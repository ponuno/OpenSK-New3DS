#pragma once
/* One job owns a single ragdoll. The world and actor list stay immutable
 * until the join. Landing, pose, capsules and pair separation stay ordered. */
extern int rag175;
extern unsigned ragFrames175,ragJobs175;
typedef struct {
    OskRagdoll *body;
    const OskCollisionWorld *col;
    f32 dt;
    unsigned rush,dragon,landed,steps,us;
} Rag175;
static Rag175 tasks175[MAX_RAGS];
static unsigned count175;

static void step175(void *arg) {
    Rag175 *job=arg;
    OskRagdoll *r=job->body;
    u64 start=sample144?osk_time_us():0;
    for (unsigned n=0;n<job->rush;n++) {
        r->grip=job->dragon && r->t>1.f ? 0.4f*(r->t-1.f) : 0.f;
        job->steps++;
        if (osk_ragdoll_step(r,job->col,job->dt)) { job->landed=1; break; }
    }
    if (sample144) job->us=(unsigned)(osk_time_us()-start);
}
static void dispatch175(const u16 *slots,unsigned count) {
    count175=0;
    if (!rag175 || count<2 || count>MAX_RAGS || !ctr_anim148_ready() || !G.rags) return;
    static int trace=-1;
    if (trace<0) trace=getenv("OSK_RAG_TRACE")!=NULL;
    if (trace) return;
    unsigned mask=0;
    for (unsigned i=0;i<count;i++) {
        const Actor *a=&G.actors[slots[i]];
        unsigned id=a->rag_slot-1u;
        if (!a->active || a->rag!=RAG_FALLS || id>=MAX_RAGS || (mask&(1u<<id))) return;
        mask|=1u<<id;
        tasks175[i]=(Rag175){
            .body=G.rags+id,.col=G.col,
            .dt=a->rag_placed?1.f/30.f:((!a->visible || a->draw_culled) && a->dist>1200.f?G.dt*2.f:G.dt),
            .rush=a->rag_placed?RAG_RUSH_STEPS:1,
            .dragon=(G.sets[a->set].set_flags&OSK_ASET_DRAGON)!=0
        };
    }
    ctr_anim148_run(step175,tasks175,sizeof tasks175[0],count);
    count175=count;
    ragFrames175++;
    ragJobs175+=count;
}
static const Rag175 *result175(const OskRagdoll *body) {
    for (unsigned i=0;i<count175;i++)
        if (tasks175[i].body==body) return tasks175+i;
    return NULL;
}
