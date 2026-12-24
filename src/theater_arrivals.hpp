#pragma once
#include "boss_entry.hpp"
#include <algorithm>
#include <cstring>
#include <span>
#include <vector>

namespace standalone::theater {
using boss_infected::Id;
using boss_infected::ScriptId;
using encounter_start::Sid;
constexpr Id Open=Sid("nr-theater-open"),Before=Sid("nr-theater-before"),Append=Sid("nr-theater-append");
constexpr Id Pending=Sid("nr-theater-pending");
constexpr Id Sources[]{boss_rooms::theater[1].source,boss_rooms::theater[2].source,boss_rooms::theater[3].source};
constexpr unsigned Source(Id s){for(unsigned i=0;i<3;++i)if(Sources[i]==s)return i;return 3;}
constexpr Id Types[]{Sid("infected-runner"),Sid("infected-stalker"),Sid("infected-clicker")};
constexpr unsigned Opening=4,Originals=6,Limit=24,MaxRows=Limit-Opening;
static_assert(Limit*2<=boss_infected::Snapshot{}.rows.size());
constexpr unsigned Budget(unsigned factor,unsigned successes,unsigned extras,unsigned free){
    if(factor<2||factor>8||successes>=Originals||extras>=MaxRows-Originals)return 0;
    // Hold back the remaining originals, plus a second census slot for each life.
    const unsigned requested=(factor-1)*(successes<Opening?2u:1u);
    const unsigned reserve=Originals-1-successes;
    return (std::min)({requested,MaxRows-Originals-extras,free>reserve?free-reserve:0u});
}
struct Room {
    Id host{},guest{},run{},encounter{};
    bool operator==(const Room&)const=default;
    explicit operator bool()const{return host&&guest&&host!=guest&&run&&encounter;}
};
struct Request {
    Id source{};
    unsigned phase{},index{},copy{};
    bool operator==(const Request&)const=default;
    bool Valid()const{return phase>=1&&phase<=2&&index<3&&Source(source)<3&&copy<=MaxRows-Originals;}
};
struct Row {
    Request request{};
    unsigned ordinal{},extras{};
    Id id{};
    bool operator==(const Row&)const=default;
    bool Valid()const{return request.Valid()&&ordinal<MaxRows&&request.copy<=extras&&extras<=MaxRows-Originals&&
                             id==ScriptId(request.source,static_cast<std::uint16_t>(ordinal));}
};
struct Ticket {
    Id scope{};Row row{};
    explicit operator bool()const{return scope!=0;}
    bool operator==(const Ticket&)const=default;
};
enum class Witness {Missing,Live,Terminal};
enum Choice : unsigned {Skip,Construct,Wait};
struct Proof {
    unsigned ordinal{},free{};
    Witness peer{};
    bool current{},existing{};
};
struct Receipt {
    Ticket ticket{};
    Id count{},marker{},id{},type{};
    unsigned generation{};
    float x{},y{},z{};
    bool registered{},appended{};
};
struct Plan {
    std::array<Row,MaxRows> rows{};
    unsigned count{};
    const Row* Find(Request request)const{
        for(unsigned i=0;i<count;++i)if(rows[i].request==request)return &rows[i];
        return nullptr;
    }
    bool Push(Row row){
        if(!row.Valid()||count>=rows.size()||Find(row.request))return false;
        auto r=row.request;
        if(r.copy){
            --r.copy;const auto* prev=Find(r);
            if(!prev||prev->extras!=row.extras)return false;
        }
        unsigned n{};
        for(unsigned i=0;i<count;++i){
            const auto& p=rows[i];
            if(p.request.source==r.source)++n;
            if(p.request.phase==r.phase&&p.request.index==r.index&&p.request.source!=r.source)return false;
        }
        if(row.ordinal!=n)return false;
        rows[count++]=row;return true;
    }
};
// The sender repeats its complete, append-only prefix. Each entry commits
// one actual append. Announcing a range alone never authorizes a guest birth.
constexpr unsigned Header=56,Stride=20,Mac=32;
struct Update {
    Room room{};bool host{};Id serial{};unsigned factor{};Plan plan{};
};
template<class Signer> std::vector<std::uint8_t> Encode(const Signer& signer,const Update& u){
    std::vector<std::uint8_t> b{'T','H','R','1'};
    auto put=[&](Id v,unsigned n){for(unsigned i=0;i<n;++i)b.push_back(static_cast<std::uint8_t>(v>>(i*8)));};
    put(u.host,1);put(u.factor,1);put(u.plan.count,2);
    for(Id v:{u.room.host,u.room.guest,u.room.run,u.room.encounter,boss_infected::Theater,u.serial})put(v,8);
    for(unsigned i=0;i<u.plan.count;++i){
        const auto& row=u.plan.rows[i];const auto& r=row.request;
        put(r.source,8);put(row.id,8);put((r.phase-1)*4+r.index,1);put(r.copy,1);put(row.ordinal,1);put(row.extras,1);
    }
    const auto mac=signer.ExtensionMac(b);b.insert(b.end(),mac.begin(),mac.end());return b;
}
inline bool Marker(std::span<const std::uint8_t> b){return b.size()>=4&&!std::memcmp(b.data(),"THR1",4);}
template<class Signer> bool Decode(const Signer& signer,std::span<const std::uint8_t> b,Update& result){
    if(!Marker(b)||b.size()<Header+Mac||b[4]>1||b[5]<2||b[5]>8||b[6]>MaxRows||b[7]||
       (!b[4]&&b[6])||b.size()!=Header+Stride*b[6]+Mac)return false;
    const auto mac=signer.ExtensionMac(b.first(b.size()-Mac));unsigned diff{};
    for(unsigned i=0;i<Mac;++i)diff|=mac[i]^b[b.size()-Mac+i];
    if(diff)return false;
    unsigned at=8;
    auto word=[&]{Id v{};for(unsigned i=0;i<8;++i)v|=Id{b[at++]}<<(i*8);return v;};
    Update u{};u.room={word(),word(),word(),word()};u.host=b[4]!=0;u.factor=b[5];
    if(!u.room||word()!=boss_infected::Theater||!(u.serial=word()))return false;
    for(unsigned i=0;i<b[6];++i){
        Row row{};auto& r=row.request;r.source=word();row.id=word();
        r.phase=1u+b[at]/4;r.index=b[at++]%4;r.copy=b[at++];row.ordinal=b[at++];row.extras=b[at++];
        if(row.extras>2*(u.factor-1)||!u.plan.Push(row))return false;
    }
    result=u;return true;
}
struct State {
    Room room{};Id scope{},lastSent{},serial{},seen{},peerAt{},until{},attempt{};
    Id firstPeer{},firstAccepted{},firstMember{};
    const char* firstReply{"none"};
    Request member{};
    bool host{},closed{};
    unsigned factor{},successes{},extras{},reserved{},capped{},refused{},timeouts{};
    Plan committed{},local{};
    std::array<Ticket,3> armed{};
    std::array<bool,3> quarantined{};
    std::array<Id,2> waitAt{};
    std::array<Receipt,MaxRows> records{};
    unsigned recorded{};
    bool Agreed(Id now)const{return scope&&room&&!closed&&factor>=2&&factor<=8&&now&&now<until;}
    bool Ready(Id now)const{return Agreed(now)&&peerAt&&now>=peerAt&&now-peerAt<1800;}
    bool Receive(const Update& u,Id now){
        if(!Agreed(now)||u.room!=room||u.host==host||u.factor!=factor||u.serial<=seen)return false;
        if(!host){
            if(u.plan.count<committed.count)return false;
            for(unsigned i=0;i<committed.count;++i)if(u.plan.rows[i]!=committed.rows[i])return false;
            committed=u.plan;
        }
        seen=u.serial;peerAt=now;return true;
    }
    void Stop(unsigned source){
        ++refused;quarantined[source]=true;armed[source]={};
    }
    Choice Prepare(Id token,Request r,Proof p,Id now){
        const auto fallback=r.copy?Skip:Construct;
        if(!r.Valid()||!token||token!=scope)return fallback;
        if(!firstMember){firstMember=now;member=r;}
        const auto i=Source(r.source);
        if(quarantined[i])return fallback;
        auto& waiting=waitAt[r.phase-1];
        auto wait=[&]{
            if(!waiting)waiting=now;
            if(now>=waiting&&now-waiting<2500)return Wait;
            ++timeouts;Stop(i);waiting=0;return fallback;
        };
        if(!Ready(now)||!p.current){Stop(i);return fallback;}
        if(local.Find(r))return Skip;
        if(armed[i])return wait();
        Row row{r,p.ordinal,0,ScriptId(r.source,static_cast<std::uint16_t>(p.ordinal))};
        if(!host){
            const auto* decision=committed.Find(r);
            if(!decision||decision->ordinal>p.ordinal)return wait();
            if(decision->ordinal!=p.ordinal||decision->id!=row.id){Stop(i);return fallback;}
            row=*decision;
            if(r.copy&&p.peer==Witness::Terminal){Stop(i);return Skip;}
            if(r.copy&&p.peer!=Witness::Live)return wait();
        }else if(r.copy){
            auto parent=r;parent.copy=0;
            const auto* original=local.Find(parent);
            if(!original||original->extras<r.copy){Stop(i);return Skip;}
            row.extras=original->extras;
        }
        if(r.copy&&(p.existing||p.free<=Originals-successes)){Stop(i);return Skip;}
        if(p.ordinal>=MaxRows){Stop(i);return fallback;}
        waiting=0;armed[i]={token,row};return Construct;
    }
    bool Allowed(Ticket ticket,Proof p,Id now)const{
        const auto& r=ticket.row.request;
        return ticket&&r.Valid()&&armed[Source(r.source)]==ticket&&ticket.scope==scope&&Ready(now)&&
            p.current&&!p.existing&&p.ordinal==ticket.row.ordinal&&
            (!r.copy||(p.free>Originals-successes&&(host||p.peer==Witness::Live)));
    }
    void Constructed(Receipt receipt){
        if(!receipt.ticket||receipt.ticket.scope!=scope||recorded>=records.size())return;
        records[recorded++]=receipt;
    }
    bool Finish(Id token,Request request,Id id,bool appended,unsigned free,Id now){
        if(!request.Valid()||!token||token!=scope)return false;
        const auto i=Source(request.source);const auto ticket=armed[i];
        if(!ticket||ticket.row.request!=request)return false;
        armed[i]={};
        Receipt* rec{};
        for(unsigned n=0;n<recorded;++n)if(records[n].ticket==ticket)rec=&records[n];
        if(rec)rec->appended=appended;
        if(!Ready(now)||!appended||!rec||!rec->registered||!rec->generation||rec->id!=id||
           rec->type!=Types[i]||id!=ticket.row.id){Stop(i);return false;}
        auto row=ticket.row;
        if(!request.copy){
            if(host){
                row.extras=Budget(factor,successes,reserved,free);
                if(row.extras<(factor-1)*(successes<Opening?2u:1u))++capped;
                reserved+=row.extras;
            }
            ++successes;
        }else ++extras;
        if(!local.Push(row)){Stop(i);return false;}
        if(host)committed=local;
        return request.copy<row.extras;
    }
};
class Channel {
    mutable std::mutex lock_;
    State state_{};
    struct Opening {
        boss_setup::Key key{};
        Id first{},phase{},scope{},peerAt{},at{};
        bool match{};
        const char* firstDecision{"none"};
        const char* decision{"none"};
        bool stock{},started{};
    };
    Opening opening_{};
public:
    // Never turn a slow first handshake into a permanent closure. Only
    // already agreed, active 2x+ attempts can yield a frame here.
    Id Open(boss_setup::Key key,Room room,Id scope,bool host,Id phase,Id now,
            boss_setup::Choice choice,bool current,bool closed){
        std::lock_guard guard(lock_);
        auto& o=opening_;
        const auto& s=state_;
        const bool match=key&&key.sub==boss_infected::Theater&&choice.sub==key.sub&&
            key.host==room.host&&key.guest==room.guest&&key.start==room.run;
        const bool bound=room&&scope&&s.scope==scope&&s.room==room&&s.host==host&&s.attempt==key.attempt;
        const bool first=!o.first||o.key!=key;
        if(first)o={key,now,phase,scope,bound?s.peerAt:0,now,match};
        const auto finish=[&](const char* reason,Id result){
            if(first)o.firstDecision=reason;
            o.at=now;o.decision=reason;return result;
        };
        if(o.stock)return 0;
        if(!match)return finish("room mismatch",0);
        if(!choice.agreed||choice.count<=1)return finish("stock",0);
        if(closed||(bound&&s.closed))return finish("closed",0);
        const bool wait=phase==o.phase&&now>=o.first&&now-o.first<600;
        if((o.started||wait)&&bound&&current&&s.factor==choice.count&&s.Ready(now)){
            o.started=true;
            return finish("peer agreed",scope);
        }
        if(!wait||o.started){
            o.stock=true;
            return finish("stock after missed agreement",0);
        }
        return finish(!bound||!current?"waiting for room":"waiting for peer",Pending);
    }
    void Link(Room room,Id scope,bool host,unsigned factor,Id until,bool closed,Id attempt=0){
        std::lock_guard guard(lock_);auto& s=state_;
        if(!room||!scope){s.until=0;return;}
        const boss_setup::Key key{room.host,room.guest,room.run,attempt,boss_infected::Theater};
        if(opening_.key!=key)opening_={};
        // A transient reconnect cannot restart the same producer at ordinal zero.
        if(s.room==room&&s.host==host&&s.attempt==attempt&&s.scope!=scope&&
           (s.closed||opening_.started||s.recorded)){
            s.closed=true;s.until=0;return;
        }
        if(s.room!=room||s.scope!=scope||s.host!=host||s.attempt!=attempt){
            s={};s.room=room;s.scope=scope;s.host=host;s.factor=factor;s.attempt=attempt;
        }
        if(closed||s.factor!=factor)s.closed=true;
        s.until=until;
    }
    template<class F> auto With(F f){std::lock_guard guard(lock_);return f(state_);}
    template<class Signer,class Send> void SendDue(const Signer& signer,Id now,Send send){
        Update u{};
        {
            std::lock_guard guard(lock_);auto& s=state_;
            if(!s.Agreed(now)||(s.lastSent&&now-s.lastSent<125))return;
            s.lastSent=now;u={s.room,s.host,++s.serial,s.factor,s.host?s.committed:Plan{}};
        }
        send(Encode(signer,u));
    }
    template<class Signer> bool Receive(const Signer& signer,std::span<const std::uint8_t> bytes,Id now){
        if(!Marker(bytes))return false;
        Update u{};
        const bool valid=Decode(signer,bytes,u);
        std::lock_guard guard(lock_);
        auto& s=state_;
        const bool accepted=valid&&s.Receive(u,now);
        if(!s.firstPeer){
            s.firstPeer=now;
            s.firstReply=!valid?"invalid packet":u.room!=s.room?"room mismatch":u.host==s.host?"wrong seat":
                u.factor!=s.factor?"factor mismatch":!s.Agreed(now)?"not open":accepted?"accepted":"stale or divergent plan";
        }
        if(accepted&&!s.firstAccepted)s.firstAccepted=now;
        return true;
    }
    void Json(std::ostream& out)const{
        State s;Opening o;
        {std::lock_guard guard(lock_);s=state_;o=opening_;}
        out<<",\"theaterArrivals\":{\"scope\":"<<s.scope<<",\"factor\":"<<s.factor<<",\"peerTick\":"<<s.peerAt
           <<",\"attempt\":"<<s.attempt<<",\"closed\":"<<s.closed<<",\"sent\":"<<s.serial
           <<",\"firstPeerTick\":"<<s.firstPeer<<",\"firstPeerDecision\":\""<<s.firstReply
           <<"\",\"firstAccepted\":"<<s.firstAccepted<<",\"firstRequest\":";
        if(!o.first)out<<"null";
        else out<<"{\"tick\":"<<o.first<<",\"phase\":"<<o.phase<<",\"scope\":"<<o.scope
                <<",\"start\":"<<o.key.start<<",\"attempt\":"<<o.key.attempt<<",\"roomMatch\":"<<o.match
                <<",\"peerTick\":"<<o.peerAt<<",\"decision\":\""<<o.firstDecision<<"\",\"lastTick\":"<<o.at
                <<",\"lastDecision\":\""<<o.decision<<"\"}";
        out<<",\"firstMemberTick\":"<<s.firstMember<<",\"firstSource\":"<<s.member.source
           <<",\"originals\":"<<s.successes<<",\"extras\":"<<s.extras<<",\"caps\":"<<s.capped
           <<",\"refused\":"<<s.refused<<",\"timeouts\":"<<s.timeouts<<",\"rows\":[";
        for(unsigned i=0;i<s.recorded;++i){
            const auto& e=s.records[i];const auto& r=e.ticket.row;
            if(i)out<<',';
            out<<"{\"phase\":"<<r.request.phase<<",\"index\":"<<r.request.index<<",\"copy\":"<<r.request.copy
               <<",\"source\":"<<r.request.source<<",\"ordinal\":"<<r.ordinal<<",\"argc\":"<<e.count
               <<",\"marker\":"<<e.marker<<",\"id\":"<<e.id<<",\"generation\":"<<e.generation
               <<",\"descriptor\":"<<e.type<<",\"position\":["<<e.x<<","<<e.y<<","<<e.z
               <<"],\"registered\":"<<e.registered<<",\"appended\":"<<e.appended<<"}";
        }
        out<<"]}";
    }
};
inline Channel arrivals;
inline std::atomic<bool> installed{};
}
