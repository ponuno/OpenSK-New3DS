/* The movie still supplies the sorted, localized game records and model
 * assets. Only this controller owns focus, touch hit testing and rendering. */
#include "catalog188.h"
static struct {
    int category,focus,count,row,gems,saved,drag,repeat,dir,detail_page;
    int motion,from;
    u64 changed;
    int counts[11];
    u16 index[OSK_INV_PLAYER_CAP];
    Row188 selected;
    Detail188 detail;
    u32 revision;
    bool ready,dirty,grid,card_dirty,texture_valid,bottom_valid,more;
    char weight[32],gold[32];
} browse188;
static bool shelf188(void) { return tab83==ITEMS83 || tab83==MAGIC83; }
static int categories188(void) { return tab83==MAGIC83?10:11; }
static const char *category188(int n) {
    if (!n) return L93(favorites);
    if (n==1) return L93(all188);
    if (tab83==MAGIC83) {
        static const int av[]={18,21,20,19,22};
        if (n<7) return app_skills_name(av[n-2]-OSK_AV_FIRST_SKILL);
        return n==7?L93(shouts188):n==8?L93(powers188):L93(active188);
    }
    const char *const names[]={L93(weapons188),L93(apparel188),L93(potions188),L93(scrolls188),
        L93(food188),L93(ingredients188),L93(books188),L93(keys188),L93(misc188)};
    return names[n-2];
}
static bool entry188(int i,Row188 *r,Detail188 *d) {
    if (browse188.gems) {
        OskItemInfo it={0};
        u32 form=ctr_gem188(i,0);
        if (!form || !osk_items_get(form,&it)) return false;
        *r=(Row188){.form=form,.count=1,.kind=it.kind};
        snprintf(r->name,sizeof r->name,"%s",it.name);
        if (d) d->model=form;
        return true;
    }
    return tab83==MAGIC83?ctr_spell188(i,r,d):ctr_item188(i,r,d);
}
static void reset188(void) {
    memset(&browse188,0,sizeof browse188);
    browse188.category=browse188.focus=1;
    browse188.drag=-1;
    browse188.dirty=true;
}
static void refresh188(void) {
    typeof(browse188) *b=&browse188;
    if (b->dirty) {
        b->count=0;
        int n=b->gems?b->gems:tab83==MAGIC83?ctr_spells188():ctr_items188();
        if (!b->gems) memset(b->counts,0,sizeof b->counts);
        for (int i=0;i<n && i<OSK_INV_PLAYER_CAP;i++) {
            Row188 r;
            if (!entry188(i,&r,NULL)) continue;
            if (!b->gems) {
                b->counts[1]++;
                if (r.favorite) b->counts[0]++;
                if (r.category>1 && r.category<11) b->counts[r.category]++;
                if (b->category==0?!r.favorite:b->category!=1 && b->category!=(int)r.category) continue;
            }
            b->index[b->count++]=i;
        }
        if (b->row>=b->count) b->row=b->count?b->count-1:0;
        b->revision=osk_inv_player()->revision;
        if (tab83==ITEMS83) ctr_totals188(b->weight,sizeof b->weight,b->gold,sizeof b->gold);
        b->ready=b->card_dirty=true; b->dirty=false;
    }
    if (b->card_dirty) {
        b->selected=(Row188){0}; b->detail=(Detail188){0};
        if (b->count) entry188(b->index[b->row],&b->selected,&b->detail);
        /* Description numbers are wrapped in Scaleform font markup. */
        char *out=b->detail.description;
        for (const char *s=out;*s;) {
            if (!strncmp(s,"<font ",6) || !strncmp(s,"</font>",7)) {
                s=strchr(s,'>');
                if (!s) break;
                s++;
            } else *out++=*s++;
        }
        *out=0;
        b->detail_page=0;
        b->card_dirty=b->texture_valid=b->bottom_valid=false;
    }
    ui_swf.item=b->grid?0:b->detail.model;
    memcpy(card.name,b->selected.name,sizeof card.name);
}
static void choose188(int n) {
    browse188.motion=0;
    browse188.focus=browse188.category=n;
    browse188.row=0;
    browse188.grid=false;
    browse188.dirty=true;
}
static void select188(int k) {
    typeof(browse188) *b=&browse188;
    if (b->row==k) return;
    b->from=b->row%5;
    b->motion=b->row/5==k/5?1:0;
    b->changed=osGetTime();
    b->row=k;
    b->card_dirty=true;
}
static void touch188(touchPosition t,u32 *down) {
    typeof(browse188) *b=&browse188;
    int x=t.px,y=t.py;
    if (!b->ready) return;
    if (*down&KEY_TOUCH) {
        b->drag=-1;
        if (y>=198) {
            *down|=b->grid||b->gems?(x<160?KEY_B:KEY_A):(x<106?KEY_B:x<214?KEY_X:KEY_A);
        } else if (b->grid) {
            if (y>=38) {
                int k=(y-38)/40*3+x*3/320;
                if (k<categories188()) choose188(k);
            }
        } else if (y<38 && !b->gems) {
            *down|=x<52?KEY_DLEFT:x>=268?KEY_DRIGHT:KEY_B;
        } else if (y>=40 && y<195) {
            b->drag=y;
            int k=b->row/5*5+(y-40)/31;
            if (k<b->count) select188(k);
        }
    } else if (b->drag>=0 && abs(y-b->drag)>=25) {
        *down|=y<b->drag?KEY_DDOWN:KEY_DUP;
        b->drag=y;
    }
}
/* Consume the native list keys before the movie sees them. Quantity and
 * message boxes, books and other submenus retain their own input. */
static void input188(u32 held,u32 down) {
    typeof(browse188) *b=&browse188;
    if (down&KEY_START) { osk_ui_open(OSK_UI_NONE); return; }
    if (!b->ready) { if (down&KEY_B) osk_ui_open(OSK_UI_NONE); return; }
    if ((down&KEY_ZR) && !b->grid) {
        b->detail_page=b->more?b->detail_page+1:0;
        b->texture_valid=false;
    }
    int dir=(held&KEY_CPAD_UP)?-1:(held&KEY_CPAD_DOWN)?1:0;
    if (!dir && !b->grid) dir=(held&KEY_DUP)?-1:(held&KEY_DDOWN)?1:0;
    bool first=dir!=b->dir;
    b->dir=dir;
    if (dir && (first || --b->repeat<=0)) {
        down|=dir<0?KEY_DUP:KEY_DDOWN;
        b->repeat=first?10:3;
    }
    int dy=(down&KEY_DDOWN)?1:(down&KEY_DUP)?-1:0;
    int dx=(down&KEY_DRIGHT)?1:(down&KEY_DLEFT)?-1:0;
    int n=categories188();
    if (down&KEY_B) {
        b->motion=0;
        b->texture_valid=b->bottom_valid=false;
        if (b->gems) { b->gems=0; b->row=b->saved; b->dirty=true; }
        else if (b->grid) osk_ui_open(OSK_UI_NONE);
        else { b->grid=true; b->focus=b->category; }
        return;
    }
    if (b->grid) {
        if (dx || dy) b->texture_valid=b->bottom_valid=false;
        if (dy) {
            int next=b->focus+dy*3;
            if (next<0) next=b->focus%3+3*((n-1-b->focus%3)/3);
            if (next>=n) next=b->focus%3;
            b->focus=next;
        } else b->focus=(b->focus+dx+n)%n;
        if (down&KEY_A) choose188(b->focus);
        return;
    }
    if (dx && !b->gems) { choose188((b->category+dx+n)%n); return; }
    if (!b->count || b->dirty || b->revision!=osk_inv_player()->revision) return;
    if (dy) { select188((b->row+dy+b->count)%b->count); return; }
    int i=b->index[b->row];
    if (b->gems) {
        if (down&KEY_A) { ctr_gem188(i,1); b->gems=0; b->row=b->saved; b->dirty=true; }
        return;
    }
    if ((down&KEY_SELECT) && tab83==ITEMS83) {
        b->gems=ctr_gems188(i);
        if (b->gems) { b->saved=b->row; b->row=0; b->dirty=true; }
        return;
    }
    u32 action=down&KEY_X?OSK_BTN_TRIANGLE:down&KEY_Y?OSK_BTN_SQUARE:down&KEY_L?OSK_BTN_L:
               down&KEY_R?OSK_BTN_R:down&KEY_A?OSK_BTN_CROSS:0;
    if (!action) return;
    b->motion=0;
    if (tab83==MAGIC83) ctr_cast188(i,action);
    else ctr_use188(i,action);
    b->dirty=true;
}
static void hint188(int x,int w,const char *label) {
    if (!label || !*label) return;
    int pad=(w-25-length189(label+3,false))/2;
    if (pad<2) pad=2;
    key189(x+pad+10,219,*label);
    small189(x+pad+25,211,w-pad-25,white83,label+3,false);
}
static void list188(void) {
    typeof(browse188) *b=&browse188;
    mist_panel189();
    silver189(lower189,34); silver189(lower189,199);
    if (!b->ready) { small189(0,105,320,silver83,L93(loading),true); return; }
    if (b->grid) {
        type189(lower189,0,16,320,white83,title83(tab83),true,true);
        for (int k=0;k<categories188();k++) {
            int x=(k%3)*107,y=39+k/3*40;
            char count[16]; snprintf(count,sizeof count,"%d",b->counts[k]);
            if (k==b->focus) { rect83(x+2,y,102,37,0x32383d); diamond83(x+26,y+27,4,white83); }
            small189(x+3,y+1,101,b->counts[k]||k==b->focus?white83:0x879096,category188(k),true);
            small189(x+3,y+19,101,silver83,count,true);
        }
        hint188(0,160,L93(leave)); hint188(160,160,L93(pad_select)); return;
    }
    char buf[64];
    snprintf(buf,sizeof buf,"%d/%d",b->count?b->row+1:0,b->count);
    if (!b->gems) {
        for (int s=-1;s<=1;s+=2) for (int j=-6;j<=6;j++)
            rect83(159+s*(144-abs(j)),16+j,2,1,silver83);
    }
    type189(lower189,78,16,164,white83,b->gems?L93(charge188):category188(b->category),true,true);
    small189(242,8,54,silver83,buf,true);
    if (!b->count) small189(0,108,320,silver83,L93(empty),true);
    int start=b->row/5*5;
    if (b->count) {
        int cy=40+31*(b->row%5);
        if (b->motion) {
            float t=fminf(1,(osGetTime()-b->changed)/80.f);
            cy+=(int)roundf(31*(b->from-b->row%5)*(1-t)*(1-t));
            if (t>=1) b->motion=0;
        }
        for (int x=5;x<315;x++) for (int j=1;j<29;j++) {
            u16 *p=pixel189(lower189,x,cy+j);
            *p=blend189(*p,rgb83(0xb9cbd6),j==1 || j==28?14:7-x/55);
        }
        diamond83(15,cy+15,5,white83); diamond83(15,cy+15,2,white83);
    } else b->motion=0;
    for (int k=start;k<b->count && k<start+5;k++) {
        int y=40+(k-start)*31;
        bool on=k==b->row;
        Row188 r;
        if (!entry188(b->index[k],&r,NULL)) continue;
        char name[232];
        if (r.count>1) snprintf(name,sizeof name,"%s (%ld)",r.name,(long)r.count);
        else snprintf(name,sizeof name,"%s",r.name);
        small189(29,y+7,230,r.stolen?0xff9990:on?white83:silver83,name,false);
        if (r.favorite) small189(260,y+7,14,white83,"*",true);
        if (r.equip) small189(275,y+7,37,white83,r.equip==2?"L":r.equip==3?"R":r.equip==4?"L+R":"+ ",true);
    }
    hint188(0,b->gems?160:106,L93(pad_back));
    if (!b->count) return;
    if (b->gems) { hint188(160,160,L93(pad_select)); return; }
    Row188 *r=&b->selected;
    if (tab83==MAGIC83 && r->kind==OSK_UI_ACTIVE) return;
    hint188(106,108,L93(fav));
    const char *a=L93(pad_select);
    if (tab83==ITEMS83) {
        if (r->kind==OSK_ITEM_BOOK) a=L93(read188);
        else if (r->kind==OSK_ITEM_WEAPON || r->kind==OSK_ITEM_AMMO || r->kind==OSK_ITEM_ARMOR ||
                 r->kind==OSK_ITEM_LIGHT || r->kind==OSK_ITEM_SCROLL)
            a=r->equip && r->equip!=2?L93(remove188):L93(wear188);
        else a=L93(use188);
    }
    hint188(214,106,a);
}
static void paint188(void) {
    typeof(browse188) *b=&browse188;
    Row188 *r=&b->selected;
    Detail188 *d=&b->detail;
    char buf[256];
    fill189(upper189,0,0,400,112,0x080c10); silver189(upper189,6);
    if (b->grid || !b->count) {
        type189(upper189,0,38,400,white83,category188(b->grid?b->focus:b->category),true,true);
        snprintf(buf,sizeof buf,"%d",b->counts[b->grid?b->focus:b->category]);
        type189(upper189,0,71,400,silver83,b->ready?buf:L93(loading),true,false);
    } else {
        type189(upper189,28,22,344,white83,r->name,true,true);
        if (tab83==ITEMS83) {
            bool armor=r->kind==OSK_ITEM_ARMOR;
            if (armor || r->kind==OSK_ITEM_WEAPON || r->kind==OSK_ITEM_AMMO) {
                snprintf(buf,sizeof buf,"%s %d",armor?L93(armor188):L93(damage188),d->stat);
                type189(upper189,3,44,110,white83,buf,true,false);
                if (d->delta) {
                    snprintf(buf,sizeof buf,"%+d",d->delta);
                    type189(upper189,113,44,38,d->delta>0?0x9ade94:0xff8980,buf,true,false);
                }
            }
            snprintf(buf,sizeof buf,"%s %.1f",L93(weight188),d->weight);
            type189(upper189,151,44,110,white83,buf,true,false);
            snprintf(buf,sizeof buf,"%s %d",L93(price188),d->value);
            type189(upper189,261,44,138,white83,buf,true,false);
            snprintf(buf,sizeof buf,L93(gold),b->weight,b->gold);
        } else {
            if (r->kind==OSK_UI_SPELL) {
                static const char *const ranks[]={"Novice","Apprentice","Adept","Expert","Master"};
                const char *const local[]={L93(novice188),L93(apprentice188),L93(adept188),L93(expert188),L93(master188)};
                const char *level=d->level;
                for (int i=0;i<5;i++) if (!strcmp(level,ranks[i])) { level=local[i]; break; }
                snprintf(buf,sizeof buf,"%s  %s  %s %s",category188(r->category),level,L93(cost188),d->cost);
            }
            else if (r->kind==OSK_UI_ACTIVE) snprintf(buf,sizeof buf,"%s  %.0f s",d->level,d->remaining);
            else if (r->kind==OSK_UI_SHOUT) snprintf(buf,sizeof buf,"%s  %d/3     %s s",L93(shouts188),d->words,d->cost);
            else snprintf(buf,sizeof buf,"%s    %s",L93(powers188),!strcmp(d->cost,"At Will")?L93(free188):L93(daily188));
            type189(upper189,2,44,396,white83,buf,true,false);
            snprintf(buf,sizeof buf,"%s",r->kind==OSK_UI_SHOUT?L93(unlock188):r->kind==OSK_UI_SPELL?L93(hand):"");
        }
        b->more=false;
        if (*d->description) {
            const char *body=d->description;
            for (int k=0;k<b->detail_page && *body;k++) body=wrap189(body,false);
            b->more=*wrap189(body,true)!=0;
            if (b->more || b->detail_page) type189(upper189,372,22,28,white83,"ZR",true,false);
        }
        else if (tab83==ITEMS83 && !b->gems) {
            type189(upper189,0,69,200,silver83,L93(drop188),true,false);
            if (r->kind==OSK_ITEM_WEAPON || r->kind==OSK_ITEM_SCROLL) type189(upper189,200,69,200,silver83,L93(hand),true,false);
        }
        fill189(upper189,10,91,380,1,0x566068);
        type189(upper189,0,101,400,silver83,buf,true,false);
    }
}
static void top188(void) {
    C3D_Tex *tex=canvas84();
    if (!tex) return;
    if (!browse188.texture_valid) {
        paint188();
        for (unsigned x=0;x<400;x++) for (unsigned y=0;y<112;y++)
            ((u16*)tex->data)[tile84(x,y,512)]=*pixel189(upper189,x,y);
        C3D_TexFlush(tex);
        browse188.texture_valid=true; browse188.bottom_valid=false;
    }
    pages84[panel84].u=400.f/512; pages84[panel84].v=112.f/256;
    SwfQuad q={.x={0,960,960,0},.y={290.1333f,290.1333f,544,544},.u1=1,.v1=1,.rgba=0xd4ffffff};
    poly84(panel84,&q);
}
