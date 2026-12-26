// Riverwood dialogue packer v2: real DIAL/INFO/NPC_/QUST/GLOB records from
// Skyrim.esm into dialogue.bin with topic conditions, speaker metadata, factions,
// quest stages and global values. Included inside namespace river by ctr_river.inc.
#pragma once

static u16 dlg_rd16(const u8 *p) { u16 v; std::memcpy(&v,p,2); return v; }
static u32 dlg_rd32(const u8 *p) { u32 v; std::memcpy(&v,p,4); return v; }
static float dlg_rdf(const u8 *p) { float v; std::memcpy(&v,p,4); return v; }

static bool dlg_form_p1(u16 f) {
    switch (f) {
    case 47: case 56: case 58: case 59: case 67: case 71: case 72: case 73: case 74:
    case 136: case 172: case 182: case 310: case 403: case 426: case 444: return true;
    default: return false;
    }
}
static const char *dlg_func_name(u16 f) {
    switch (f) {
    case 46: return "GetDead"; case 47: return "GetItemCount"; case 48: return "GetGold";
    case 50: return "GetTalkedToPC"; case 56: return "GetQuestRunning"; case 58: return "GetStage";
    case 59: return "GetStageDone"; case 67: return "GetInCell"; case 70: return "GetIsSex";
    case 71: return "GetInFaction"; case 72: return "GetIsID"; case 73: return "GetFactionRank";
    case 74: return "GetGlobalValue"; case 130: return "GetPCIsRace"; case 131: return "GetPCIsSex";
    case 426: return "GetIsVoiceType"; case 566: return "GetIsAliasRef"; case 629: return "GetVMQuestVariable";
    case 630: return "GetVMScriptVariable"; case 624: return "GetInContainer";
    default: return nullptr;
    }
}

struct DlgBuildInfo {
    u32 dial=0, form=0, speaker=0;
    u16 flags=0;
    std::vector<std::string> lines;
    std::vector<RwDlgCond> conds;
};

static bool build_dialogue(const LoadOrder &db, const std::string &data_root,
                           std::vector<u8> &outfile) {
    static_assert(sizeof(RwDlgHeader)==80,"header layout");
    static_assert(sizeof(RwDlgText)==12,"text layout");
    static_assert(sizeof(RwDlgTopic)==24,"topic layout");
    static_assert(sizeof(RwDlgNpc)==40,"npc layout");
    static_assert(sizeof(RwDlgCond)==20,"cond layout");
    static_assert(sizeof(RwDlgFaction)==8,"faction layout");
    static_assert(sizeof(RwDlgQuest)==12,"quest layout");
    static_assert(sizeof(RwDlgGlobal)==8,"global layout");
    std::string data=data_root;
    if (!data.empty() && data.back()!='/' && data.back()!='\\') data.push_back('/');
    StringTables st;
    int tables=st.load_for_plugin(data+"Strings","Skyrim.esm","russian");
    if (!tables) {
        std::cerr<<"dialogue: no Russian string tables in "<<data<<"Strings\n";
        return false;
    }
    auto lstr=[&](const Record &r,const Subrecord *s)->std::string {
        if (!s) return {};
        const Plugin &p=*db.plugins()[r.plugin];
        if (!p.localized()) return std::string((const char *)s->data,strnlen((const char *)s->data,s->size));
        if (s->size<4) return {};
        u32 id=dlg_rd32(s->data); std::string out;
        if (!id || !st.find(p.name,id,out)) return {};
        return out;
    };
    auto read_conds=[&](const Record &rec,const RecordData &d,std::vector<RwDlgCond> &out) {
        for (const Subrecord &s : d.subs()) {
            if (s.type!=tag("CTDA") || s.size<28) continue;
            RwDlgCond c{};
            u8 t=s.data[0]; c.op=(u8)(t>>5); u8 fl=(u8)(t&0x1F);
            c.flags=(fl&0x01)?1:0; // OR-with-next
            bool use_glob=(fl&0x04)!=0;
            if (use_glob) c.flags|=2;
            bool alias=(fl&0x06)!=0;
            c.func=dlg_rd16(s.data+8);
            c.value=use_glob?0.f:dlg_rdf(s.data+4);
            c.run_on=(u8)(dlg_rd32(s.data+20)&0xFF);
            u32 raw1=dlg_rd32(s.data+12), raw2=dlg_rd32(s.data+16);
            c.param1=(!alias && dlg_form_p1(c.func))?db.resolve(rec.plugin,raw1):raw1;
            c.param2=raw2; // GetStageDone stage index
            out.push_back(c);
        }
    };
    struct DialM { std::string edid, prompt, subtype; std::vector<u32> infos; std::vector<RwDlgCond> conds; };
    std::unordered_map<u32,DialM> dials;
    std::unordered_map<u32,u32> info_dial;
    std::unordered_map<u32,std::string> quest_edid;
    std::unordered_map<u32,float> glob_value;
    std::unordered_map<std::string,u32> cell_ids;
    u32 cur=0;
    for (const Record &r : db.records()) {
        if (r.type==tag("DIAL")) {
            cur=r.form_id; DialM m; RecordData d;
            if (db.read(r,d)) {
                m.edid=d.zstring(tag("EDID"));
                m.prompt=lstr(r,d.find(tag("FULL")));
                if (auto sn=d.find(tag("SNAM")); sn && sn->size>=4) m.subtype=tag_str(dlg_rd32(sn->data));
                read_conds(r,d,m.conds);
            }
            dials[r.form_id]=m;
        } else if (r.type==tag("INFO") && cur) {
            info_dial[r.form_id]=cur;
            auto it=dials.find(cur);
            if (it!=dials.end()) it->second.infos.push_back(r.form_id);
        } else if (r.type==tag("QUST")) {
            RecordData d; if (db.read(r,d)) quest_edid[r.form_id]=d.zstring(tag("EDID"));
        } else if (r.type==tag("GLOB")) {
            RecordData d; if (db.read(r,d)) { auto s=d.find(tag("DATA")); if (s && s->size>=4) glob_value[r.form_id]=dlg_rdf(s->data); }
        } else if (r.type==tag("CELL")) {
            RecordData d; if (db.read(r,d)) { std::string e=d.zstring(tag("EDID")); if (!e.empty()) cell_ids[e]=r.form_id; }
        }
    }
    auto read_info=[&](u32 id,DlgBuildInfo &bi)->bool {
        bi=DlgBuildInfo{}; bi.form=id;
        const Record *r=db.winner(id);
        if (!r) { std::cerr<<"dialogue: INFO "<<std::hex<<id<<std::dec<<" missing\n"; return false; }
        RecordData d;
        if (!db.read(*r,d)) return false;
        auto dit=info_dial.find(id);
        if (dit==info_dial.end()) { std::cerr<<"dialogue: INFO "<<std::hex<<id<<std::dec<<" has no DIAL\n"; return false; }
        bi.dial=dit->second;
        if (auto s=d.find(tag("ANAM")); s && s->size>=4) bi.speaker=dlg_rd32(s->data);
        if (auto s=d.find(tag("ENAM")); s && s->size>=4) bi.flags=dlg_rd16(s->data);
        else if (auto s=d.find(tag("DATA")); s && s->size>=4) bi.flags=dlg_rd16(s->data+2);
        read_conds(*r,d,bi.conds);
        bool have=false;
        for (const Subrecord &s : d.subs()) {
            if (s.type==tag("TRDT") && s.size>=16) have=true;
            else if (s.type==tag("NAM1") && have) {
                std::string line=lstr(*r,&s); have=false;
                if (!line.empty()) bi.lines.push_back(std::move(line));
            }
        }
        if (bi.lines.empty()) {
            std::cerr<<"dialogue: INFO "<<std::hex<<id<<std::dec<<" has no response text\n";
            return false;
        }
        return true;
    };
    // Generic hellos from the voice-type topic, used only when an NPC has no
    // Riverwood-specific HELO line (Ralof).
    auto voice_greets=[&](u32 vtc)->std::vector<u32> {
        std::vector<u32> out;
        for (const auto &kv : dials) {
            if (kv.second.subtype!="HELO" || kv.second.edid!="DialogueGenericHello") continue;
            for (u32 iid : kv.second.infos) {
                const Record *r=db.winner(iid); RecordData d;
                if (!r || !db.read(*r,d)) continue;
                bool match=false, ok=true;
                for (const Subrecord &s : d.subs()) {
                    if (s.type!=tag("CTDA") || s.size<28) continue;
                    u8 fl=(u8)(s.data[0]&0x1F); u8 op=(u8)(s.data[0]>>5); u16 fn=dlg_rd16(s.data+8);
                    u32 p1=(! (fl&0x06)) ? db.resolve(r->plugin,dlg_rd32(s.data+12)) : dlg_rd32(s.data+12);
                    float val=dlg_rdf(s.data+4);
                    if (fn==426 && op==0 && val==1.0f && !(fl&0x06)) {
                        if (p1==vtc) { match=true; continue; }
                        if (p1>0xFFF && db.winner(p1) && db.winner(p1)->type==tag("VTYP")) continue;
                    }
                    ok=false; break;
                }
                if (!match || !ok) continue;
                DlgBuildInfo bi;
                if (!read_info(iid,bi)) continue;
                if (bi.lines.size()!=1 || bi.lines[0].size()>100) continue;
                bool seen=false;
                for (u32 g : out) {
                    DlgBuildInfo old;
                    if (read_info(g,old) && old.lines.size()==1 && old.lines[0]==bi.lines[0]) { seen=true; break; }
                }
                if (seen) continue;
                out.push_back(iid);
                if (out.size()>=5) return out;
            }
        }
        return out;
    };
    std::vector<RwDlgNpc> npcs;
    std::vector<RwDlgTopic> topics;
    std::vector<RwDlgText> greets, resps;
    std::vector<RwDlgCond> conds;
    std::vector<RwDlgFaction> faction_rows;
    std::vector<u8> text;
    auto add_text=[&](const std::string &s,u32 &off)->bool {
        if (s.empty() || s.size()>65534 || text.size()+s.size()>16*1024*1024) return false;
        off=(u32)text.size(); text.insert(text.end(),s.begin(),s.end()); return true;
    };
    struct NpcSpec { const char *edid; u32 form; u32 vtc; const char *cell_edid; std::vector<u32> greets, topics; };
    std::vector<NpcSpec> specs={
        {"Alvor",0x13475,0x13ae6,"",{0x45468,0x45469,0x4546a,0x4546d},
         {0xbabe2,0x56b24,0x56b22,0xbc913}},
        {"Ralof",0x2bf9d,0x13ae6,"",{},
         {0x56aa8,0x56aac,0x56aa9,0x56aaa,0xde1a0,0x17224}},
        {"Sven",0x1347f,0x13ad1,"",{0x4540a,0x4540c,0x45410,0x45411},
         {0xbb965,0xbb964,0x5c823,0x5c824}},
        {"Faendal",0x13480,0x13ad2,"",{0xbcd00,0x4543a,0x4543c,0x4543d},
         {0x5c825,0x5c822,0x5c82e,0xada60}},
        {"CamillaValerius",0x1347b,0x13adc,"",{0x45459,0x4545a,0x4545b,0x4545d},
         {0x5c83a,0x5c833,0x17e04}},
        {"Gerdur",0x1347c,0x13ae7,"",{0x453ff,0x45400,0x45401,0x45402,0x45403},
         {0xfe2d3,0xfe2d4,0x56ab1,0xdf1f2,0xdf1fd,0xdf1fa,0xdf1f3,0xdf1f4}},
        {"Orgnar",0x13479,0x13ada,"RiverwoodSleepingGiantInn",
         {0x45441,0x45442,0x45447,0x45448},
         {0x153b8,0xd5538,0xd553a,0x21109,0x453ed,0x8ec3e}},
        {"Delphine",0x13478,0x14432,"RiverwoodSleepingGiantInn",
         {0x4544c,0x4544d,0x45450,0x45451},
         {0x9cc9c,0x453eb,0xc65a1,0x32909,0x32901}},
        {"LucanValerius",0x1347a,0x13ad5,"RiverwoodRiverwoodTrader",
         {0x4545f,0x45460,0x45461,0x45462},
         {0xbb962,0x8afa2}},
    };
    for (auto &spec : specs) {
        const Record *nr=db.winner(spec.form); RecordData nd;
        if (!nr || !db.read(*nr,nd)) { std::cerr<<"dialogue: NPC_ "<<spec.edid<<" missing\n"; return false; }
        std::string name=lstr(*nr,nd.find(tag("FULL")));
        if (name.empty()) { std::cerr<<"dialogue: NPC_ "<<spec.edid<<" has no name\n"; return false; }
        RwDlgNpc np{}; np.form_id=spec.form;
        if (auto s=nd.find(tag("VTCK")); s && s->size>=4) np.voice_type=db.resolve(nr->plugin,dlg_rd32(s->data));
        if (!np.voice_type) np.voice_type=spec.vtc;
        if (auto s=nd.find(tag("RNAM")); s && s->size>=4) np.race=db.resolve(nr->plugin,dlg_rd32(s->data));
        if (auto s=nd.find(tag("ACBS")); s && s->size>=4) np.sex=(u16)(dlg_rd32(s->data)&1);
        if (spec.cell_edid && spec.cell_edid[0]) {
            auto it=cell_ids.find(spec.cell_edid);
            if (it==cell_ids.end()) { std::cerr<<"dialogue: CELL "<<spec.cell_edid<<" missing\n"; return false; }
            np.cell=it->second;
        }
        np.faction_first=(u32)faction_rows.size();
        for (const Subrecord &s : nd.subs()) {
            if (s.type!=tag("SNAM") || s.size<8) continue;
            RwDlgFaction fr{};
            fr.form_id=db.resolve(nr->plugin,dlg_rd32(s.data));
            fr.rank=(u8)(dlg_rd32(s.data+4)&0xFF);
            faction_rows.push_back(fr);
        }
        np.faction_count=(u16)(faction_rows.size()-np.faction_first);
        if (!add_text(name,np.name_off)) return false;
        np.name_len=(u16)name.size();
        std::vector<u32> gl=spec.greets;
        if (gl.empty()) gl=voice_greets(spec.vtc);
        if (gl.empty()) { std::cerr<<"dialogue: NPC_ "<<spec.edid<<" has no greetings\n"; return false; }
        np.first_greet=(u16)greets.size();
        for (u32 gid : gl) {
            DlgBuildInfo bi;
            if (!read_info(gid,bi)) return false;
            RwDlgText gt{}; std::string payload;
            for (size_t i=0;i<bi.lines.size();++i) { if (i) payload.push_back('\n'); payload+=bi.lines[i]; }
            if (!add_text(payload,gt.text_off)) return false;
            gt.text_len=(u16)payload.size(); gt.info_id=gid; gt.flags=bi.flags;
            greets.push_back(gt);
        }
        np.greet_count=(u16)(greets.size()-np.first_greet);
        np.first_topic=(u16)topics.size();
        for (u32 iid : spec.topics) {
            DlgBuildInfo bi;
            if (!read_info(iid,bi)) return false;
            auto dt=dials.find(bi.dial);
            if (dt==dials.end() || dt->second.prompt.empty()) {
                std::cerr<<"dialogue: INFO "<<std::hex<<iid<<std::dec<<" topic prompt empty\n"; return false;
            }
            RwDlgTopic tp{};
            if (!add_text(dt->second.prompt,tp.prompt_off)) return false;
            tp.prompt_len=(u16)dt->second.prompt.size();
            std::string payload;
            for (size_t i=0;i<bi.lines.size();++i) { if (i) payload.push_back('\n'); payload+=bi.lines[i]; }
            if (payload.empty() || payload.size()>RW_DLG_MAX_RESPONSE) {
                std::cerr<<"dialogue: INFO "<<std::hex<<iid<<std::dec<<" payload "<<payload.size()<<" bytes rejected\n";
                return false;
            }
            RwDlgText rt{};
            if (!add_text(payload,rt.text_off)) return false;
            rt.text_len=(u16)payload.size(); rt.info_id=iid; rt.flags=bi.flags;
            tp.first=(u32)resps.size(); tp.count=1; resps.push_back(rt);
            tp.cond_first=(u32)conds.size();
            for (auto &c : dt->second.conds) conds.push_back(c);
            for (auto &c : bi.conds) conds.push_back(c);
            tp.cond_count=(u32)conds.size()-tp.cond_first;
            topics.push_back(tp);
            std::cout<<"dialogue topic "<<spec.edid<<" ["<<dt->second.edid<<"] info 0x"<<std::hex<<iid<<std::dec
                     <<" prompt "<<tp.prompt_len<<"B reply "<<bi.lines.size()<<" lines conds "<<tp.cond_count<<'\n';
        }
        np.topic_count=(u16)(topics.size()-np.first_topic);
        npcs.push_back(np);
        std::cout<<"dialogue NPC "<<spec.edid<<": name "<<np.name_len<<"B, "<<np.greet_count<<" greetings, "
                 <<np.topic_count<<" topics, "<<np.faction_count<<" factions, vtc "<<std::hex<<np.voice_type
                 <<" cell "<<np.cell<<std::dec<<'\n';
    }
    std::set<u32> quest_forms, global_forms;
    std::map<u16,int> census;
    for (auto &c : conds) {
        census[c.func]++;
        if (c.func==56 || c.func==58 || c.func==59) quest_forms.insert(c.param1);
        else if (c.func==74) global_forms.insert(c.param1);
    }
    std::vector<RwDlgQuest> quest_rows;
    std::vector<RwDlgGlobal> global_rows;
    for (u32 f : quest_forms) {
        RwDlgQuest q{}; q.form_id=f;
        auto it=quest_edid.find(f);
        if (it!=quest_edid.end() && !it->second.empty()) {
            std::string &e=it->second;
            if (text.size()+e.size()<16*1024*1024) {
                q.edid_off=(u32)text.size(); q.edid_len=(u16)e.size();
                text.insert(text.end(),e.begin(),e.end());
            }
        }
        quest_rows.push_back(q);
    }
    for (u32 f : global_forms) {
        float v=0; auto it=glob_value.find(f); if (it!=glob_value.end()) v=it->second;
        RwDlgGlobal g{}; g.form_id=f; g.value=v; global_rows.push_back(g);
    }
    RwDlgHeader h{};
    h.magic=RW_DLG_MAGIC;
    h.npc_count=(u32)npcs.size(); h.topic_count=(u32)topics.size();
    h.greet_count=(u32)greets.size(); h.response_count=(u32)resps.size();
    h.cond_count=(u32)conds.size(); h.faction_count=(u32)faction_rows.size();
    h.quest_count=(u32)quest_rows.size(); h.global_count=(u32)global_rows.size();
    size_t off=sizeof(h);
    h.npc_off=(u32)off; off+=npcs.size()*sizeof(RwDlgNpc);
    h.topic_off=(u32)off; off+=topics.size()*sizeof(RwDlgTopic);
    h.greet_off=(u32)off; off+=greets.size()*sizeof(RwDlgText);
    h.response_off=(u32)off; off+=resps.size()*sizeof(RwDlgText);
    h.cond_off=(u32)off; off+=conds.size()*sizeof(RwDlgCond);
    h.faction_off=(u32)off; off+=faction_rows.size()*sizeof(RwDlgFaction);
    h.quest_off=(u32)off; off+=quest_rows.size()*sizeof(RwDlgQuest);
    h.global_off=(u32)off; off+=global_rows.size()*sizeof(RwDlgGlobal);
    h.text_off=(u32)off; h.text_size=(u32)text.size(); off+=text.size();
    h.total_size=(u32)off;
    outfile.assign(off,0);
    u8 *p=outfile.data();
    std::memcpy(p,&h,sizeof(h)); p+=sizeof(h);
    auto putv=[&](const auto &v) { if (!v.empty()) { std::memcpy(p,v.data(),v.size()*sizeof(v[0])); p+=v.size()*sizeof(v[0]); } };
    putv(npcs); putv(topics); putv(greets); putv(resps); putv(conds);
    putv(faction_rows); putv(quest_rows); putv(global_rows);
    if (!text.empty()) { std::memcpy(p,text.data(),text.size()); p+=text.size(); }
    if ((size_t)(p-outfile.data())!=off) { std::cerr<<"dialogue: serialization size mismatch\n"; return false; }
    std::cout<<"dialogue.bin "<<outfile.size()<<" bytes: "<<npcs.size()<<" NPCs, "<<topics.size()<<" topics, "
             <<greets.size()<<" greetings, "<<resps.size()<<" responses, "<<conds.size()<<" conditions, "
             <<faction_rows.size()<<" factions, "<<quest_rows.size()<<" quests, "<<global_rows.size()<<" globals, text "
             <<text.size()<<"B (string tables "<<tables<<")\n";
    std::cout<<"dialogue condition census:";
    for (auto &kv : census) {
        const char *nm=dlg_func_name(kv.first);
        if (nm) std::cout<<' '<<nm<<'='<<kv.second;
        else std::cout<<" f"<<kv.first<<'='<<kv.second;
    }
    std::cout<<'\n';
    return true;
}
