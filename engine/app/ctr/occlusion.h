// Current-frame occluders only. Each cone is the intersection of three
// edge half-spaces and a plane behind the triangle's farthest vertex.
typedef struct { float edge[3][3],far_z,area; } Occluder;
static Occluder blockers[8];
static unsigned blocker_count,weakest,probes,occluded;

static bool hidden_part(float x,float y,float z,float radius) {
    for (unsigned i=0;i<blocker_count;i++) {
        const Occluder *o=blockers+i;
        if (z-radius<=o->far_z) continue;
        unsigned j=0;
        for (;j<3;j++) {
            const float *n=o->edge[j];
            if (!(n[0]*x+n[1]*y+n[2]*z>radius)) break;
        }
        if (j==3) return true;
    }
    return false;
}

static void probe_faces(const OskFrameView *view,const WorldVertex96 *v,const u16 *idx,unsigned len) {
    const float *m=view->view;
    // Sample at most 32 faces per part. Missing an occluder costs only work.
    unsigned step=3*(1+(len-1)/96);
    for (unsigned i=0;i+2<len && probes<384;i+=step) {
        probes++;
        float p[3][3],far_z=0;
        unsigned j=0;
        for (;j<3;j++) {
            const float *a=v[idx[i+j]].xyz;
            float x=a[0]-view->cam_pos[0],y=a[1]-view->cam_pos[1],z=a[2]-view->cam_pos[2];
            float d=-(x*m[8]+y*m[9]+z*m[10]);
            if (!(d>16 && d<6000)) break;
            if (d>far_z) far_z=d;
            p[j][0]=(x*m[0]+y*m[1]+z*m[2])/d;
            p[j][1]=(x*m[4]+y*m[5]+z*m[6])/d;
            p[j][2]=1;
        }
        if (j!=3) continue;
        float area=(p[1][0]-p[0][0])*(p[2][1]-p[0][1])-
                   (p[1][1]-p[0][1])*(p[2][0]-p[0][0]);
        if (!(fabsf(area)>.008f) || (blocker_count==8 && fabsf(area)<=blockers[weakest].area)) continue;
        Occluder *o=blockers+(blocker_count<8?blocker_count++:weakest);
        o->area=fabsf(area);
        o->far_z=far_z;
        for (j=0;j<3;j++) {
            const float *a=p[j],*b=p[(j+1)%3];
            float x=a[1]-b[1],y=b[0]-a[0],z=a[0]*b[1]-b[0]*a[1];
            float inv=(area>0?1.f:-1.f)/sqrtf(x*x+y*y+z*z);
            o->edge[j][0]=x*inv; o->edge[j][1]=y*inv; o->edge[j][2]=z*inv;
        }
        weakest=0;
        for (j=1;j<blocker_count;j++) if (blockers[j].area<blockers[weakest].area) weakest=j;
    }
}
