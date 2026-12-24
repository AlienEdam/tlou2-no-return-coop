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
// Ready only advertises support. A guest commitment is irrevocable until
// the host selects stock. Only a committed guest can receive a repeat plan.
enum class Path : unsigned char {Ready,Committed,Repeat,Stock};
struct Update {
    Room room{};bool host{};Id serial{};unsigned factor{};Plan plan{};Path path{};
};
template<class Signer> std::vector<std::uint8_t> Encode(const Signer& signer,const Update& u){
    std::vector<std::uint8_t> b{'T','H','R','2'};
    auto put=[&](Id v,unsigned n){for(unsigned i=0;i<n;++i)b.push_back(static_cast<std::uint8_t>(v>>(i*8)));};
    put(u.host,1);put(u.factor,1);put(u.plan.count,1);put(static_cast<unsigned>(u.path),1);
    for(Id v:{u.room.host,u.room.guest,u.room.run,u.room.encounter,boss_infected::Theater,u.serial})put(v,8);
    for(unsigned i=0;i<u.plan.count;++i){
        const auto& row=u.plan.rows[i];const auto& r=row.request;
        put(r.source,8);put(row.id,8);put((r.phase-1)*4+r.index,1);put(r.copy,1);put(row.ordinal,1);put(row.extras,1);
    }
    const auto mac=signer.ExtensionMac(b);b.insert(b.end(),mac.begin(),mac.end());return b;
}
inline bool Marker(std::span<const std::uint8_t> b){return b.size()>=4&&!std::memcmp(b.data(),"THR2",4);}
template<class Signer> bool Decode(const Signer& signer,std::span<const std::uint8_t> b,Update& result){
    if(!Marker(b)||b.size()<Header+Mac||b[4]>1||b[5]<2||b[5]>8||b[6]>MaxRows||b[7]>unsigned(Path::Stock)||
       (b[4]?b[7]==unsigned(Path::Committed):b[7]==unsigned(Path::Repeat))||
       (b[6]&&b[7]!=unsigned(Path::Repeat))||
       (!b[4]&&b[6])||b.size()!=Header+Stride*b[6]+Mac)return false;
    const auto mac=signer.ExtensionMac(b.first(b.size()-Mac));unsigned diff{};
    for(unsigned i=0;i<Mac;++i)diff|=mac[i]^b[b.size()-Mac+i];
    if(diff)return false;
    unsigned at=8;
    auto word=[&]{Id v{};for(unsigned i=0;i<8;++i)v|=Id{b[at++]}<<(i*8);return v;};
    Update u{};u.room={word(),word(),word(),word()};u.host=b[4]!=0;u.factor=b[5];u.path=Path(b[7]);
    if(!u.room||word()!=boss_infected::Theater||!(u.serial=word()))return false;
    for(unsigned i=0;i<b[6];++i){
        Row row{};auto& r=row.request;r.source=word();row.id=word();
        r.phase=1u+b[at]/4;r.index=b[at++]%4;r.copy=b[at++];row.ordinal=b[at++];row.extras=b[at++];
        if(row.extras>2*(u.factor-1)||!u.plan.Push(row))return false;
    }
    result=u;return true;
}
// A single worker writes this snapshot. The two local attempt numbers
// differ. The boots, signed start and encounter identify the wire room.
struct Peer {
    Room room{};Id scope{},lastSent{},serial{},seen{},peerAt{},until{},attempt{};
    Id firstPeer{},firstAccepted{},birthToken{};
    const char* firstReply{"none"};
    bool host{},closed{};
    unsigned factor{};
    Path peer{};
    Plan committed{};
    std::array<Proof,3> members{};
    bool Agreed(Id now)const{return scope&&room&&!closed&&factor>=2&&factor<=8&&now&&now<until;}
    bool Fresh(Id now)const{return Agreed(now)&&peerAt&&now>=peerAt&&now-peerAt<1800;}
    bool Receive(const Update& u,Id now){
        if(!scope||closed||u.room!=room||u.host==host||u.factor!=factor||u.serial<=seen||
           (!Agreed(now)&&u.path!=Path::Stock))return false;
        // Do not let reordered readiness erase a terminal verdict. In
        // particular, a delayed commitment cannot reopen a stock attempt.
        if(peer!=Path::Ready&&u.path!=peer&&u.path!=Path::Stock)return false;
        if(!host&&u.path!=Path::Stock){
            if(u.plan.count<committed.count)return false;
            for(unsigned i=0;i<committed.count;++i)if(u.plan.rows[i]!=committed.rows[i])return false;
            committed=u.plan;
        }
        peer=u.path;seen=u.serial;peerAt=now;return true;
    }
};
struct State : Peer {
    Id firstMember{};
    Request member{};
    Path path{};
    unsigned successes{},extras{},reserved{},capped{},refused{},timeouts{};
    Plan local{};
    std::array<Ticket,3> armed{};
    std::array<bool,3> quarantined{};
    std::array<Id,2> waitAt{};
    std::array<Receipt,MaxRows> records{};
    unsigned recorded{};
    bool Ready(Id now)const{
        return Fresh(now)&&(host?(path==Path::Repeat&&peer==Path::Committed):
            (path==Path::Committed&&peer==Path::Repeat));
    }
    void Stop(unsigned source){
        ++refused;quarantined[source]=true;armed[source]={};
    }
    Choice Prepare(Id token,Request r,Proof p,Id now){
        const auto fallback=r.copy?Skip:Construct;
        if(!r.Valid()||!token||token!=scope)return fallback;
        if(!firstMember){firstMember=now;member=r;}
        const auto i=Source(r.source);
        // The host can choose stock while the committed guest is already
        // in the private helper. Before the first append its originals
        // still use the normal roster, with no poisoned source ordinals.
        if(!local.count&&(peer==Path::Stock||path==Path::Stock))return fallback;
        if(quarantined[i])return fallback;
        auto& waiting=waitAt[r.phase-1];
        auto wait=[&]{
            if(!waiting)waiting=now;
            if(now>=waiting&&now-waiting<2500)return Wait;
            ++timeouts;Stop(i);waiting=0;return fallback;
        };
        if(!host&&path==Path::Committed&&peer==Path::Ready&&Agreed(now))return wait();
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
    struct Opening {
        boss_setup::Key key{};
        Id first{},phase{},scope{},peerAt{},at{};
        bool match{};
        const char* firstDecision{"none"};
        const char* decision{"none"};
        Path path{};
        bool started{};
    };
    struct Report {Opening opening{};State state{};};
    // The worker and the VM publish in opposite directions. Neither
    // waits for the other. Only the worker touches wire_.
    Peer wire_{};
    MotionSnapshot<Peer> incoming_;
    Path advertised_{};
    MotionSnapshot<Report> outgoing_;
    Report local_{};
    std::atomic_flag editing_{};
    // The synchronous constructor returns before the VM append. Keep
    // its result separate from competing VM tracks and network updates.
    std::array<MotionSnapshot<Receipt>,3> receipts_{};
    std::array<MotionSnapshot<Ticket>,3> tickets_{};
    static boss_setup::Key Key(const Peer& p){
        return {p.room.host,p.room.guest,p.room.run,p.attempt,boss_infected::Theater};
    }
    template<class F> Id Edit(Id busy,F change){
        if(editing_.test_and_set())return busy;
        Peer p{};
        if(incoming_.stamp.load()&&!incoming_.Read(p)){
            editing_.clear();return busy;
        }
        auto& s=local_.state;
        const auto prior=s.armed;
        if(p.room){
            if(p.room!=s.room||p.scope!=s.scope||p.attempt!=s.attempt||p.host!=s.host)s={};
            static_cast<Peer&>(s)=p;
            if(s.host)s.committed=s.local;
        }else s.until=0;
        const Id result=change(s,local_.opening);
        for(unsigned i=0;i<3;++i)if(prior[i]!=s.armed[i])tickets_[i].Store(s.armed[i]);
        s.path=local_.opening.path;
        outgoing_.Store(local_);
        editing_.clear();
        return result;
    }
public:
    template<class Matches>
    Id ScriptOpen(bool paired,const boss_setup::Entry& entry,Id attempt,Id scope,Id phase,Id now,bool active,Matches matches){
        if(!paired)return 0;
        boss_setup::Start start{};
        if(!entry.Read(start))return Pending;
        const auto& key=start.key;
        if(!key||key.sub!=boss_infected::Theater||key.attempt!=attempt)return 0;
        return Open(key,scope,phase,now,start.choice,active,!matches(key));
    }
    // Ready is never permission. Only an actual guest callback can
    // commit to following this host's plan before its first deadline.
    Id Open(boss_setup::Key key,Id scope,Id phase,Id now,boss_setup::Choice choice,bool current,bool closed){
        if(!key||key.sub!=boss_infected::Theater||choice.sub!=key.sub||!choice.agreed||choice.count<=1)return 0;
        return Edit(Pending,[&](State& s,Opening& o)->Id{
            const bool match=Key(s)==key;
            const bool bound=match&&scope&&s.scope==scope&&s.room;
            const bool first=!o.first||o.key!=key;
            if(first)o={key,now,phase,scope,bound?s.peerAt:0,now,true};
            auto finish=[&](const char* why,Id result){
                if(first)o.firstDecision=why;
                o.at=now;o.decision=why;return result;
            };
            auto stock=[&](const char* why){
                o.path=Path::Stock;
                return finish(why,0);
            };
            if(o.path==Path::Stock)return 0;
            if(closed||(match&&(s.closed||s.peer==Path::Stock)))return stock("closed or peer stock");
            const bool ready=bound&&current&&s.factor==choice.count&&s.Fresh(now);
            const bool waiting=now>=o.first&&now-o.first<600;
            if(o.path!=Path::Ready&&(!bound||o.scope!=scope))return stock("scope changed");
            if(o.started)return scope;
            if(o.path==Path::Ready){
                if(!waiting)return stock("stock after missed agreement");
                if(!ready)return finish(!bound||!current?"waiting for room":"waiting for peer",Pending);
                if(s.host){
                    if(s.peer!=Path::Committed)return finish("waiting for guest commitment",Pending);
                    o.path=Path::Repeat;
                }else o.path=Path::Committed;
                o.scope=scope;
            }
            // After promising to follow, the guest may no longer time
            // out to the original helper on its own. At the deadline the
            // private helper still waits for each signed host append.
            if(o.path==Path::Committed&&(!bound||s.peer!=Path::Repeat)&&waiting)
                return finish("committed to host plan",Pending);
            o.started=true;
            return finish("peer agreed",o.scope);
        });
    }
    template<class Publish> void PublishWith(Publish publish){incoming_.StoreWith(wire_,publish);}
    void Link(Room room,Id scope,bool host,unsigned factor,Id until,bool closed,Id attempt=0,
              Id birthToken=0,std::array<Proof,3> members={}){
        auto& s=wire_;
        if(!room||!scope){
            if(s.until){s.until=0;incoming_.Store(s);}
            return;
        }
        const bool same=s.room==room&&s.host==host&&s.attempt==attempt;
        if(!same){
            s={};s.room=room;s.scope=scope;s.host=host;s.factor=factor;s.attempt=attempt;
            advertised_=Path::Ready;
        }else if(s.scope!=scope){
            if(advertised_!=Path::Ready||s.peer!=Path::Ready)s.closed=true;
            s.scope=scope;
        }
        if(closed||s.factor!=factor)s.closed=true;
        s.until=until;s.birthToken=birthToken;s.members=members;
        incoming_.Store(s);
    }
    bool Requested()const{
        const auto data=outgoing_.Load();
        return data.opening.first&&data.opening.key==Key(wire_)&&data.opening.path!=Path::Stock;
    }
    template<class Signer,class Send> void SendDue(const Signer& signer,Id now,Send send){
        auto& s=wire_;
        Report view{};
        if(outgoing_.stamp.load()&&!outgoing_.Read(view))return;
        auto path=view.opening.key==Key(s)?view.opening.path:Path::Ready;
        if((path==Path::Repeat||path==Path::Committed)&&
           (view.opening.scope!=s.scope||view.state.room!=s.room))s.closed=true;
        if(s.closed||s.peer==Path::Stock)path=Path::Stock;
        if(!s.room||s.factor<2||s.factor>8||(path!=Path::Stock&&!s.Agreed(now))||
           (s.lastSent&&advertised_==path&&now-s.lastSent<125))return;
        if(path==Path::Repeat&&(s.peer!=Path::Committed||view.state.scope!=s.scope))return;
        s.lastSent=now;advertised_=path;
        send(Encode(signer,{s.room,s.host,++s.serial,s.factor,path==Path::Repeat?view.state.local:Plan{},path}));
    }
    template<class Signer> bool Receive(const Signer& signer,std::span<const std::uint8_t> bytes,Id now){
        if(!Marker(bytes))return false;
        Update u{};
        const bool valid=Decode(signer,bytes,u);
        auto& s=wire_;
        const bool accepted=valid&&s.Receive(u,now);
        if(!s.firstPeer){
            s.firstPeer=now;
            s.firstReply=!valid?"invalid packet":u.room!=s.room?"room mismatch":u.host==s.host?"wrong seat":
                u.factor!=s.factor?"factor mismatch":!s.Agreed(now)?"not open":accepted?"accepted":"stale or divergent plan";
        }
        if(accepted&&!s.firstAccepted)s.firstAccepted=now;
        if(accepted||s.firstPeer==now)incoming_.Store(s);
        return true;
    }
    // The VM never reads the roster under its lock. A worker snapshot
    // older than our own last append is pending, not an ordinal mismatch.
    template<class Current>
    Id Member(Id token,Request r,Id now,bool before,Id id,Current current){
        return Edit(before?Id{Wait}:Pending,[&](State& s,Opening& o)->Id{
            const auto i=Source(r.source);
            if(i>=3||!r.Valid()||!token||s.scope!=token||!o.started||o.scope!=token||o.key!=Key(s))
                return before&&!r.copy?1:0;
            auto p=s.members[i];
            const bool live=current(s)&&s.Agreed(now);
            if(before){
                unsigned used{};
                for(unsigned n=0;n<s.local.count;++n)if(s.local.rows[n].request.source==r.source)++used;
                if(live&&s.peer!=Path::Stock&&(!p.current||p.ordinal<used)&&!s.quarantined[i]){
                    auto& at=s.waitAt[r.phase-1];
                    if(!at)at=now;
                    if(now>=at&&now-at<2500)return Wait;
                    ++s.timeouts;s.Stop(i);at=0;
                }
                p.current=p.current&&live;
                return s.Prepare(token,r,p,now);
            }
            const auto rec=receipts_[i].Load();
            if(s.armed[i]&&rec.ticket==s.armed[i]&&rec.ticket.row.request==r)s.Constructed(rec);
            // Account for the constructor if the worker has not seen it yet.
            if(s.armed[i]&&p.ordinal<=s.armed[i].row.ordinal&&p.free)--p.free;
            return s.Finish(token,r,id,id&&live,p.free,now);
        });
    }
    void Constructed(Receipt r){
        const auto i=Source(r.ticket.row.request.source);
        if(i<3)receipts_[i].Store(r);
    }
    bool Quarantined(Id scope,unsigned type)const{
        const auto s=Snapshot();return s.scope==scope&&s.quarantined[type];
    }
    State Snapshot()const{return outgoing_.Load().state;}
    Ticket TicketFor(unsigned type)const{return tickets_[type].Load();}
    void Json(std::ostream& out)const{
        auto report=outgoing_.Load();
        auto& s=report.state;auto& o=report.opening;
        Peer p{};
        if(incoming_.Read(p)){
            if(Key(p)!=o.key){s={};o={};}
            static_cast<Peer&>(s)=p;
        }
        out<<",\"theaterArrivals\":{\"scope\":"<<s.scope<<",\"factor\":"<<s.factor<<",\"peerTick\":"<<s.peerAt
           <<",\"path\":"<<unsigned(o.path)<<",\"peerPath\":"<<unsigned(s.peer)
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
