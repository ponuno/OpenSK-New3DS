/* cc -fsanitize=address,undefined check_probes168.c -o check168 */
#include <stdint.h>
#include <assert.h>
typedef uint32_t u32;
typedef uint16_t u16;
typedef uint8_t u8;
typedef uint64_t u64;
#include "probes168.h"

int main(int argc,char **argv) {
    FILE *f=tmpfile();
    assert(f);
    Probe168 row={42,40,{-128,0,256},{2,2,2},128,0};
    u8 values[24]={0};
    values[21]=80;
    values[22]=64;
    values[23]=32;
    row.hash=hash168(hash168(2166136261u,(const u8 *)&row,28),values,24);
    fwrite("PRB1\1\0\0\0",8,1,f);
    fwrite(&row,sizeof row,1,f);
    fwrite(values,sizeof values,1,f);
    rewind(f);
    assert(!read168(f,41));
    rewind(f);
    rgb168=read168(f,42);
    assert(rgb168 && sample168(-64,64,320)==0x04080a);
    assert(!sample168(-129,0,256) && !sample168(0,20,256) && !sample168(NAN,0,256));
    u8 rgba[]={255,128,64,13};
    apply168(rgba,0x204050);
    assert(rgba[0]==255 && rgba[1]==160 && rgba[2]==72 && rgba[3]==13);
    free(rgb168);
    fseek(f,40,SEEK_SET);
    fputc(1,f);
    rewind(f);
    assert(!read168(f,42));
    fclose(f);
    if(argc==2) {
        f=fopen(argv[1],"rb");
        assert(f);
        u32 n;
        fseek(f,4,SEEK_SET);
        assert(fread(&n,4,1,f)==1 && n>0);
        for(unsigned i=0;i<n;i++) {
            fseek(f,8+i*32,SEEK_SET);
            assert(fread(&cell168,4,1,f)==1);
            rewind(f);
            rgb168=read168(f,cell168);
            assert(rgb168);
            for(int j=0;j<3;j++) {
                float p[3];
                for(int k=0;k<3;k++) p[k]=grid168.origin[k]+grid168.step*(grid168.dims[k]-1)*(j*.49999f);
                u32 color=sample168(p[0],p[1],p[2]);
                skins168++;
                if(color) lit168++;
                for(int k=0;k<3;k++) assert(((color>>(k*8))&255)<=80);
            }
            free(rgb168);
        }
        fclose(f);
        printf("PASS: %u interior grids, %u samples\n",n,skins168);
    }
    puts("PASS: interpolation, bounds, saturation, missing and corrupt data");
}
