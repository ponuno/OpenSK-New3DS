#include "font189.inc"
/* The card temporarily borrows page83 before the touch list is restored.
   Keep both rasters in native display pixels, including in wide mode. */
typedef struct { int w,h; } Surface189;
static const Surface189 lower189={320,240},upper189={400,112};
_Static_assert(400*112<=sizeof page83/sizeof *page83,"card scratch");
static inline u16 *pixel189(Surface189 s,int x,int y) {
    return page83+(x+1)*s.h-1-y;
}
static inline u16 blend189(u16 bg,u16 fg,int a) {
    const u32 mask=0x07e0f81f;
    u32 b=(bg|((u32)bg<<16))&mask,f=(fg|((u32)fg<<16))&mask;
    u32 v=(b+(((f-b)*a)>>5))&mask;
    return v|(v>>16);
}
static void fill189(Surface189 s,int x,int y,int w,int h,u32 rgb) {
    u16 col=rgb83(rgb);
    for (int i=x;i<x+w;i++) for (int j=y;j<y+h;j++)
        if ((unsigned)i<s.w && (unsigned)j<s.h) *pixel189(s,i,j)=col;
}
static int length189(const char *str,bool large) {
    const u8 *adv=large?advance189_24:advance189_18;
    int n=0;
    while (*str) n+=adv[glyph83(&str)];
    return n;
}
static void type189(Surface189 s,int x,int cy,int w,u32 rgb,const char *str,bool center,bool large) {
    if (!str || !*str) return;
    int n=length189(str,large);
    if (large && n>w) { large=false; n=length189(str,false); }
    const u8 *adv=large?advance189_24:advance189_18,*atlas=large?alpha189_24:alpha189_18;
    int size=large?24:18,y=cy-size/2,right=x+w;
    if (center && n<w) x+=(w-n)/2;
    u16 col=rgb83(rgb);
    while (*str && x<right) {
        int c=glyph83(&str);
        const u8 *glyph=atlas+c*size*size/2;
        for (int j=0;j<size;j++) {
            if ((unsigned)(y+j)>=s.h) continue;
            for (int i=0;i<size && x+i<right;i++) {
                int k=j*size+i,a=(glyph[k/2]>>(k&1?0:4))&15;
                if (!a || (unsigned)(x+i)>=s.w) continue;
                u16 *dst=pixel189(s,x+i,y+j);
                *dst=a==15?col:blend189(*dst,col,(a*32+7)/15);
            }
        }
        x+=adv[c];
    }
}
static void small189(int x,int y,int w,u32 color,const char *s,bool centre) {
    type189(lower189,x,y+8,w,color,s,centre,false);
}
static void silver189(Surface189 s,int y) {
    int x=s.w/2;
    for (int sign=-1;sign<=1;sign+=2) {
        for (int i=9;i<x-9;i++) {
            int sx=x+i*sign;
            fill189(s,sx,y,1,1,0x939fa6);
            if (i<26) {
                int h=i<16?(i-9)*4/6:(26-i)*4/10;
                fill189(s,sx,y-h,1,1,0xc3cdd0);
                fill189(s,sx,y+h,1,1,0x879399);
            }
            if (i>x-16) {
                int h=(x-10-i)/2;
                fill189(s,sx,y-h,1,1,silver83);
                fill189(s,sx,y+h,1,1,silver83);
            }
        }
        for (int i=-6;i<=6;i++) {
            fill189(s,x+i,y+sign*(6-abs(i)),1,1,silver83);
            if (abs(i)<=3) fill189(s,x+i,y+sign*(3-abs(i)),1,1,white83);
        }
    }
}
static void mist_panel189(void) {
    /* Two columns per sample. No RNG, texture upload or blur on ARM11. */
    static u16 ramp[32];
    if (!ramp[0]) for (int i=0;i<32;i++)
        ramp[i]=rgb83(((3+i*3/4)<<16)|((6+i)<<8)|(10+5*i/4));
    for (int x=0;x<160;x++) {
        u16 *p=page83+x*480;
        for (int y=0;y<120;y++) {
            int v=mist189[y*160+x];
            u16 color=ramp[y<19 || y>100?v/3:v];
            p[2*y]=p[2*y+1]=p[240+2*y]=p[241+2*y]=color;
        }
    }
}
static void key189(int x,int y,char key) {
    for (int i=-10;i<=10;i++) for (int j=-10;j<=10;j++) {
        int rr=i*i+j*j;
        if (rr>100) continue;
        u16 *p=pixel189(lower189,x+i,y+j);
        *p=blend189(*p,rgb83(0xe4e9e9),rr<81?32:(101-rr)*32/21);
    }
    type189(lower189,x-10,y,19,0x080c10,(char[]){key,0},true,false);
}
static const char *wrap189(const char *str,bool paint) {
    for (int line=0;line<2 && *str;line++) {
        const char *end=str,*space=NULL;
        int w=0;
        while (*end && *end!='\n' && end-str<184) {
            if (*end==' ') space=end;
            const char *next=end;
            w+=advance189_18[glyph83(&next)];
            if (w>378) { if (space && space>str) end=space; break; }
            end=next;
        }
        if (paint) {
            char text[192];
            memcpy(text,str,end-str); text[end-str]=0;
            type189(upper189,8,62+line*18,384,white83,text,true,false);
        }
        str=end;
        while (*str==' ' || *str=='\n' || *str=='\r') str++;
    }
    return str;
}
