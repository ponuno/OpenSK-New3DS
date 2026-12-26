/* MapMenu owns the camera, markers and fast travel. Use the same view as
 * ui_swf_map.c:project, with the PICA screen rotation and reversed depth. */
static MapMesh93 *map_mesh93;
static unsigned map_count93;

static void map_free93(void) {
    map_mesh93=NULL;
    map_count93=0;
}

static bool map_prepare93(void) {
    if (!hz_points || !hz_colour.data) return false;
    if (map_mesh93) return map_count93!=0;
    /* begin_layer84 already fenced the last scene. Invalidate both banks'
       packet references before lending their storage to the paused map. */
    if (!screen.models || !osk_app_is_paused()) return false;
    saved.count=0;
    for (int i=0;i<2;i++) { tail[i]=0; generation[i]++; }
    MapMesh93 *m=map_mesh93=&screen.models->paused_map;
    for (int j=0;j<MAP93_H;j++) for (int i=0;i<MAP93_W;i++) {
        int x=i*MAP93_STEP,y=j*MAP93_STEP,k=j*MAP93_W+i;
        const HzPoint *p=hz_points+y*HZ_WIDTH+x;
        float shade=.86f;
        if (p->valid && x && y && p[-1].valid && p[-HZ_WIDTH].valid) {
            float slope=(p[-1].z-p[-HZ_WIDTH].z)/1024.f;
            shade=fminf(1.f,fmaxf(.42f,shade+.48f*slope));
        }
        m->v[k]=(RwVertex){{(HZ_X0+x)*HZ_GRID,(HZ_Y0+y)*HZ_GRID,p->valid?2.f*p->z:-90000.f},
                            {shade,shade,shade,1}};
        m->uv[k][0]=(x*2+.5f)/1024.f;
        m->uv[k][1]=1.f-(y*2+.5f)/1024.f;
        if (!i || !j || !p->valid || m->v[k-1].xyz[2]<-80000 ||
            m->v[k-MAP93_W].xyz[2]<-80000 || m->v[k-MAP93_W-1].xyz[2]<-80000) continue;
        u16 face[]={k-MAP93_W-1,k-MAP93_W,k-1,k-1,k-MAP93_W,k};
        memcpy(m->idx+map_count93,face,sizeof face);
        map_count93+=6;
    }
    GSPGPU_FlushDataCache(m,sizeof *m);
    OSK_LOGI("CTR93 map 3D %u triangles %u KiB",map_count93/3,(unsigned)sizeof *m/1024);
    return map_count93!=0;
}

static void map_draw93(const OskUiMapView *v) {
    float sy=sinf(v->yaw),cy=cosf(v->yaw),sd=-sinf(v->pitch),cd=cosf(v->pitch);
    float x=v->eye[0],y=v->eye[1],z=v->eye[2],along=x*sy+y*cy;
    C3D_Mtx view,proj,mvp;
    Mtx_Identity(&view);
    view.r[0]=FVec4_New(cy,-sy,0,y*sy-x*cy);
    view.r[1]=FVec4_New(sy*sd,cy*sd,cd,-along*sd-z*cd);
    view.r[2]=FVec4_New(-sy*cd,-cy*cd,sd,along*cd-z*sd);
    Mtx_PerspTilt(&proj,2.f*atanf(.75f*tanf(32.5f*M_PI/180)),960.f/544.f,4000,500000,false);
    Mtx_Multiply(&mvp,&proj,&view);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,&mvp);
    C3D_DepthTest(true,GPU_GREATER,GPU_WRITE_ALL);
    C3D_TexBind(0,&hz_colour);
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,GPU_TEXTURE0,0);
    C3D_TexEnvFunc(env,C3D_Both,GPU_MODULATE);
    buffers(map_mesh93->v,&map_mesh93->uv[0][0]);
    C3D_DrawElements(GPU_TRIANGLES,map_count93,C3D_UNSIGNED_SHORT,map_mesh93->idx);
    Mtx_Identity(&view);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,&view);
    C3D_DepthTest(false,GPU_ALWAYS,GPU_WRITE_COLOR);
    buffers(stream84->v,&stream84->uv[0][0]);
}
