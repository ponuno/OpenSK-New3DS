/* One cached top-screen overlay. Dialogue owns timing and speaker selection.
 * The cart hides the HUD, so this is deliberately independent of the reticle. */
static C3D_Tex sub96_tex;
static struct Sub96 {
    RwVertex v[4];
    float uv[8];
} *sub96;
static char sub96_last[512+OSK_NAME_LEN+4];
static unsigned sub96_lines,sub96_draws;

static void subtitles96_free(void) {
    if (sub96_tex.data) C3D_TexDelete(&sub96_tex);
    if (sub96) linearFree(sub96);
    sub96=NULL;
    sub96_last[0]=0;
}

static void sub96_update(const char *text,unsigned name_bytes) {
    const char *begin[8],*end[8],*p=text;
    int widths[8],rows=0;
    while (*p && rows<8) {
        while (*p==' ' || *p=='\r' || *p=='\n') p++;
        if (!*p) break;
        const char *space=NULL;
        int width=0,at_space=0;
        begin[rows]=p;
        while (*p && *p!='\r' && *p!='\n') {
            if (*p==' ') { space=p; at_space=width; }
            const char *next=p;
            int advance=g_font_adv[glyph83(&next)];
            if (width+advance>368) {
                if (space) { p=space; width=at_space; }
                break;
            }
            width+=advance;
            p=next;
        }
        widths[rows]=width;
        end[rows++]=p;
    }
    memset(sub96_tex.data,0,sub96_tex.size);
    u16 *pixels=sub96_tex.data;
    for (int row=0;row<rows;row++) {
        int y=128-16*(rows-row),x=256-widths[row]/2;
        for (p=begin[row];p<end[row];) {
            u16 color=(unsigned)(p-text)<name_bytes?0xfda0:0xfff0;
            int c=glyph83(&p);
            for (int j=0;j<16;j++) for (int i=0;i<16;i++) {
                int k=((c>>4)*16+j)*256+(c&15)*16+i;
                int a=(g_font_4bpp[k/2]>>(k&1?0:4))&15;
                if (!a) continue;
                unsigned t=tile84(x+i,y+j,512);
                if (a>(pixels[t]&15) || !(pixels[t]&0xfff0)) pixels[t]=color|a;
                for (int dy=-1;dy<=1;dy++) if ((unsigned)(y+j+dy)<128)
                    for (int dx=-1;dx<=1;dx++) {
                        u16 *edge=pixels+tile84(x+i+dx,y+j+dy,512);
                        if (*edge<a) *edge=a;
                    }
            }
            x+=g_font_adv[c];
        }
    }
    C3D_TexFlush(&sub96_tex);
    sub96_lines++;
}

static void subtitles96_draw(void) {
    if (!osk_ui_settings()->subtitles_general || osk_dialogue_active() ||
        osk_ui_active() || osk_ui_box_active() || osk_app_player_dead()) return;
    const OskDialogueView *dv=osk_dialogue_view();
    if (!dv || dv->active || !dv->subtitle || !*dv->subtitle) return;
    if (!sub96) {
        sub96=linearAlloc(sizeof *sub96);
        if (!sub96 || !C3D_TexInit(&sub96_tex,512,128,GPU_RGBA4)) {
            subtitles96_free();
            return;
        }
        for (int i=0;i<4;i++) {
            sub96->v[i]=(RwVertex){{(i&2?-100.f:28.f)/120,(i&1?-1.f:1.f),-.5f},{1,1,1,1}};
            sub96->uv[2*i]=(i&1?456.f:56.f)/512;
            sub96->uv[2*i+1]=(i&2)?0:1;
        }
        GSPGPU_FlushDataCache(sub96,sizeof *sub96);
        C3D_TexSetFilter(&sub96_tex,GPU_NEAREST,GPU_NEAREST);
    }
    char line[sizeof sub96_last];
    const char *name=dv->subtitle_speaker?dv->subtitle_speaker:"";
    snprintf(line,sizeof line,"%s%s%s",name,*name?": ":"",dv->subtitle);
    if (strcmp(line,sub96_last)) {
        strcpy(sub96_last,line);
        sub96_update(line,strlen(name));
    }
    C3D_TexBind(0,&sub96_tex);
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env,C3D_Both,GPU_TEXTURE0,0,0);
    C3D_TexEnvFunc(env,C3D_Both,GPU_REPLACE);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE_MINUS_SRC_ALPHA,GPU_ONE,GPU_ZERO);
    buffers(sub96->v,sub96->uv);
    C3D_DrawArrays(GPU_TRIANGLE_STRIP,0,4);
    sub96_draws++;
}
