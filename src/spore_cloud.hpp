#pragma once
#include "session_evidence.hpp"
#include "lib/enemy/types.hpp"
#include <cstring>
#include <span>

namespace standalone::spores {
using evidence::Id;
using evidence::Point;
using Bytes=std::span<const std::uint8_t>;
inline constexpr std::uint32_t Tag=0x31434C53;
inline constexpr Id Types[]{0x35c94204712e3136ULL,0x66a857b325e51b44ULL};
struct Event {
    Id host{},guest{},serial{},start{},type{},owner{};
    std::uint32_t tag{Tag},run{},room{},age{},duration{};
    std::array<float,3> xyz{};
    Point Origin()const{return Point::From(xyz);}
    bool Valid()const{
        const auto p=Origin();
        return serial&&start&&tag==Tag&&(type==Types[0]||type==Types[1])&&duration&&duration<=120000&&
            age<duration&&age<=1200&&p.known&&std::abs(p.x)<100000&&std::abs(p.y)<100000&&std::abs(p.z)<100000;
    }
    bool Matches(const nr_enemy::Link& l)const{return l.hostBoot==host&&l.joinBoot==guest&&l.run==run&&l.encounter==room;}
};
static_assert(sizeof(Event)==80&&std::is_trivially_copyable_v<Event>);
inline bool Marker(Bytes b){
    std::uint32_t tag{};
    if(b.size()!=sizeof(Event)+32)return false;
    std::memcpy(&tag,b.data()+offsetof(Event,tag),4);return tag==Tag;
}
struct Trace {
    Id at{};const char* action{};const char* why{};Event e{};
    void Json(std::ostream& o)const{
        o<<"{\"at\":"<<at<<",\"action\":\""<<action<<"\",\"reason\":\""<<why<<"\",\"room\":"<<e.room
         <<",\"serial\":"<<e.serial<<",\"owner\":"<<e.owner<<",\"type\":"<<e.type<<",\"start\":"<<e.start
         <<",\"durationMs\":"<<e.duration<<",\"ageMs\":"<<e.age<<",\"position\":";
        e.Origin().Json(o);o<<'}';
    }
};
inline evidence::History<Trace,128> journal;
inline void Refuse(Id now,const char* why,Event e={}){journal.Add({now,"refused",why,e});}
struct Channel {
    struct Pending {Event e{};Id at{},due{};unsigned attempts{};};
    std::array<Pending,32> queue{};
    std::mutex lock;
    Id serial{},high{},bits{};
    nr_enemy::Link bound{};
    void Bind(const nr_enemy::Link& l){
        if(!bound.Same(l)||bound.host!=l.host){bound=l;queue={};high=bits=0;}
    }
    bool Push(Event e,Id now){
        for(auto& q:queue)if(!q.at||now-q.at>1200){q={e,now,now};return true;}
        Refuse(now,"queue full",e);return false;
    }
    void Created(const nr_enemy::Link& l,Event e,Id now){
        std::unique_lock guard(lock,std::try_to_lock);
        if(!guard){Refuse(now,"publish busy",e);return;}
        Bind(l);e.host=l.hostBoot;e.guest=l.joinBoot;e.run=l.run;e.room=l.encounter;e.serial=++serial;e.start=now;
        if(!l.host||!l.Fresh(now)||!e.Valid()){Refuse(now,"inactive or invalid creation",e);return;}
        if(Push(e,now))journal.Add({now,"created","stock start",e});
    }
    template<class Sign,class Transmit> void Send(const nr_enemy::Link& l,Id now,bool supported,Sign sign,Transmit transmit){
        if(!l.host||!l.Fresh(now))return;
        std::array<Event,8> work{};unsigned n{};
        {
            std::unique_lock guard(lock,std::try_to_lock);if(!guard)return;
            Bind(l);
            for(auto& q:queue)if(q.at&&q.due<=now&&n<work.size()){
                if(now-q.at>1200||now-q.at>=q.e.duration){
                    Refuse(now,supported?"expired":"peer capability missing",q.e);q={};continue;
                }
                if(!supported)continue;
                q.e.age=static_cast<unsigned>(now-q.at);work[n++]=q.e;q.due=now+90;
                if(++q.attempts==3)q={};
            }
        }
        for(unsigned j=0;j<n;++j){
            std::array<std::uint8_t,sizeof(Event)+32> packet{};
            std::memcpy(packet.data(),&work[j],sizeof(Event));
            const auto mac=sign(Bytes(packet).first(sizeof(Event)));
            std::copy_n(mac.begin(),32,packet.begin()+sizeof(Event));transmit(Bytes(packet));
            journal.Add({now,"sent","stock creation",work[j]});
        }
    }
    template<class Verify> bool Receive(Bytes b,const nr_enemy::Link& l,Id now,bool supported,Verify verify){
        if(!Marker(b)||!verify(b.first(sizeof(Event)),b.last(32))){Refuse(now,"authentication");return false;}
        Event e;std::memcpy(&e,b.data(),sizeof(e));
        if(!supported||l.host||!l.Fresh(now)||!e.Matches(l)||!e.Valid()){
            Refuse(now,"capability, authority, room or payload",e);return false;
        }
        std::unique_lock guard(lock,std::try_to_lock);if(!guard){Refuse(now,"receive busy",e);return false;}
        Bind(l);
        if(e.serial<=high&&(high-e.serial>=64||(bits&(Id{1}<<(high-e.serial))))){
            Refuse(now,"repeat serial",e);return true;
        }
        if(!Push(e,now))return false;
        if(e.serial>high){bits=e.serial-high>=64?0:bits<<(e.serial-high);high=e.serial;}
        bits|=Id{1}<<(high-e.serial);
        journal.Add({now,"received","authenticated",e});return true;
    }
    bool Take(const nr_enemy::Link& l,Id now,Event& e){
        if(l.host||!l.Fresh(now))return false;
        std::unique_lock guard(lock,std::try_to_lock);if(!guard)return false;
        Bind(l);
        for(auto& q:queue)if(q.at&&now>=q.at+80){
            const auto age=now-q.at+q.e.age;e=q.e;q={};
            if(age>=e.duration||age>1200){Refuse(now,"expired before placement",e);continue;}
            e.age=static_cast<unsigned>(age);return true;
        }
        return false;
    }
};
inline Channel channel;
// Match opposite origins one-for-one. Two close stock bursts are distinct.
struct Recent {
    struct Entry {Event e{};Id at{};bool mirrored{};};
    std::array<Entry,64> rows{};unsigned next{};
    bool Matched(const Event& e,Id now,bool mirrored){
        for(auto& r:rows)if(r.at&&r.mirrored!=mirrored&&r.e.host==e.host&&r.e.guest==e.guest&&
            r.e.run==e.run&&r.e.room==e.room&&r.e.type==e.type&&(!r.e.owner||!e.owner||r.e.owner==e.owner)&&
            now>=r.at&&now-r.at<=1500&&r.e.Origin().Distance(e.Origin())<.9f){r={};return true;}
        return false;
    }
    void Add(Event e,Id now,bool mirrored){rows[next++%rows.size()]={e,now,mirrored};}
};
}
