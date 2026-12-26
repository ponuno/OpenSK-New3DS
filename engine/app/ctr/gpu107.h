/* Render the same game snapshot without ticking quests, animation or physics.
 * The audio thread keeps running. C3D_GetDrawingTime reports the preceding
 * submission: discard several frames after every mode change. */
enum { WARM107=8, SAMPLES107=41 };
static float median107(float *v) {
    for (unsigned i=1;i<SAMPLES107;i++) {
        float x=v[i];
        unsigned j=i;
        while (j && v[j-1]>x) { v[j]=v[j-1]; j--; }
        v[j]=x;
    }
    return v[SAMPLES107/2];
}

static bool gpu_series107(const char *name,int mq) {
    typedef struct { const char *tag; unsigned omit; bool low,wide; unsigned flags; } Run;
    static const Run original[]={
        {"full",FULL107,true,true},
        {"no_skin",NO_SKIN107,true,true},
        {"no_static",NO_STATIC107,true,true},
        {"no_land",NO_LAND107,true,true},
        {"no_particles",NO_PARTICLES107,true,true},
        {"no_texture",NO_TEXTURE107,true,true},
        {"no_horizon",NO_HORIZON107,true,true},
        {"high_wide",FULL107,false,true},
        {"high",FULL107,false,false},
        {"low",FULL107,true,false},
        {"repeat",FULL107,true,true}
    };
    static const Run trials[]={
        {"full",FULL107,true,true,0},
        {"cull",FULL107,true,true,CULL109},
        {"clip",FULL107,true,true,CLIP109},
        {"core2",FULL107,true,true,CORE109},
        {"etc1",FULL107,true,true,ETC109},
        {"all",FULL107,true,true,CULL109|CLIP109|CORE109|ETC109},
        {"repeat",FULL107,true,true,0}
    };
    static const Run grid[]={
        {"full",FULL107,true,true,0},
        {"indices",FULL107,true,true,0},
        {"short",FULL107,true,true,0},
        {"both",FULL107,true,true,0},
        {"repeat",FULL107,true,true,0}
    };
    const Run *runs=probe112?grid:probe109?trials:original;
    unsigned nr=probe112?sizeof grid/sizeof *grid:probe109?sizeof trials/sizeof *trials:sizeof original/sizeof *original;
    bool wide=wide93_requested,low=scale_scene,adaptive=adaptive93,ok=false;
    typeof(profile) prior=profile;
    typeof(dyn_cost93) cost=dyn_cost93;
    adaptive93=false;
    OSK_LOGI("CTR107 begin %s stage %d camera %.1f %.1f %.1f",name,mq,
             scene->view.cam_pos[0],scene->view.cam_pos[1],scene->view.cam_pos[2]);
    if (probe109) {
        if (!tiles109) tiles109=linearMemAlign(sizeof(Tile109)*TILES109,128);
        if (!tiles109 || !open_etc109() || !init_worker109()) {
            OSK_LOGW("CTR109 setup failed: tiles %d pack %d core %d",tiles109!=NULL,etc_file109!=NULL,worker109.thread!=NULL);
            goto done;
        }
    }
    for (unsigned r=0;r<nr;r++) {
        unsigned startShort=shortDraws112,startOrder=orderedDraws112;
        if (probe112) {
            /* A starts with the larger float allocation. Invalidate CPU tags
             * only; land_draw fences the previous GPU batch before rewriting. */
            short112=(r&2)!=0;
            order112=(r&1)!=0;
            memset(land_cache,0,sizeof land_cache);
            land_full96=NULL;
        }
        flags109=runs[r].flags;
        omit107=runs[r].omit;
        wide93_requested=runs[r].wide;
        scale_scene=runs[r].low;
        float gpu[SAMPLES107],cpu[SAMPLES107],wait[SAMPLES107],wall[SAMPLES107];
        unsigned skin=0,batches=0,land=0,sprites=0;
        /* Finish on the same skin bank for every screenshot. */
        unsigned warm=WARM107+((probe109 || probe112)?1:0);
        for (unsigned j=0;j<warm+SAMPLES107;j++) {
            if (!aptMainLoop()) goto done;
            hidScanInput();
            if (hidKeysDown()&KEY_START) goto done;
            if (j==warm) memset(&work109,0,sizeof work109);
            unsigned s=dyn_skin_parts,b=screen.batches,l=screen.draws,p=dyn_sprites;
            u64 w=wait_ticks,t=svcGetSystemTick();
            if (!land_draw(scene)) goto done;
            u64 elapsed=svcGetSystemTick()-t;
            if (j<warm) continue;
            unsigned i=j-warm;
            if (wide93_active!=runs[r].wide || menu93_low!=runs[r].low ||
                skin_omitted96 || !isfinite(gpu_previous_ms)) goto done;
            gpu[i]=gpu_previous_ms;
            wall[i]=elapsed*(1000.f/SYSCLOCK_ARM11);
            wait[i]=(wait_ticks-w)*(1000.f/SYSCLOCK_ARM11);
            cpu[i]=wall[i]-wait[i];
            skin+=dyn_skin_parts-s;
            batches+=screen.batches-b;
            land+=screen.draws-l;
            sprites+=dyn_sprites-p;
        }
        if ((skin==0)!=(omit107==NO_SKIN107) || (batches==0)!=(omit107==NO_STATIC107) ||
            (land==0)!=(omit107==NO_LAND107) || (omit107==NO_PARTICLES107 && sprites)) goto done;
        float mid=median107(gpu);
        if (probe112) {
            char path[80];
            snprintf(path,sizeof path,"sdmc:/grid112-%s.bgr",runs[r].tag);
            if ((shortDraws112!=startShort)!=short112 || (orderedDraws112!=startOrder)!=order112 ||
                !land_capture(path)) goto done;
        }
        if (probe109) {
            OSK_LOGI("CTR109 %s %s cull %u etc %u clip %u removed %u jobs %u omitted %u",
                name,runs[r].tag,work109.culled_batches,work109.compressed,work109.clipped,
                work109.removed,work109.jobs,skin_omitted96);
            if (shots109) {
                char path[80];
                snprintf(path,sizeof path,"sdmc:/test109-%s-%s.bgr",name,runs[r].tag);
                if (!land_capture(path)) goto done;
            }
        }
        OSK_LOGI("CTR107 %s %s n %u gpu %.3f p95 %.3f cpu %.3f wait %.3f wall %.3f skin %u static %u land %u sprites %u",
                 name,runs[r].tag,SAMPLES107,mid,gpu[38],median107(cpu),median107(wait),median107(wall),
                 skin/SAMPLES107,batches/SAMPLES107,land/SAMPLES107,sprites/SAMPLES107);
        osk_log_flush();
    }
    ok=true;
done:
    if (probe112) {
        short112=order112=false;
        memset(land_cache,0,sizeof land_cache);
        land_full96=NULL;
    }
    flags109=0;
    stop_worker109();
    if (etc_file109) { fclose(etc_file109); etc_file109=NULL; }
    if (!ok) OSK_LOGW("CTR107 incomplete %s omit %u wide %d low %d",name,omit107,wide93_active,menu93_low);
    omit107=FULL107;
    adaptive93=adaptive;
    scale_scene=low;
    wide93_requested=wide;
    profile=prior;
    dyn_cost93=cost;
    return ok;
}
