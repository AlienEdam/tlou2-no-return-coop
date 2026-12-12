#pragma once
#include <memory>
#include <array>
#include <cstdint>
#include <mutex>
#include <optional>
#include <sstream>

namespace standalone::clicker_outcome {
using Id=std::uint64_t;
inline std::optional<unsigned> KillerSeat(Id killer,const std::array<Id,2>& players){
    if(!killer||!players[0]||!players[1]||players[0]==players[1])return {};
    for(unsigned i=0;i<players.size();++i)if(killer==players[i])return i;
    return {};
}
struct Death {
    Id host{},guest{},run{},encounter{},book{},spawner{},occurrence{},victim{},peer{},at{};
    unsigned generation{};Id move{};unsigned actionGeneration{};Id orderedAttacker{};unsigned seat{2};
    Id nativeKiller{};std::optional<unsigned> nativeKillerSeat{};
};
class History {
    std::mutex mutex_;std::array<Death,32> rows_{};unsigned count_{};
public:
    void Put(Death d){
        std::lock_guard lock(mutex_);
        for(auto& old:rows_)if(old.host==d.host&&old.guest==d.guest&&old.run==d.run&&old.encounter==d.encounter&&
            old.book==d.book&&old.victim==d.victim&&old.generation==d.generation&&old.at)return;
        rows_[count_++%rows_.size()]=d;
    }
    std::string Json(){
        struct Snapshot {
            decltype(rows_) rows;
        };
        auto snapshot=std::make_unique<Snapshot>();
        {
            std::lock_guard lock(mutex_);
            snapshot->rows=rows_;
        }
        std::ostringstream out;out<<'[';bool comma=false;
        for(const auto& d:snapshot->rows)if(d.at){
            if(comma)out<<',';comma=true;out<<"{\"authority\":\"host npc-died\",\"hostBoot\":"<<d.host<<",\"guestBoot\":"<<d.guest
                <<",\"run\":"<<d.run<<",\"encounter\":"<<d.encounter<<",\"book\":"<<d.book<<",\"spawner\":"<<d.spawner
                <<",\"occurrence\":"<<d.occurrence<<",\"victim\":"<<d.victim<<",\"peerVictim\":"<<d.peer
                <<",\"bodyGeneration\":"<<d.generation<<",\"tick\":"<<d.at<<",\"action\":"<<d.move
                <<",\"actionGeneration\":"<<d.actionGeneration<<",\"orderedAttacker\":"<<d.orderedAttacker
                <<",\"orderedAttackerSeat\":"<<d.seat<<",\"nativeKiller\":";
            if(d.nativeKiller)out<<d.nativeKiller;else out<<"null";
            out<<",\"nativeKillerSeat\":";
            if(d.nativeKillerSeat)out<<*d.nativeKillerSeat;else out<<"null";
            out<<'}';
        }out<<']';return out.str();
    }
};
inline History history;
}
