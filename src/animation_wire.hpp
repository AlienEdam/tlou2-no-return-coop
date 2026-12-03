#pragma once
#include "native-join-run/control.hpp"
#include "player_pose_math.hpp"
#include "player_secondary_pose.hpp"
#include <algorithm>
#include <atomic>
#include <bit>
#include <memory>
#include <chrono>
#include <mutex>
#include <vector>

namespace standalone::animation {
using native_join::Place;
using native_join::Get;
using native_join::Put;
using Bytes=std::vector<std::uint8_t>;
using Span=join_flow::Span;
using Bone=std::array<float,12>;    // scale, quaternion and local translation
using Matrix=std::array<float,16>;
constexpr unsigned MaxBones=512, Chunk=960, Header=32, Tag=32;
constexpr unsigned FrameHeader=168, JointBytes=88, JobTrailer=16, MaxBytes=FrameHeader+MaxBones*JointBytes+JobTrailer;
inline constexpr char PacketMagic[]="NSA3";
struct Rig {
    std::uint64_t look{},topology{};
    std::uint32_t skeleton{},table{};
    std::uint16_t core{},total{};
    bool operator==(const Rig&)const=default;
};
struct Joint {Bone local{};Matrix model{};};
struct Frame {
    Rig rig{};Place place{};
    std::vector<Joint> joints;
    std::uint64_t captured{},jobUs{};
    std::uint32_t nativeAction{};
    std::uint32_t sourceGeneration{};
    native_join::Body body{};
    Matrix skeletonRoot{};
    player_secondary::Rows secondary;
};
inline bool ValidRoot(const Matrix& m){
    if(!player_math::ValidMatrix(m,1000000.f))return false;
    for(unsigned i=0;i<12;++i)if(std::abs(m[i])>32.f)return false;
    return true;
}
inline bool ValidMotion(const Frame& f){
    return f.captured&&f.captured<(1ULL<<53)&&f.sourceGeneration&&
        f.body.v[3]==1.f&&native_join::ValidBody(f.body)&&ValidRoot(f.skeletonRoot);
}
inline bool Valid(const Rig& r){return r.look&&r.topology&&r.skeleton&&r.core&&r.core<=r.total&&r.total<=MaxBones;}
inline bool Valid(const Joint& j){
    for(float v:j.local)if(!std::isfinite(v))return false;
    float n=0;
    for(unsigned i=0;i<4;++i)n+=j.local[4+i]*j.local[4+i];
    if(n<.96f||n>1.04f)return false;
    for(unsigned i=0;i<3;++i)if(std::abs(j.local[i])>16||std::abs(j.local[8+i])>32)return false;
    for(unsigned i=0;i<16;++i)if(!std::isfinite(j.model[i])||std::abs(j.model[i])>(i>=12?32.f:16.f))return false;
    return std::abs(j.model[3])+std::abs(j.model[7])+std::abs(j.model[11])<.001f&&std::abs(j.model[15]-1)<.001f;
}
inline Bytes Encode(const Frame& f){
    if(!Valid(f.rig)||!f.place.node||!f.place.sub||!ValidMotion(f)||f.joints.size()!=f.rig.core)return {};
    if(f.jobUs>(1ULL<<60)||(f.nativeAction&&!f.jobUs))return {};
    const auto baseBytes=FrameHeader+JointBytes*f.rig.core;
    size_t extraBytes=f.secondary.empty()?0:8;
    unsigned next=f.rig.core;
    for(const auto& r:f.secondary){
        if(r.index<next||r.index>=f.rig.total||!player_secondary::ValidRow(r)){extraBytes=0;break;}
        next=r.index+1u;extraBytes+=4+(r.flags&1?48:0)+(r.flags&2?28:0);
    }
    Bytes b(baseBytes+(f.jobUs?JobTrailer:0)+extraBytes,0);
    if(f.jobUs){Put(b.data()+baseBytes,0x31424f4a,4);Put(b.data()+baseBytes+4,f.nativeAction,4);Put(b.data()+baseBytes+8,f.jobUs,8);}
    Put(b.data(),f.place.node,8);Put(b.data()+8,f.place.sub,8);Put(b.data()+16,f.place.start,4);
    Put(b.data()+24,f.rig.look,8);Put(b.data()+32,f.rig.topology,8);
    Put(b.data()+40,f.rig.skeleton,4);Put(b.data()+44,f.rig.table,4);Put(b.data()+48,f.rig.core,2);Put(b.data()+50,f.rig.total,2);
    Put(b.data()+56,f.captured,8);Put(b.data()+64,f.sourceGeneration,4);
    size_t at=72;
    auto write=[&](float v){Put(b.data()+at,std::bit_cast<std::uint32_t>(v),4);at+=4;};
    for(float v:f.body.v)write(v);
    for(float v:f.skeletonRoot)write(v);
    for(const Joint& j:f.joints){
        if(!Valid(j))return {};
        for(unsigned i=0;i<12;++i)if(i!=3&&i!=11)write(j.local[i]);
        for(unsigned i=0;i<16;++i)if((i%4)!=3)write(j.model[i]);
    }
    if(extraBytes){
        at=baseBytes+(f.jobUs?JobTrailer:0);Put(b.data()+at,0x334a4553,4);
        Put(b.data()+at+4,f.secondary.size(),2);at+=8;
        for(const auto& r:f.secondary){
            Put(b.data()+at,r.index,2);b[at+2]=r.flags;at+=4;
            if(r.flags&player_secondary::Model)for(unsigned i=0;i<16;++i)if((i%4)!=3)write(r.model[i]);
            if(r.flags&player_secondary::World){
                for(unsigned i=0;i<3;++i)write(r.relative.position[i]);
                for(float v:r.relative.rotation)write(v);
            }
        }
    }
    return b;
}
inline bool DecodeSecondary(Span b,const Rig& rig,player_secondary::Rows& rows){
    if(b.size()<8||Get(b.data(),4)!=0x334a4553||Get(b.data()+6,2))return false;
    const auto count=Get(b.data()+4,2);
    if(!count||count>static_cast<unsigned>(rig.total-rig.core))return false;
    rows.reserve(static_cast<size_t>(count));size_t at=8;unsigned next=rig.core;
    auto read=[&](){const auto v=static_cast<std::uint32_t>(Get(b.data()+at,4));at+=4;return std::bit_cast<float>(v);};
    for(unsigned n=0;n<count;++n){
        if(at+4>b.size())return false;
        player_secondary::Row r;r.index=static_cast<std::uint16_t>(Get(b.data()+at,2));r.flags=b[at+2];
        if(r.index<next||r.index>=rig.total||!r.flags||r.flags>7||
            ((r.flags&player_secondary::ParentWorld)&&!(r.flags&player_secondary::World))||b[at+3])return false;
        next=r.index+1u;at+=4;
        if(at+(r.flags&1?48:0)+(r.flags&2?28:0)>b.size())return false;
        if(r.flags&player_secondary::Model){
            r.model=player_math::IdentityMatrix;
            for(unsigned i=0;i<16;++i)if((i%4)!=3)r.model[i]=read();
        }
        if(r.flags&player_secondary::World){
            for(unsigned i=0;i<3;++i)r.relative.position[i]=read();
            r.relative.position[3]=1;
            for(float& v:r.relative.rotation)v=read();
        }
        if(!player_secondary::ValidRow(r))return false;
        rows.push_back(r);
    }
    return at==b.size();
}
inline std::atomic<std::uint64_t> secondaryWireRefused{};
inline bool Decode(Span b,Frame& out){
    if(b.size()<FrameHeader||Get(b.data()+20,4)||Get(b.data()+52,4)||Get(b.data()+68,4))return false;
    Frame f;f.place={Get(b.data(),8),Get(b.data()+8,8),static_cast<std::uint32_t>(Get(b.data()+16,4))};
    f.rig={Get(b.data()+24,8),Get(b.data()+32,8),static_cast<std::uint32_t>(Get(b.data()+40,4)),static_cast<std::uint32_t>(Get(b.data()+44,4)),
        static_cast<std::uint16_t>(Get(b.data()+48,2)),static_cast<std::uint16_t>(Get(b.data()+50,2))};
    if(!Valid(f.rig)||!f.place.node||!f.place.sub)return false;
    const auto baseBytes=FrameHeader+JointBytes*f.rig.core;
    if(b.size()<baseBytes||b.size()>MaxBytes)return false;
    size_t extraAt=baseBytes;
    if(b.size()>=baseBytes+4&&Get(b.data()+baseBytes,4)==0x31424f4a){
        if(b.size()<baseBytes+JobTrailer)return false;
        f.nativeAction=static_cast<std::uint32_t>(Get(b.data()+baseBytes+4,4));f.jobUs=Get(b.data()+baseBytes+8,8);
        if(!f.jobUs||f.jobUs>(1ULL<<60))return false;
        extraAt+=JobTrailer;
    }
    if(b.size()!=extraAt&&(b.size()<extraAt+4||Get(b.data()+extraAt,4)!=0x334a4553))return false;
    f.captured=Get(b.data()+56,8);f.sourceGeneration=static_cast<std::uint32_t>(Get(b.data()+64,4));
    size_t at=72;
    auto read=[&](){const auto v=static_cast<std::uint32_t>(Get(b.data()+at,4));at+=4;return std::bit_cast<float>(v);};
    for(float& v:f.body.v)v=read();
    for(float& v:f.skeletonRoot)v=read();
    if(!ValidMotion(f))return false;
    f.joints.resize(f.rig.core);
    for(auto& j:f.joints){
        for(unsigned i=0;i<12;++i)j.local[i]=i==3?0.f:i==11?1.f:read();
        for(unsigned i=0;i<16;++i)j.model[i]=(i%4)!=3?read():i==15?1.f:0.f;
        if(!Valid(j))return false;
    }
    if(b.size()>extraAt&&!DecodeSecondary(b.subspan(extraAt),f.rig,f.secondary)){f.secondary.clear();++secondaryWireRefused;}
    out=std::move(f);return true;
}
using Key=join_flow::Bytes32;
inline Key Mac(const Key& k,Span b){return join_flow::Sha(k,{join_flow::Text("standalone-r28-player-animation"),b});}
inline std::uint64_t SourceTag(const Key& key,Span core){
    const auto digest=join_flow::Sha(key,{join_flow::Text("standalone-r28-player-skin-source"),core.first(72)});
    const auto tag=Get(digest.data(),8);return tag?tag:1;
}
inline unsigned OptionalStart(Span frame){
    const auto core=Get(frame.data()+48,2);
    if(!core||core>MaxBones)return 0;
    auto at=FrameHeader+JointBytes*static_cast<unsigned>(core);
    if(frame.size()>=at+JobTrailer&&Get(frame.data()+at,4)==0x31424f4a)at+=JobTrailer;
    return frame.size()>=at+8&&Get(frame.data()+at,4)==0x334a4553?at:0;
}
inline std::atomic<std::uint64_t> secondaryIncompleteFrames{};
template<class Send> unsigned SendFrame(Span frame,std::uint64_t seq,bool guest,const Key& key,Send&& send){
    if(!seq||frame.size()<FrameHeader||frame.size()>MaxBytes)return 0;
    const auto core=OptionalStart(frame);
    const auto source=core?SourceTag(key,frame):0;
    unsigned delivered=0;
    const auto sendAt=[&](std::size_t off){
        const auto n=(std::min)(size_t(Chunk),frame.size()-off);
        Bytes w(Header+n+Tag,0);std::memcpy(w.data(),PacketMagic,4);w[4]=1;w[5]=guest?1:0;
        Put(w.data()+6,core,2);Put(w.data()+8,seq,8);Put(w.data()+16,frame.size(),4);Put(w.data()+20,off/Chunk,2);
        Put(w.data()+24,source,8);
        std::memcpy(w.data()+Header,frame.data()+off,n);
        const auto mac=Mac(key,{w.data(),Header+n});std::memcpy(w.data()+Header+n,mac.data(),mac.size());
        if(send(w))++delivered;
    };
    // Stage optional-only fragments first. Once every required core fragment
    // has arrived the receiver draws immediately, including any complete tail.
    const std::size_t coreEnd=core?((core+Chunk-1)/Chunk)*Chunk:frame.size();
    for(std::size_t off=coreEnd;off<frame.size();off+=Chunk)sendAt(off);
    for(std::size_t off=0;off<(std::min)(coreEnd,frame.size());off+=Chunk)sendAt(off);
    return delivered;
}
class Inbox {
    struct Partial {std::uint64_t seq{},since{},mask{},source{};unsigned bytes{},core{};Bytes data;};
    std::array<Partial,3> pending_{};
    std::uint64_t done_{};
public:
    void Reset(){pending_={};done_=0;}
    std::uint64_t Sequence()const{return done_;}
    bool Receive(Span w,bool guest,const Key& key,std::uint64_t now,Frame& out){
        if(w.size()<=Header+Tag||w.size()>Header+Chunk+Tag||std::memcmp(w.data(),PacketMagic,4)||w[4]!=1||w[5]!=(guest?0:1)||
           Get(w.data()+22,2))return false;
        const auto seq=Get(w.data()+8,8),bytes=Get(w.data()+16,4),idx=Get(w.data()+20,2);
        const auto core=static_cast<unsigned>(Get(w.data()+6,2));const auto source=Get(w.data()+24,8);
        if(seq<=done_||bytes<FrameHeader||bytes>MaxBytes||idx>=(bytes+Chunk-1)/Chunk||
            (core?(core<FrameHeader||core>=bytes||!source):source!=0))return false;
        const auto n=(std::min)(std::uint64_t(Chunk),bytes-idx*Chunk);
        if(w.size()!=Header+n+Tag)return false;
        Key tag{};std::memcpy(tag.data(),w.data()+Header+n,Tag);
        if(!join_flow::Same(tag,Mac(key,w.first(Header+n))))return false;
        Partial* p=nullptr;
        for(auto& e:pending_){
            if(e.seq&&(now<e.since||now-e.since>250))e={};
            if(e.seq==seq&&e.source==source&&e.bytes==bytes&&e.core==core)p=&e;
        }
        if(!p){
            p=&*std::min_element(pending_.begin(),pending_.end(),[](const auto& a,const auto& b){return a.seq<b.seq;});
            if(p->seq>seq)return false;
            *p={seq,now,0,source,static_cast<unsigned>(bytes),core,Bytes(static_cast<size_t>(bytes))};
        }
        if(bytes!=p->bytes||(p->mask&(1ULL<<idx)))return false;
        std::memcpy(p->data.data()+idx*Chunk,w.data()+Header,static_cast<size_t>(n));p->mask|=1ULL<<idx;
        const auto count=(bytes+Chunk-1)/Chunk;
        const bool full=p->mask==((1ULL<<count)-1);
        if(core){
            const auto needed=(1ULL<<((core+Chunk-1)/Chunk))-1;
            if((p->mask&needed)!=needed)return false;
            const auto base=FrameHeader+JointBytes*Get(p->data.data()+48,2);
            if((core!=base&&core!=base+JobTrailer)||SourceTag(key,p->data)!=source||
                (core!=base&&Get(p->data.data()+base,4)!=0x31424f4a)){*p={};return false;}
        }else if(!full)return false;
        if(!full||!Decode(p->data,out)){
            if(!core||!Decode(Span(p->data).first(core),out)){*p={};return false;}
            if(!full)++secondaryIncompleteFrames;else ++secondaryWireRefused;
        }
        done_=seq;*p={};return true;
    }
};
static_assert((MaxBytes+Chunk-1)/Chunk<64);
static_assert(MaxBytes<=65535);
struct Sample {Frame f;std::uint64_t at{},ticket{},sequence{};};
inline std::atomic<std::shared_ptr<const Sample>> outbound{},inbound{};
inline std::atomic<std::uint64_t> captured{},sent{},received{},applied{},rigRejected{},captureRefused{};
}
