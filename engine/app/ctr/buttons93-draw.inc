/* draw_clip: retain the movie's opacity, clipping, and stage position.
 * The original caps are 27 stage units (53 for pairs). Grow leftwards
 * into the margin rather than covering the following action text. */
if (c->picture==KEY93_HIDE) return;
const int pair=c->picture==KEY93_PAIR;
const int wide=c->picture==KEY93_SEL || c->picture==KEY93_START;
const float h=fmaxf(27.f*fabsf(m[3]),34.f);
const float w=wide?h*2:pair?h*.86f:h;
const float right=m[4]+(pair?53.f:wide?42.f:27.f)*m[0]+3.f;
const float cy=m[5]+13.5f*m[3];
const float top=cy<544.f?fminf(cy-h*.5f,544.f-h):cy-h*.5f;
static const float identity[6]={1,0,0,1,0,0};
static const u32 art[10]={(u32)BUTTON_IMAGE93,[9]=0xffffffffu};
const float tint[4]={1,1,1,mul[3]},offset[4]={0,0,0,add[3]};
for (int j=0;j<=pair;j++) {
    int key=pair?KEY93_L+j:c->picture;
    int i=key-KEY93_A+(key==KEY93_START); /* SELECT spans two cells */
    float u=(i%4)*.25f,v=(i/4)*.25f;
    float uv[4]={u,v,u+(wide?.5f:.25f),v+.25f};
    float x=right-(pair-j)*(w+1.f);
    float box[4]={x-w,top,x,top+h};
    draw_quad(p,ds,identity,art,box,uv,tint,offset,clip);
}
