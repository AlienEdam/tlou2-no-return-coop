#pragma once
// Enemy pose sync, wire format (enemy dev10, Combined dev21; dev11 = Combined dev22; dev12 = Combined dev23). No game access.
// dev12: each pose carries P1's capture time (microseconds), and P2 glides between poses (Glide, below). Datagram version 3.
// dev11: a pose can carry the rig's joint names (every 8th one does), because the two PCs pick each enemy's look
// separately and looks can have different skeletons (dev21 test: 11,579 of 11,582 writes refused as a rig mismatch).
// One enemy pose (root, rig, joint masks, core local joints, world joints relative to the root, model joints) is quantized
// to about 8 KB and sent as up to 16 signed 1200-byte datagrams ("NEP1"), from P1 to P2.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>
namespace nr_enemy::pose {
using Clock=std::uint64_t;
inline constexpr unsigned MaxJoints=256,MaskWords=MaxJoints/64;
inline constexpr std::uint32_t Magic=0x3150454e; // "NEP1"
// Standalone r10's v3 frames carried a placeholder actor transform.
inline constexpr unsigned FrameVersion=4;
inline constexpr std::size_t DatagramBytes=1200,HeaderBytes=50,MacBytes=32,ChunkBytes=DatagramBytes-HeaderBytes-MacBytes;
inline constexpr unsigned MaxFragments=16;inline constexpr std::size_t MaxFrameBytes=ChunkBytes*MaxFragments;
#pragma warning(push)
#pragma warning(disable:4324)
struct alignas(16) NativePose {std::array<float,4> position{0,0,0,1};std::array<float,4> rotation{0,0,0,1};};
#pragma warning(pop)
static_assert(sizeof(NativePose)==32);
struct LocalJoint {std::array<float,4> scale{1,1,1,0},rotation{0,0,0,1},position{0,0,0,1};};
static_assert(sizeof(LocalJoint)==48);
using JointMatrix=std::array<float,16>;
inline constexpr JointMatrix Identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
struct Rig {std::uint32_t skeleton{};std::uint16_t count{},core{};std::uint64_t topology{};bool operator==(const Rig&)const=default;};
inline bool Active(const std::array<std::uint64_t,MaskWords>& m,unsigned i){return i<MaxJoints&&((m[i/64]>>(i%64))&1)!=0;}
struct Frame {
    std::uint64_t spawner{};std::uint16_t occurrence{};std::uint32_t sequence{};
    NativePose body{};Rig rig{};std::array<std::uint64_t,MaskWords> active{},modelActive{};
    std::array<LocalJoint,MaxJoints> local{};std::array<NativePose,MaxJoints> relative{};std::array<JointMatrix,MaxJoints> model{};
    std::uint32_t capturedUs{};bool hasNames{};std::array<std::uint64_t,MaxJoints> names{}; // dev12: capturedUs fills padding
};
// dev11: for each joint of the rig being written, the joint with the same name in the sender's rig, or -1.
inline unsigned MapByName(const std::array<std::uint64_t,MaxJoints>& mine,unsigned mineCount,const std::array<std::uint64_t,MaxJoints>& theirs,unsigned theirCount,
    std::array<std::int16_t,MaxJoints>& map){
    unsigned mapped{};for(unsigned j=0;j<MaxJoints;++j)map[j]=-1;
    for(unsigned j=0;j<mineCount&&j<MaxJoints;++j){if(!mine[j])continue;
        for(unsigned i=0;i<theirCount&&i<MaxJoints;++i)if(theirs[i]==mine[j]){map[j]=static_cast<std::int16_t>(i);++mapped;break;}}
    return mapped;
}
using Quat=std::array<float,4>;
inline Quat Multiply(const Quat& a,const Quat& b){
    return {a[3]*b[0]+a[0]*b[3]+a[1]*b[2]-a[2]*b[1],a[3]*b[1]-a[0]*b[2]+a[1]*b[3]+a[2]*b[0],
            a[3]*b[2]+a[0]*b[1]-a[1]*b[0]+a[2]*b[3],a[3]*b[3]-a[0]*b[0]-a[1]*b[1]-a[2]*b[2]};
}
inline std::array<float,4> Rotate(const Quat& q,const std::array<float,4>& v){
    const Quat p{v[0],v[1],v[2],0},inverse{-q[0],-q[1],-q[2],q[3]};auto r=Multiply(Multiply(q,p),inverse);r[3]=1;return r;
}
inline NativePose Relative(const NativePose& body,const NativePose& world){
    const Quat inverse{-body.rotation[0],-body.rotation[1],-body.rotation[2],body.rotation[3]};
    auto d=world.position;for(unsigned j=0;j<3;++j)d[j]-=body.position[j];
    return {Rotate(inverse,d),Multiply(inverse,world.rotation)};
}
inline NativePose World(const NativePose& body,const NativePose& relative){
    auto p=Rotate(body.rotation,relative.position);for(unsigned j=0;j<3;++j)p[j]+=body.position[j];
    return {p,Multiply(body.rotation,relative.rotation)};
}
inline bool Unit(const Quat& q){float n{};for(float v:q){if(!std::isfinite(v))return false;n+=v*v;}return n>.98f&&n<1.02f;}
inline bool Finite(const NativePose& p,float limit=100000){for(unsigned j=0;j<3;++j)if(!std::isfinite(p.position[j])||std::fabs(p.position[j])>limit)return false;return Unit(p.rotation);}
// dev12 (Combined dev23): P2 glides each copy from the pose on screen to each new pose over the time P1 took between the
// two captures (x1.25, 20-200 ms), so it moves on every frame instead of stepping at the 10-30 poses a second the budget
// allows (dev22 test: smooth enough to read, but steppy). Another rig, a jump over 1.5 m or a capture gap over 1 s
// switches at once, as dev11 did for every pose.
inline constexpr std::uint32_t GlideMinUs=20000,GlideMaxUs=200000,GlideGapMaxUs=1000000;inline constexpr float GlideStretch=1.25f,GlideSnapMetres=1.5f;
inline Quat Nlerp(const Quat& a,Quat b,float t){
    float d{};for(unsigned j=0;j<4;++j)d+=a[j]*b[j];if(d<0)for(auto& v:b)v=-v;
    Quat q{};float n{};for(unsigned j=0;j<4;++j){q[j]=a[j]+(b[j]-a[j])*t;n+=q[j]*q[j];}
    if(!(n>1e-12f))return b;n=1/std::sqrt(n);for(auto& v:q)v*=n;return q;
}
inline std::array<float,4> Lerp4(const std::array<float,4>& a,const std::array<float,4>& b,float t){std::array<float,4> r{};for(unsigned j=0;j<4;++j)r[j]=a[j]+(b[j]-a[j])*t;return r;}
inline NativePose BlendPose(const NativePose& a,const NativePose& b,float t){return {Lerp4(a.position,b.position,t),Nlerp(a.rotation,b.rotation,t)};}
// The pose t of the way from a to b (same rig). A joint b has and a lacks is b's.
inline void BlendFrames(const Frame& a,const Frame& b,float t,Frame& out){
    out.spawner=b.spawner;out.occurrence=b.occurrence;out.sequence=b.sequence;out.capturedUs=b.capturedUs;out.rig=b.rig;
    out.active=b.active;out.modelActive=b.modelActive;out.hasNames=false;out.body=BlendPose(a.body,b.body,t);
    for(unsigned i=0;i<b.rig.core&&i<MaxJoints;++i){const auto& x=a.local[i];const auto& y=b.local[i];
        out.local[i]={Lerp4(x.scale,y.scale,t),Nlerp(x.rotation,y.rotation,t),Lerp4(x.position,y.position,t)};}
    for(unsigned i=0;i<b.rig.count&&i<MaxJoints;++i){
        if(Active(b.active,i))out.relative[i]=Active(a.active,i)?BlendPose(a.relative[i],b.relative[i],t):b.relative[i];
        if(Active(b.modelActive,i)){
            if(Active(a.modelActive,i))for(unsigned j=0;j<16;++j)out.model[i][j]=a.model[i][j]+(b.model[i][j]-a.model[i][j])*t;
            else out.model[i]=b.model[i];}
    }
}
class Glide {
    Frame from_{},shown_{};std::uint64_t startUs_{};std::uint32_t lengthUs_{};bool active_{},shownValid_{};
public:
    bool Gliding()const{return active_;}
    std::uint32_t LengthUs()const{return lengthUs_;}
    void Stop(){active_=false;}
    // What the copy shows now, given the last pose it was given.
    const Frame& OnScreen(const Frame& target)const{return active_?(shownValid_?shown_:from_):target;}
    // A new pose arrives after `previous`: glide to it from what is on screen. False: show it at once.
    bool Start(const Frame& previous,const Frame& next,std::uint64_t nowUs){
        const Frame& screen=OnScreen(previous);const std::uint32_t gap=next.capturedUs-previous.capturedUs;
        float d2{};for(unsigned j=0;j<3;++j){const float d=next.body.position[j]-screen.body.position[j];d2+=d*d;}
        if(screen.rig!=next.rig||previous.spawner!=next.spawner||previous.occurrence!=next.occurrence||!gap||gap>GlideGapMaxUs
            ||!(d2<=GlideSnapMetres*GlideSnapMetres)){active_=false;return false;}
        if(&screen!=&from_)from_=screen;
        lengthUs_=(std::clamp)(static_cast<std::uint32_t>(static_cast<float>(gap)*GlideStretch),GlideMinUs,GlideMaxUs);
        startUs_=nowUs;active_=true;shownValid_=false;return true;
    }
    // The pose to write now: on the way to `target`, or `target` itself once there.
    const Frame& At(const Frame& target,std::uint64_t nowUs){
        if(!active_)return target;
        const std::uint64_t elapsed=nowUs>startUs_?nowUs-startUs_:0;
        if(elapsed>=lengthUs_){active_=false;return target;}
        BlendFrames(from_,target,static_cast<float>(elapsed)/static_cast<float>(lengthUs_),shown_);shownValid_=true;return shown_;
    }
};
// Quantization. Rotations: 1/32767. Local positions: 1/4096 m (+-8 m). Relative and model positions: 1/2048 m (+-16 m).
// Model 3x3 rotation-scale entries: 1/16384 (+-2). A value out of range sends that joint (or that local scale) as floats.
inline std::int16_t Q16(float v,float scale){const float s=std::round(v*scale);return static_cast<std::int16_t>(s>32767?32767:s<-32767?-32767:s);}
inline bool Fits(float v,float limit){return std::isfinite(v)&&std::fabs(v)<limit;}
struct Out {
    std::vector<std::uint8_t> bytes;
    void Put(std::uint64_t n,unsigned count){for(unsigned i=0;i<count;++i)bytes.push_back(static_cast<std::uint8_t>(n>>(8*i)));}
    void I16(std::int16_t v){Put(static_cast<std::uint16_t>(v),2);}
    void F32(float f){std::uint32_t u;std::memcpy(&u,&f,4);Put(u,4);}
};
struct In {
    std::span<const std::uint8_t> bytes;std::size_t at{};bool ok{true};
    std::uint64_t Get(unsigned count){if(at>bytes.size()||count>bytes.size()-at){ok=false;return 0;}std::uint64_t n{};for(unsigned i=0;i<count;++i)n|=std::uint64_t(bytes[at++])<<(8*i);return n;}
    float I16(float scale){return static_cast<float>(static_cast<std::int16_t>(static_cast<std::uint16_t>(Get(2))))/scale;}
    float F32(){const auto u=static_cast<std::uint32_t>(Get(4));float f;std::memcpy(&f,&u,4);return f;}
};
inline bool ValidRig(const Rig& r){return r.count&&r.count<=MaxJoints&&r.core&&r.core<=r.count;}
inline std::vector<std::uint8_t> EncodeFrame(const Frame& f){
    Out o;o.bytes.reserve(9000);
    o.Put(f.rig.skeleton,4);o.Put(f.rig.count,2);o.Put(f.rig.core,2);o.Put(f.rig.topology,8);o.Put(f.capturedUs,4);
    o.Put(f.hasNames?1:0,1);if(f.hasNames)for(unsigned i=0;i<f.rig.count;++i)o.Put(f.names[i],8);
    for(unsigned j=0;j<3;++j)o.F32(f.body.position[j]);for(float v:f.body.rotation)o.F32(v);
    const unsigned maskBytes=(f.rig.count+7u)/8u;
    for(unsigned b=0;b<maskBytes;++b)o.Put((f.active[b/8]>>(8*(b%8)))&0xff,1);
    for(unsigned b=0;b<maskBytes;++b)o.Put((f.modelActive[b/8]>>(8*(b%8)))&0xff,1);
    for(unsigned i=0;i<f.rig.core;++i){const auto& l=f.local[i];
        for(float v:l.rotation)o.I16(Q16(v,32767));for(unsigned j=0;j<3;++j)o.I16(Q16(Fits(l.position[j],7.99f)?l.position[j]:0,4096));
        bool unit=true;for(unsigned j=0;j<3;++j)unit=unit&&std::fabs(l.scale[j]-1)<1e-4f;bool outOfRange=false;for(unsigned j=0;j<3;++j)outOfRange=outOfRange||!Fits(l.position[j],7.99f);
        o.Put((unit?0u:1u)|(outOfRange?2u:0u),1);
        if(!unit)for(unsigned j=0;j<3;++j)o.F32(l.scale[j]);
        if(outOfRange)for(unsigned j=0;j<3;++j)o.F32(l.position[j]);
    }
    for(unsigned i=0;i<f.rig.count;++i)if(Active(f.active,i)){const auto& p=f.relative[i];
        bool fits=true;for(unsigned j=0;j<3;++j)fits=fits&&Fits(p.position[j],15.99f);
        o.Put(fits?0:1,1);
        if(fits)for(unsigned j=0;j<3;++j)o.I16(Q16(p.position[j],2048));else for(unsigned j=0;j<3;++j)o.F32(p.position[j]);
        for(float v:p.rotation)o.I16(Q16(v,32767));
    }
    for(unsigned i=0;i<f.rig.count;++i)if(Active(f.modelActive,i)){const auto& m=f.model[i];
        bool fits=true;for(unsigned r=0;r<3;++r)for(unsigned c=0;c<3;++c)fits=fits&&Fits(m[r*4+c],1.99f);
        for(unsigned c=0;c<3;++c)fits=fits&&Fits(m[12+c],15.99f);
        o.Put(fits?0:1,1);
        if(fits){for(unsigned r=0;r<3;++r)for(unsigned c=0;c<3;++c)o.I16(Q16(m[r*4+c],16384));for(unsigned c=0;c<3;++c)o.I16(Q16(m[12+c],2048));}
        else for(unsigned r=0;r<4;++r)for(unsigned c=0;c<3;++c)o.F32(m[r*4+c]);
    }
    return o.bytes;
}
inline bool DecodeFrame(std::span<const std::uint8_t> bytes,Frame& f){
    In in{bytes};
    f.rig.skeleton=static_cast<std::uint32_t>(in.Get(4));f.rig.count=static_cast<std::uint16_t>(in.Get(2));f.rig.core=static_cast<std::uint16_t>(in.Get(2));f.rig.topology=in.Get(8);f.capturedUs=static_cast<std::uint32_t>(in.Get(4));
    if(!in.ok||!ValidRig(f.rig))return false;
    {const auto flags=in.Get(1);if(flags>1)return false;f.hasNames=flags==1;if(f.hasNames)for(unsigned i=0;i<f.rig.count;++i)f.names[i]=in.Get(8);}
    for(unsigned j=0;j<3;++j)f.body.position[j]=in.F32();f.body.position[3]=1;for(auto& v:f.body.rotation)v=in.F32();
    if(!Finite(f.body))return false;
    const unsigned maskBytes=(f.rig.count+7u)/8u;f.active={};f.modelActive={};
    for(unsigned b=0;b<maskBytes;++b)f.active[b/8]|=in.Get(1)<<(8*(b%8));
    for(unsigned b=0;b<maskBytes;++b)f.modelActive[b/8]|=in.Get(1)<<(8*(b%8));
    for(unsigned i=f.rig.count;i<MaxJoints;++i){f.active[i/64]&=~(std::uint64_t{1}<<(i%64));f.modelActive[i/64]&=~(std::uint64_t{1}<<(i%64));}
    for(unsigned i=0;i<f.rig.core;++i){auto& l=f.local[i];l=LocalJoint{};
        for(auto& v:l.rotation)v=in.I16(32767);for(unsigned j=0;j<3;++j)l.position[j]=in.I16(4096);
        const auto flags=in.Get(1);
        if(flags&1)for(unsigned j=0;j<3;++j)l.scale[j]=in.F32();
        if(flags&2)for(unsigned j=0;j<3;++j)l.position[j]=in.F32();
        if(flags&~3ull)return false;
    }
    for(unsigned i=0;i<f.rig.count;++i)if(Active(f.active,i)){auto& p=f.relative[i];
        const auto wide=in.Get(1);if(wide>1)return false;
        for(unsigned j=0;j<3;++j)p.position[j]=wide?in.F32():in.I16(2048);p.position[3]=1;
        for(auto& v:p.rotation)v=in.I16(32767);
    }
    for(unsigned i=0;i<f.rig.count;++i)if(Active(f.modelActive,i)){auto& m=f.model[i];m=Identity;
        const auto wide=in.Get(1);if(wide>1)return false;
        if(!wide){for(unsigned r=0;r<3;++r)for(unsigned c=0;c<3;++c)m[r*4+c]=in.I16(16384);for(unsigned c=0;c<3;++c)m[12+c]=in.I16(2048);}
        else for(unsigned r=0;r<4;++r)for(unsigned c=0;c<3;++c)m[r*4+c]=in.F32();
    }
    return in.ok&&in.at==bytes.size();
}
// One datagram: header (50 bytes), chunk, HMAC over header and chunk.
struct Header {
    std::uint64_t hostBoot{},joinBoot{};std::uint32_t run{},encounter{};std::uint64_t spawner{};std::uint16_t occurrence{};
    std::uint32_t sequence{};std::uint8_t index{},count{};std::uint16_t total{},chunk{};
};
inline void PutHeader(Out& o,const Header& h){
    o.Put(Magic,4);o.Put(FrameVersion,1);o.Put(1,1);o.Put(h.hostBoot,8);o.Put(h.joinBoot,8);o.Put(h.run,4);o.Put(h.encounter,4);o.Put(h.spawner,8);o.Put(h.occurrence,2);
    o.Put(h.sequence,4);o.Put(h.index,1);o.Put(h.count,1);o.Put(h.total,2);o.Put(h.chunk,2);
}
inline bool IsPoseDatagram(std::span<const std::uint8_t> w){
    return w.size()>HeaderBytes+MacBytes&&w.size()<=DatagramBytes&&w[0]==0x4e&&w[1]==0x45&&w[2]==0x50&&w[3]==0x31;
}
inline bool ReadHeader(std::span<const std::uint8_t> w,Header& h){
    if(!IsPoseDatagram(w))return false;In in{w.first(HeaderBytes)};
    if(in.Get(4)!=Magic||in.Get(1)!=FrameVersion||in.Get(1)!=1)return false;
    h.hostBoot=in.Get(8);h.joinBoot=in.Get(8);h.run=static_cast<std::uint32_t>(in.Get(4));h.encounter=static_cast<std::uint32_t>(in.Get(4));
    h.spawner=in.Get(8);h.occurrence=static_cast<std::uint16_t>(in.Get(2));h.sequence=static_cast<std::uint32_t>(in.Get(4));
    h.index=static_cast<std::uint8_t>(in.Get(1));h.count=static_cast<std::uint8_t>(in.Get(1));h.total=static_cast<std::uint16_t>(in.Get(2));h.chunk=static_cast<std::uint16_t>(in.Get(2));
    return in.ok&&h.count&&h.count<=MaxFragments&&h.index<h.count&&h.total&&h.total<=MaxFrameBytes&&h.chunk&&h.chunk<=ChunkBytes
        &&w.size()==HeaderBytes+h.chunk+MacBytes&&std::size_t(h.index)*ChunkBytes+h.chunk<=h.total
        &&(h.index+1u==h.count?std::size_t(h.index)*ChunkBytes+h.chunk==h.total:h.chunk==ChunkBytes);
}
// Splits an encoded frame into datagrams; mac(span) returns the 32-byte MAC of header+chunk.
template<class Mac,class Emit> unsigned Fragment(const std::vector<std::uint8_t>& frame,Header h,Mac&& mac,Emit&& emit){
    if(frame.empty()||frame.size()>MaxFrameBytes)return 0;
    h.count=static_cast<std::uint8_t>((frame.size()+ChunkBytes-1)/ChunkBytes);h.total=static_cast<std::uint16_t>(frame.size());unsigned sent{};
    for(unsigned i=0;i<h.count;++i){
        const auto at=std::size_t(i)*ChunkBytes;const auto size=(std::min)(ChunkBytes,frame.size()-at);
        h.index=static_cast<std::uint8_t>(i);h.chunk=static_cast<std::uint16_t>(size);
        Out o;o.bytes.reserve(DatagramBytes);PutHeader(o,h);o.bytes.insert(o.bytes.end(),frame.begin()+static_cast<std::ptrdiff_t>(at),frame.begin()+static_cast<std::ptrdiff_t>(at+size));
        const auto m=mac(std::span<const std::uint8_t>(o.bytes));o.bytes.insert(o.bytes.end(),m.begin(),m.end());
        if(emit(std::span<const std::uint8_t>(o.bytes)))++sent;
    }
    return sent;
}
// Network thread only: collects one frame per enemy; a newer sequence for that enemy replaces an unfinished older one.
class Assembler {
    struct Slot {std::uint64_t spawner{};std::uint16_t occurrence{};std::uint32_t sequence{};std::uint16_t total{};std::uint32_t have{};unsigned count{};Clock at{};
        std::array<std::uint8_t,MaxFrameBytes> bytes{};};
    std::array<Slot,16> slots_{};
public:
    std::uint64_t replaced{},duplicates{},old{};
    void Reset(){for(auto& s:slots_){s.spawner=s.sequence=s.have=s.count=0;s.at=0;}}
    // Returns the complete frame bytes once every fragment of h.sequence is in.
    std::span<const std::uint8_t> Add(const Header& h,std::span<const std::uint8_t> chunk,Clock now){
        Slot* slot=nullptr;Slot* spare=&slots_[0];
        for(auto& s:slots_){if(s.spawner==h.spawner&&s.occurrence==h.occurrence){slot=&s;break;}if(s.at<spare->at)spare=&s;}
        if(!slot){slot=spare;*slot=Slot{};slot->spawner=h.spawner;slot->occurrence=h.occurrence;}
        if(slot->sequence&&h.sequence<slot->sequence){++old;return {};}
        if(h.sequence!=slot->sequence||h.total!=slot->total||h.count!=slot->count){if(slot->have&&slot->have!=0xffffffffu)++replaced;slot->sequence=h.sequence;slot->total=h.total;slot->count=h.count;slot->have=0;}
        if(slot->have&(1u<<h.index)){++duplicates;return {};}
        std::memcpy(slot->bytes.data()+std::size_t(h.index)*ChunkBytes,chunk.data(),chunk.size());slot->have|=1u<<h.index;slot->at=now;
        if(slot->have!=((slot->count>=32?0u:(1u<<slot->count))-1u))return {};
        slot->have=0xffffffffu; // complete; a resend of this sequence is a duplicate
        return std::span<const std::uint8_t>(slot->bytes.data(),slot->total);
    }
};
}
