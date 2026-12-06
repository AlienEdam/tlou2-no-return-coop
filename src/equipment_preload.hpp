#pragma once
#include "equipment_inventory.hpp"
#include "lib/join-run/menu_document.hpp"

namespace standalone::equipment {
// Retail characters-available order and the weapon IDs in each stock starting profile.
// A profile can request art. Only the owner's current inventory can grant an item.
inline constexpr std::array<std::array<GearId,2>,12> StartingWeapons=[]{
    using native_join::menu::Sid;
    return std::array<std::array<GearId,2>,12>{{
        {Sid("pistol-beretta"),0},                                      // Ellie
        {Sid("pistol-glock"),0},                                        // Abby
        {Sid("pistol-revolver-taurus"),0},                               // Dina
        {Sid("pistol-revolver-joel-player"),Sid("two-by-four")},         // Joel
        {Sid("pistol-beretta"),Sid("bow-ellie")},                        // Lev
        {Sid("pistol-glock"),Sid("rifle-tommy-abby-player")},            // Tommy
        {Sid("pistol-beretta"),0},                                      // Yara
        {Sid("pistol-glock"),0},                                        // Jesse
        {Sid("pistol-xcaliber"),Sid("rifle-vepr")},                      // Manny
        {Sid("pistol-revolver-taurus"),0},                               // Mel
        {Sid("pistol-beretta"),Sid("rifle-assault-firefly-ellie-player")},// Marlene
        {Sid("pistol-glock"),0}                                         // Bill
    }};
}();

class WeaponPreloader {
    std::uint64_t attempt_{},checkedAt_{};
    unsigned cursor_{};
    std::array<std::uint64_t,encounter_join::WeaponArtPlans.size()> recheckAt_{};
public:
    // The caller supplies an authenticated selection and, when available, a complete
    // same-scene inventory. Each poll allows two weapon plans onto the script thread.
    template<class Check> unsigned Poll(std::uint64_t attempt,unsigned character,
                                       const Inventory* owned,std::uint64_t now,Check check){
        if(!attempt||character>=StartingWeapons.size()){attempt_=0;return 0;}
        if(attempt!=attempt_||now<checkedAt_){
            attempt_=attempt;checkedAt_=0;cursor_=0;recheckAt_.fill(0);
        }else if(checkedAt_&&now-checkedAt_<100)return 0;
        checkedAt_=now;
        const bool actual=owned&&owned->valid&&owned->count<=InventoryLimit;
        const unsigned count=actual?owned->count:static_cast<unsigned>(StartingWeapons[character].size());
        if(!count){cursor_=0;return 0;}
        unsigned requested=0;
        for(unsigned scanned=0;scanned<count&&requested<2;++scanned){
            const unsigned at=cursor_%count;
            cursor_=(at+1)%count;
            const auto id=actual?owned->items[at].weapon:StartingWeapons[character][at];
            const auto* plan=encounter_join::FindWeaponArt(id);
            if(!plan)continue;
            auto& next=recheckAt_[static_cast<std::size_t>(plan-encounter_join::WeaponArtPlans.data())];
            if(now<next)continue;
            ++requested;
            // A scene reload can replace the game's package registry inside one run.
            // A resident plan keeps its want and occasionally rechecks the current registry.
            next=check(id)?now+2000:0;
        }
        return requested;
    }
};
}
