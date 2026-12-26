#pragma once
/* Both levels use 8x8 Morton tiles. Every aligned 2x2 group is consecutive.
 * The destination can alias the source: the output tile never overtakes
 * the four input tiles when reducing a row left to right. */
static void map_half96(u16 *dst,const u16 *src,unsigned w,unsigned h,bool rgb) {
    static const unsigned spread[]={0,1,4,5,16,17,20,21};
    for (unsigned y=0;y<h/2;y+=8) for (unsigned x=0;x<w/2;x+=8) {
        u16 *tile=dst+(y*(w/2)+x*8);
        for (unsigned j=0;j<64;j++) {
            unsigned i=(j&1)|((j>>1)&2)|((j>>2)&4);
            unsigned k=((j>>1)&1)|((j>>2)&2)|((j>>3)&4);
            const u16 *a=src+((2*y+2*k)/8*(w/8)+(2*x+2*i)/8)*64+
                        spread[2*i&7]+2*spread[2*k&7];
            unsigned rb=0,g=0;
            if (rgb) {
                for (int l=0;l<4;l++) { rb+=a[l]&0xf81f; g+=a[l]&0x7e0; }
                tile[j]=(((rb+0x1002)>>2)&0xf81f)|(((g+0x40)>>2)&0x7e0);
            } else {
                for (int l=0;l<4;l++) { rb+=a[l]&0xf0f0; g+=a[l]&0x0f0f; }
                tile[j]=(((rb+0x2020)>>2)&0xf0f0)|(((g+0x0202)>>2)&0x0f0f);
            }
        }
    }
}
