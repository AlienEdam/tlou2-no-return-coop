#pragma once
#include "melee_query.hpp"
#include "../method6/src/online-multiplayer/world-sync/native-enemy-candidate-v15/dodge_moves.hpp"
#include <array>
#include <cmath>

namespace standalone::guest_dodge {
using Id=std::uint64_t;

// Stock open and contextual dodges are solo P2 actions. Counterattacks also appear
// in the dodge catalog, and keep their normal ownership even before choosing a victim.
inline bool SoloDodge(const melee_query::Reading& player,Id local){
    return player.valid&&local&&player.attacker==local&&!player.defender&&
        nr_dodge::DodgeMove(player.move)&&!nr_dodge::CounterMove(player.move);
}
inline bool PlayerBusy(const melee_query::Reading& player,Id local,Id enemy,bool ordinary,bool paired){
    if(!player.valid||!local||!enemy||local==enemy)return true;
    if(!player.move)return false;
    if(ordinary&&SoloDodge(player,local))return false;
    if(ordinary&&paired&&player.attacker==enemy&&player.defender==local)return true;
    return player.attacker==local||((player.attacker||player.defender)&&player.attacker!=enemy&&player.defender!=enemy);
}

// The ordinary NPC start uses the defender-side alignment point. The stock local
// coordinate system is Y-up with yaw measured from +Z towards +X.
inline float TowardAttacker(const std::array<float,3>& attacker,const std::array<float,3>& defender,float fallback){
    const float x=attacker[0]-defender[0],z=attacker[2]-defender[2];
    if(!std::isfinite(x)||!std::isfinite(z)||x*x+z*z<=.05f*.05f)return fallback;
    return std::atan2(x,z);
}
inline bool FitsDefender(const std::array<float,3>& anchor,const std::array<float,3>& defender,float tolerance){
    const float dx=anchor[0]-defender[0],dy=anchor[1]-defender[1],dz=anchor[2]-defender[2];
    return std::isfinite(dy)&&std::fabs(dy)<=tolerance&&dx*dx+dz*dz<=tolerance*tolerance;
}
inline bool DifferentNpcParticipants(const melee_query::Reading& npc,Id enemy,Id local){
    return npc.move&&((npc.attacker&&npc.attacker!=enemy)||(npc.defender&&npc.defender!=local));
}
inline bool TargetsLocal(const melee_query::Reading& npc,Id enemy,Id local,Id aiTarget,bool spore){
    return npc.valid&&npc.move&&enemy&&local&&enemy!=local&&(npc.attacker==enemy||spore)&&
        (npc.defender?npc.defender==local:aiTarget==local);
}

enum class Stage : unsigned { Matched=1, Precursor, PlayerBusy, NpcBusy, Range, ProcessWait, Submitted, Refused, Arguments, Awaiting, GrabOwnerRequired, GrabEvaded, GrabEscaped };
inline void Split(Id value,std::array<float,8>& lanes,unsigned start){
    for(unsigned i=0;i<4;++i)lanes[start+i]=static_cast<float>((value>>(16*i))&0xffffu);
}
}
