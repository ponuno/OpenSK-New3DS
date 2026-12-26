/* Only react to GPU pressure. A long AI update or an SD read alone should
 * not soften the image. Require headroom for the 1.56x pixel count on return. */
typedef struct {
    unsigned pressure,headroom;
    bool low;
} Scale93;

static bool scale93_update(Scale93 *s,float gpu_ms) {
    if (!(gpu_ms>0.f)) return s->low;
    if (!s->low) {
        s->pressure=gpu_ms>=29.f?s->pressure+1:0;
        if (s->pressure>=3) {
            s->low=true;
            s->pressure=0;
        }
    } else {
        s->headroom=gpu_ms<18.f?s->headroom+1:0;
        if (s->headroom>=45) {
            s->low=false;
            s->headroom=0;
        }
    }
    return s->low;
}
