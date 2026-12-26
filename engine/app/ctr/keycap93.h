#pragma once
/* Supersample only when building a texture or repainting the touch panel.
 * The same face works at native HUD, touch and movie-atlas resolutions. */
static inline unsigned keycap93(char key,int i,int j,int size) {
    int coverage=0,light=0;
    for (int v=0;v<4;v++) for (int u=0;u<4;u++) {
        int x=(8*i+2*u+1)*100/size-400,y=(8*j+2*v+1)*100/size-400;
        int ax=x<0?-x:x,ay=y<0?-y:y;
        int dx=ax>222?ax-222:0,dy=ay>222?ay-222:0;
        int d=dx*dx+dy*dy;
        if (d>170*170) continue;
        coverage++;
        int ink=d>=110*110;
        if (!ink) {
            if (ay<202) {
                if (key=='A') ink|=ax<=145+y*34/100 &&
                    (ax>=48+y*34/100 || (y>=38 && y<=110));
                if (key=='X') ink|=ax<=ay*68/100+54 && ax>=ay*68/100-54;
                if (key=='Y') ink|=y>24?ax<48:ax<=68-y*64/100 && ax>=-38-y*64/100;
                if (key=='B') {
                    int bx=x-37,by=ay-100,r=bx*bx+by*by;
                    ink|=(x>=-159 && x<=-70) || (x>=-75 && x<37 && (ay<36 || ay>130)) ||
                         (bx>=0 && r<=103*103 && r>=34*34);
                }
            }
        }
        light+=ink?244:19;
    }
    if (!coverage) return 0;
    unsigned c=light/coverage;
    return (unsigned)(coverage*255/16)<<24 | (c+1)<<16 | (c+2)<<8 | c;
}
