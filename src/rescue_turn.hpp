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
    Id entity{},move{},clip{};
    unsigned generation{},actionGeneration{};
    float phase{-1};
    Sample body,rendered,offset,predicted;
    float errorDegrees{-1};
};
struct Row {
    Key key{};
    const char* edge{};
    std::array<Role,3> roles{};
    std::optional<Frame> bound,input;
    Sample pelvis,spine,reference,derived;
    unsigned firstMismatch{};
};
// Observe TW's actual output list. A modifier on an unrelated slot is not
// evidence that the saved track was flipped. Track possible blend ancestry.
struct Program {
    Key key{};
    Id clip{};
    unsigned generation{},source{},slot{},all{},related{},baseRoute{};
    float phase{-1};
    bool found{},complete{};
};
template<class Name>
inline void Inspect(Program& p,const unsigned* words,unsigned length,Name name){
    Id ancestry{};
    const auto bit=[](unsigned n)->Id{return n<64?Id{1}<<n:0;};
    for(unsigned at=0;at<length;){
        const auto* cmd=words+at;
        const auto op=cmd[0]&65535u,size=cmd[0]>>16;
        if(size<2||size>length-at)return;
        if(op==7&&size==6){
            const auto dst=bit(cmd[4]);if(!dst)return;
            ancestry&=~dst;
            if(name(Id{cmd[2]}|(Id{cmd[3]}<<32))==p.clip){
                ancestry|=dst;p.found=true;p.slot=cmd[4];p.source=cmd[1];
                const auto phase=std::bit_cast<float>(cmd[5]);
                if(std::isfinite(phase))p.phase=phase;
            }
        }else if((op==8||op==9)&&size>=4){
            const bool carries=(ancestry&(bit(cmd[1])|bit(cmd[2])))!=0;
            ancestry=(ancestry&~bit(cmd[3]))|(carries?bit(cmd[3]):0);
        }else if(op==15&&size>=3){
            ancestry=(ancestry&~bit(cmd[2]))|((ancestry&bit(cmd[1]))?bit(cmd[2]):0);
        }else if(op==10||op==11){
            const unsigned flag=op==10?1u:2u;
            p.all|=flag;if(ancestry&bit(cmd[1]))p.related|=flag;
        }else if(op==13)ancestry&=~bit(cmd[1]);
        else if(op==4){p.complete=at+size==length;return;}
        at+=size;
    }
}
struct Alignment {
    Key key{};
    Id actor{},clip{};
    float phase{};
    std::optional<Frame> reference,aligned;
    bool diagnostic{};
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
inline void Write(std::ostream& s,const Row& r){
    Write(s,r.key);s<<",\"edge\":\""<<r.edge<<"\",\"HVI\":[";
    for(unsigned i=0;i<3;++i){
        const auto& a=r.roles[i];
        if(i)s<<',';
        s<<'['<<a.entity<<','<<a.generation<<','<<a.move<<','<<a.actionGeneration<<','<<a.clip<<','
         <<(std::isfinite(a.phase)?a.phase:-1)<<',';
        Write(s,a.body);s<<',';Write(s,a.rendered);s<<',';Write(s,a.offset);s<<',';Write(s,a.predicted);
        s<<','<<a.errorDegrees<<']';
    }
    s<<"],\"bodyFrame\":";Write(s,r.bound);s<<",\"inputLocator\":";Write(s,r.input);
    s<<",\"pelvis\":";Write(s,r.pelvis);s<<",\"spinec\":";Write(s,r.spine);
    s<<",\"referenceFromInfected\":";Write(s,r.derived);s<<",\"signedReference\":";Write(s,r.reference);
    s<<",\"firstMismatchMask\":"<<r.firstMismatch<<'}';
}
inline void Write(std::ostream& s,const Program& p){
    Write(s,p.key);s<<",\"clip\":"<<p.clip<<",\"generation\":"<<p.generation<<",\"found\":"<<p.found
        <<",\"complete\":"<<p.complete<<",\"phase\":"<<p.phase<<",\"source\":"<<p.source<<",\"slot\":"<<p.slot
        <<",\"baseRoute\":"<<p.baseRoute<<",\"listModifiers\":"<<p.all<<",\"trackModifiers\":"<<p.related<<'}';
}
inline void Write(std::ostream& s,const Alignment& a){
    Write(s,a.key);s<<",\"actor\":"<<a.actor<<",\"clip\":"<<a.clip<<",\"phase\":"<<a.phase;
    s<<",\"diagnostic\":"<<a.diagnostic<<",\"ap\":";Write(s,a.reference);s<<",\"align\":";Write(s,a.aligned);s<<'}';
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
inline Ring<Row,1536> poses;
inline Ring<Alignment,512> channels;
inline Ring<Program,1536> programs;
inline void Json(std::ostream& s){
    s<<"{\"poses\":";poses.Json(s);s<<",\"stockChannels\":";channels.Json(s);s<<",\"victimPrograms\":";programs.Json(s);s<<'}';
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
inline thread_local bool probing{};
inline std::mutex watchLock;
inline std::atomic<bool> enabled{};
inline void Publish(const Watch& next){
    std::lock_guard guard(watchLock);watch=next;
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
    a.diagnostic=probing;a.key=watch.key;a.key.tick=now;a.actor=actor;a.clip=clip;a.phase=phase;return true;
}
}
