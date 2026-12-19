#pragma once
#include "roots.hpp"
#include <atomic>
#include <cmath>
#include <bit>
#include <algorithm>
#include <mutex>
#include <optional>
#include <ostream>
#include <vector>

namespace standalone::rescue_turn {
using Id=std::uint64_t;
using r97_roots::Pose;
using Sample=std::optional<Pose>;
struct Key {
    Id scope{},grab{},press{},frame{},tick{};
    bool localVictim{},host{};
};
struct Frame {Id tags{},binding{};Pose parent{},local{};};
static_assert(sizeof(Frame)==0x50);
struct Role {
    Id entity{},clip{};
    unsigned generation{};
    float phase{-1};
    Sample body,rendered;
};
struct Row {
    Key key{};
    const char* edge{};
    const char* phaseSource{"none"};
    std::array<Role,3> roles{};
    std::optional<Frame> bound,input;
    Sample pelvis,spine,reference;
};
struct Relocation {
    Key key{};
    Id spawner{},occurrence{},slot{},oldBody{},newBody{},oldEntity{},newEntity{};
    unsigned oldGeneration{},newGeneration{};
    const char* stage{};
    const char* lost{};
    float phase{-1};
    bool sameLife{};
};
// Observe TW's actual output list. A modifier on an unrelated slot is not
// evidence that the saved track was flipped. Track possible blend ancestry.
struct Program {
    Key key{};
    Id clip{};
    unsigned generation{},source{},slot{},all{},related{},baseRoute{};
    float frameIndex{-1};
    unsigned frameCount{};
    bool found{},complete{};
};
struct Track {Id name{};unsigned frames{};};
template<class Resolve>
inline void Inspect(Program& p,const unsigned* words,unsigned length,Resolve resolve){
    if(!words||length<4||words[0]!=0x20003||!words[1]||words[1]>64)return;
    std::array<bool,64> carries{};
    // Never import unknown ancestry from a previous list or another seat.
    struct Snapshot {Id key{};bool related{};};
    std::array<Snapshot,8> saved{};
    const auto valid=[&](unsigned slot){return slot<words[1];};
    for(unsigned at=2;at<length;){
        const auto* c=words+at;
        const auto op=c[0]&65535u,n=c[0]>>16;
        if(n<2||n>length-at)return;
        if(op==7&&n==6&&valid(c[4])){
            const auto track=resolve(Id{c[2]}|(Id{c[3]}<<32));
            if(!track.name)return;
            carries[c[4]]=track.name==p.clip;
            if(carries[c[4]]){
                const auto index=std::bit_cast<float>(c[5]);
                p.found=true;p.slot=c[4];p.source=c[1];p.frameCount=track.frames;
                p.frameIndex=std::isfinite(index)?index:-1.f;
                if(!track.frames||!(index>=0&&index<=float(track.frames-1)))return;
            }
        }else if((op==8||op==9)&&n==(op==8?6u:12u)&&valid(c[1])&&valid(c[2])&&valid(c[3])){
            const auto weight=std::bit_cast<float>(c[5]);
            if(!(weight>=0&&weight<=1))return;
            carries[c[3]]=carries[c[1]]||carries[c[2]];
        }else if(op==15&&n==4&&valid(c[1])&&valid(c[2])){
            carries[c[2]]=carries[c[1]];
        }else if((op==10||op==11)&&n==2&&valid(c[1])){
            const unsigned flag=op==10?1u:2u;
            p.all|=flag;if(carries[c[1]])p.related|=flag;
        }else if(((op==13&&n==2)||((op==0x0c||op==0x20)&&n==10))&&valid(c[1])){
            carries[c[1]]=false;
        }else if((op==0x21||op==0x22)&&n==4&&valid(c[1])){
            const Id key=Id{c[2]}|(Id{c[3]}<<32);
            if(!key)return;
            auto entry=std::find_if(saved.begin(),saved.end(),[&](auto& item){return !item.key||item.key==key;});
            if(entry==saved.end())return;
            if(op==0x22)*entry={key,carries[c[1]]};
            else if(entry->key==key)carries[c[1]]=entry->related;
            else return;
        }else if(op==25&&(n==10||n==16)&&valid(c[6])){
            const Id kind=Id{c[2]}|(Id{c[3]}<<32);
            if(n==10){
                if(!valid(c[7])||(kind!=0xae11f3fb9eb0b934ULL&&
                   (kind!=0x1af9425621463f95ULL||!valid(c[9]))))return;
            }else if(kind!=0x0bd2e9d87d2e194aULL)return;
        }else if(op==4){p.complete=n==2&&at+n==length;return;}
        else if(!((op==0x1b&&n==4)||(op==0x1c&&n==2)||(op==0x1d&&n==6)))return;
        at+=n;
    }
}
struct Alignment {
    Key key{};
    Id actor{},clip{};
    float phase{};
    std::optional<Frame> reference,aligned;
};
inline bool Finite(const Pose& p){
    float n{};
    for(float f:p.position)if(!std::isfinite(f))return false;
    for(float f:p.rotation)n+=f*f;
    return n>.8f&&n<1.2f;
}
inline void Write(std::ostream& s,const Sample& p){
    if(!p||!Finite(*p)){s<<"null";return;}
    s<<'[';
    for(unsigned i=0;i<3;++i)s<<p->position[i]<<',';
    for(unsigned i=0;i<4;++i)s<<p->rotation[i]<<(i==3?']':',');
}
inline void Write(std::ostream& s,const std::optional<Frame>& f){
    if(!f){s<<"null";return;}
    s<<"{\"parentBinding\":"<<f->binding<<",\"parent\":";Write(s,Sample{f->parent});
    s<<",\"local\":";Write(s,Sample{f->local});s<<'}';
}
inline void Write(std::ostream& s,const Key& k){
    s<<"{\"scope\":"<<k.scope<<",\"grab\":"<<k.grab<<",\"press\":"<<k.press
     <<",\"render\":"<<k.frame<<",\"tick\":"<<k.tick<<",\"physicalVictim\":"<<k.localVictim<<",\"host\":"<<k.host;
}
inline void Write(std::ostream& s,const Relocation& r){
    Write(s,r.key);
    s<<",\"spawner\":"<<r.spawner<<",\"occurrence\":"<<r.occurrence<<",\"slot\":"<<r.slot
     <<",\"oldBody\":"<<r.oldBody<<",\"newBody\":"<<r.newBody<<",\"oldEntity\":"<<r.oldEntity
     <<",\"newEntity\":"<<r.newEntity<<",\"oldGeneration\":"<<r.oldGeneration<<",\"newGeneration\":"<<r.newGeneration
     <<",\"sameLife\":"<<r.sameLife<<",\"stage\":\""<<r.stage<<"\",\"runnerPhase\":";
    if(std::isfinite(r.phase)&&r.phase>=0&&r.phase<=1)s<<r.phase;else s<<"null";
    s<<",\"lost\":\""<<r.lost<<"\"}";
}
inline void Write(std::ostream& s,const Row& r){
    Write(s,r.key);s<<",\"edge\":\""<<r.edge<<"\",\"phaseSource\":\""<<r.phaseSource<<"\",\"HVI\":[";
    for(unsigned i=0;i<3;++i){
        const auto& a=r.roles[i];
        if(i)s<<',';
        // Keep the original tuple positions. No action, offset or yaw is inferred.
        s<<'['<<a.entity<<','<<a.generation<<",0,0,"<<a.clip<<','<<(std::isfinite(a.phase)?a.phase:-1)<<',';
        Write(s,a.body);s<<',';Write(s,a.rendered);s<<",null,null,-1]";
    }
    s<<"],\"bodyFrame\":";Write(s,r.bound);s<<",\"inputLocator\":";Write(s,r.input);
    s<<",\"pelvis\":";Write(s,r.pelvis);s<<",\"spinec\":";Write(s,r.spine);
    s<<",\"signedReference\":";Write(s,r.reference);s<<'}';
}
inline void Write(std::ostream& s,const Program& p){
    Write(s,p.key);s<<",\"clip\":"<<p.clip<<",\"generation\":"<<p.generation<<",\"found\":"<<p.found
        <<",\"complete\":"<<p.complete<<",\"frameIndex\":"<<p.frameIndex<<",\"frameCount\":"<<p.frameCount<<",\"source\":"<<p.source<<",\"slot\":"<<p.slot
        <<",\"baseRoute\":"<<p.baseRoute<<",\"listModifiers\":"<<p.all<<",\"trackModifiers\":"<<p.related<<'}';
}
inline void Write(std::ostream& s,const Alignment& a){
    Write(s,a.key);s<<",\"actor\":"<<a.actor<<",\"clip\":"<<a.clip<<",\"normalizedPhase\":"<<a.phase;
    s<<",\"ap\":";Write(s,a.reference);s<<",\"align\":";Write(s,a.aligned);s<<'}';
}
template<class T,size_t Capacity> struct Ring {
    std::mutex lock;
    std::array<T,Capacity> data{};
    Id count{};
    std::atomic<Id> missed{};
    void Add(const T& row){
        std::unique_lock guard(lock,std::try_to_lock);
        if(!guard){++missed;return;}
        data[count++%Capacity]=row;
    }
    void Json(std::ostream& s){
        std::vector<T> copy;
        Id total{};
        {
            std::lock_guard guard(lock);
            total=count;copy.reserve(static_cast<size_t>((std::min)(Id{Capacity},total)));
            for(Id n=total>Capacity?total-Capacity:0;n<total;++n)copy.push_back(data[n%Capacity]);
        }
        s<<"{\"total\":"<<total<<",\"missed\":"<<missed.load()<<",\"overwritten\":"<<total-copy.size()<<",\"rows\":[";
        bool comma=false;
        for(const auto& row:copy){if(comma)s<<',';Write(s,row);comma=true;}
        s<<"]}";
    }
};
inline Ring<Relocation,128> relocations;
inline Ring<Row,1536> poses;
inline Ring<Alignment,512> channels;
inline Ring<Program,1536> programs;
inline void Json(std::ostream& s){
    s<<"{\"runnerMoves\":";relocations.Json(s);
    s<<",\"posePhaseUnit\":\"normalizedProgress\",\"poses\":";poses.Json(s);s<<",\"stockChannels\":";channels.Json(s);s<<",\"victimPrograms\":";programs.Json(s);s<<'}';
}
// Published by the script callback. Channel workers never wait or follow body pointers.
struct Watch {
    Key key{};
    std::array<Id,3> actors{},clips{};
    Id intro{},until{};
    unsigned victimGeneration{};
    bool Match(Id actor,Id clip,Id now)const{
        if(!key.press||now>until||!actor||!clip)return false;
        for(unsigned i=0;i<3;++i)if(actors[i]==actor&&(clips[i]==clip||(!i&&intro==clip)))return true;
        return false;
    }
};
inline Watch watch;
inline std::mutex watchLock;
inline std::atomic<bool> enabled{};
inline void Publish(const Watch& next){
    std::unique_lock guard(watchLock,std::try_to_lock);
    if(!guard){enabled.store(false,std::memory_order_release);++poses.missed;return;}
    watch=next;
    enabled.store(next.key.press!=0,std::memory_order_release);
}
inline bool Watching(Program& p,bool remote,unsigned generation,Id now){
    std::unique_lock guard(watchLock,std::try_to_lock);
    if(!guard){++programs.missed;return false;}
    if(!watch.key.press||watch.key.localVictim==remote||now>watch.until||!generation||
       generation!=watch.victimGeneration)return false;
    p.key=watch.key;p.key.tick=now;p.generation=generation;p.clip=watch.clips[1];return true;
}
inline bool Observe(Alignment& a,Id actor,Id clip,float phase,Id now){
    std::unique_lock guard(watchLock,std::try_to_lock);
    if(!guard){++channels.missed;return false;}
    if(!std::isfinite(phase)||phase<0||phase>1||!watch.Match(actor,clip,now))return false;
    a.key=watch.key;a.key.tick=now;a.actor=actor;a.clip=clip;a.phase=phase;return true;
}
}
