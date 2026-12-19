#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>

namespace standalone::wave_trace {
using Id=std::uint64_t;
struct Room {
    Id host{},guest{};
    unsigned run{},encounter{};
    bool operator==(const Room&)const=default;
};
template<class S> Room Of(const S& s){return {s.host,s.guest,s.run,s.encounter};}
enum class Event {Wait,Call,Construction,Published,Received,Binding,Repair,Draw,General,Addressed};
struct Row {
    Event event{};
    Id tick{},scope{},requested{},spawner{},hostId{},guestId{},generation{},frame{},sequence{};
    Room room{};
    unsigned occurrence{},slot{},frontier{},ordinal{},rank{};
    bool managed{},known{},point{},repair{},returned{},host{},terminal{};
    Id firstWait{},deadline{},call{},vm{};
    unsigned retries{},gateSlot{};
    const char* reason="none";
    const char* end="bypass";
};
struct Attempt {
    Row row{};
    bool guest{},waiting{};
    Attempt* previous{};
};
inline thread_local Attempt* active{};
struct Dispatch {
    Attempt attempt{};
    explicit Dispatch(Id requested){
        attempt.previous=active;active=&attempt;attempt.row.requested=requested;
    }
    ~Dispatch(){active=attempt.previous;}
};

// One immutable stream for the process. No game worker waits for another
// producer or for JSON formatting. Only the writer accesses the index.
template<unsigned Capacity=16384> class Journal {
    struct Entry {Row row{};unsigned next{};};
    std::array<Entry,Capacity> entries{};
    std::array<unsigned,4096> heads{};
    std::array<Row,128> pending{};
    std::atomic_flag busy=ATOMIC_FLAG_INIT;
    std::atomic<unsigned> count{};
    std::atomic<Id> dropped{};
    Id serial{};
    bool Enter(){
        if(!busy.test_and_set(std::memory_order_acquire))return true;
        ++dropped;return false;
    }
    void Append(const Row& r,bool first=false){
        // The draw can precede roster publication. Join it later by local
        // scope, ID and handle generation, without consulting the roster here.
        auto& head=heads[(r.scope*31+r.spawner+r.hostId+r.guestId+r.generation*17+r.occurrence*7+
                          static_cast<unsigned>(r.event))%heads.size()];
        if(first)for(auto i=head;i;i=entries[i-1].next){
            const auto& a=entries[i-1].row;
            if(a.event==r.event&&a.scope==r.scope&&a.room==r.room&&a.host==r.host&&a.spawner==r.spawner&&
               a.occurrence==r.occurrence&&a.hostId==r.hostId&&a.guestId==r.guestId&&a.generation==r.generation)return;
        }
        const auto n=count.load(std::memory_order_relaxed);
        if(n==Capacity){++dropped;return;}
        entries[n]={r,first?head:0};
        if(first)head=n+1;
        count.store(n+1,std::memory_order_release);
    }
public:
    void Lost(){++dropped;}
    void Note(const Row& r,bool first=false){
        if(!Enter())return;
        Append(r,first);busy.clear(std::memory_order_release);
    }
    void Finish(Attempt& a,bool yielded,bool failed,Id now){
        if(!a.guest||!Enter())return;
        auto r=a.row;r.tick=now;
        Row* match=nullptr;Row* free=nullptr;
        for(auto& p:pending){
            if(!p.call||p.scope!=r.scope){if(!free)free=&p;continue;}
            if(r.vm&&p.vm==r.vm&&p.requested==r.requested){match=&p;break;}
        }
        if(match){
            r.call=match->call;r.firstWait=match->firstWait;r.retries=match->retries+1;
            if(!r.deadline)r.deadline=match->deadline;
            if(!r.room.run)r.room=match->room;
            if(!r.known){r.known=match->known;r.managed=match->managed;r.ordinal=match->ordinal;}
            if(!r.gateSlot)r.gateSlot=match->gateSlot;
            if(!r.frontier)r.frontier=match->frontier;
            if(!a.waiting)r.reason=match->reason;
            if(r.slot&&std::string_view(r.end)=="ready"){
                const std::string_view why=match->reason;
                r.end=why=="look"?"look ready":why=="unreadable body"?"body ready":"birth arrived";
            }
        }else r.call=++serial;
        r.event=yielded?Event::Wait:Event::Call;
        if(failed)r.end="failed yield";
        if(yielded){
            if(!r.firstWait)r.firstWait=now;
            r.end="yield";
            if(!match||match->deadline!=r.deadline||match->gateSlot!=r.gateSlot)Append(r);
            if(match)*match=r;
            else if(free)*free=r;
            else ++dropped;
        }else{
            if(match)*match={};
            Append(r);
        }
        busy.clear(std::memory_order_release);
    }
    std::string Json()const{
        using std::to_string;
        constexpr const char* names[]{"wait","call","construction","published","received","binding","repair","draw","general","addressed"};
        const auto n=count.load(std::memory_order_acquire);
        std::string out="{\"capacity\":"+to_string(Capacity)+",\"dropped\":"+to_string(dropped.load())+",\"records\":[";
        for(unsigned i=0;i<n;++i){
            const auto& r=entries[i].row;
            if(i)out+=',';
            out+="{\"event\":\"";out+=names[static_cast<unsigned>(r.event)];out+='"';
            auto field=[&](const char* key,Id v){out+=",\"";out+=key;out+="\":";out+=to_string(v);};
            field("tick",r.tick);field("scope",r.scope);field("hostBoot",r.room.host);field("guestBoot",r.room.guest);
            field("run",r.room.run);field("encounter",r.room.encounter);field("spawner",r.spawner);
            field("occurrence",r.occurrence);field("slot",r.slot);field("hostId",r.hostId);field("guestId",r.guestId);
            field("generation",r.generation);field("host",r.host);field("frame",r.frame);field("sequence",r.sequence);
            field("point",r.point);field("terminal",r.terminal);field("bindingRank",r.rank);field("repair",r.repair);
            if(r.event==Event::Call||r.event==Event::Wait){
                field("call",r.call);field("requested",r.requested);field("ordinal",r.ordinal);
                field("managedKnown",r.known);field("managed",r.managed);field("gateSlot",r.gateSlot);
                field("frontier",r.frontier);field("firstWait",r.firstWait);field("deadline",r.deadline);
                field("retries",r.retries);field("returned",r.returned);
                out+=",\"reason\":\"";out+=r.reason;out+="\",\"end\":\"";out+=r.end;out+='"';
            }
            out+='}';
        }
        return out+"]}";
    }
};
inline Journal<> journal;
template<class B> void Choice(Row& r,const B& b){
    r.spawner=b.spawner;r.hostId=b.hostId;r.occurrence=b.occurrence;r.slot=b.slot;r.point=b.hasPoint;
}
template<class S,class B> Row Birth(Event event,const S& room,const B& b,Id tick){
    Row r{};r.event=event;r.room=Of(room);r.tick=tick;Choice(r,b);return r;
}
template<class S,class B,class Body> void Bound(const S& room,const B& b,const Body& body,Id tick,unsigned rank,bool repair){
    auto r=Birth(Event::Binding,room,b,tick);r.guestId=body.id;r.generation=body.generation;
    r.rank=rank;r.repair=repair;journal.Note(r);
}
template<class Packet> void Motion(const Packet& packet,bool addressed,bool host,Id scope,Id now){
    const auto& s=packet.sample;
    Row r{};r.event=addressed?Event::Addressed:Event::General;r.host=host;r.scope=scope;r.tick=now;
    r.room={packet.hostBoot,packet.joinBoot,packet.run,packet.encounter};
    r.spawner=s.spawner;r.occurrence=s.occurrence;r.sequence=s.sequence;
    r.hostId=s.sourceId;r.guestId=s.targetId;r.generation=s.sourceGeneration;
    journal.Note(r,true);
}
}
