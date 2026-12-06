#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <mutex>
#include <sstream>

namespace standalone::evaluated_pose_runs {
using Id=std::uint64_t;
struct Key {
    Id scope{},wire{},ticket{},stage{},move{},spawner{},occurrence{},host{},guest{},actor{},generation{},clip{};
    unsigned channel{},role{};
    bool operator==(const Key&)const=default;
};
struct Run {
    Key key{};Id first{},last{},start{},end{},firstHash{},lastHash{},heldSince{},maxHeld{};
    float firstPhase{},lastPhase{};
};
class Journal {
    std::array<Run,256> rows{};
    std::array<unsigned,2> active{};
    std::uint64_t written{};
    std::mutex lock;
public:
    void Draw(Key key,Id frame,Id tick,float phase,Id hash){
        if(key.role>=2||!key.scope||!key.wire||!key.actor||!key.generation||!key.clip||
           !frame||!tick||!hash||!(phase>=0&&phase<=1))return;
        std::unique_lock guard(lock,std::try_to_lock);if(!guard)return;
        auto slot=active[key.role];auto& prior=rows[slot];
        if(prior.key==key&&prior.last==frame)return;
        if(prior.key!=key||frame!=prior.last+1||tick<prior.end){
            slot=static_cast<unsigned>(written++%rows.size());active[key.role]=slot;
            rows[slot]={key,frame,frame,tick,tick,hash,hash,tick,0,phase,phase};
            return;
        }
        if(prior.lastHash!=hash)prior.heldSince=tick;
        prior.last=frame;prior.end=tick;prior.lastPhase=phase;prior.lastHash=hash;
        prior.maxHeld=(std::max)(prior.maxHeld,tick-prior.heldSince);
    }
    std::string Json(){
        decltype(rows) snapshot;Id count;
        {std::lock_guard guard(lock);snapshot=rows;count=written;}
        std::ostringstream out;out<<"{\"overwritten\":"<<(count>rows.size()?count-rows.size():0)<<",\"rows\":[";
        bool comma=false;
        for(const auto& r:snapshot){if(!r.first)continue;if(comma)out<<',';comma=true;const auto& k=r.key;
            out<<"{\"scope\":"<<k.scope<<",\"wire\":"<<k.wire<<",\"ticket\":"<<k.ticket<<",\"stage\":"<<k.stage
               <<",\"move\":"<<k.move<<",\"spawner\":"<<k.spawner<<",\"occurrence\":"<<k.occurrence
               <<",\"hostId\":"<<k.host<<",\"guestId\":"<<k.guest<<",\"actorId\":"<<k.actor<<",\"generation\":"<<k.generation
               <<",\"clip\":"<<k.clip<<",\"channel\":"<<k.channel<<",\"role\":"<<k.role<<",\"firstRender\":"<<r.first
               <<",\"lastRender\":"<<r.last<<",\"firstTick\":"<<r.start<<",\"lastTick\":"<<r.end
               <<",\"firstPhase\":"<<r.firstPhase<<",\"lastPhase\":"<<r.lastPhase<<",\"firstPose\":"<<r.firstHash
               <<",\"lastPose\":"<<r.lastHash<<",\"longestHeldMs\":"<<r.maxHeld<<'}';
        }
        out<<"]}";return out.str();
    }
};
inline Journal journal;
}
