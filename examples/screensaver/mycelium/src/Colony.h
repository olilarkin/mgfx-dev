#pragma once
#include <simd/simd.h>
#include <vector>
#include <algorithm>
#include <cmath>

namespace {
using RGB = simd_float3;
using XY = simd_float2;
struct Colony {
    struct Agent { XY p; float angle; };
    struct Pulse { XY p; float radius, strength; };
    int w,h,n;
    float scale;
    std::vector<Agent> spores;
    std::vector<RGB> trail,next,appeal,deposit;
    std::vector<float> food,light,wave;
    std::vector<RGB> bloom,temp;
    int bw,bh;
    uint32_t frame=0;
    float b[21]{};
    RGB ink[3],background;
    Pulse pulses[8]{};
    int count=0;

    static uint32_t hash(uint32_t x) {
        uint32_t s=x*747796405u+2891336453u;
        uint32_t v=((s>>((s>>28)+4))^s)*277803737u;
        return (v>>22)^v;
    }
    static float unit(uint32_t x) { return float(x>>8)*(1.f/16777216.f); }
    static XY dir(float a) { return XY{cosf(a),sinf(a)}; }
    XY wrap(XY p) const {
        if(p.x<0 || p.x>=w) p.x-=floorf(p.x/w)*w;
        if(p.y<0 || p.y>=h) p.y-=floorf(p.y/h)*h;
        return p;
    }
    int cell(XY p) const { return std::clamp(int(p.y),0,h-1)*w+std::clamp(int(p.x),0,w-1); }
    Colony(int width,int height):w(width),h(height),n(w*h),scale(sqrtf(n/1600000.f)),
        spores(n*13/10),trail(n),next(n),appeal(n),deposit(n),food(n),light(n),wave(n),
        bloom(n/16),temp(n/16),bw(w/4),bh(h/4) {
        for(uint32_t i=0;i<spores.size();i++) {
            auto a=hash(i),v=hash(a);
            spores[i]={wrap(XY{w*.5f,h*.5f}+dir(unit(a)*6.283185f)*(.42f*h*sqrtf(unit(v)))),unit(hash(v))*6.283185f};
        }
    }
    template<class F> static void each(int size,F f) {
        dispatch_apply(16,DISPATCH_APPLY_AUTO,^(size_t k) {
            for(int i=size*k/16,end=size*(k+1)/16;i<end;i++) f(i);
        });
    }
    void controls(mgfx::JsContext& js,double t) {
        std::string text;
        js.setVirtualTime(t*1000);
        if(!js.evaluateString("myceliumStep(_performance_now()/1000)",text))
            throw std::runtime_error("Unable to advance score");
        NSArray *state=[NSJSONSerialization JSONObjectWithData:[NSData dataWithBytes:text.data() length:text.size()] options:0 error:nil];
        if(state.count!=3 || [state[0] count]!=21) throw std::runtime_error("Invalid colony parameters");
        for(int i=0;i<21;i++) b[i]=[state[0][i] floatValue];
        for(int j=0;j<3;j++) ink[j]=RGB{b[8+j*3],b[9+j*3],b[10+j*3]};
        background=RGB{b[17],b[18],b[19]};
        count=0;
        for(NSArray *p in state[1]) {
            float age=t-[p[2] doubleValue];
            if(count<8) pulses[count++]={{[p[0] floatValue]*w,[p[1] floatValue]*h},age*330*scale,[p[3] floatValue]*expf(-1.7f*age)};
        }
        NSArray *lines=state[2];
        if(lines.count) {
            std::vector<simd_float4> paths;
            for(NSUInteger i=0;i+3<lines.count;i+=4)
                paths.push_back(simd_float4{[lines[i] floatValue],[lines[i+1] floatValue],[lines[i+2] floatValue],[lines[i+3] floatValue]});
            each(n,[&](int i){
                XY p={float(i%w)+.5f,float(i/w)+.5f};
                float d=1e9f;
                for(auto s:paths) {
                    XY a=s.xy, v=s.zw-a;
                    float u=std::clamp(simd_dot(p-a,v)/std::max(simd_length_squared(v),.001f),0.f,1.f);
                    d=std::min(d,simd_length_squared(p-a-u*v));
                }
                food[i]=expf(-std::max(0.f,sqrtf(d)/scale-13.f)/34.f);
            });
        }
    }
    void step() {
        const auto seed=hash(++frame);
        each(n,[&](int i){
            RGB v=trail[i];
            RGB a=v*RGB{expf(-v.x*.625f),expf(-v.y*.625f),expf(-v.z*.625f)};
            appeal[i]=a+b[6]*a.yzx+b[7]*a.zxy+b[20]*food[i];
            float r=0;
            XY p={float(i%w),float(i/w)};
            for(int k=0;k<count;k++){
                float d=(simd_length(p-pulses[k].p)-pulses[k].radius)/(20*scale);
                if(fabsf(d)<3) r+=pulses[k].strength*expf(-d*d);
            }
            wave[i]=r;
        });
        each(int(spores.size()),[&](int j){
            auto& a=spores[j];
            auto random=hash(j^seed);
            int species=j%3;
            auto sense=[&](float angle){return appeal[cell(wrap(a.p+dir(angle)*(b[1]*scale)))][species];};
            float f=sense(a.angle),l=sense(a.angle-b[0]),r=sense(a.angle+b[0]);
            float turn=b[2]*(.5f+unit(random));
            if(f<l && f<r) a.angle+=(random&1)?turn:-turn;
            else if(l>f) a.angle-=turn;
            else if(r>f) a.angle+=turn;
            a.angle+=(unit(hash(random))-.5f)*.12f;
            int pos=cell(a.p);
            float on=b[20]>.01f?std::clamp(4*food[pos]-3,0.f,1.f):0.f;
            XY v=dir(a.angle)*(b[3]*(.75f+.5f*unit(hash(j)))*(1-.6f*on));
            if(wave[pos]>.001f) for(int k=0;k<count;k++) {
                XY away=a.p-pulses[k].p;
                float dist=simd_length(away),d=(dist-pulses[k].radius)/(20*scale);
                if(fabsf(d)<3) v+=away*(pulses[k].strength*expf(-d*d)*7*(1-.9f*on)/std::max(dist,1.f));
            }
            a.p=wrap(a.p+v*scale);
            uint32_t luck=hash(random^0x9e3779b9u);
            if(unit(luck)<.0006f) a.p=XY{unit(hash(luck))*w,unit(hash(luck+1))*h};
        });
        // Scatter deposits on one thread so overlapping spores cannot race.
        for(int j=0;j<int(spores.size());j++) deposit[cell(spores[j].p)][j%3]+=1;
        each(h,[&](int y){
            int above=(y+h-1)%h*w, below=(y+1)%h*w;
            for(int x=0;x<w;x++){
                int i=y*w+x;
                auto column=[&](int k){return trail[above+k]+trail[y*w+k]+trail[below+k];};
                RGB avg=(column(x?x-1:w-1)+column(x)+column(x+1==w?0:x+1))/9.f;
                RGB v=(trail[i]*(1-b[5])+avg*b[5])*b[4]+simd_min(deposit[i],RGB{12,12,12})*((1-b[4])*.55f);
                deposit[i]=RGB{}; next[i]=v;
                light[i]=1-expf(-.6f*simd_reduce_add(v));
            }
        });
        trail.swap(next);
    }
    RGB tint(RGB v) const {
        RGB q=v*v;
        return (ink[0]*q.x+ink[1]*q.y+ink[2]*q.z)/std::max(1e-6f,simd_reduce_add(q));
    }
    void paint(SkBitmap& bitmap,float t) {
        each(bw*bh,[&](int i){
            RGB sum{};
            int a=(i/bw)*4*w+(i%bw)*4;
            for(int y=0;y<4;y++) for(int x=0;x<4;x++){
                RGB v=trail[a+y*w+x]; float s=std::min(2.5f,simd_reduce_add(v));
                sum+=tint(v)*(s*std::min(1.f,s*.5f));
            }
            bloom[i]=sum/16.f;
        });
        for(int axis=0;axis<2;axis++){
            each(bw*bh,[&](int i){
                RGB sum{};
                for(int d=-6;d<=6;d++) {
                    int j=axis?std::clamp(i/bw+d,0,bh-1)*bw+i%bw:i/bw*bw+std::clamp(i%bw+d,0,bw-1);
                    sum+=bloom[j]*float(7-abs(d));
                }
                temp[i]=sum/49.f;
            });
            temp.swap(bloom);
        }
        XY l=dir(t*.12f-2.2f)*.8f;
        RGB lamp={l.x,l.y,.6f},halfway=simd_normalize(lamp+RGB{0,0,1});
        bool rgba=bitmap.colorType()==kRGBA_8888_SkColorType;
        each(h,[&](int y){
            auto *out=bitmap.getAddr32(0,y);
            for(int x=0;x<w;x++){
                int i=y*w+x;
                float z=light[i];
                RGB normal=simd_normalize(RGB{(light[x?i-1:i]-light[x<w-1?i+1:i])*2.6f,
                    (light[y?i-w:i]-light[y<h-1?i+w:i])*2.6f,1});
                float diff=std::max(0.f,simd_dot(normal,lamp)),spec=std::max(0.f,simd_dot(normal,halfway));
                for(int k=0;k<6;k++) spec*=spec;
                RGB c=tint(trail[i]);
                RGB base=background+(c*(.22f+1.5f*diff)+(c*.4f+.6f)*(.55f*spec))*(z*z);
                float u=x*.25f,v=y*.25f, fx=u-int(u),fy=v-int(v);
                int y0=int(v)*bw,y1=std::min(y0+bw,bw*bh-bw);
                auto row=[&](int j){return bloom[j+int(u)]*(1-fx)+bloom[j+std::min(int(u)+1,bw-1)]*fx;};
                RGB glow=row(y0)*(1-fy)+row(y1)*fy;
                float dx=float(x)/w-.5f,dy=float(y)/h-.5f;
                RGB a=(base*(1+2.2f*wave[i])+glow*(.3f+wave[i]))*(1-1.1f*(dx*dx+dy*dy));
                RGB f=simd_clamp(a*(2.51f*a+.03f)/(a*(2.43f*a+.59f)+.14f),0.f,1.f); RGB rgb=RGB{powf(f.x,.4545f),powf(f.y,.4545f),powf(f.z,.4545f)}*255;
                out[x]=0xff000000u|(uint32_t(rgb[rgba?2:0])<<16)|(uint32_t(rgb.y)<<8)|uint32_t(rgb[rgba?0:2]);
            }
        });
    }
};
}
