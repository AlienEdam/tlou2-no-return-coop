#pragma once
#include "boss_infected.hpp"
#include <climits>
#include <cmath>
#include <ostream>

namespace standalone::boss_setup {
using boss_infected::Id;
using boss_infected::Theater;
using boss_infected::Resort;
using encounter_start::Sid;
constexpr Id Setup=Sid("nr-boss-setup"),Readback=Sid("nr-boss-readback");
constexpr Id Target(Id sub){
    const auto* room=boss_rooms::Find(sub);
    const auto* role=room?room->Setup():nullptr;
    return role?role->source:0;
}
// Garage is the Courthouse car park. These health routes do not enroll
// additional actors in the named roster.
constexpr Id Court=Sid("t2r-courthouse-carpark"),Rat=Sid("t2r-ratking-fight"),Duo=Sid("t2r-brute-archer-fight");
constexpr std::array HealthRooms{Theater,Resort,Court,boss_rooms::Arcade,Rat,Duo};
constexpr bool HealthRoom(Id sub){
    for(const auto map:HealthRooms)if(sub==map)return true;
    return false;
}
constexpr std::array<Id,2> Managers(Id sub){
    if(sub==Court)return {Sid("ss-bloater-king")};
    if(sub==Rat)return {Sid("ss-t2r-med-ratking-fight-lower-phase"),Sid("ss-t2r-med-ratking-split")};
    if(sub==Duo)return {Sid("ss-archer-brute-fight")};
    const auto* room=boss_rooms::Find(sub);
    return room&&room->node==boss_rooms::Boss?room->owners:std::array<Id,2>{};
}
struct Key {
    Id host{},guest{},start{},attempt{},sub{};
    explicit operator bool()const{return host&&guest&&host!=guest&&start&&attempt&&HealthRoom(sub);}
    bool operator==(const Key&)const=default;
};
struct Agreement {
    Key key{};
    Id until{};
    unsigned health{},count{};
    bool repeats{},frozen{};
    bool Matches(Key k,Id now)const{
        return k&&key==k&&now&&(frozen||now<until)&&health&&health<=8&&count&&count<=8;
    }
};
// Published with the signed board start, before the local scene opens. The
// live task must independently identify the boss map when using that start.
class Departure {
    std::mutex lock_;
    Agreement current_{};
public:
    void Publish(Agreement a){
        std::lock_guard guard(lock_);
        current_=a;
    }
    Agreement Read(Id start,Id attempt,Id sub){
        std::lock_guard guard(lock_);
        auto a=current_;
        if(!start||a.key.start!=start||!attempt||attempt!=a.key.attempt||
           !Target(sub)||(a.key.sub&&a.key.sub!=sub))return {};
        a.key.sub=sub;
        return a;
    }
};
inline Departure departure;
struct Routes {
    std::atomic<unsigned> resolved{},installed{},refused{};
};
inline std::array<Routes,std::size(boss_rooms::rooms)> counters{};
inline Routes& Route(Id sub){
    // Callers have already selected a verified setup owner.
    static Routes unknown;
    const auto* room=boss_rooms::Find(sub);
    return room&&room->Setup()?counters[room-boss_rooms::rooms]:unknown;
}
struct Sample {
    Key key{};
    Id tick{},route{},mode{},target{},maximum{},hp{},afterMax{},afterHp{},readAt{};
    float observedMax{},observedHp{};
    unsigned factor{1},duplicates{};
    bool alive{},attached{},validRead{},decided{};
    const char* result{"no matching room"};
    Id slot{},generation{};
};
inline void Write(std::ostream& out,const Sample& s){
    out<<"{\"tick\":"<<s.tick<<",\"hostBoot\":"<<s.key.host<<",\"guestBoot\":"<<s.key.guest
       <<",\"start\":"<<s.key.start<<",\"attempt\":"<<s.key.attempt<<",\"route\":"<<s.route
       <<",\"sub\":"<<s.key.sub<<",\"mode\":"<<s.mode<<",\"target\":"<<s.target<<",\"alive\":"<<s.alive
       <<",\"max\":"<<s.maximum<<",\"current\":"<<s.hp<<",\"factor\":"<<s.factor<<",\"maxArg\":"<<s.afterMax
       <<",\"currentArg\":"<<s.afterHp<<",\"readTick\":"<<s.readAt<<",\"duplicates\":"<<s.duplicates
       <<",\"attached\":"<<s.attached<<",\"decision\":\""<<s.result<<"\",\"readback\":";
    if(s.validRead)out<<"["<<s.observedMax<<","<<s.observedHp<<"]";else out<<"null";
    out<<"}";
}
inline unsigned Decide(Sample& s,Agreement agreement,bool active,unsigned courtFactor=0){
    s.afterMax=s.maximum;s.afterHp=s.hp;
    if(!s.key||s.route!=s.key.sub||!active)s.result="no matching room";
    else if(!s.target||(s.target!=Target(s.route)&&!(s.route==boss_rooms::Duo&&s.target==boss_rooms::duo[1].source)))s.result="wrong target";
    else if(!s.alive)s.result="not living";
    else if(s.mode!=4)s.result="missing or wrong mode";
    else if(!s.hp||s.hp>s.maximum||s.maximum>INT_MAX)s.result="invalid health";
    else if(s.route==boss_rooms::Court&&courtFactor&&courtFactor<=8){
        s.decided=true;s.factor=courtFactor;s.result="retained garage total";
    }
    else if(!agreement.Matches(s.key,s.tick))s.result="no confirmed settings";
    else if(s.route==boss_rooms::Court){
        s.decided=true;s.factor=agreement.health;s.result="scaled total supplied by garage";
    }
    else if(s.maximum>INT_MAX/Id{agreement.health})s.result="overflow";
    else{
        s.decided=true;s.factor=agreement.health;
        s.afterMax*=s.factor;s.afterHp*=s.factor;
        s.result=s.factor>1?"scaled":"confirmed stock";
    }
    return s.factor;
}
}
