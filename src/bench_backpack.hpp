// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "partner_backpack.hpp"
#include "partner_bench_capture.hpp"

namespace standalone::bench {
namespace pack=partner_backpack;
struct BackpackSwap {
    native_join::Place place{};
    mem::Handle player{},prop{};
    Id art{},at{};
    bool Matches(native_join::Place room,const pack::Binding& bag,Id now)const{
        return at&&now>=at&&now-at<=100&&place==room&&!room.start&&
            pack::Same(player,bag.owner)&&pack::Same(prop,bag.propHandle)&&
            art==bag.art&&bag.active&&bag.visible;
    }
};
// The script thread can ask the bench. The animation callback can only
// consume a fresh observation and must never wait for the script thread.
class BackpackWatch {
    std::atomic_flag busy{};
    BackpackSwap sample{};
public:
    void Publish(BackpackSwap next){
        if(busy.test_and_set(std::memory_order_acquire))return;
        sample=next;
        busy.clear(std::memory_order_release);
    }
    BackpackSwap Read(){
        if(busy.test_and_set(std::memory_order_acquire))return {};
        const auto result=sample;
        busy.clear(std::memory_order_release);
        return result;
    }
};
inline BackpackWatch backpack;
inline std::atomic<Id> swapSamples{},swapClear{},swapUnknown{},swapHolds{};

template<class ReadFlag> BackpackSwap ObserveBackpack(const SceneState& scene,mem::Handle player,Id now,ReadFlag read){
    if(!scene.Hub()||scene.place.start||!pack::inventoryPeer.load()||!pack::Same(player,mem::Seat(0)))return {};
    const auto bag=pack::Bound(player);
    if(!bag.active||!bag.visible)return {};
    Id swapped{};
    if(!read(Sid("backpack-swapped?"),swapped)||swapped>1){Count(swapUnknown);return {};}
    if(!pack::Same(player,mem::Seat(0)))return {};
    const auto after=pack::Bound(player);
    if(!pack::SameInstance(bag,after)||!after.active||!after.visible)return {};
    if(!swapped){Count(swapClear);return {};}
    Count(swapSamples);
    return {scene.place,player,bag.propHandle,bag.art,now};
}

// A workbench never opens the inventory menu. Classify its completed
// loose swap on the signed inventory stream without starting a menu outro.
inline partner_hideout::InventoryPhase BackpackPhase(partner_hideout::InventoryPhase ordinary,
        native_join::Place room,mem::Handle player,const pack::Bag& bag,Id now){
    using Phase=partner_hideout::InventoryPhase;
    if(ordinary!=Phase::Returning||room.start||!partner_hideout::Track(bag))return ordinary;
    const auto sample=backpack.Read();
    if(sample.art!=bag.art||!pack::Same(player,mem::Seat(0))||!sample.Matches(room,pack::Bound(player),now))return ordinary;
    Count(swapHolds);
    return Phase::Holding;
}
}
