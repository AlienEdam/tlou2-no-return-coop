#pragma once
// Player action sampling follows Twelve Weeks' anim-tx.cpp and anim-rx.cpp (GPL-3.0).
// Only portable clip identities and scalar values cross the link. The player keeps its own graph and masks.
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

namespace nr::fullpose::reload {
constexpr unsigned MaxClips=48,MaxBlends=64,MaxWords=1280;
constexpr std::uint32_t Tag=0x31525047; // GPR1, player table and optional reload
constexpr std::uint64_t MaxAge=250,JobWindow=60;
struct Clip {std::uint64_t name{};std::uint32_t skeleton{};float phase{};};
struct Graph {
    std::uint64_t shape{};
    unsigned clips{},blends{};
    std::array<Clip,MaxClips> clip{};
    std::array<float,MaxBlends> weight{};
};
struct Action {
    std::uint64_t id{},weapon{};
    bool hasGrip{};
    float grip{};
    Graph graph{};
};
struct Sites {
    std::array<unsigned,MaxClips> phase{};
    std::array<unsigned,MaxBlends> weight{};
    std::array<bool,MaxBlends> feather{};
};
inline bool Fresh(std::uint64_t now,std::uint64_t at,std::uint64_t limit=MaxAge){
    return at && (now>=at?now-at<=limit:at-now<=2);
}
inline bool UnitWeight(float x){return std::isfinite(x)&&x>=0&&x<=1;}
inline bool Phase(float x){return std::isfinite(x)&&std::fabs(x)<=1000000;}
inline bool Valid(const Action& a){
    const auto& g=a.graph;
    if(!a.id)return !a.weapon&&!a.hasGrip&&!a.grip&&!g.shape&&!g.clips&&!g.blends;
    if(!a.weapon||!UnitWeight(a.grip)||(!a.hasGrip&&a.grip!=0)||g.clips>MaxClips||g.blends>MaxBlends)return false;
    if(!g.shape)return !g.clips&&!g.blends;
    if(!g.clips)return false;
    for(unsigned i=0;i<g.clips;++i)if(!g.clip[i].name||!g.clip[i].skeleton||!Phase(g.clip[i].phase))return false;
    for(unsigned i=0;i<g.blends;++i)if(!UnitWeight(g.weight[i]))return false;
    return true;
}
inline bool SameGraph(const Graph& a,const Graph& b){
    if(!a.shape||a.shape!=b.shape||a.clips!=b.clips||a.blends!=b.blends)return false;
    for(unsigned i=0;i<a.clips;++i)
        if(a.clip[i].name!=b.clip[i].name||a.clip[i].skeleton!=b.clip[i].skeleton)return false;
    return true;
}
inline void Blend(const Action& a,const Action& b,float t,Action& out){
    if(!a.id||a.id!=b.id||a.weapon!=b.weapon)return;
    if(a.hasGrip&&b.hasGrip)out.grip=std::lerp(a.grip,b.grip,t);
    if(!SameGraph(a.graph,b.graph))return;
    for(unsigned i=0;i<a.graph.clips;++i){
        const float first=a.graph.clip[i].phase,last=b.graph.clip[i].phase;
        // A wrapped or restarted clip switches at its sample boundary.
        if(last>=first&&last-first<=8)out.graph.clip[i].phase=std::lerp(first,last,t);
    }
    for(unsigned i=0;i<a.graph.blends;++i)out.graph.weight[i]=std::lerp(a.graph.weight[i],b.graph.weight[i],t);
}
template<class Resolve> bool Describe(const std::uint32_t* words,unsigned count,Resolve&& resolve,Graph& g,Sites& sites){
    g={};sites={};
    if(!words||count<4||count>MaxWords)return false;
    std::uint64_t shape=14695981039346656037ULL;
    auto mix=[&](std::uint32_t value){shape=(shape^value)*1099511628211ULL;};
    unsigned slots=0;bool end=false;
    for(unsigned at=0;at<count;){
        const unsigned h=words[at],op=h&0xffffu,size=h>>16;
        if(!size||size>count-at||(!at&&op!=3)||end)return false;
        mix(h);
        if(op==3){
            if(at||size!=2||!(slots=words[at+1])||slots>64)return false;
            mix(slots);
        }else if(op==4){
            if(size!=2||at+size!=count)return false;
            mix(words[at+1]);end=true;
        }else if(op==7){
            if(size!=6||g.clips==MaxClips||words[at+4]>=slots)return false;
            auto& clip=g.clip[g.clips];const auto pointer=std::uint64_t(words[at+2])|(std::uint64_t(words[at+3])<<32);
            if(!resolve(pointer,clip.name,clip.skeleton)||!clip.name||!clip.skeleton)return false;
            clip.phase=std::bit_cast<float>(words[at+5]);if(!Phase(clip.phase))return false;
            mix(words[at+4]);sites.phase[g.clips++]=at+5;
        }else if(op==8||op==9){
            if(size!=(op==8?6u:12u)||g.blends==MaxBlends)return false;
            for(unsigned k=1;k<=3;++k){if(words[at+k]>=slots)return false;mix(words[at+k]);}
            mix(words[at+4]);
            const float w=std::bit_cast<float>(words[at+5]);if(!UnitWeight(w))return false;
            sites.feather[g.blends]=op==9;sites.weight[g.blends]=at+5;g.weight[g.blends++]=w;
        }else if(op==0x0a||op==0x0b||op==0x0d){
            if(size!=2||words[at+1]>=slots)return false;mix(words[at+1]);
        }else if(op==0x0f){
            if(size<3||words[at+1]>=slots||words[at+2]>=slots)return false;
            mix(words[at+1]);mix(words[at+2]);
        }else if(op==0x19){
            if(size<4)return false;mix(words[at+2]);mix(words[at+3]); // Local procedural solver and its own data.
        }else if(op!=0x1b&&op!=0x1c&&op!=0x1d){
            return false; // Unknown, raw-pose and retarget commands use the owner's solved bones.
        }
        at+=size;
    }
    if(!end||!g.clips)return false;g.shape=shape?shape:1;return true;
}
// Construct changes in a private copy of the destination's own list. No packet can supply a pointer or an opcode.
inline bool Retime(const Graph& target,const Graph& local,const Sites& sites,std::uint32_t* scratch){
    if(!SameGraph(target,local))return false;
    // Feather masks are already materialized for the native weight. A different weight needs the owner's solved pose.
    for(unsigned i=0;i<local.blends;++i)if(sites.feather[i]&&target.weight[i]!=local.weight[i])return false;
    for(unsigned i=0;i<local.clips;++i)scratch[sites.phase[i]]=std::bit_cast<std::uint32_t>(target.clip[i].phase);
    for(unsigned i=0;i<local.blends;++i)scratch[sites.weight[i]]=std::bit_cast<std::uint32_t>(target.weight[i]);
    return true;
}
template<class Writer> void Write(Writer& w,std::uint32_t table,const Action& a){
    if(!table&&!a.id)return;
    w.Put(Tag,4);w.Put(table,4);w.Put(a.id?1:0,1);
    if(!a.id)return;
    w.Put(a.id,8);w.Put(a.weapon,8);w.Put(a.hasGrip?1:0,1);w.Float(a.grip);w.Put(a.graph.shape,8);
    w.Put(a.graph.clips,1);w.Put(a.graph.blends,1);
    for(unsigned i=0;i<a.graph.clips;++i){const auto& c=a.graph.clip[i];w.Put(c.name,8);w.Put(c.skeleton,4);w.Float(c.phase);}
    for(unsigned i=0;i<a.graph.blends;++i)w.Float(a.graph.weight[i]);
}
template<class Reader> bool Read(Reader& r,std::uint32_t& table,Action& a){
    table=0;a={};if(!r.ok)return false;
    if(r.at==r.bytes.size())return true;
    if(r.Get(4)!=Tag)return false;
    table=static_cast<std::uint32_t>(r.Get(4));const auto present=r.Get(1);
    if(present>1||!table)return false;
    if(present){
        a.id=r.Get(8);a.weapon=r.Get(8);const auto grip=r.Get(1);if(!a.id||grip>1)return false;
        a.hasGrip=grip!=0;a.grip=r.Float();a.graph.shape=r.Get(8);
        a.graph.clips=static_cast<unsigned>(r.Get(1));a.graph.blends=static_cast<unsigned>(r.Get(1));
        if(a.graph.clips>MaxClips||a.graph.blends>MaxBlends||r.bytes.size()-r.at!=16*a.graph.clips+4*a.graph.blends)return false;
        for(unsigned i=0;i<a.graph.clips;++i){auto& c=a.graph.clip[i];c.name=r.Get(8);c.skeleton=static_cast<std::uint32_t>(r.Get(4));c.phase=r.Float();}
        for(unsigned i=0;i<a.graph.blends;++i)a.graph.weight[i]=r.Float();
    }
    return r.ok&&r.at==r.bytes.size()&&Valid(a);
}
}
