#pragma once
#include "session_evidence.hpp"
#include "motion_snapshot.hpp"
#include "lib/enemy/types.hpp"
#include <cstring>
#include <span>

namespace standalone::spores {
using evidence::Id;
using evidence::Point;
using Bytes=std::span<const std::uint8_t>;
inline constexpr std::uint32_t Tag=0x33434C53;
inline constexpr Id Types[]{0x35c94204712e3136ULL,0x66a857b325e51b44ULL};
struct Event {
    Id host{},guest{},serial{},type{},owner{};
    std::uint32_t tag{Tag},run{},room{},duration{},remaining{};
    std::array<float,3> xyz{};
    Point Origin()const{return Point::From(xyz);}
    bool Valid()const{
        const auto p=Origin();
        return serial&&tag==Tag&&(type==Types[0]||type==Types[1])&&duration<=120000&&
            remaining&&remaining<=duration&&p.known&&std::abs(p.x)<100000&&std::abs(p.y)<100000&&std::abs(p.z)<100000;
    }
    bool Matches(const nr_enemy::Link& l)const{return l.hostBoot==host&&l.joinBoot==guest&&l.run==run&&l.encounter==room;}
};
static_assert(sizeof(Event)==72&&std::is_trivially_copyable_v<Event>);
inline bool Marker(Bytes b){
    std::uint32_t tag{};
    if(b.size()!=sizeof(Event)+32)return false;
    std::memcpy(&tag,b.data()+offsetof(Event,tag),4);return tag==Tag;
}
struct Trace {
    Id at{};const char* action{};const char* why{};Event e{};unsigned applied{};
    void Json(std::ostream& o)const{
        o<<"{\"at\":"<<at<<",\"action\":\""<<action<<"\",\"reason\":\""<<why<<"\",\"room\":"<<e.room
         <<",\"serial\":"<<e.serial<<",\"owner\":"<<e.owner<<",\"type\":"<<e.type
         <<",\"hostDurationMs\":"<<e.duration<<",\"hostRemainingMs\":"<<e.remaining
         <<",\"guestAppliedMs\":"<<applied<<",\"position\":";
        e.Origin().Json(o);o<<'}';
    }
};
inline evidence::History<Trace,128> journal;
inline void Refuse(Id now,const char* why,Event e={}){journal.Add({now,"refused",why,e});}
inline bool Paired(const nr_enemy::Link& l){
    return l.enabled&&l.connected&&l.hostBoot&&l.joinBoot&&l.run&&l.encounter;
}
// One network publisher. A signed start chooses the route before either
// seat can spawn. No peer freshness or capability change rewrites the choice.
// Native readers use a single atomic for suppression even during publication.
struct Authority {
    MotionSnapshot<nr_enemy::Link> room;
    std::atomic<bool> suppress{};
    void Set(const nr_enemy::Link& l){
        const bool guest=Paired(l)&&!l.host;
        if(guest)suppress=true;
        room.Store(l);
        if(!guest)suppress=false;
    }
    bool Active(const nr_enemy::Link& l)const{
        const auto selected=room.Load();
        return Paired(l)&&Paired(selected)&&selected.Same(l)&&selected.host==l.host;
    }
};
inline Authority authority;
inline void Choose(Id host,Id guest,unsigned run,bool localHost,bool enabled){
    // Standalone has exactly one enemy epoch per signed start, including
    // the first constructor before the network worker sees the roster.
    authority.Set(enabled?nr_enemy::Link{host,guest,run,1,0,true,localHost,true}:nr_enemy::Link{});
}
struct Channel {
    struct Pending {Event e{};Id at{},due{};unsigned attempts{};};
    std::array<Pending,32> queue{};
    std::mutex lock;
    Id serial{};
    // Serials are monotone for a host boot, even across room and queue resets.
    // Only the network receiver writes these windows. Claim before any
    // terminal refusal, including queue contention, overflow and zero remaining duration.
    struct Window {Id host{},high{},bits{};};
    std::array<Window,8> windows{};
    unsigned next{};
    bool First(const Event& e){
        auto it=std::find_if(windows.begin(),windows.end(),[&](auto& v){return v.host==e.host;});
        auto& w=it!=windows.end()?*it:windows[next++%windows.size()];
        if(w.host!=e.host)w={e.host};
        if(e.serial>w.high){
            const auto step=e.serial-w.high;
            w.bits=step>=64?0:w.bits<<step;w.high=e.serial;
        }
        const auto diff=w.high-e.serial;
        if(diff>=64||(w.bits&(Id{1}<<diff)))return false;
        w.bits|=Id{1}<<diff;return true;
    }
    nr_enemy::Link bound{};
    void Bind(const nr_enemy::Link& l,Id now,const char* why="room changed"){
        if(!bound.Same(l)||bound.host!=l.host){
            for(auto& q:queue)if(q.e.serial)Refuse(now,why,q.e);
            bound=l;queue={};
        }
    }
    // The network thread clears pending work even on a same-room disconnect.
    void Reset(Id now,const char* why="disconnected"){
        std::lock_guard guard(lock);Bind({},now,why);
    }
    bool Push(Event e,Id now){
        for(auto& q:queue)if(!q.e.serial){
            q={e,now,now};return true;
        }
        Refuse(now,"queue full",e);return false;
    }
    void Created(const nr_enemy::Link& l,Event e,Id now){
        std::unique_lock guard(lock,std::try_to_lock);
        if(!guard){Refuse(now,"publish busy",e);return;}
        Bind(l,now);e.host=l.hostBoot;e.guest=l.joinBoot;e.run=l.run;e.room=l.encounter;e.serial=++serial;e.remaining=e.duration;
        if(!l.host||!Paired(l)||!e.Valid()){Refuse(now,"inactive or invalid creation",e);return;}
        if(Push(e,now))journal.Add({now,"created","stock start",e});
    }
    template<class Sign,class Transmit> void Send(const nr_enemy::Link& l,Id now,bool supported,Sign sign,Transmit transmit){
        if(!l.host||!supported||!Paired(l))return;
        std::array<Event,8> work{};unsigned n{};
        {
            std::unique_lock guard(lock,std::try_to_lock);if(!guard)return;
            Bind(l,now);
            for(auto& q:queue)if(q.e.serial&&q.due<=now&&n<work.size()){
                const auto elapsed=now-q.at;
                if(elapsed>=q.e.duration){
                    q.e.remaining=0;Refuse(now,"no remaining duration",q.e);q={};continue;
                }
                q.e.remaining=q.e.duration-static_cast<unsigned>(elapsed);
                work[n++]=q.e;q.due=now+90;
                if(++q.attempts==3)q={};
            }
        }
        for(unsigned j=0;j<n;++j){
            std::array<std::uint8_t,sizeof(Event)+32> packet{};
            std::memcpy(packet.data(),&work[j],sizeof(Event));
            const auto mac=sign(Bytes(packet).first(sizeof(Event)));
            std::copy_n(mac.begin(),32,packet.begin()+sizeof(Event));const bool ok=transmit(Bytes(packet));
            journal.Add({now,ok?"sent":"send failed",ok?"stock creation":"UDP write",work[j]});
        }
    }
    template<class Verify> bool Receive(Bytes b,const nr_enemy::Link& l,Id now,bool supported,Verify verify){
        if(!Marker(b)||!verify(b.first(sizeof(Event)),b.last(32))){Refuse(now,"authentication");return false;}
        Event e;std::memcpy(&e,b.data(),sizeof(e));
        if(l.host||!Paired(l)||!e.Matches(l)||!e.serial){
            Refuse(now,"authority or room",e);return false;
        }
        if(!First(e)){Refuse(now,"repeat serial",e);return true;}
        if(!supported||!e.Valid()){
            Refuse(now,!supported?"peer capability missing":!e.remaining?"no remaining duration":"invalid payload",e);
            return false;
        }
        std::unique_lock guard(lock,std::try_to_lock);if(!guard){Refuse(now,"receive busy",e);return false;}
        Bind(l,now);
        if(!Push(e,now))return false;
        journal.Add({now,"received","authenticated",e});return true;
    }
    template<class Ready> bool Take(const nr_enemy::Link& l,Id now,Event& e,Ready ready){
        if(l.host||!Paired(l))return false;
        std::unique_lock guard(lock,std::try_to_lock);if(!guard)return false;
        Bind(l,now);
        for(auto& q:queue)if(q.e.serial){
            if(!ready()){
                if(!q.attempts++)journal.Add({now,"deferred","process manager busy or unreadable",q.e});
                return false;
            }
            e=q.e;q={};return true;
        }
        return false;
    }
};
inline Channel channel;
inline bool (*allowDirect)(const void*,Id){};
inline void (*nameSource)(Id,Event&){}; // Recording only: owner, and its melee move as the serial.
}
