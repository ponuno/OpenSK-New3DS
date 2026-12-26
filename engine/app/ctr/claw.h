// Test 45: immediately after town() and before stress.h's snapshot reloads, verify the MS13
// journal state: CLAW_QUEST running at stage 10 with objective 10 displayed and its text and
// target count logged. Included after town.h: uses its CLAW_QUEST enum and main.c's OSK_LOGI.
// No stage is forced; this only reads.
static bool claw(void) {
    OskQuestSys *q=osk_quest_app_sys();
    if (!q) { OSK_LOGI("CTR91 claw FAIL no quest sys"); return false; }
    int running=osk_quest_is_running(q,CLAW_QUEST);
    int stage=osk_quest_get_stage(q,CLAW_QUEST);
    int state=osk_quest_objective_state(q,CLAW_QUEST,10);
    char text[256]={0};
    int has_text=osk_quest_objective_text(q,CLAW_QUEST,10,text,sizeof text);
    OskQuestTarget targets[8];
    u32 ntargets=osk_quest_objective_targets(q,CLAW_QUEST,10,targets,8);
    OSK_LOGI("CTR91 claw running %d stage %d obj 10 state %d text %d targets %lu \"%s\"",
             running,stage,state,has_text,(unsigned long)ntargets,text);
    bool ok=running && stage==10 && state>=0 && (state&OSK_QOBJ_DISPLAYED) &&
            !(state&OSK_QOBJ_FAILED) && has_text && text[0];
    OSK_LOGI("CTR91 claw %s",ok?"OK":"FAIL");
    return ok;
}
