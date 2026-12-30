#include "lang93.h"
#include "../../gfx/ctr/font_atlas.c"
#include "../../gfx/ctr/title86.inc"
#include "game/skills.h"
#include "app/app_skills.h"
#include "inventory/inventory.h"
#include "ui/ui_data.h"

// consoleInit leaves the bottom display single-buffered RGB565.
static u16 page83[320*240];
enum { ink83=0x10151a, silver83=0xb3bdc2, white83=0xf5f2e7, gold83=0xe6cc91 };
static u16 rgb83(u32 c) { return ((c>>8)&0xf800)|((c>>5)&0x7e0)|((c>>3)&31); }
static void rect83(int x,int y,int w,int h,u32 c) {
    u16 v=rgb83(c);
    for (int i=x;i<x+w;i++) if ((unsigned)i<320)
        for (int j=y;j<y+h;j++) if ((unsigned)j<240) page83[i*240+239-j]=v;
}
static void diamond83(int x,int y,int r,u32 c) {
    for (int i=-r;i<=r;i++) {
        rect83(x+i,y-r+abs(i),1,1,c);
        rect83(x+i,y+r-abs(i),1,1,c);
    }
}
static void rule83(int y) {
    rect83(10,y,143,1,0x768087); rect83(168,y,142,1,0x768087);
    diamond83(160,y,5,silver83); diamond83(160,y,2,white83);
}
#include "glyph93.h"
static void text86(int x,int y,int w,u32 color,const char *s,bool centre,bool large) {
    if (!s) return;
    const u8 *adv=large?title86_adv:g_font_adv,*atlas=large?title86_4bpp:g_font_4bpp;
    int size=large?24:16;
    int right=x+w,n=0;
    for (const char *p=s;*p && n<w;) n+=adv[glyph83(&p)];
    if (large && n>=w) { text86(x,y+4,w,color,s,centre,false); return; }
    if (centre && n<w) x+=(w-n)/2;
    while (*s && x<right) {
        int c=glyph83(&s);
        for (int i=0;i<size && x+i<right;i++) for (int j=0;j<size;j++) {
            int k=((c>>4)*size+j)*size*16+(c&15)*size+i;
            int a=(atlas[k/2]>>(k&1?0:4))&15;
            if (!a || (unsigned)(x+i)>=320 || (unsigned)(y+j)>=240) continue;
            u16 *dst=page83+(x+i)*240+239-y-j;
            u32 mask=0x07e0f81f,src=rgb83(color),bg=*dst;
            src=(src|(src<<16))&mask; bg=(bg|(bg<<16))&mask;
            u32 v=(bg+(((src-bg)*((a*32+7)/15))>>5))&mask;
            *dst=v|(v>>16);
        }
        x+=adv[c];
    }
}
static void label83(int x,int y,int w,u32 color,const char *s,bool centre) {
    text86(x,y,w,color,s,centre,false);
}
static const char *wrap83(const char *s,int y,int lines) {
    while (s && *s && lines--) {
        const char *p=s,*space=NULL;
        int width=0;
        while (*p && *p!='\n' && p-s<120) {
            if (*p==' ') space=p;
            const char *next=p;
            width+=g_font_adv[glyph83(&next)];
            if (width>290) { if (space && space>s) p=space; break; }
            p=next;
        }
        char line[128];
        memcpy(line,s,p-s); line[p-s]=0;
        if (y>=0) label83(12,y,296,white83,line,false);
        s=p; while (*s==' ' || *s=='\n') s++;
        y+=18;
    }
    return s;
}
static void show83(const char *shot) {
    u8 *dst=gfxGetFramebuffer(GFX_BOTTOM,GFX_LEFT,NULL,NULL);
    memcpy(dst,page83,sizeof page83);
    GSPGPU_FlushDataCache(dst,sizeof page83);
    if (shot) {
        FILE *fp=fopen(shot,"wb");
        if (fp) { fwrite(page83,1,sizeof page83,fp); fclose(fp); }
    }
}
enum { HOME83,SKILLS83,MAGIC83,ITEMS83,MAP83,JOURNAL83 };
static int tab83,row83,first83,total83,zoom83=1;
static const char *title83(int tab) {
    const char *titles[]={"",L93(skills),L93(magic),L93(items),L93(map),L93(quests)};
    return titles[tab];
}
#include "style189.h"
#include "radar88.h"
extern const char *ctr93_action_prompt(void);
static int talk_cursor93(const OskDialogueView *d);
static struct {
    u32 speaker,turn;
    int first,selected,page;
    bool more,valid;
} talk_panel93;
enum { TALK_ROWS93=4, TALK_Y93=34, TALK_H93=40 };
#include "keycap93.h"
static void pad_button93(int x,int w,const char *label) {
    rect83(x,200,w,36,0x10171c);
    rect83(x+2,200,w-4,1,0x7d817c);
    rect83(x+2,235,w-4,1,0x485052);
    if ((*label=='A' || *label=='B' || *label=='X' || *label=='Y') && label[1]==' ') {
        for (int j=0;j<24;j++) for (int i=0;i<24;i++) {
            u32 c=keycap93(*label,i,j,24);
            if (c>>24) rect83(x+6+i,206+j,1,1,c);
        }
        label83(x+32,210,w-34,white83,label+3,true);
    } else text86(x,206,w,gold83,label,true,true);
}
#include "wheel188.h"
static void home83(const OskDialogueView *d) {
    if (d && d->active) {
        background88(5);
        int sel=talk_cursor93(d);
        if (!talk_panel93.valid || talk_panel93.speaker!=d->speaker || talk_panel93.turn!=d->turn ||
            talk_panel93.selected!=sel) {
            talk_panel93.page=0;
            talk_panel93.first=sel/TALK_ROWS93*TALK_ROWS93;
        }
        talk_panel93.valid=true;
        talk_panel93.speaker=d->speaker;
        talk_panel93.turn=d->turn;
        talk_panel93.selected=sel;
        text86(8,3,304,gold83,d->speaker_name,true,true); rule83(30);
        if (d->speaking) {
            const char *line=d->line;
            for (int i=0;i<talk_panel93.page;i++) line=wrap83(line,-200,8);
            line=wrap83(line,40,8);
            talk_panel93.more=line && *line;
        } else {
            int start=talk_panel93.first;
            for (int i=start;i<(int)d->nchoices && i<start+TALK_ROWS93;i++) {
                int y=TALK_Y93+(i-start)*TALK_H93;
                rect83(5,y,310,38,i==sel?0x415766:0x1b2a34);
                if (i==sel) rect83(5,y,3,38,gold83);
                const char *rest=wrap83(d->choices[i],-32,1);
                wrap83(d->choices[i],y+(rest && *rest?1:11),2);
            }
            talk_panel93.more=start+TALK_ROWS93<(int)d->nchoices;
        }
        if (d->speaking?talk_panel93.page:talk_panel93.first) pad_button93(4,38,"<");
        pad_button93(45,99,L93(leave));
        if (d->speaking || (d->nchoices && sel>=talk_panel93.first && sel<talk_panel93.first+TALK_ROWS93))
            pad_button93(147,128,d->speaking?L93(skip):L93(reply));
        if (talk_panel93.more) pad_button93(278,38,">");
        return;
    }
    talk_panel93.valid=false;
    mist_panel189();
    for (int y=23;y<=186;y+=163) {
        rect83(9,y,302,1,0x879498);
        for (int x=9;x<100;x+=80) {
            diamond83(x,y,3,silver83); diamond83(319-x,y,3,silver83);
        }
    }
    char buf[64];
    const OskPlayerSkills *s=osk_app_player_skills();
    int minutes=(int)(scene->hour*60);
    snprintf(buf,sizeof buf,L93(level),(unsigned long)(s?s->level:1));
    small189(0,3,90,silver83,buf,true);
    snprintf(buf,sizeof buf,"%02d:%02d",minutes/60,minutes%60);
    small189(231,3,89,silver83,buf,true);
    float dist=0;
    const OskUiMarker *place=osk_ui_map_nearest(scene->map_pos,scene->map_world,1,&dist);
    type189(lower189,90,11,140,white83,place && dist<5000?place->at.name:L93(skyrim),true,true);
    radar88();
    wheel_draw188();
    const OskAppCombatInfo *a=osk_app_combat_info();
    const int order[]={1,0,2};
    const u32 color[]={0xb43734,0x366aba,0x4d973f};
    for (int i=0;i<3;i++) {
        int k=order[i],x=12+i*102;
        snprintf(buf,sizeof buf,"%.0f / %.0f",a->av[k],a->av_max[k]);
        small189(x,188,92,white83,buf,true);
        gauge88(x,209,92,a->av[k]/fmaxf(1,a->av_max[k]),color[k]);
    }
    const char *prompt=ctr93_action_prompt();
    if (prompt && *prompt) {
        char line[OSK_PROMPT_LEN+8];
        bool crime=!strncmp(prompt,"~!",2);
        snprintf(line,sizeof line,"%s%s",*prompt=='~'?"A  ":"",prompt+(*prompt=='~')+crime);
        for (char *p=line;*p;p++) if (*p=='\n' || *p=='\r') *p=' ';
        small189(4,219,312,crime?0xff6464:white83,line,true);
    } else small189(4,219,312,white83,L93(home),true);
}
static void journal83(u32 form) {
    static OskUiJournalQuest quests[160];
    static u32 forms[2048];
    OskQuestSys *qs=osk_quest_app_sys();
    u32 total=0;
    if (qs) {
        u32 nt=osk_quest_list_touched(qs,forms,OSK_ARRAY_COUNT(forms));
        for (u32 i=0;i<nt && total<OSK_ARRAY_COUNT(quests);i++) {
            u32 f=forms[i],t=osk_quest_type(qs,f);
            int done=osk_quest_is_completed(qs,f),run=osk_quest_is_running(qs,f);
            if (!done && !run) continue;
            const char *name=osk_quest_name(qs,f);
            if (t==6 || t==0) continue;
            if (!name[0] || !strcmp(name,osk_quest_edid(qs,f))) continue;
            OskUiJournalObjective obj;
            if (!osk_ui_journal_objectives(qs,f,&obj,1) && !osk_quest_journal_entry(qs,f)) continue;
            char title[OSK_NAME_LEN];
            osk_quest_fill_text(qs,f,name,title,sizeof title);
            OskUiJournalQuest *q=&quests[total++];
            memset(q,0,sizeof *q);
            q->form=f;
            q->completed=(u8)(done!=0);
            osk_ui_sanitize(q->name,sizeof q->name,title);
        }
    }
    background88(JOURNAL83);
    label83(0,6,320,white83,title83(JOURNAL83),true);
    rule83(28);
    int sel=-1;
    for (u32 i=0;i<total;i++) if (quests[i].form==form) { sel=(int)i; break; }
    if (!total) label83(0,94,320,silver83,L93(empty),true);
    else {
        int first=sel>4?sel-4:0;
        if (first+9>(int)total) first=(int)total>9?(int)total-9:0;
        for (int i=first;i<(int)total && i<first+9;i++) {
            int y=38+19*(i-first);
            bool selected=i==sel;
            if (selected) { rect83(6,y-1,308,18,0x344049); diamond83(15,y+8,4,white83); }
            label83(25,y,282,selected?white83:silver83,quests[i].name,false);
        }
    }
    label83(0,219,320,gold83,L93(navigate),true);
}
static void list83(u32 down) {
    static OskUiSpell spells[256];
    static OskUiJournalQuest quests[128];
    static u16 items[OSK_INV_PLAYER_CAP];
    OskInventory *inv=osk_inv_player();
    const OskUiMagic *magic=osk_app_ui_magic();
    const OskPlayerSkills *s=osk_app_player_skills();
    char buf[160],detail[256]="";
    rect83(0,0,320,240,ink83);
    label83(0,6,320,white83,title83(tab83),true); rule83(29);
    label83(15,6,20,silver83,"<",true); label83(285,6,20,silver83,">",true);
    if (tab83==MAP83) {
        if ((down&KEY_R) && zoom83<8) zoom83*=2;
        if ((down&KEY_L) && zoom83>1) zoom83/=2;
        int cx=floorf(scene->map_pos[0]/HZ_GRID)-HZ_X0,cy=floorf(scene->map_pos[1]/HZ_GRID)-HZ_Y0;
        for (int x=8;x<312;x++) for (int y=38;y<205;y++) {
            int i=cx+(x-160)/zoom83,j=cy+(121-y)/zoom83;
            if ((unsigned)i>=HZ_WIDTH || (unsigned)j>=HZ_HEIGHT) continue;
            HzPoint p=hz_points[j*HZ_WIDTH+i];
            if (p.valid) rect83(x,y,1,1,(p.rgb[0]<<16)|(p.rgb[1]<<8)|p.rgb[2]);
        }
        diamond83(160,121,7,ink83); diamond83(160,121,6,white83);
        rect83(159,119,3,5,gold83);
        label83(0,219,320,silver83,L93(zoom),true);
        return;
    }
    total83=tab83==SKILLS83?(s?OSK_SKILL_COUNT:0):
        tab83==MAGIC83?magic->list(spells,256):
        tab83==ITEMS83?osk_inv_list(inv,OSK_ICAT_ALL,items,OSK_INV_PLAYER_CAP):
        osk_ui_journal_build(osk_quest_app_sys(),quests,128);
    if (down&KEY_DUP) row83--;
    if (down&KEY_DDOWN) row83++;
    if (row83>=total83) row83=total83-1;
    if (row83<0) row83=0;
    first83=row83>3?row83-3:0;
    if (first83+7>total83) first83=total83>7?total83-7:0;
    if (!total83) label83(0,94,320,silver83,L93(empty),true);
    for (int i=first83;i<total83 && i<first83+7;i++) {
        int y=38+19*(i-first83);
        bool sel=i==row83;
        if (sel) { rect83(6,y-1,308,18,0x344049); diamond83(15,y+8,4,white83); }
        if (tab83==SKILLS83) {
            snprintf(buf,sizeof buf,"%s   %.0f",app_skills_name(i),s->base[i]);
            if (sel) snprintf(detail,sizeof detail,L93(xp),s->xp[i],osk_skills_xp_needed(s,i));
        } else if (tab83==MAGIC83) {
            OskUiSpell *p=spells+i;
            ui_spell_name(p,buf,sizeof buf);
            if (sel) {
                snprintf(detail,sizeof detail,L93(cost),p->equip?L93(equipped):"",p->cost);
                if (p->kind!=OSK_UI_ACTIVE && (down&(KEY_L|KEY_R|KEY_A))) {
                    magic->select(p->form,!!(down&KEY_L)); list83(0); return;
                }
            }
        } else if (tab83==ITEMS83) {
            OskInvStack *st=inv->s+items[i];
            OskItemInfo info={0}; osk_inv_stack_info(st,&info);
            bool worn=st->flags&OSK_INVF_EQUIPPED;
            snprintf(buf,sizeof buf,"%s%s  (%ld)",worn?"* ":"",info.name,(long)st->count);
            if (sel) {
                snprintf(detail,sizeof detail,L93(weight),info.weight,osk_inv_weight(inv));
                if (down&KEY_A) {
                    if (info.kind==OSK_ITEM_WEAPON || info.kind==OSK_ITEM_ARMOR || info.kind==OSK_ITEM_AMMO)
                        osk_inv_equip(st->form,!worn);
                    else osk_inv_use(st->form);
                    list83(0); return;
                }
            }
        } else {
            snprintf(buf,sizeof buf,"%s",quests[i].name);
            OskUiJournalObjective obj;
            if (sel && osk_ui_journal_objectives(osk_quest_app_sys(),quests[i].form,&obj,1))
                snprintf(detail,sizeof detail,"%s",obj.text);
        }
        label83(25,y,282,sel?white83:silver83,buf,false);
    }
    wrap83(detail,174,2); rule83(214);
    label83(0,220,320,gold83,tab83==ITEMS83?L93(equip):
            tab83==MAGIC83?L93(hands):L93(navigate),true);
}
