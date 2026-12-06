#pragma once
#include "equipment_carry.hpp"
#include "equipment_upgrade_catalog.hpp"

namespace standalone::equipment {
// The native inventory reader accepts up to 96 rows. Only owned weapons with a
// known art plan are on this list. Held and worn attachment points travel separately.
inline constexpr unsigned InventoryLimit=96;
struct OwnedWeapon {
    GearId weapon{};
    std::uint64_t upgrades{};
    bool upgradesKnown{};
    bool operator==(const OwnedWeapon&)const=default;
    bool Sane()const{
        return encounter_join::FindWeaponArt(weapon)&&
            (!upgrades||(upgradesKnown&&!(upgrades&~AllowedUpgradeMask(weapon))));
    }
};
struct Inventory {
    bool valid{};
    std::uint8_t count{};
    std::array<OwnedWeapon,InventoryLimit> items{};
    bool operator==(const Inventory& other)const{
        return valid==other.valid&&count==other.count&&count<=InventoryLimit&&
            std::equal(items.begin(),items.begin()+count,other.items.begin());
    }
    const OwnedWeapon* Find(GearId weapon)const{
        if(!valid||count>InventoryLimit)return nullptr;
        const auto end=items.begin()+count;
        const auto found=std::lower_bound(items.begin(),end,weapon,[](const auto& row,GearId id){return row.weapon<id;});
        return found!=end&&found->weapon==weapon?&*found:nullptr;
    }
    bool Sane()const{
        if(!valid||count>InventoryLimit)return false;
        for(unsigned i=0;i<count;++i)
            if(!items[i].Sane()||(i&&items[i-1].weapon>=items[i].weapon))return false;
        return true;
    }
    // Only publish valid=true after the entire native enumeration succeeds.
    bool Add(OwnedWeapon row){
        if(count>=InventoryLimit||!row.Sane())return false;
        const auto end=items.begin()+count;
        const auto at=std::lower_bound(items.begin(),end,row.weapon,[](const auto& entry,GearId id){return entry.weapon<id;});
        if(at!=end&&at->weapon==row.weapon)return false;
        std::move_backward(at,end,end+1);*at=row;++count;return true;
    }
};
}
