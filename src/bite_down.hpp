// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cmath>
#include <cstdint>
#include <string_view>

namespace standalone::bite_down {
using Id=std::uint64_t;
inline bool enabled{}; // Read once, before registering hooks.
inline bool LegacyPair(bool requested){return requested&&!enabled;}

// The owner has already taken the injury. Only the local fall can wait.
// A stable empty first scan may precede the native layer. A lost clock
// after observation, an incomplete scan or a different allocation ends it.
struct Frame {
    bool verified{};
    Id instance{},sampler{},art{},data{};
    float phase{},seconds{};
};
struct Clock {
    Frame prior{};
    Id deadline{};
    bool Continue(const Frame& f,Id age,unsigned acquire,unsigned limit){
        if(!f.verified||age>=limit)return false;
        if(!f.instance)return !prior.instance&&age<acquire;
        if(!f.sampler||!f.art||!f.data||!std::isfinite(f.phase)||f.phase<0||f.phase>=1||
           !std::isfinite(f.seconds)||f.seconds<=.2f||f.seconds>float(limit)/1000.f)return false;
        if(!prior.instance){
            if(age>=acquire)return false;
            deadline=age+static_cast<Id>(std::ceil(1000.f*f.seconds*(1.f-f.phase)));
        }else if(f.instance!=prior.instance||f.sampler!=prior.sampler||f.art!=prior.art||
                 f.data!=prior.data||f.seconds!=prior.seconds||f.phase<prior.phase)return false;
        if(age>=deadline)return false;
        prior=f;
        return true;
    }
};
template<class Cast> bool Registered(const Cast& c){
    return !c.struggle&&c.move.Valid()&&c.victimAction&&c.playerSlot&&c.enemySlot&&
        c.playerGeneration&&c.enemyGeneration&&c.patientBody&&c.holderBody&&c.patientBody!=c.holderBody&&
        c.patientAction&&c.holderAction&&c.patientGeneration&&c.holderGeneration;
}
// A tagged hit on a different enemy is never evidence for the current hold.
// A direct stock zero can have no enclosing hit. It still needs both live roles.
template<class Cast,class Hit> bool Attributed(const Cast& c,const Hit& hit,bool host){
    if(!Registered(c)||!hit.route)return false;
    const std::string_view route=hit.route;
    if(!hit.hit)return route=="debit"||route=="health set"||route=="stock die";
    return route=="physical hit"&&hit.spawner==c.move.spawner&&hit.ordinal==c.move.occurrence&&
        hit.hostId==(host?c.move.ownerEnemy:c.move.otherEnemy)&&hit.guestId==(host?c.move.otherEnemy:c.move.ownerEnemy);
}
struct Issuer {
    Id action{},generation{},move{},actor{},patientSlot{},enemySlot{};
    unsigned patientGeneration{},enemyGeneration{};
    template<class Cast> bool Matches(const Cast& c)const{
        return Registered(c)&&actor==c.patientBody&&patientSlot==c.playerSlot&&patientGeneration==c.playerGeneration&&
            enemySlot==c.enemySlot&&enemyGeneration==c.enemyGeneration&&
            ((action==c.patientAction&&generation==c.patientGeneration&&move==c.victimAction)||
             (action==c.holderAction&&generation==c.holderGeneration&&move==c.move.action));
    }
};
}
