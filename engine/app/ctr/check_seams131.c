#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include "seams131.h"

static HzPoint grid[HZ_HEIGHT][HZ_WIDTH];
int main(void) {
    Patch131 patches[100];
    for (int i=0;i<100;i++) patches[i]=(Patch131){i%10-5,i/10-5,0,0};
    unsigned edges=0;
    for (int i=0;i<100;i++) edges+=__builtin_popcount(exposed131(patches,100,i));
    assert(edges==40 && exposed131(patches,100,44)==0);
    patches[45].x+=20;
    assert(exposed131(patches,100,44)==2);
    for (int y=0;y<HZ_HEIGHT;y++) for (int x=0;x<HZ_WIDTH;x++)
        grid[y][x]=(HzPoint){.valid=1,.z=x*x%251-y*y%241};
    float z[3],other[3];
    for (int side=0;side<4;side++) {
        int dx=(side==1)-(side==3),dy=(side==2)-(side==0);
        assert(ridge131(*grid,-3,-5,side,z));
        assert(ridge131(*grid,-3+dx,-5+dy,side^2,other));
        for (int i=0;i<17;i++) {
            unsigned a=sample131(side,i);
            assert(a<289 && (int)a-(int)sample131(side^2,i)==16*(dx+17*dy));
            assert(height131(z,i)==height131(other,i));
            if (!(i%8)) assert(height131(z,i)==z[i/8]);
            else assert(height131(z,i)==(height131(z,i-1)+height131(z,i+1))*.5f);
        }
    }
    grid[-HZ_Y0][-HZ_X0+1].valid=0;
    assert(!ridge131(*grid,0,0,0,z));
    assert(!ridge131(*grid,-200,0,1,z));
    assert(!ridge131(*grid,122,0,0,z));
    puts("PASS: outer perimeter, missing neighbour, all four edges, signed grids, invalid heights");
}
