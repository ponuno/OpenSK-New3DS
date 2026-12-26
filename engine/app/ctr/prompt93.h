/* A cached, transparent rollover plate in logical 400x240 coordinates.
 * The app's prompt is authoritative: a notice is not an activation target. */
static C3D_Tex prompt_tex93;
static struct Prompt93 {
    RwVertex v[4];
    float uv[8];
    char last[OSK_PROMPT_LEN];
} *prompt93;

static void prompt93_free(void) {
    if (prompt_tex93.data) C3D_TexDelete(&prompt_tex93);
    if (prompt93) linearFree(prompt93);
    prompt93=NULL;
}

static void prompt93_px(int x,int y,u16 rgba) {
    if ((unsigned)x<256 && (unsigned)y<64)
        ((u16 *)prompt_tex93.data)[tile84(x,y,256)]=rgba;
}

static void prompt93_text(const char *s,int x,int y,u16 color) {
    for (;*s && *s!='\n' && x<249;) {
        int c=glyph83(&s);
        for (int j=0;j<16;j++) for (int i=0;i<16;i++) {
            int k=((c>>4)*16+j)*256+(c&15)*16+i;
            int a=(g_font_4bpp[k/2]>>(k&1?0:4))&15;
            if (a) prompt93_px(x+i,y+j,color|a);
        }
        x+=g_font_adv[c];
    }
}

static void prompt93_update(const char *raw) {
    snprintf(prompt93->last,sizeof prompt93->last,"%s",raw);
    memset(prompt_tex93.data,0,prompt_tex93.size);
    const char *s=raw+1;
    while (*s==' ') s++;
    bool crime=*s=='!';
    if (crime) s++;
    while (*s==' ') s++;
    u16 color=crime?0xf550:0xfff0;
    /* Open diamond around the centre cross, clear of the target itself. */
    for (int x=-8;x<=8;x++) for (int sign=-1;sign<=1;sign+=2) {
        int y=9+sign*(8-abs(x));
        prompt93_px(129+x,y+1,0x000e);
        prompt93_px(128+x,y,color|15);
    }
    for (int row=0;row<3 && *s;row++) {
        const char *p=s;
        int w=0;
        while (*p && *p!='\n') w+=g_font_adv[glyph83(&p)];
        int y=17+row*15,x=128-(w+(row?0:20))/2;
        if (x<3) x=3;
        if (!row) {
            for (int j=0;j<18;j++) for (int i=0;i<18;i++) {
                unsigned c=keycap93('A',i,j,18);
                if (c>>24) prompt93_px(x+i,y+j,((c&240)*0x111)|(c>>28));
            }
            x+=20;
        }
        prompt93_text(s,x+1,y+1,0);
        prompt93_text(s,x,y,color);
        s=p+(*p=='\n');
    }
    C3D_TexFlush(&prompt_tex93);
}

static bool prompt93_draw(void) {
    const char *s=ctr93_action_prompt();
    if (!s || *s!='~' || !osk_ui_settings()->crosshair) return false;
    if (!prompt93) {
        prompt93=linearAlloc(sizeof *prompt93);
        if (!prompt93 || !C3D_TexInit(&prompt_tex93,256,64,GPU_RGBA4)) {
            prompt93_free();
            return false;
        }
        memset(prompt93,0,sizeof *prompt93);
        for (int i=0;i<4;i++) {
            prompt93->v[i]=(RwVertex){{(i&2?-55.f:9.f)/120,(i&1?-128.f:128.f)/200,-.5f},{1,1,1,1}};
            prompt93->uv[i*2]=(i&1)?1:0;
            prompt93->uv[i*2+1]=(i&2)?0:1;
        }
        GSPGPU_FlushDataCache(prompt93,sizeof *prompt93);
        C3D_TexSetFilter(&prompt_tex93,GPU_NEAREST,GPU_NEAREST);
    }
    if (strcmp(s,prompt93->last)) prompt93_update(s);
    C3D_TexBind(0,&prompt_tex93);
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env,C3D_Both,GPU_TEXTURE0,0,0);
    C3D_TexEnvFunc(env,C3D_Both,GPU_REPLACE);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE_MINUS_SRC_ALPHA,GPU_ONE,GPU_ZERO);
    buffers(prompt93->v,prompt93->uv);
    C3D_DrawArrays(GPU_TRIANGLE_STRIP,0,4);
    return true;
}
