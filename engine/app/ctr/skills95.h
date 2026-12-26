/* Included after card86.h. Keep the tree, rank and purchase in statsmenu. */
#include "skills95_core.h"
#include "lang93.h"

#define SK95(id,ru,en,de,fr,it,es,pl,cs) \
    static const char *const label93_##id[]={ru,en,de,fr,it,es,pl,cs}
SK95(points95,"Очки способностей","Perk points","Talentpunkte","Points d’atout","Punti talento","Puntos de ventaja","Punkty atutów","Body perků");
SK95(raise95,"Что повысить?","Raise which attribute?","Attribut erhöhen","Attribut à augmenter","Aumenta attributo","Subir atributo","Zwiększ atrybut","Zvýšit vlastnost");
SK95(take95,"A  Изучить","A  Take","A  Lernen","A  Acquérir","A  Impara","A  Adquirir","A  Naucz","A  Získat");
SK95(ask95,"Потратить 1 очко?","Spend 1 perk point?","1 Talentpunkt ausgeben?","Dépenser 1 point d’atout ?","Spendere 1 punto talento?","¿Gastar 1 punto de ventaja?","Wydać 1 punkt atutu?","Utratit 1 bod?");
SK95(max95,"Изучено","Learned","Erlernt","Acquis","Appreso","Adquirida","Zdobyto","Naučeno");
SK95(locked95,"Недоступно","Locked","Gesperrt","Verrouillé","Bloccato","Bloqueada","Zablokowano","Zamčeno");
SK95(none95,"Нет очков","No points","Keine Punkte","Aucun point","Nessun punto","Sin puntos","Brak punktów","Bez bodů");
#undef SK95

static bool skills95_wait(void) {
    OskUiContext c={.skills=osk_app_player_skills(),.level_up=osk_app_level_up};
    return tab83==SKILLS83 && ui_levelup_wanted(&c);
}

static void skills95_pad(touchPosition p,u32 *held,u32 *down) {
    if (!skills95_wait()) {
        touch86(p,held,down);
        /* The movie handles buttons before refreshing the ranks in tick. */
        if (skills95_refresh_pending()) *down&=~KEY_A;
        return;
    }
    if (*down&KEY_TOUCH) {
        int col=skills95_hit(p.px,p.py);
        if (col>=0) {
            skills95_column=col;
            *down&=~KEY_A;
        } else if (p.py>=196) *down|=p.px<160?KEY_B:KEY_A;
    }
    if (*down&KEY_B) *down|=KEY_ZL; /* leave the level unspent */
}

static u32 skills95_answer(touchPosition p) {
    if (p.py>=196) return p.px<160?KEY_B:KEY_A;
    if (p.py>=112 && p.py<182) return p.px<160?KEY_DLEFT:KEY_DRIGHT;
    return 0;
}

static void skills95_confirm(void) {
    int index,count;
    const char *title,*label;
    if (!ctr_box93(&title,&label,&index,&count)) return;
    Skills95 v=skills95_view();
    background88(SKILLS83);
    label83(0,20,320,gold83,L93(ask95),true);
    text86(8,60,304,white83,v.name,true,true);
    for (int i=0;i<2;i++) {
        int x=4+i*156;
        rect83(x,112,154,70,i==index?0x39464d:0x10171c);
        label83(x,139,154,i==index?gold83:white83,i?L93(no):L93(yes),true);
    }
    pad_button93(4,154,L93(cancel));
    pad_button93(162,154,L93(pad_select));
}

static void skills95_card(void) {
    const OskPlayerSkills *s=osk_app_player_skills();
    const OskAppCombatInfo *a=osk_app_combat_info();
    const char *names[]={L93(magicka),L93(health),L93(stamina)};
    const u32 colors[]={0x427fc0,0xbd4541,0x4c9c55};
    char text[224];
    background88(SKILLS83);
    if (!s) return;
    bool level=skills95_wait();
    if (level) {
        snprintf(text,sizeof text,L93(level),(unsigned long)s->level+1);
        label83(0,10,320,gold83,text,true);
        text86(4,35,312,white83,L93(raise95),true,true);
        pad_button93(4,154,L93(cancel));
        pad_button93(162,154,L93(ok));
    } else {
        Skills95 v=skills95_view();
        const char *action=L93(pad_select);
        snprintf(text,sizeof text,"%s: %u",L93(points95),(unsigned)s->perk_points);
        label83(4,7,312,gold83,text,true);
        if (v.form) {
            snprintf(text,sizeof text,"%s  %d/%d",v.name,v.owned,v.ranks);
            if (v.owned==v.ranks) action=L93(max95);
            else if (!v.open) action=L93(locked95);
            else action=s->perk_points?L93(take95):L93(none95);
        } else {
            char skill[96];
            swfm_skill_name(v.skill,skill,sizeof skill);
            snprintf(text,sizeof text,"%s  %.0f",skill,osk_skills_value(s,v.skill));
        }
        text86(42,30,236,white83,text,true,true);
        for (int j=-7;j<=7;j++) {
            rect83(19+abs(j),44+j,2,1,silver83);
            rect83(299-abs(j),44+j,2,1,silver83);
        }
        wrap83(card.body,62,v.form && !v.open && v.owned<v.ranks?3:4);
        if (v.form && !v.open && v.owned<v.ranks) {
            char skill[96];
            swfm_skill_name(v.skill,skill,sizeof skill);
            if (v.required[0]) snprintf(text,sizeof text,"%s: %s",ui_say("Requires"),v.required);
            else if (v.need>0) snprintf(text,sizeof text,"%s: %s %.0f",ui_say("Requires"),skill,v.need);
            else snprintf(text,sizeof text,"%s",L93(locked95));
            label83(4,120,312,0xff9988,text,true);
        }
        pad_button93(2,92,L93(pad_back));
        pad_button93(98,112,action);
        pad_button93(214,104,L93(close));
    }
    for (int i=0;i<3;i++) {
        int x=7+i*104,k=skills95_av[i];
        bool focus=level && i==skills95_column;
        if (level) {
            rect83(x-2,70,100,124,focus?0x39464d:0x10171c);
            if (focus) text86(x,85,96,gold83,"+10",true,true);
        }
        snprintf(text,sizeof text,"%.0f / %.0f",a->av[k],a->av_max[k]);
        label83(x,level?120:145,96,focus?gold83:silver83,names[i],true);
        label83(x,level?148:165,96,white83,text,true);
        gauge88(x+4,184,88,a->av[k]/fmaxf(a->av_max[k],1),colors[i]);
    }
}
