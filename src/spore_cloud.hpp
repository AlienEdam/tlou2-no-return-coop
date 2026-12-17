#pragma once
#include "session_evidence.hpp"
#include "lib/enemy/types.hpp"
#include <cstring>
#include <span>

namespace standalone::spores {
using evidence::Id;
using evidence::Point;
using Bytes=std::span<const std::uint8_t>;
inline constexpr std::uint32_t Tag=0x32434C53,Probe=0x32504C53;
inline constexpr Id Types[]{0x35c94204712e3136ULL,0x66a857b325e51b44ULL};
struct Event {
    Id host{},guest{},serial{},start{},type{},owner{},echo{};
    std::uint32_t tag{Tag},run{},room{},age{},duration{};
    std::array<float,3> xyz{};
    Point Origin()const{return Point::From(xyz);}
    bool Valid()const{
        const auto p=Origin();
        return serial&&start&&tag==Tag&&(type==Types[0]||type==Types[1])&&duration&&duration<=120000&&
            age<duration&&age<=1200&&p.known&&std::abs(p.x)<100000&&std::abs(p.y)<100000&&std::abs(p.z)<100000;
    }
    // The guest sent echo before the host could sign this packet. Charging
    // the entire round trip plus the host age deliberately overestimates age.
    bool Timely(Id now)const{
        if(!echo||now<echo||now-echo>1200)return false;
        const auto upper=now-echo+age+32; // two coarse uptime readings
        return upper<duration&&upper<=1200;
    }
    bool Matches(const nr_enemy::Link& l)const{return l.hostBoot==host&&l.joinBoot==guest&&l.run==run&&l.encounter==room;}
};
static_assert(sizeof(Event)==88&&std::is_trivially_copyable_v<Event>);
inline bool Marker(Bytes b){
    std::uint32_t tag{};
    if(b.size()!=sizeof(Event)+32)return false;
    std::memcpy(&tag,b.data()+offsetof(Event,tag),4);return tag==Tag||tag==Probe;
}
struct Trace {
    Id at{};const char* action{};const char* why{};Event e{};
    void Json(std::ostream& o)const{
        o<<"{\"at\":"<<at<<",\"action\":\""<<action<<"\",\"reason\":\""<<why<<"\",\"room\":"<<e.room
         <<",\"serial\":"<<e.serial<<",\"owner\":"<<e.owner<<",\"type\":"<<e.type<<",\"start\":"<<e.start
         <<",\"durationMs\":"<<e.duration<<",\"ageMs\":"<<e.age<<",\"guestEcho\":"<<e.echo<<",\"position\":";
        e.Origin().Json(o);o<<'}';
    }
};
inline evidence::History<Trace,128> journal;
inline void Refuse(Id now,const char* why,Event e={}){journal.Add({now,"refused",why,e});}
struct Channel {
    struct Pending {Event e{};Id at{},due{};unsigned attempts{};};
    std::array<Pending,32> queue{};
    std::mutex lock;
    Id serial{},lastProbe{},guestTick{};
    // Serials are monotone for a host boot, even across room and queue resets.
    // Only the network receiver writes these windows. Claim before any
    // terminal refusal, including queue contention, overflow and expiry.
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
    void Bind(const nr_enemy::Link& l){
        if(!bound.Same(l)||bound.host!=l.host){
            for(auto& q:queue)if(q.at)Refuse(l.at,"room changed",q.e);
            bound=l;queue={};lastProbe=guestTick=0;
        }
    }
    bool Push(Event e,Id now){
        for(auto& q:queue)if(!q.at||(now>=q.at&&now-q.at>1200)){
            if(q.at)Refuse(now,"expired in queue",q.e);
            q={e,now,now};return true;
        }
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
        if(!l.Fresh(now))return;
        std::array<Event,8> work{};unsigned n{};
        {
            std::unique_lock guard(lock,std::try_to_lock);if(!guard)return;
            Bind(l);
            if(!l.host){
                if(!supported||(lastProbe&&now-lastProbe<300))return;
                lastProbe=now;
                auto& probe=work[n++];probe.tag=Probe;probe.start=now;
                probe.host=l.hostBoot;probe.guest=l.joinBoot;probe.run=l.run;probe.room=l.encounter;
            }else for(auto& q:queue)if(q.at&&q.due<=now&&n<work.size()){
                if(now-q.at>1200||now-q.at>=q.e.duration){
                    Refuse(now,!supported?"peer capability missing":!guestTick?"no guest clock":"expired",q.e);q={};continue;
                }
                if(!supported||!guestTick)continue;
                q.e.echo=guestTick;
                q.e.age=static_cast<unsigned>(now-q.at);work[n++]=q.e;q.due=now+90;
                if(++q.attempts==3)q={};
            }
        }
        for(unsigned j=0;j<n;++j){
            std::array<std::uint8_t,sizeof(Event)+32> packet{};
            std::memcpy(packet.data(),&work[j],sizeof(Event));
            const auto mac=sign(Bytes(packet).first(sizeof(Event)));
            std::copy_n(mac.begin(),32,packet.begin()+sizeof(Event));const bool ok=transmit(Bytes(packet));
            if(work[j].tag==Probe){
                if(!ok)journal.Add({now,"send failed","guest clock",work[j]});
            }else journal.Add({now,ok?"sent":"send failed",ok?"stock creation":"UDP write",work[j]});
        }
    }
    template<class Verify> bool Receive(Bytes b,const nr_enemy::Link& l,Id now,bool supported,Verify verify){
        if(!Marker(b)||!verify(b.first(sizeof(Event)),b.last(32))){Refuse(now,"authentication");return false;}
        Event e;std::memcpy(&e,b.data(),sizeof(e));
        if(!e.Matches(l)||!l.hostBoot||!l.joinBoot||l.host!=(e.tag==Probe)){
            Refuse(now,"authority or room",e);return false;
        }
        if(l.host){
            if(!supported||!l.Fresh(now)||!e.start||e.serial)return false;
            std::unique_lock guard(lock,std::try_to_lock);if(!guard)return false;
            Bind(l);guestTick=(std::max)(guestTick,e.start);return true;
        }
        if(!e.serial)return false;
        if(!First(e)){Refuse(now,"repeat serial",e);return true;}
        if(!supported||!l.Fresh(now)||!e.Valid()){
            Refuse(now,"capability, link or payload",e);return false;
        }
        if(!e.Timely(now)){Refuse(now,"expired or missing guest clock",e);return false;}
        std::unique_lock guard(lock,std::try_to_lock);if(!guard){Refuse(now,"receive busy",e);return false;}
        Bind(l);
        if(!Push(e,now))return false;
        journal.Add({now,"received","authenticated",e});return true;
    }
    template<class Ready> bool Take(const nr_enemy::Link& l,Id now,Event& e,Ready ready){
        if(l.host||!l.Fresh(now))return false;
        std::unique_lock guard(lock,std::try_to_lock);if(!guard)return false;
        Bind(l);
        for(auto& q:queue)if(q.at&&now>=q.due&&now>=q.at+80){
            if(!q.e.Timely(now)){Refuse(now,"expired before placement",q.e);q={};continue;}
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
inline bool (*allowDirect)(const void*){};
// Match opposite origins one-for-one. Two close stock bursts are distinct.
struct Recent {
    struct Entry {Event e{};Id at{};bool mirrored{};};
    std::array<Entry,64> rows{};unsigned next{};
    static bool Active(const Entry& r,Id now){
        return r.at&&now>=r.at&&now-r.at<=(r.mirrored?(std::max)(1500u,r.e.duration):1500u);
    }
    bool Matched(const Event& e,Id now,bool mirrored){
        for(auto& r:rows)if(r.at&&r.mirrored!=mirrored&&r.e.host==e.host&&r.e.guest==e.guest&&
            r.e.run==e.run&&r.e.room==e.room&&r.e.type==e.type&&(!r.e.owner||!e.owner||r.e.owner==e.owner)&&
            Active(r,now)&&r.e.Origin().Distance(e.Origin())<.9f){r={};return true;}
        return false;
    }
    bool Add(Event e,Id now,bool mirrored){
        for(unsigned i=0;i<rows.size();++i){
            auto& r=rows[next++%rows.size()];
            if(!r.at||(now>=r.at&&!Active(r,now))){r={e,now,mirrored};return true;}
        }
        return false;
    }
};
}
