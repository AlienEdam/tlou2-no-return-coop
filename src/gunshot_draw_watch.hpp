#pragma once
#include "clicker_reaction.hpp"
#include "gunshot_draw_tap.hpp"

namespace standalone::gunshot_draw {
struct Watch {
    clicker_reaction::Key key{};
    Id scope{},actor{},entity{},handle{},control{},clip{},began{};
    unsigned generation{};
    bool operator==(const Watch&)const=default;
};
struct Graph {
    Id serial{},frame{},rig{};
    Writer writer{};
    Fact contributes{};
};
struct Slot {
    std::atomic<Watch> watch{};
    std::atomic<Id> through{},nativeOpportunity{},coreWriteFrame{},preservedFrame{};
    std::atomic<Graph> graph{};
};
inline std::array<Slot,32> watches{};
inline bool Completed(unsigned i,const Graph& graph,Id rig,Id frame){
    return graph.serial&&graph.rig==rig&&graph.frame==frame&&
           graph.serial==player_draw::NR_ProgramSerial[i+2].load()&&graph.serial==player_draw::NR_CompletedProgram[i+2].load();
}
inline void Disarm(unsigned i){
    const auto bit=std::uint32_t{1}<<i;
    activeMask.fetch_and(~bit);
    watches[i].through.store(0);
    watches[i].nativeOpportunity.store(0);
    watches[i].watch.store({});
    player_draw::NR_ProgramEnd[i+2].store(0);
    player_draw::NR_WoundPrograms.fetch_and(~bit);
}
inline void Reset(){
    auto mask=activeMask.load();
    while(mask){const auto i=std::countr_zero(mask);Disarm(i);mask&=mask-1;}
}
inline void Expire(Id now){
    auto mask=activeMask.load();
    while(mask){
        const auto i=std::countr_zero(mask);
        if(now>watches[i].through.load())Disarm(i);
        mask&=mask-1;
    }
}
inline void Arm(unsigned i,const Watch& watch,Id now){
    if(i>=watches.size())return;
    auto& slot=watches[i];
    if(slot.watch.load()!=watch){
        Disarm(i);slot.graph.store({});slot.coreWriteFrame.store(0);slot.preservedFrame.store(0);slot.watch.store(watch);
    }
    slot.through.store(now+clicker_reaction::StunSearch::windowMs);
    activeMask.fetch_or(std::uint32_t{1}<<i);
}
template<class Match>
inline int Find(Id now,Match matches){
    auto mask=activeMask.load(std::memory_order_acquire);
    while(mask){
        const auto i=std::countr_zero(mask);
        if(now<=watches[i].through.load()&&matches(watches[i].watch.load()))return i;
        mask&=mask-1;
    }
    return -1;
}
// A reported phase alone cannot displace a streamed command. One ordinary
// native build is eligible only after a completed peer graph omitted this clip.
inline bool OfferNative(const clicker_reaction::Row& r,const clicker_reaction::Playback& p,Id now){
    return p.state==clicker_reaction::Presentation::Witness&&!r.draw.contribution.frame&&
           r.draw.peerMissFrame&&
           now>=r.peerAt&&now-r.peerAt<clicker_reaction::StunSearch::windowMs;
}
}
