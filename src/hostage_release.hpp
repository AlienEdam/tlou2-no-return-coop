#pragma once
#include "lethal_contacts.hpp"
#include "player_shot_surface_fields.hpp"

namespace standalone::hostage_release {
using U=std::uint64_t;
using Key=lethal_contacts::Key;
struct Grip {
    Key key{};
    U version{},player{},playerSlot{},playerGeneration{},controller{},linkSlot{},linkGeneration{},linkBody{},body{};
    unsigned family{};
    bool host{};
    bool operator==(const Grip&)const=default;
    explicit operator bool()const{
        return key.scope&&key.target&&key.victim&&version&&player&&playerSlot&&playerGeneration&&
            controller&&linkSlot&&linkGeneration&&linkBody&&body&&(family==1||family==2);
    }
};
struct Sample {
    Grip grip{};
    bool zero{};
};
inline bool Gun(const hits::Blow& b){
    return (b.cause==hits::BlowCause::Gun||b.cause==hits::BlowCause::Headshot)&&player_shot_surface::Firearm(b.weapon);
}
inline bool Gun(const hits::Event& e){
    if(!e.serial||e.finisher||(e.cause!=hits::Cause::Bullet&&e.cause!=hits::Cause::MeasuredBullet))return false;
    return player_shot_surface::Firearm(e.blow.weapon?e.blow.weapon:
        e.hostContact.weapon?e.hostContact.weapon:e.bullet.weapon);
}
inline U Contact(const lethal_contacts::Slot& slot,const Key& key,const nr_enemy::View& row,bool host){
    if(slot.key!=key||!slot.serial||slot.ambiguous||slot.issued||slot.pendingShot||!Gun(slot.hit))return 0;
    if(host)return row.guestDeathReported&&row.reportedShot==slot.serial?slot.serial:0;
    return row.peerKilled&&!row.peerAlive?slot.serial:0;
}
// Only the serialized encounter script owns this state. A living physical link
// must precede the shot. Changing either handle invalidates the entire request.
struct Watch {
    Grip live{};
    U shot{};
    bool conflict{},spent{};
    void Begin(const Sample& s){
        if(!s.grip||s.grip!=live||(shot&&!s.zero)){
            *this={};
            if(s.grip&&!s.zero)live=s.grip;
        }
    }
    bool Matches(const Key& key,bool host)const{
        return live&&!spent&&!conflict&&live.host==host&&live.key==key;
    }
    void Applied(const Key& key,bool host,U serial){
        if(!serial||!Matches(key,host))return;
        if(shot&&shot!=serial)conflict=true;
        else shot=serial;
    }
    void Applied(const hits::Event& e,const hits::Stamp& victim,bool host){
        if(live&&Gun(e))Applied({e.scope,e.target,victim},host,e.serial);
    }
    template<class Read,class Killed,class End>
    bool Finish(Read read,Killed killed,End end){
        if(!live||!shot||conflict||spent)return false;
        const auto expected=live;
        const auto exact=[&]{
            const auto s=read();
            return s.grip==expected&&s.zero;
        };
        if(!exact()||!killed(expected)||!exact()||live!=expected||spent||conflict)return false;
        // The native may have taken effect even if its call does not return.
        spent=true;
        end(expected);
        return true;
    }
};
inline Watch watch;
inline bool Holding(const Key&,bool host);
}
