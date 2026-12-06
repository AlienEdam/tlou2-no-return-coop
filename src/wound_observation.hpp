#pragma once
#include "clicker_reaction.hpp"
#include <algorithm>
#include <cmath>
#include <span>

namespace standalone::wound_observation {
using clicker_reaction::Id;
using clicker_reaction::Key;
using clicker_reaction::Sample;
enum class State {NoSelection, Selected, Evaluated, NeverEvaluated, Incomplete};
struct Row {
    Key key{}; Id body{},slot{},began{},firstFrame{},firstTick{},firstQpc{},previous{},lastFrame{},selectedQpc{};
    unsigned generation{};Sample sample{};State state{};bool complete{true};float phase{};
};
class Journal {
    std::array<Row,128> rows{};unsigned next{};std::mutex lock;
    std::atomic<bool> pending{};
public:
    void Record(Key key,Id body,Id slot,unsigned generation,const Sample& sample,Id now){
        if(!key.scope||!key.target||!key.serial||!body||!slot||!generation)return;
        std::lock_guard guard(lock);
        Row* entry=nullptr;
        for(auto& r:rows){
            if(r.key==key){
                if(r.body!=body||r.generation!=generation||r.state!=State::NoSelection||!sample.committed)return;
                entry=&r;continue;
            }
            if(r.key.target==key.target&&r.key.scope==key.scope&&r.state==State::Selected)r.state=State::Incomplete;
        }
        auto& r=entry?*entry:rows[next++%rows.size()];
        r={};r.key=key;r.body=body;r.slot=slot;r.generation=generation;r.began=now;r.sample=sample;
        if(sample.committed&&sample.body==body&&sample.symbol&&sample.controller&&sample.descriptor){
            r.state=State::Selected;r.selectedQpc=sample.selectedQpc;pending=true;
        }
    }
    // Read the already selected local layer without sending a witness or requesting playback.
    template<class Read,class Clock> void Poll(const hits::Scope& scope,Id now,Id frame,Read read,Clock clock){
        if(!pending.load()||!frame)return;
        std::array<unsigned,128> slots{};unsigned size{};
        {std::lock_guard guard(lock);
         for(unsigned i=0;i<rows.size();++i){auto& r=rows[i];if(r.state!=State::Selected)continue;
             if(r.key.scope!=scope||now<r.began||now-r.began>3000){r.state=State::Incomplete;continue;}
             if(r.lastFrame!=frame)slots[size++]=i;
         }
         if(!size){pending=std::any_of(rows.begin(),rows.end(),[](const Row& r){return r.state==State::Selected;});return;}
        }
        for(unsigned i:std::span(slots).first(size)){
            Row copy;{std::lock_guard guard(lock);copy=rows[i];}
            if(copy.state!=State::Selected)continue;
            bool ended{};const auto phase=read(copy,ended);const Id q=clock();
            std::lock_guard guard(lock);auto& r=rows[i];
            if(r.key!=copy.key||r.generation!=copy.generation||r.state!=State::Selected||r.lastFrame==frame)continue;
            if(!r.lastFrame){r.complete=now>=r.sample.onset&&now-r.sample.onset<=20;}
            else if(frame!=r.lastFrame+1||now<r.previous)r.complete=false;
            r.lastFrame=frame;r.previous=now;
            if(phase&&std::isfinite(*phase)&&*phase>0&&*phase<=1){
                r.state=State::Evaluated;r.firstFrame=frame;r.firstTick=now;r.firstQpc=q;r.phase=*phase;
            }else if(ended)r.state=r.complete?State::NeverEvaluated:State::Incomplete;
            else if(!phase||!std::isfinite(*phase)||*phase!=0)r.complete=false;
        }
    }
    std::string Json(){
        decltype(rows) snapshot;unsigned written;
        {std::lock_guard guard(lock);snapshot=rows;written=next;}
        constexpr const char* names[]{"no selected layer","selected","evaluated","never evaluated","incomplete"};
        std::ostringstream out;out<<"{\"overwritten\":"<<(written>rows.size()?written-rows.size():0)<<",\"rows\":[";
        bool comma=false;
        for(const auto& r:snapshot){if(!r.key.serial)continue;if(comma)out<<',';comma=true;
            const auto& k=r.key;
            out<<"{\"hostBoot\":"<<k.scope.hostBoot<<",\"guestBoot\":"<<k.scope.guestBoot<<",\"run\":"<<k.scope.run
               <<",\"encounter\":"<<k.scope.encounter<<",\"spawner\":"<<k.target.spawner<<",\"occurrence\":"<<k.target.occurrence
               <<",\"hostId\":"<<k.target.hostId<<",\"guestId\":"<<k.target.guestId<<",\"serial\":"<<k.serial
               <<",\"hostOrigin\":"<<k.hostOrigin<<",\"generation\":"<<r.generation<<",\"clip\":"<<r.sample.symbol
               <<",\"state\":\""<<names[static_cast<unsigned>(r.state)]<<"\",\"selectedQpc\":"<<r.selectedQpc
               <<",\"firstQpc\":"<<r.firstQpc<<",\"firstTick\":"<<r.firstTick<<",\"firstFrame\":"<<r.firstFrame<<",\"phase\":"<<r.phase<<'}';
        }
        out<<"]}";return out.str();
    }
};
inline Journal journal;
}
