// Quest journal + merchant items packer (journal.bin v1). Included inside
// namespace river by ctr_river.inc. Reads real QUST/INFO/CONT records.
#pragma once

static u16 jr_rd16(const u8 *p) { u16 v; std::memcpy(&v,p,2); return v; }
static u32 jr_rd32(const u8 *p) { u32 v; std::memcpy(&v,p,4); return v; }
static float jr_rdf(const u8 *p) { float v; std::memcpy(&v,p,4); return v; }

static bool build_journal(const LoadOrder &db, const std::string &data_root, std::vector<u8> &outfile) {
    static_assert(sizeof(RwJournalHeader)==56,"journal header");
    static_assert(sizeof(RwJournalQuest)==24,"journal quest");
    static_assert(sizeof(RwJournalLog)==12,"journal log");
    static_assert(sizeof(RwItemDef)==24,"item def");
    static_assert(sizeof(RwStock)==12,"stock");
    static_assert(sizeof(RwMiscText)==12,"misc");
    std::string data=data_root;
    if (!data.empty() && data.back()!='/' && data.back()!='\\') data.push_back('/');
    StringTables st;
    int tables=st.load_for_plugin(data+"Strings","Skyrim.esm","russian");
    if (!tables) { std::cerr<<"journal: no Russian string tables\n"; return false; }
    auto lstr=[&](const Record &r,const Subrecord *s)->std::string {
        if (!s) return {};
        const Plugin &p=*db.plugins()[r.plugin];
        if (!p.localized()) return std::string((const char *)s->data,strnlen((const char *)s->data,s->size));
        if (s->size<4) return {};
        u32 id=jr_rd32(s->data); std::string out;
        if (!id || !st.find(p.name,id,out)) return {};
        return out;
    };
    auto info_text=[&](u32 id)->std::string {
        const Record *r=db.winner(id); RecordData d;
        if (!r || !db.read(*r,d)) return {};
        bool have=false;
        for (const Subrecord &s : d.subs()) {
            if (s.type==tag("TRDT") && s.size>=16) have=true;
            else if (s.type==tag("NAM1") && have) return lstr(*r,&s);
        }
        return {};
    };
    struct CondS { u16 func; u8 op; u32 param1; float val; };
    struct Cand { std::string text; std::vector<CondS> conds; };
    struct JQuestTmp { u32 form; std::string edid, name; std::vector<std::pair<u16,std::string>> logs; };
    std::vector<JQuestTmp> quests;
    size_t total_logs=0;
    // mode: 0 = MS13 (prefer Lucan-alive text), 1 = MQ102 (Ralof branch),
    // 2 = FreeformRiverwood01 (objectives), 3 = generic (prefer unconditional text).
    auto add_quest=[&](const Record *qr,const std::string &edid,int mode,JQuestTmp &out)->int {
        RecordData d;
        if (!qr || qr->type!=tag("QUST") || !db.read(*qr,d)) return 0;
        std::string name=lstr(*qr,d.find(tag("FULL")));
        if (name.empty()) return 0;
        std::map<u16,std::vector<Cand>> cands;
        std::vector<std::string> objectives;
        bool in_obj=false; u16 stage=0; std::vector<CondS> pending;
        for (const Subrecord &s : d.subs()) {
            if (s.type==tag("INDX") && s.size>=2) { stage=jr_rd16(s.data); pending.clear(); in_obj=false; }
            else if (s.type==tag("QSDT")) { pending.clear(); }
            else if (s.type==tag("CTDA") && s.size>=28) {
                CondS c{}; u8 t=s.data[0]; c.op=(u8)(t>>5); c.func=jr_rd16(s.data+8); c.val=jr_rdf(s.data+4);
                bool alias=(t&0x06)!=0; bool useglob=(t&0x04)!=0;
                u32 raw=jr_rd32(s.data+12);
                c.param1=(!alias && !useglob && (c.func==56||c.func==58||c.func==59||c.func==74||c.func==71||c.func==72||c.func==426))?db.resolve(qr->plugin,raw):raw;
                pending.push_back(c);
            } else if (s.type==tag("CNAM")) {
                std::string t=lstr(*qr,&s);
                if (!t.empty()) cands[stage].push_back({t,pending});
                pending.clear();
            } else if (s.type==tag("QOBJ")) { in_obj=true; }
            else if (s.type==tag("NNAM") && in_obj) {
                std::string t=lstr(*qr,&s);
                if (!t.empty()) objectives.push_back(t);
            } else if (s.type==tag("ANAM") && in_obj) in_obj=false;
        }
        std::map<u16,std::string> chosen;
        if (mode==2) {
            if (objectives.size()<4) return 0;
            chosen[10]=objectives[2]+"\n"+objectives[3];   // Sven branch
            chosen[110]=objectives[0]+"\n"+objectives[1];  // Faendal branch
        } else {
            for (auto &kv : cands) {
                std::string pick;
                if (mode==1) {
                    for (auto &c : kv.second) {
                        bool ralof=false, hadvar=false;
                        for (auto &k : c.conds) if (k.func==59 && k.param1==0x2610a && k.op==0 && k.val>0.5f) ralof=true;
                        for (auto &k : c.conds) if (k.param1==0x2bf9c) hadvar=true;
                        if (ralof && !hadvar) { pick=c.text; break; }
                    }
                } else if (mode==0) {
                    for (auto &c : kv.second) {
                        bool camilla_only=false;
                        for (auto &k : c.conds) if (k.func==46 && k.op==0 && k.val>0.5f) camilla_only=true;
                        if (!camilla_only) { pick=c.text; break; }
                    }
                } else {
                    for (auto &c : kv.second)
                        if (c.conds.empty() && c.text.find('<')==std::string::npos) { pick=c.text; break; }
                    if (pick.empty())
                        for (auto &c : kv.second)
                            if (c.text.find('<')==std::string::npos) { pick=c.text; break; }
                }
                if (pick.empty() && !kv.second.empty() && mode!=3) pick=kv.second.front().text;
                if (pick.empty() && !kv.second.empty() && mode==3 && kv.second.front().text.find('<')==std::string::npos) pick=kv.second.front().text;
                if (!pick.empty()) chosen[kv.first]=pick;
            }
        }
        if (chosen.empty()) return 0;
        out=JQuestTmp{}; out.form=qr->form_id; out.edid=edid; out.name=name;
        for (auto &kv : chosen) out.logs.push_back({kv.first,kv.second});
        return 1;
    };
    struct JSpec { const char *edid; u32 form; int mode; };
    std::vector<JSpec> specs={
        {"MQ102",0x4e50d,1},
        {"FreeformRiverwood01",0x74a83,2},
        {"MS13",0x39645,0},
    };
    std::set<u32> special_forms;
    for (auto &spec : specs) {
        special_forms.insert(spec.form);
        const Record *qr=db.winner(spec.form); JQuestTmp jq;
        if (!add_quest(qr,spec.edid,spec.mode,jq)) {
            std::cerr<<"journal: special QUST "<<spec.edid<<" missing name/logs\n"; return false;
        }
        total_logs+=jq.logs.size();
        std::cout<<"journal quest "<<spec.edid<<" form 0x"<<std::hex<<spec.form<<std::dec<<" stages:";
        for (auto &lg : jq.logs) std::cout<<' '<<lg.first;
        std::cout<<'\n';
        quests.push_back(std::move(jq));
    }
    int extra_quests=0; size_t extra_logs=0;
    for (const Record &r : db.records()) {
        if (r.type!=tag("QUST") || db.winner(r.form_id)!=&r || special_forms.count(r.form_id)) continue;
        if (quests.size()>=RW_JOURNAL_MAX_QUESTS) break;
        RecordData d;
        if (!db.read(r,d)) continue;
        std::string edid=d.zstring(tag("EDID"));
        std::string raw=lstr(r,d.find(tag("FULL")));
        if (raw.empty() || raw.find('<')!=std::string::npos) continue;
        JQuestTmp jq;
        if (!add_quest(&r,edid,3,jq)) continue;
        if (total_logs+jq.logs.size()>RW_JOURNAL_MAX_LOGS) continue;
        total_logs+=jq.logs.size(); extra_logs+=jq.logs.size(); extra_quests++;
        quests.push_back(std::move(jq));
    }
    std::cout<<"journal generic quests "<<extra_quests<<" with "<<extra_logs<<" stage logs; total "
             <<quests.size()<<" quests / "<<total_logs<<" logs\n";
    // Merchant stock: concrete items of Lucan's ESM chest.
    struct ItemTmp { u32 form; std::string name; u32 value; u16 flags; };
    std::vector<ItemTmp> items;
    struct StockTmp { u32 form; u32 price; int stock; };
    std::vector<StockTmp> stock;
    const Record *chest=nullptr;
    for (auto &r : db.records()) {
        if (r.type!=tag("CONT") || db.winner(r.form_id)!=&r) continue;
        RecordData d; if (!db.read(r,d)) continue;
        if (d.zstring(tag("EDID"))=="MerchantRiverwoodTraderChest") { chest=&r; break; }
    }
    if (!chest) { std::cerr<<"journal: MerchantRiverwoodTraderChest missing\n"; return false; }
    {
        RecordData cd; db.read(*chest,cd);
        for (const Subrecord &s : cd.subs()) {
            if (s.type!=tag("CNTO") || s.size<8) continue;
            u32 item=db.resolve(chest->plugin,jr_rd32(s.data)); u32 cnt=jr_rd32(s.data+4);
            const Record *ir=db.winner(item);
            if (!ir || !(ir->type==tag("ALCH")||ir->type==tag("BOOK")||ir->type==tag("ARMO")||ir->type==tag("WEAP")||
                         ir->type==tag("MISC")||ir->type==tag("INGR")||ir->type==tag("AMMO")||ir->type==tag("SLGM")||ir->type==tag("SCRL"))) continue;
            RecordData id; if (!db.read(*ir,id)) continue;
            std::string nm=lstr(*ir,id.find(tag("FULL")));
            if (nm.empty()) continue;
            u32 val=0;
            if (ir->type==tag("ALCH")) { if (auto e=id.find(tag("ENIT")); e && e->size>=4) val=jr_rd32(e->data); }
            else if (ir->type==tag("BOOK")) { if (auto e=id.find(tag("DATA")); e && e->size>=12) val=jr_rd32(e->data+8); }
            else { if (auto e=id.find(tag("DATA")); e && e->size>=4) val=jr_rd32(e->data); }
            if (val==0) val=1;
            bool found=false;
            for (auto &it : items) if (it.form==item) { found=true; break; }
            u16 iflags=RW_ITEM_SELLABLE;
            if (ir->type==tag("BOOK")) iflags|=RW_ITEM_SPELL_TOME;
            if (ir->type==tag("ARMO")) iflags|=RW_ITEM_APPAREL;
            if (ir->type==tag("ALCH")) iflags|=RW_ITEM_POTION;
            if (!found) items.push_back({item,nm,val,iflags});
            bool sf=false;
            for (auto &sr : stock) if (sr.form==item) { sr.stock+=(int)cnt; sf=true; break; }
            if (!sf) stock.push_back({item,val,cnt?(int)cnt:1});
        }
    }
    if (items.empty()) { std::cerr<<"journal: merchant chest has no concrete items\n"; return false; }
    std::vector<RwMiscText> misc;
    std::vector<u8> text;
    auto add_text=[&](const std::string &s,u32 &off)->bool {
        if (s.empty() || s.size()>65534 || text.size()+s.size()>16*1024*1024) return false;
        off=(u32)text.size(); text.insert(text.end(),s.begin(),s.end()); return true;
    };
    std::vector<RwJournalQuest> quest_rows;
    std::vector<RwJournalLog> log_rows;
    for (auto &q : quests) {
        RwJournalQuest row{}; row.form_id=q.form;
        if (!add_text(q.name,row.name_off)) return false;
        row.name_len=(u16)q.name.size(); row.log_first=(u32)log_rows.size(); row.flags=1;
        for (auto &lg : q.logs) {
            RwJournalLog lr{}; lr.stage=lg.first;
            if (!add_text(lg.second,lr.text_off)) return false;
            lr.text_len=(u16)lg.second.size(); log_rows.push_back(lr);
        }
        row.log_count=(u16)q.logs.size();
        quest_rows.push_back(row);
    }
    std::vector<RwItemDef> item_rows;
    for (auto &it : items) {
        RwItemDef row{}; row.form_id=it.form; row.value=it.value; row.flags=it.flags;
        if (!add_text(it.name,row.name_off)) return false;
        row.name_len=(u16)it.name.size(); item_rows.push_back(row);
    }
    std::vector<RwStock> stock_rows;
    for (auto &s : stock) stock_rows.push_back({s.form,s.price,s.stock});
    struct MiscSpec { u32 id, info; };
    MiscSpec mspec[]={{RW_MISC_RENT_SUCCESS,0x9cc9b},{RW_MISC_RENT_ALREADY,0x9cc9a},{RW_MISC_RENT_POOR,0x9cc9c}};
    for (auto &ms : mspec) {
        std::string t=info_text(ms.info);
        if (t.empty()) { std::cerr<<"journal: rent INFO 0x"<<std::hex<<ms.info<<std::dec<<" missing\n"; return false; }
        RwMiscText row{}; row.id=ms.id;
        if (!add_text(t,row.text_off)) return false;
        row.text_len=(u16)t.size(); misc.push_back(row);
    }
    RwJournalHeader h{}; h.magic=RW_JOURNAL_MAGIC;
    h.quest_count=(u32)quest_rows.size(); h.log_count=(u32)log_rows.size();
    h.item_count=(u32)item_rows.size(); h.stock_count=(u32)stock_rows.size(); h.misc_count=(u32)misc.size();
    size_t off=sizeof(h);
    h.quest_off=(u32)off; off+=quest_rows.size()*sizeof(RwJournalQuest);
    h.log_off=(u32)off; off+=log_rows.size()*sizeof(RwJournalLog);
    h.item_off=(u32)off; off+=item_rows.size()*sizeof(RwItemDef);
    h.stock_off=(u32)off; off+=stock_rows.size()*sizeof(RwStock);
    h.misc_off=(u32)off; off+=misc.size()*sizeof(RwMiscText);
    h.text_off=(u32)off; h.text_size=(u32)text.size(); off+=text.size();
    h.total_size=(u32)off;
    outfile.assign(off,0);
    u8 *p=outfile.data(); std::memcpy(p,&h,sizeof(h)); p+=sizeof(h);
    auto putv=[&](const auto &v) { if (!v.empty()) { std::memcpy(p,v.data(),v.size()*sizeof(v[0])); p+=v.size()*sizeof(v[0]); } };
    putv(quest_rows); putv(log_rows); putv(item_rows); putv(stock_rows); putv(misc);
    if (!text.empty()) { std::memcpy(p,text.data(),text.size()); p+=text.size(); }
    if ((size_t)(p-outfile.data())!=off) { std::cerr<<"journal: serialization mismatch\n"; return false; }
    std::cout<<"journal.bin "<<outfile.size()<<" bytes: "<<quest_rows.size()<<" quests, "<<log_rows.size()<<" logs, "
             <<item_rows.size()<<" items, "<<stock_rows.size()<<" stock, "<<misc.size()<<" misc, text "<<text.size()<<"B\n";
    std::cout<<"journal stock:";
    for (auto &s : stock_rows) std::cout<<" 0x"<<std::hex<<s.item_form<<std::dec<<"@"<<s.price<<"x"<<s.stock;
    std::cout<<'\n';
    return true;
}
