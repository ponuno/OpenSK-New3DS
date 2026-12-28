#include <assert.h>
#include <stdio.h>
#include "decal142.h"

int main(void) {
    OskMaterial dirt={.diffuse_key=0x7fa5d23b753932f3ULL,.flags=0x939};
    OskMaterial wall={.diffuse_key=0x409a293723ac9293ULL,.flags=0x139};
    assert(decal142(&dirt,1)==DECAL142 && decal142(&wall,1)==DECAL142);
    assert(!decal142(&wall,0));
    dirt.flags=0x138;
    assert(!decal142(&dirt,1));
    wall.flags|=OSK_MAT_TWO_SIDED;
    assert(!decal142(&wall,1));
    wall.flags=OSK_MAT_DECAL|OSK_MAT_ALPHA_TEST|OSK_MAT_ALPHA_BLEND;
    assert(!decal142(&wall,1));
    wall.flags=OSK_MAT_ALPHA_TEST;
    wall.diffuse_key=1;
    assert(!decal142(&wall,1));
    OskMaterial snow={.diffuse_key=0x548b390de80c2957ULL,.flags=0x839};
    OskMaterial rope={.diffuse_key=0x4bd03714b1dc0b4dULL,.flags=0x929};
    for (int inside=0;inside<=1;inside++) {
        assert(decal142(&snow,inside)==DECAL142 && decal142(&rope,inside)==DECAL142);
        OskMaterial solid=snow;
        solid.flags=0x38;
        assert(!decal142(&solid,inside));
        solid.flags=0x80043d;
        assert(!decal142(&solid,inside));
        solid.flags=0x128;
        assert(!decal142(&solid,inside));
        solid.flags=rope.flags|OSK_MAT_EFFECT;
        assert(!decal142(&solid,inside));
    }
    for (unsigned i=0;i<=9215;i++) {
        unsigned key=i*512+256+107;
        assert(texture142(key)==i && texture142(key|DECAL142)==i);
        assert(((key|DECAL142)&511)==363 && (key|DECAL142)>9215*512+511);
    }
    puts("PASS: overlay materials, 9216 map slots, alpha reference and pass order");
}
