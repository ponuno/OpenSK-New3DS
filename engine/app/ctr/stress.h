// Test 44: after town(), reload the frame-119 snapshot three more times and check the restored
// outdoor Riverwood state (position, health, level, inventory, the fight NPC alive again) plus
// bounded memory drift between the settled rounds. Included after batch.h: uses town.h's
// step/idle/settle/scene and main.c's save_test, ctr_bulk_stats and OSK_LOGI.
// Round 1 sets the reference; rounds 2-3 must match it (position/health within tolerance,
// level/inventory exact) and memory drift must stay within the byte tolerances below.
enum { CTR91_ROUNDS=3, CTR91_WORLD=0x3c, CTR91_FIGHT_NPC=0x13482,
       CTR91_POS_TOL=4, CTR91_HP_TOL=1, /* world units, health points */
       CTR91_HEAP_TOL=512<<10, CTR91_LINEAR_TOL=1<<20, CTR91_BULK_TOL=512<<10, CTR91_PEAK_TOL=1<<20 }; /* bytes */
typedef struct {
    float pos[3],hp;
    unsigned long heap,linear,bulk,peak;
    unsigned level,stacks,failed;
    int items,gold;
} Ctr44Round;
static bool stress(void) {
    Ctr44Round base={0};
    if (!osk_actors_is_dead(CTR91_FIGHT_NPC))
        OSK_LOGI("CTR91 stress DIAG fight npc %08lx not dead before the first reload",(unsigned long)CTR91_FIGHT_NPC);
    for (unsigned round=1;round<=CTR91_ROUNDS;++round) {
        if (!save_test(true)) { OSK_LOGI("CTR91 stress round %u FAIL reload",round); osk_log_flush(); return false; }
        if (!settle(0) || !idle(45)) { OSK_LOGI("CTR91 stress round %u FAIL settle or idle",round); osk_log_flush(); return false; }
        Ctr44Round cur={0};
        const OskAppCombatInfo *c=osk_app_combat_info();
        const OskPlayerSkills *sk=osk_app_player_skills();
        OskInventory *p=osk_inv_player();
        struct mallinfo info=mallinfo();
        OskHeapStats hs;
        cur.failed=ctr_bulk_stats(&hs);
        cur.heap=(unsigned long)info.uordblks;
        cur.linear=(unsigned long)linearSpaceFree();
        cur.bulk=(unsigned long)hs.used;
        cur.peak=(unsigned long)hs.peak_used;
        if (scene) memcpy(cur.pos,scene->player_pos,sizeof cur.pos);
        if (c) cur.hp=c->av[0];
        if (sk) cur.level=sk->level;
        if (p) {
            cur.stacks=p->n;
            for (unsigned i=0;i<p->n;++i) cur.items+=p->s[i].count;
            cur.gold=osk_inv_count(p,OSK_FORM_GOLD);
        }
        int npc_dead=osk_actors_is_dead(CTR91_FIGHT_NPC);
        if (!scene || scene->interior || scene->location_form!=CTR91_WORLD || !c || c->dead ||
            !isfinite(cur.hp) || !isfinite(cur.pos[0]) || !isfinite(cur.pos[1]) || !isfinite(cur.pos[2]) ||
            cur.hp<=0 || cur.hp>c->av_max[0]+CTR91_HP_TOL || !sk || !cur.level || !p || npc_dead || cur.failed) {
            OSK_LOGI("CTR91 stress round %u FAIL state interior %u loc %08lx hp %.1f max %.1f dead %u level %u stacks %u npc dead %d",
                     round,scene?(unsigned)scene->interior:1,scene?(unsigned long)scene->location_form:0ul,
                     cur.hp,c?c->av_max[0]:-1.f,c?(unsigned)c->dead:1,cur.level,cur.stacks,npc_dead);
            osk_log_flush();
            return false;
        }
        if (round==1) base=cur;
        else {
            float dx=cur.pos[0]-base.pos[0],dy=cur.pos[1]-base.pos[1],dz=cur.pos[2]-base.pos[2];
            float drift=sqrtf(dx*dx+dy*dy+dz*dz);
            long dheap=(long)cur.heap-(long)base.heap,dlinear=(long)cur.linear-(long)base.linear;
            long dbulk=(long)cur.bulk-(long)base.bulk,dpeak=(long)cur.peak-(long)base.peak;
            if (drift>CTR91_POS_TOL || fabsf(cur.hp-base.hp)>CTR91_HP_TOL ||
                cur.level!=base.level || cur.stacks!=base.stacks || cur.items!=base.items || cur.gold!=base.gold ||
                labs(dheap)>CTR91_HEAP_TOL || labs(dlinear)>CTR91_LINEAR_TOL ||
                labs(dbulk)>CTR91_BULK_TOL || labs(dpeak)>CTR91_PEAK_TOL || cur.failed!=base.failed) {
                OSK_LOGI("CTR91 stress round %u FAIL drift pos %.2f hp %.2f level %u/%u stacks %u/%u items %d/%d gold %d/%d heap %+ld linear %+ld bulk %+ld peak %+ld failed %u/%u",
                         round,drift,fabsf(cur.hp-base.hp),cur.level,base.level,cur.stacks,base.stacks,
                         cur.items,base.items,cur.gold,base.gold,dheap,dlinear,dbulk,dpeak,cur.failed,base.failed);
                osk_log_flush();
                return false;
            }
        }
        OSK_LOGI("CTR91 stress round %u OK pos %.1f %.1f %.1f hp %.1f level %u stacks %u items %d gold %d heap %lu KiB linear %lu KiB bulk %lu KiB peak %lu KiB failed %u",
                 round,cur.pos[0],cur.pos[1],cur.pos[2],cur.hp,cur.level,cur.stacks,cur.items,cur.gold,
                 cur.heap>>10,cur.linear>>10,cur.bulk>>10,cur.peak>>10,cur.failed);
        osk_log_flush();
    }
    return true;
}
