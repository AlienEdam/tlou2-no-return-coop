#pragma once
#include "post_flow_release.hpp"

// r222 (GOAL 73): the host keeps P2's signed order when bystander playback presents a stage,
// so the next recoil in the same chain is not refused as out of order.
namespace r222_tests {
inline constexpr char Marker[]="PASS r222 bystander-presented stages advance the signed order, so the next recoil is not out of order";
inline void Run(){
    namespace pd=standalone::player_dodge;
    using Move=decltype(pd::Mirror{}.last);
    // A real retail knife chain (the r169 episode 17 rows): root, then three successive stages.
    constexpr std::uint64_t root=12666925175148488666ULL,before=1021524688483558570ULL,
        fifth=9637267175827472014ULL,sixth=5450997581730766587ULL,seventh=15000190659408695438ULL,target=8419391988441179580ULL;
    const auto stage=[&](std::uint64_t serial,std::uint32_t index,std::uint64_t previous,std::uint64_t name){
        Move m{};m.witnessedPair=true;m.episode=17;m.serial=serial;m.name=name;
        m.spawner=8410816843716098218ULL;m.ordinal=0;m.hostId=m.guestId=target;m.phase={root,previous,index};
        return m;
    };
    pd::Mirror mirror{};
    mirror.scope=7;mirror.episode=17;mirror.last=stage(95,5,before,fifth);mirror.lastSignedPlayback=95;
    const auto bystander=stage(96,6,fifth,sixth),recoil=stage(97,7,sixth,seventh);
    Check(standalone::r97_melee::ValidPlayerMelee(bystander)&&mirror.IsNextWitnessed(bystander),"r222 fixture chain is a valid witnessed melee");
    Check(!mirror.IsNextWitnessed(recoil),"r222 without the bystander stage the recoil is out of order");
    Check(!mirror.PresentedElsewhere(8,bystander,mirror.pair),"r222 another scope cannot advance it");
    Check(!mirror.PresentedElsewhere(7,recoil,mirror.pair),"r222 a stage out of order cannot advance it");
    Check(mirror.PresentedElsewhere(7,bystander,mirror.pair)&&mirror.last.serial==96&&mirror.lastSignedPlayback==95,
          "r222 a bystander-presented stage advances only the received order");
    Check(mirror.IsNextWitnessed(recoil),"r222 the next recoil follows the bystander stage");
    mirror.closed=true;
    Check(!mirror.PresentedElsewhere(7,recoil,mirror.pair),"r222 a closed mirror cannot advance");
    std::cout<<Marker<<'\n';
}
}
