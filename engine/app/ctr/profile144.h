#pragma once
/* Only the game thread writes these counters. The last phase includes
   ragdoll separation and accounting after the animation jobs finish. */
typedef struct {
    u64 setup,face,behavior,motion,gaze,lod,separate,animation,finish,draws;
    unsigned active,visible,animated;
} Actor144;
extern Actor144 actor144;
extern int sample144;
typedef struct {
    unsigned init,player,env,res,world,props,physics,draws,lights,grass,actors,items,combat,fx,audio,quest,tail;
    unsigned context,update,cells,nearby,scan,packages,vehicles,triggers,events;
    u32 parts[4];
    unsigned input,blessings,clocks,marks,stream,ragBodies,ragSteps,ragTime,ragPose;
} App174;
extern App174 app174;
#define SPLIT174(field) do { if (sample144) { \
    u64 now174=osk_time_us(); app174.field=(unsigned)(now174-mark174); mark174=now174; \
} } while (0)
