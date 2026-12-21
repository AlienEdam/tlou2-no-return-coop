#pragma once
#include "combat_observation.hpp"
#include "melee_trace.hpp"
#include "native_melee_action.hpp"
#include "lib/join-run/native_memory.hpp"
#include <array>
#include <mutex>
#include <sstream>
#include <vector>

namespace standalone::grab_record {
using U=std::uint64_t;
namespace mem=native_join::native;
inline std::atomic<U> frameNumber{};
struct Identity {
    U id{};
    unsigned generation{};
    bool operator==(const Identity&)const=default;
};
struct Action {
    U address{},actual{};
    unsigned generation{};
    victim_roots::Lineage chain{};
    std::array<Identity,4> targets{},participants{};
    unsigned read{};
    bool operator==(const Action&)const=default;
};
// Read the current definition independently of the requested name recorded
// by the playback code. Preserve both selected handles and registered rows.
inline Action Read(U instance){
    Action a{instance};
    if(!instance||!mem::Read(instance+0x94,a.generation)||!a.generation)return a;
    U def{};unsigned gen{};
    if(mem::Read(instance+0xe90,def)&&def&&mem::Read(def,a.actual))a.read|=1;
    if(mem::Read(instance+0xd18,a.chain))a.read|=2;
    std::array<mem::Handle,4> h{};
    std::array<U,4> rows{};
    if(mem::Read(instance+0x1108,h)){
        a.read|=4;
        for(unsigned i=0;i<4;++i){
            a.targets[i].generation=h[i].generation;
            if(auto body=mem::Resolve(h[i]))mem::Read(body+0xc0,a.targets[i].id);
        }
    }
    if(mem::Read(instance+0x10e8,rows)){
        a.read|=8;
        for(unsigned i=0;i<4;++i)if(auto r=rows[i]){
            U parent{};
            if(!mem::Read(r+0x10,parent)||parent!=instance||!mem::Read(r+0x40,a.participants[i].id)){
                a.read&=~8u;continue;
            }
            for(auto target:a.targets)if(target.id&&target.id==a.participants[i].id)
                a.participants[i].generation=target.generation;
        }
    }
    if(!mem::Read(instance+0x94,gen)||gen!=a.generation)return {instance};
    return a;
}
struct Watch {
    U record{},scope{},began{},move{},episode{},wire{};
    std::array<U,2> clips{},bodies{};
    std::array<Identity,2> actors{};
    victim_roots::Lineage selection{};
    bool owner{},host{};
    bool operator==(const Watch&)const=default;
};
struct Event {
    const char* kind{};
    const char* reason{};
    U tick{},frame{},wire{},value{},render{},source{};
    int role{-1},ai{-1},clip{-1};
    float phase{-1.f};
    std::array<Action,2> actions{};
};
struct Record {
    Watch key{};
    std::array<Event,160> events{};
    unsigned total{};
    void Add(Event e){
        // Reserve the original selection, constructor and early checks even
        // when a prolonged hold requires the tail to wrap.
        events[total<events.size()?total:80+(total-80)%80]=e;
        ++total;
    }
};
class Journal {
    std::array<std::atomic<Watch>,2> active{};
    std::array<Record,16> records{};
    std::mutex mutex;
    std::atomic<U> total{};
public:
    std::atomic<U> lost{};
    std::atomic<unsigned> mask{};
    Watch Current(bool owner)const{return active[owner].load();}
    Watch Select(Watch w,Event e){
        std::unique_lock guard(mutex,std::try_to_lock);
        if(!guard){++lost;return {};}
        w.record=++total;
        auto& r=records[(total-1)%records.size()];
        r.key=w;r.total=0;
        e.tick=w.began;e.frame=frameNumber.load();e.wire=w.wire;
        r.Add(e);
        active[w.owner].store(w);mask.fetch_or(1u<<unsigned(w.owner));
        return w;
    }
    void Note(Watch w,Event e,bool retire=false){
        if(!w.record)return;
        if(!e.tick)e.tick=GetTickCount64();
        if(!e.frame)e.frame=frameNumber.load();
        std::unique_lock guard(mutex,std::try_to_lock);
        if(!guard){++lost;return;}
        auto& r=records[(w.record-1)%records.size()];
        if(r.key.record!=w.record){++lost;return;}
        if(w.episode&&!r.key.episode)r.key.episode=w.episode;
        if(w.wire>=r.key.wire)r.key.wire=w.wire;
        if(!e.wire)e.wire=r.key.wire;
        r.Add(e);
        if(active[w.owner].load().record!=w.record)return;
        if(retire){active[w.owner].store({});mask.fetch_and(~(1u<<unsigned(w.owner)));}
        else active[w.owner].store(r.key);
    }
    std::string Json(){
        if(!total.load()&&!lost.load())return R"({"total":0,"lost":0,"grabs":[]})";
        std::vector<Record> copy(records.size());U count{};
        {std::lock_guard guard(mutex);count=total;
         for(size_t i=0;i<records.size();++i){
            const auto& r=records[i];auto& dst=copy[i];dst.key=r.key;dst.total=r.total;
            std::copy_n(r.events.begin(),(std::min<size_t>)(r.total,r.events.size()),dst.events.begin());
         }}
        std::ostringstream o;
        o<<"{\"total\":"<<count<<",\"lost\":"<<lost.load()<<",\"grabs\":[";
        bool comma=false;
        for(const auto& r:copy){
            const auto& k=r.key;if(!k.record)continue;
            if(comma)o<<',';comma=true;
            o<<"{\"record\":"<<k.record<<",\"scope\":"<<k.scope<<",\"owner\":"<<k.owner<<",\"host\":"<<k.host
             <<",\"episode\":"<<k.episode<<",\"move\":"<<k.move<<",\"clips\":["<<k.clips[0]<<','<<k.clips[1]
             <<"],\"selectedChain\":["<<k.selection.id<<','<<k.selection.step<<','<<k.selection.context<<"],\"actors\":[";
            for(unsigned i=0;i<2;++i)o<<(i?",[":"[")<<k.actors[i].id<<','<<k.actors[i].generation<<']';
            o<<"],\"total\":"<<r.total<<",\"events\":[";
            std::vector<U> tokens;
            for(unsigned n=0;n<r.total;++n){
                if(n==80&&r.total>160)n=r.total-80;
                const auto& e=r.events[n<160?n:80+(n-80)%80];
                if(n)o<<',';
                o<<"{\"event\":\""<<e.kind<<"\",\"reason\":\""<<(e.reason?e.reason:"")<<"\",\"tick\":"<<e.tick
                 <<",\"frame\":"<<e.frame<<",\"wire\":"<<e.wire<<",\"role\":"<<e.role<<",\"result\":"<<e.value
                 <<",\"control\":"<<e.ai<<",\"clipCheck\":"<<e.clip<<",\"phase\":"<<e.phase
                 <<",\"render\":"<<e.render<<",\"pairedFrame\":"<<e.source<<",\"actions\":[";
                bool second=false;
                for(const auto& a:e.actions){
                    if(second)o<<',';second=true;
                    if(!a.address){o<<"null";continue;}
                    auto it=std::find(tokens.begin(),tokens.end(),a.address);
                    const auto token=it-tokens.begin()+1;
                    if(it==tokens.end())tokens.push_back(a.address);
                    o<<"{\"id\":"<<token<<",\"generation\":"<<a.generation<<",\"actual\":"<<a.actual
                     <<",\"read\":"<<a.read<<",\"chain\":["<<a.chain.id<<','<<a.chain.step<<','<<a.chain.context<<']';
                    const auto slots=[&](const auto& rows){
                        for(unsigned i=0;i<4;++i)o<<(i?",[":"[")<<rows[i].id<<','<<rows[i].generation<<']';
                    };
                    o<<",\"targets\":[";slots(a.targets);o<<"],\"slots\":[";slots(a.participants);o<<"]}";
                }
                o<<"]}";
            }
            o<<"]}";
        }
        o<<"]}";return o.str();
    }
};
inline Journal journal;
inline void (*armDraw)(const Watch&){};
inline void (*cancelDraw)(const Watch&){};
inline std::atomic<U> drawn[2]{};
inline void Controller(U action,unsigned role,const char* kind,U result,U body=0,U removedId=0){
    if(!journal.mask.load(std::memory_order_relaxed))return;
    melee_trace::ErrorState keep;
    const auto a=Read(action);
    if(removedId)history_log::Keep(history_log::Bite,"removal slots",
        "actionTag allocation move step removed readMask holder holderGeneration victim victimGeneration registeredHolder registeredVictim",
        {obs::Tag(action),a.generation,a.actual,a.chain.step,removedId,a.read,a.targets[0].id,a.targets[0].generation,
         a.targets[1].id,a.targets[1].generation,a.participants[0].id,a.participants[1].id});
    for(bool owner:{false,true}){
        const auto w=journal.Current(owner);
        if(!w.record)continue;
        const unsigned i=removedId?(removedId==w.actors[0].id?0u:1u):role;
        if(i>=2||(removedId&&removedId!=w.actors[i].id)||(body&&body!=w.bodies[i]))continue;
        const auto& who=w.actors[i];
        U id{};unsigned gen{};
        const bool same=body&&mem::Read(body+0xc0,id)&&id==who.id&&mem::Read(body+0x94,gen)&&gen==who.generation;
        if(std::find(a.targets.begin(),a.targets.end(),who)==a.targets.end()&&
           std::find(a.participants.begin(),a.participants.end(),who)==a.participants.end()&&
           !same&&!removedId)continue;
        Event e{kind};e.actions[i]=a;e.role=i;e.value=result;
        journal.Note(w,e);
    }
}
}
