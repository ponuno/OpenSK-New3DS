// Standalone CTR post-pass. All work happens on a private copy of one OSKP.
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#undef near
#undef far
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#endif
#include <osk/mesh.h>
#include <osk/world.h>
#include <osk/pak.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>
#ifdef _OPENMP
#include <omp.h>
#endif

using namespace std;
static void check(bool ok) {
    if (!ok) throw runtime_error("invalid OSKP, unsupported layout or file I/O failure");
}
struct Blob {
    u8 *p;
    size_t size;
    template<class T> T *at(size_t off=0,size_t count=1) const {
        check(off<=size && off%alignof(T)==0 && count<=(size-off)/sizeof(T));
        return reinterpret_cast<T*>(p+off);
    }
};
struct Stats {
    u64 total=0, shaded=0, loss=0;
    void put(u8 *v,float ao) {
        const u8 a=u8(lroundf(clamp(ao,0.f,1.f)*255));
        v[11]=a;
        total++;
        shaded+=a!=0;
        loss+=a;
    }
};
struct V {
    float x,y,z;
    float axis(int i) const { return i==0?x:i==1?y:z; }
    V operator+(V b) const { return {x+b.x,y+b.y,z+b.z}; }
    V operator-(V b) const { return {x-b.x,y-b.y,z-b.z}; }
    V operator*(float s) const { return {x*s,y*s,z*s}; }
    V cross(V b) const { return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x}; }
    float dot(V b) const { return x*b.x+y*b.y+z*b.z; }
    V unit() const { return *this*(1/sqrtf(max(1.e-12f,dot(*this)))); }
};
struct Triangle {
    V a,b,c;
    bool hit(V p,V d,float &far) const {
        V e=b-a,f=c-a,h=d.cross(f);
        float det=e.dot(h);
        if (fabsf(det)<1.e-7f) return false;
        V t=p-a;
        float u=t.dot(h)/det;
        if (u<0 || u>1) return false;
        V q=t.cross(e);
        float v=d.dot(q)/det;
        if (v<0 || u+v>1) return false;
        float dist=f.dot(q)/det;
        if (dist<=.025f || dist>=far) return false;
        far=dist;
        return true;
    }
};
struct Node {
    V lo,hi;
    size_t first,end,next;
};
struct Tree {
    vector<Triangle> triangles;
    vector<Node> nodes;
    // Preorder with a skip index for stackless traversal.
    void build(size_t first,size_t end) {
        V lo=triangles[first].a,hi=lo;
        for (size_t j=first;j<end;j++) {
            auto &t=triangles[j];
            for (V v:{t.a,t.b,t.c}) {
                lo={min(lo.x,v.x),min(lo.y,v.y),min(lo.z,v.z)};
                hi={max(hi.x,v.x),max(hi.y,v.y),max(hi.z,v.z)};
            }
        }
        size_t id=nodes.size();
        nodes.push_back({lo,hi,first,end,0});
        if (end-first>6) {
            V s=hi-lo;
            int axis=s.x>s.y?0:1;
            if (s.z>s.axis(axis)) axis=2;
            size_t mid=(first+end)/2;
            auto begin=triangles.begin();
            nth_element(begin+first,begin+mid,begin+end,[axis](const Triangle &a,const Triangle &b){
                return (a.a+a.b+a.c).axis(axis)<(b.a+b.b+b.c).axis(axis);
            });
            nodes[id].end=first;
            build(first,mid);
            build(mid,end);
        }
        nodes[id].next=nodes.size();
    }
    float trace(V p,V d,float radius) const {
        float far=radius;
        auto inv=[](float x){ return fabsf(x)<1.e-12f?1.e12f:1.f/x; };
        V r{inv(d.x),inv(d.y),inv(d.z)};
        for (size_t i=0;i<nodes.size();) {
            auto &n=nodes[i];
            float near=0,limit=far;
            for (int k=0;k<3;k++) {
                float a=(n.lo.axis(k)-p.axis(k))*r.axis(k);
                float b=(n.hi.axis(k)-p.axis(k))*r.axis(k);
                near=max(near,min(a,b));
                limit=min(limit,max(a,b));
            }
            if (near>limit) { i=n.next; continue; }
            for (size_t j=n.first;j<n.end;j++) triangles[j].hit(p,d,far);
            i++;
        }
        return 1-far/radius;
    }
};

static void model(Blob b,const vector<V> &rays,Stats &stats) {
    auto &h=*b.at<OskMeshHeader>();
    check(h.magic==OSK_MESH_MAGIC && h.version==1);
    if (h.vertex_format!=OSK_VF_STATIC && h.vertex_format!=OSK_VF_STATIC_NM) return;
    check(h.vertex_stride==osk_vertex_stride(h.vertex_format) && !(h.vertex_offset&1));
    auto sub=b.at<OskSubmesh>(h.submesh_offset,h.submesh_count);
    auto mat=b.at<OskMaterial>(h.material_offset,h.material_count);
    auto idx=b.at<u16>(h.index_offset,h.index_count);
    auto raw=b.at<u8>(h.vertex_offset,size_t(h.vertex_count)*h.vertex_stride);
    vector<V> pos(h.vertex_count);
    vector<u32> receivers;
    Tree tree;
    for (unsigned i=0;i<h.submesh_count;i++) {
        auto &s=sub[i];
        check(s.material<h.material_count && u64(s.vertex_first)+s.vertex_count<=h.vertex_count &&
              u64(s.index_first)+s.index_count<=h.index_count && s.index_count%3==0);
        auto &m=mat[s.material];
        if (s.flags&(OSK_SUBMESH_ANIMATED|OSK_SUBMESH_SKIN_BAKED|OSK_SUBMESH_BILLBOARD|OSK_SUBMESH_WEAPON_BLOOD) ||
            m.shader_class>OSK_SHADER_LIT_NM ||
            m.flags&(OSK_MAT_ALPHA_TEST|OSK_MAT_ALPHA_BLEND|OSK_MAT_GLOW|OSK_MAT_EFFECT|OSK_MAT_TREE_ANIM|
                     OSK_MAT_DECAL|OSK_MAT_NO_ZWRITE|OSK_MAT_SKY|OSK_MAT_WATER|OSK_MAT_REFRACTION|OSK_MAT_SHADER_ANIM))
            continue;
        for (u32 j=s.vertex_first;j<s.vertex_first+s.vertex_count;j++) {
            auto q=reinterpret_cast<const s16*>(raw+size_t(j)*h.vertex_stride);
            auto coord=[&](int k){ return q[k]*h.pos_scale[k]+h.pos_bias[k]; };
            pos[j]={coord(0),coord(1),coord(2)};
            check(isfinite(pos[j].dot(pos[j])));
            receivers.push_back(j);
        }
        for (u32 j=s.index_first;j<s.index_first+s.index_count;j+=3) {
            auto point=[&](int k){
                check(idx[j+k]<s.vertex_count);
                return pos[s.vertex_first+idx[j+k]];
            };
            tree.triangles.push_back({point(0),point(1),point(2)});
        }
    }
    if (tree.triangles.empty()) return;
    tree.build(0,tree.triangles.size());
    float radius=clamp(h.sphere[3]*.4f,8.f,160.f);
    for (u32 i:receivers) {
        auto v=raw+size_t(i)*h.vertex_stride;
        V n=V{float(s8(v[8])),float(s8(v[9])),float(s8(v[10]))}.unit();
        V t=n.cross(fabsf(n.z)<.95f?V{0,0,1}:V{0,1,0}).unit(),u=n.cross(t);
        V origin=pos[i]+n*(radius*.002f+.04f);
        float sum=0;
        for (V r:rays) sum+=tree.trace(origin,t*r.x+u*r.y+n*r.z,radius);
        stats.put(v,sum/rays.size());
    }
}

using Key=tuple<u32,int,int>;
struct Land {
    u8 *quad[4];
    float height[33][33];
    Key key;
    Land(Blob b) {
        auto &h=*b.at<OskTerrainHeader>();
        check(h.magic==OSK_TERRAIN_MAGIC && h.version==1 && h.vertex_format==OSK_VF_TERRAIN);
        key={h.world_form_id,h.grid_x,h.grid_y};
        for (int q=0;q<4;q++) {
            quad[q]=b.at<u8>(h.quad[q].vertex_offset,289*16);
            for (int j=0;j<289;j++) {
                s16 z;
                memcpy(&z,quad[q]+16*j+4,2);
                height[(q>>1)*16+j/17][(q&1)*16+j%17]=z*h.pos_scale[2]+h.pos_bias[2];
            }
        }
    }
    void bake(const map<Key,Land*> &grid,int steps,Stats &stats) {
        auto [world,gx,gy]=key;
        // Fill a halo in a fixed order so coincident border samples agree.
        float z[49][49];
        for (auto &row:z) fill(begin(row),end(row),-INFINITY);
        for (int y=-1;y<=1;y++) for (int x=-1;x<=1;x++) {
            auto it=grid.find({world,gx+x,gy+y});
            if (it==grid.end()) continue;
            int dx=x*32+8,dy=y*32+8;
            for (int r=max(0,-dy);r<=min(32,48-dy);r++)
                for (int c=max(0,-dx);c<=min(32,48-dx);c++)
                    z[dy+r][dx+c]=it->second->height[r][c];
        }
        for (int q=0;q<4;q++) for (int j=0;j<289;j++) {
            int x=8+(q&1)*16+j%17,y=8+(q>>1)*16+j/17;
            float sum=0;
            // Opposite horizons cancel the slope of a flat inclined plane.
            for (auto [dx,dy]:{pair{1,0},pair{0,1},pair{1,1},pair{1,-1}}) {
                float slope[2]={-INFINITY,-INFINITY};
                for (int k=1;k<=steps;k++) {
                    slope[0]=max(slope[0],(z[y+k*dy][x+k*dx]-z[y][x])/k);
                    slope[1]=max(slope[1],(z[y-k*dy][x-k*dx]-z[y][x])/k);
                }
                float rise=max(0.f,slope[0]+slope[1]);
                sum+=rise/sqrtf(rise*rise+65536.f*(dx*dx+dy*dy));
            }
            stats.put(quad[q]+16*j,sum*.25f);
        }
    }
};

static void bake(Blob file,int samples,int steps) {
    auto &h=*file.at<OskPakHeader>();
    check(h.magic==OSK_PAK_MAGIC && h.version==1 && h.header_size==64 && h.toc_offset>=64);
    auto entries=file.at<OskPakEntry>(h.toc_offset,h.entry_count);
    vector<Blob> meshes;
    vector<Land> land;
    vector<pair<u64,u64>> ranges;
    for (u32 i=0;i<h.entry_count;i++) {
        auto &e=entries[i];
        check(e.offset>=64 && e.offset<=h.toc_offset && e.size<=h.toc_offset-e.offset);
        ranges.emplace_back(e.offset,e.offset+e.size);
        if (e.type!=OSK_ASSET_MESH && e.type!=OSK_ASSET_TERRAIN) continue;
        check(!e.flags && e.offset%64==0);
        Blob b{file.p+e.offset,e.size};
        if (e.type==OSK_ASSET_MESH) meshes.push_back(b);
        else land.emplace_back(b);
    }
    sort(ranges.begin(),ranges.end());
    for (size_t i=1;i<ranges.size();i++) check(ranges[i-1].second<=ranges[i].first);
    map<Key,Land*> grid;
    for (auto &l:land) check(grid.emplace(l.key,&l).second);
    vector<V> rays;
    for (int i=0;i<samples;i++) {
        float r=(i+.5f)/samples,a=i*2.39996323f;
        rays.push_back({sqrtf(r)*cosf(a),sqrtf(r)*sinf(a),sqrtf(1-r)});
    }
    vector<Stats> results(meshes.size()+land.size());
    int failed=0;
    #pragma omp parallel for schedule(dynamic) reduction(|:failed)
    for (int i=0;i<int(results.size());i++) {
        try {
            if (size_t(i)<meshes.size()) model(meshes[i],rays,results[i]);
            else land[i-meshes.size()].bake(grid,steps,results[i]);
        } catch (...) { failed=1; }
    }
    check(!failed);
    Stats sum;
    for (auto s:results) {
        sum.total+=s.total;
        sum.shaded+=s.shaded;
        sum.loss+=s.loss;
    }
    printf("mesh=%zu LAND=%zu eligible=%llu shaded=%llu meanAO=%.5f ",
           meshes.size(),land.size(),sum.total,sum.shaded,sum.loss/(255.*max<u64>(1,sum.total)));
}

#ifdef _WIN32
int wmain(int argc,wchar_t **argv) {
    if (argc!=4) {
        fprintf(stderr,"osk-light95 Performance|Balanced|Quality input.osk new-output.osk\n");
        return 2;
    }
    wstring mode=argv[1];
    int n=mode==L"Performance"?4:mode==L"Balanced"?10:mode==L"Quality"?24:0;
    if (!n) return 2;
    double start=omp_get_wtime();
    omp_set_num_threads(min(6,omp_get_max_threads()));
    if (!CopyFileW(argv[2],argv[3],TRUE)) {
        fprintf(stderr,"light95: copy failed (%lu); destination must be new\n",GetLastError());
        return 1;
    }
    HANDLE f=CreateFileW(argv[3],GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr);
    HANDLE m=nullptr;
    void *p=nullptr;
    int rc=0;
    try {
        LARGE_INTEGER size;
        check(f!=INVALID_HANDLE_VALUE && GetFileSizeEx(f,&size));
        m=CreateFileMappingW(f,nullptr,PAGE_READWRITE,0,0,nullptr);
        check(m!=nullptr);
        p=MapViewOfFile(m,FILE_MAP_WRITE,0,0,0);
        check(p!=nullptr);
        bake({static_cast<u8*>(p),size_t(size.QuadPart)},n,n==4?1:n==10?4:8);
        check(FlushViewOfFile(p,0) && FlushFileBuffers(f));
        printf("seconds=%.3f\n",omp_get_wtime()-start);
    } catch (const exception &e) {
        fprintf(stderr,"light95: %s\n",e.what());
        rc=1;
    }
    if (p) UnmapViewOfFile(p);
    if (m) CloseHandle(m);
    if (f!=INVALID_HANDLE_VALUE) CloseHandle(f);
    if (rc) DeleteFileW(argv[3]);
    return rc;
}
#else
int main(int argc,char **argv) {
    if (argc!=4) return 2;
    string mode=argv[1];
    int n=mode=="Performance"?4:mode=="Balanced"?10:mode=="Quality"?24:0;
    if (!n) return 2;
#ifdef _OPENMP
    omp_set_num_threads(min(6,omp_get_max_threads()));
#endif
    int fd=open(argv[3],O_CREAT|O_EXCL|O_RDWR,0644);
    if (fd<0) { perror("light95: output"); return 1; }
    FILE *src=fopen(argv[2],"rb");
    void *p=MAP_FAILED;
    size_t size=0;
    int rc=1;
    try {
        check(src!=nullptr);
        vector<char> buf(1024*1024);
        while (size_t count=fread(buf.data(),1,buf.size(),src)) {
            for (size_t off=0;off<count;) {
                ssize_t written=write(fd,buf.data()+off,count-off);
                if (written<0 && errno==EINTR) continue;
                check(written>0);
                off+=written;
            }
            size+=count;
        }
        check(!ferror(src) && size);
        p=mmap(nullptr,size,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
        check(p!=MAP_FAILED);
        bake({static_cast<u8*>(p),size},n,n==4?1:n==10?4:8);
        check(msync(p,size,MS_SYNC)==0 && fsync(fd)==0);
        rc=0;
    } catch (const exception &e) {
        fprintf(stderr,"light95: %s\n",e.what());
    }
    if (src) fclose(src);
    if (p!=MAP_FAILED) munmap(p,size);
    if (close(fd)) rc=1;
    if (rc) unlink(argv[3]);
    return rc;
}
#endif
