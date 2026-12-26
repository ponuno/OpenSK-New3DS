/* Only included in the patched CTR translation unit. */
#include "hud95_state.h"
#include "glyph93.h"
extern const u8 g_font_adv[480]; /* panel83.h */
static Hud95 hud95_state;
const Hud95 *ctr95_hud(void) { return &hud95_state; }

/* Prefer a direct, unobstructed hostile capsule over the shared last-hit
 * target. Before the first blow, use the nearest engaged hostile. Never
 * change CB.enemy_ref: the combat system owns its timeout and identity. */
static int hud95_target(const OskFrameView *view, int have_hit) {
    int nearest=-1, hostile=0;
    float best=1e30f;
    for (u32 i=0;i<CB.cap_n;i++) {
        const OskCombatant *c=CB.cap_cbt[i];
        if (!c || c->ref_id!=CB.cap_ref[i]) c=osk_combatant_get(CB.cap_ref[i]);
        if (!c || !(c->flags&OSK_CBT_F_HOSTILE) || (c->flags&OSK_CBT_F_DEAD) || c->av.cur[0]<=0) continue;
        hostile=1;
        if (have_hit || !(c->flags&OSK_CBT_F_IN_COMBAT) || c->searches) continue;
        const float *p=CB.caps[i].feet;
        float x=p[0]-A.player.pos[0],y=p[1]-A.player.pos[1],z=p[2]-A.player.pos[2];
        float d=x*x+y*y+z*z;
        if (d<best) best=d,nearest=(int)i;
    }
    if (!hostile) return -1;
    float fwd[3],eye[3];
    aim_ray(view,fwd,eye);
    OskActorPick pick;
    int i=cb_cap(osk_actors_pick(eye,fwd,3000.f,0,&pick));
    if (i>=0) {
        const OskCombatant *c=osk_combatant_get(CB.cap_ref[i]);
        OskRayHit hit;
        if (c && (c->flags&OSK_CBT_F_HOSTILE) && !(c->flags&OSK_CBT_F_DEAD) && c->av.cur[0]>0 &&
            (!osk_collision_raycast(A.col,eye,fwd,pick.dist,&hit) || hit.distance+2.f>=pick.dist)) return i;
    }
    return nearest;
}

/* Split long translations into timed lines at a space or a glyph boundary.
 * The queue stores the untouched UTF-8 so later additions still coalesce. */
static int hud95_page(const char *text,int *page,char out[256]) {
    while (*text) {
        const char *end=text,*space=NULL;
        int width=0;
        while (*end && *end!='\n') {
            const char *p=end;
            int c=glyph83(&p);
            if (c<32) c=' ';
            if (c==' ') space=end;
            if ((width+=g_font_adv[c])>246) {
                if (space && space>text) end=space;
                break;
            }
            end=p;
        }
        if (!*page) {
            snprintf(out,256,"%.*s",(int)(end-text),text);
            return 1;
        }
        --*page;
        text=end;
        while (*text==' ' || *text=='\n') text++;
    }
    return 0;
}

/* The rect HUD never advances either movie FIFO. Give each objective
 * its own reading time, even when appended to a title in the same tick. */
static void hud95_notices(Hud95 *s,OskHud *h,float dt) {
    s->note[0]=s->message[0]=0;
    if (h->note_count) {
        OskHudNote *n=h->notes;
        int page=(int)(h->note_t/3.f);
        int shown=hud95_page(n->title,&page,s->note);
        for (int i=0;!shown && i<n->obj_count;i++) shown=hud95_page(n->obj[i],&page,s->note);
        if (shown) h->note_t+=dt;
        else {
            memmove(n,n+1,--h->note_count*sizeof *n);
            h->note_t=0;
        }
    }
    if (h->msg_qn) {
        OskHudMsg *m=h->msg_q;
        int page=(int)(m->frame/60.f);
        if (hud95_page(m->text,&page,s->message)) m->frame+=dt*(h->msg_qn>2?48.f:24.f);
        else memmove(m,m+1,--h->msg_qn*sizeof *m);
    }
}

static void hud95_capture(const OskHudInput *in,const OskFrameView *view) {
    Hud95 *s=&hud95_state;
    if (in->hidden || in->dead || osk_dialogue_active() || CB.hud_fade>=1.f) {
        s->visible=0;
        return;
    }
    float dt=fminf(.25f,fmaxf(0,in->dt));
    if (!s->visible) memset(s,0,sizeof *s);
    s->visible=1;
    s->yaw=in->view_yaw;
    s->marker_n=in->markers?in->marker_count:0;
    if (s->marker_n>OSK_HUD_MAX_MARKERS) s->marker_n=OSK_HUD_MAX_MARKERS;
    if (s->marker_n) memcpy(s->markers,in->markers,s->marker_n*sizeof *s->markers);
    s->float_n=in->floats?in->float_count:0;
    if (s->float_n>8) s->float_n=8;
    if (s->float_n) memcpy(s->targets,in->floats,s->float_n*sizeof *s->targets);
    const char *label=in->sneak_label?in->sneak_label:"";
    if (in->sneaking && (!s->sneak || strcmp(label,s->label))) {
        snprintf(s->label,sizeof s->label,"%s",label);
        s->label_time=2.f;
    } else s->label_time=fmaxf(0,s->label_time-dt);
    s->sneak=in->sneaking;
    s->detection=in->detection;
    int i=hud95_target(view,in->enemy_name!=NULL);
    if (i>=0) {
        u32 ref=CB.cap_ref[i];
        if (!s->enemy || s->ref!=ref) cb_name(ref,CB.caps[i].id,s->name,sizeof s->name);
        s->enemy=1;
        s->ref=ref;
        s->hp=osk_av_fraction(&osk_combatant_get(ref)->av,OSK_AV_HEALTH);
    } else {
        s->enemy=in->enemy_name!=NULL;
        s->ref=in->enemy_ref;
        s->hp=in->enemy_health;
        if (s->enemy) snprintf(s->name,sizeof s->name,"%s",in->enemy_name);
    }
    s->damage=CB.pc.av.cur[0]<s->last_health-.01f?.45f:fmaxf(0,s->damage-dt);
    /* FL is the engine's GetHit/low-health heartbeat, including its pause and cadence. */
    if (FL.low && FL.heart_t>1.5f) s->damage=fmaxf(s->damage,(FL.heart_t-1.5f)*.45f);
    s->hurting=app_magic_player_hurting();
    s->last_health=CB.pc.av.cur[0];
    s->magic=in->flash_magicka?.8f:fmaxf(0,s->magic-dt);
    s->stamina=in->flash_stamina?.8f:fmaxf(0,s->stamina-dt);
    s->warning=in->shout_flash?.8f:fmaxf(0,s->warning-dt);
    s->shout=in->has_shout?in->shout:1.f;
    s->ammo=in->ammo_shown;
    if (s->ammo) snprintf(s->arrows,sizeof s->arrows,"%ld  %s",(long)in->ammo_count,in->ammo_name?in->ammo_name:"");
    s->charged=in->charge_shown[1];
    s->charge=in->charge[1];
    hud95_notices(s,&CB.hud,dt);
}
