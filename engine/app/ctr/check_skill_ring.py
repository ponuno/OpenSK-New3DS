"""Render the real LE statsmenu movie with the CTR ring sender and labelled test skills."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[3]
skills = (root/"engine/ui/ui_swf_skills.c").read_text()
sender = skills[skills.index("static void refresh_ring("):skills.index("static Node *selected(")]
src = r"""
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "swf/swf.h"
#include "core/letters.h"
#include <osk/oswz.h>
int osk_letters_get(u32 c,f32 a,f32 b,OskLetterPic *out){return 0;}
void ctr_field(const char*s,unsigned len,float x,float y,unsigned rgba){
    if ((rgba>>24)>48) printf("%.*s\n",(int)len,s);
}
static void emit(void *user,const SwfQuad *q){}
enum { SKILLS=18 };
typedef struct { u32 legendary[SKILLS]; } OskPlayerSkills;
static struct { OskPlayerSkills *skills; } ctx;
static struct { SwfPlayer *p; typeof(ctx) *ctx; } W;
static int k_ring[SKILLS];
static float osk_skills_value(const OskPlayerSkills *s,int k){return 15+k;}
static float osk_skills_base(const OskPlayerSkills *s,int k){return 15+k+(k%3)-1;}
static float osk_skills_progress(const OskPlayerSkills *s,int k){return 0;}
static void swfm_skill_name(int k,char *out,size_t cap){snprintf(out,cap,"Skill_%02d",k);}
static SwfVal swfm_str(const char *s){return swf_string(W.p,s);}
""" + sender + r"""
int main(int argc,char **argv){
    FILE *f=fopen(argv[1],"rb");
    OskOswzHeader h;
    assert(f && fread(&h,sizeof h,1,f)==1 && h.magic==OSK_OSWZ_MAGIC);
    assert(h.packed_size<=24<<20 && h.raw_size<=24<<20);
    u8 *in=malloc(h.packed_size),*out=malloc(h.raw_size);
    assert(in && out && fread(in,1,h.packed_size,f)==h.packed_size);
    fclose(f);
    assert(osk_lz4_unpack(in,h.packed_size,out,h.raw_size));
    SwfPlayer *p=swf_open(out,h.raw_size,NULL,NULL);
    assert(p);
    OskPlayerSkills s={0};
    W.p=p; W.ctx=&ctx; ctx.skills=&s;
    for(int k=0;k<SKILLS;k++)k_ring[k]=k;
    SwfVal plat[]={swf_num(3),swf_bool(0)},fade=swf_string(p,"FadeIn");
    swf_call(p,"InitExtensions",0,NULL);
    swf_call(p,"SetPlatform",2,plat);
    swf_call(p,"gotoAndPlay",1,&fade);
    refresh_ring();
    for(int i=0;i<360;i++){
        swf_advance(p,1.f/24);
        SwfVal v=swf_num(i);
        swf_delegate(p,"SetDirection",1,&v);
        swf_draw(p,emit,NULL);
    }
    swf_close(p); free(out); free(in);
}
"""
if len(sys.argv)!=2:
    raise SystemExit("usage: check_skill_ring.py PATH/TO/statsmenu.oswz")
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp)/"ring"
    subprocess.run(["cc","-DOSK_CTR=1","-Iengine","-Iengine/swf","-Ishared/include",
                    "-x","c","-",*sorted(Path("engine/swf").glob("*.c")),"-lm","-o",exe],
                   cwd=root,input=src,text=True,check=True)
    labels = set(subprocess.check_output([exe,sys.argv[1]],text=True).splitlines())
    missing = {f"SKILL_{k:02} {15+k}" for k in range(18)} - labels
    leaked = {s for s in labels if any(c in s.upper() for c in ("#FFFFFF","#FF0000","#189515"))}
    if missing or leaked:
        raise SystemExit(f"missing={missing} colors={leaked}")
    print("PASS: 18 skill names and levels, 360 angles, no visible color codes")
