#pragma once
#include "../src/equipment_native.hpp"
#include <cstdio>
#include <set>
#include <stdexcept>
#include <vector>

namespace r257_preload_tests {
namespace eq=standalone::equipment;
inline void Run(){
    using native_join::menu::Sid;
    const auto demand=[](bool good){if(!good)throw std::runtime_error("r257 partner weapon preload");};
    eq::OwnerSampleKey joel{{0x20000,2},0x30000,0x40000,14,3,{9,10,11}};
    auto changed=joel;changed.character=0;demand(changed!=joel);
    changed=joel;changed.inventory+=256;demand(changed!=joel);
    changed=joel;changed.seat.generation++;demand(changed!=joel);
    for(const auto& kit:eq::StartingWeapons)
        for(auto weapon:kit)if(weapon)demand(encounter_join::FindWeaponArt(weapon)!=nullptr);
    for(unsigned observer=0;observer<2;++observer){
        eq::WeaponPreloader warmer;std::vector<eq::GearId> requests;
        auto ready=[&](eq::GearId id){requests.push_back(id);return true;};
        const std::uint64_t ticket=3+observer;
        demand(warmer.Poll(0,3,nullptr,90,ready)==0);
        demand(warmer.Poll(ticket,99,nullptr,95,ready)==0);
        demand(warmer.Poll(ticket,3,nullptr,100,ready)==2);
        demand(requests==std::vector<eq::GearId>{Sid("pistol-revolver-joel-player"),Sid("two-by-four")});
        demand(warmer.Poll(ticket,3,nullptr,200,ready)==0);
        eq::Inventory inv;inv.valid=true;
        demand(warmer.Poll(ticket,3,&inv,300,ready)==0);
        const auto picked=Sid("pistol-beretta");
        demand(inv.Add({picked,0,false}));
        unsigned tries=0;
        auto cold=[&](eq::GearId id){demand(id==picked);return ++tries==2;};
        demand(warmer.Poll(ticket,3,&inv,400,cold)==1);
        demand(warmer.Poll(ticket,3,&inv,410,cold)==0);
        demand(warmer.Poll(ticket,3,&inv,500,cold)==1);
        demand(warmer.Poll(ticket,3,&inv,600,cold)==0&&tries==2);
        unsigned afterReload=0;
        auto reloaded=[&](eq::GearId id){demand(id==picked);return ++afterReload==2;};
        demand(warmer.Poll(ticket,3,&inv,2500,reloaded)==1);
        demand(warmer.Poll(ticket,3,&inv,2600,reloaded)==1&&afterReload==2);
        requests.clear();
        demand(warmer.Poll(ticket+4,0,nullptr,700,ready)==1&&requests[0]==picked);
        eq::Inventory many;many.valid=true;
        for(unsigned i=0;i<8;++i)demand(many.Add({encounter_join::WeaponArtPlans[i].weapon,0,false}));
        std::set<eq::GearId> attempted;
        auto delayed=[&](eq::GearId id){attempted.insert(id);return false;};
        for(unsigned i=0;i<4;++i)demand(warmer.Poll(ticket+9,3,&many,1000+100*i,delayed)==2);
        demand(attempted.size()==8);
    }
    std::puts("PASS r257 partner weapon preload prepares stock kits and owned pickups on both observers before drawing");
}
}
