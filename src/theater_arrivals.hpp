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
// Next asks the script for this original's following copy. Spend stays in C++.
enum Choice : unsigned {Skip,Construct,Wait,Next,Spend};
struct Proof {
    unsigned ordinal{},free{};
    Witness peer{};
    bool current{},existing{},busy{};
};
struct Receipt {
    Ticket ticket{};
    Id count{},marker{},id{},type{};
    unsigned generation{};
    float x{},y{},z{};
    bool registered{},appended{},retry{};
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
// Both thresholds travel in every signed update. A completed first track
// can still have receipts in flight when the other track asks to start.
enum class Path : unsigned char {Ready,Committed,Repeat,Stock};
using Paths=std::array<Path,2>;
inline void Stock(Paths& paths,unsigned track){
    // Once an original has bypassed the plan, later source ordinals cannot
    // be inferred from that plan. Keep the earlier prefix for its own track.
    for(;track<paths.size();++track)paths[track]=Path::Stock;
}
struct Update {
    Room room{};bool host{};Id serial{};unsigned factor{};Plan plan{};Paths path{};
    // A stop can race a constructor. Until the host settles that ticket,
    // absence from the prefix is not a final answer for this threshold.
    unsigned pending{};
};
template<class Signer> std::vector<std::uint8_t> Encode(const Signer& signer,const Update& u){
    std::vector<std::uint8_t> b{'T','H','R','4'};
    auto put=[&](Id v,unsigned n){for(unsigned i=0;i<n;++i)b.push_back(static_cast<std::uint8_t>(v>>(i*8)));};
    put(u.host,1);put(u.factor,1);put(u.plan.count,1);
    put(unsigned(u.path[0])|(unsigned(u.path[1])<<2)|(u.pending<<4),1);
    for(Id v:{u.room.host,u.room.guest,u.room.run,u.room.encounter,boss_infected::Theater,u.serial})put(v,8);
    for(unsigned i=0;i<u.plan.count;++i){
        const auto& row=u.plan.rows[i];const auto& r=row.request;
        put(r.source,8);put(row.id,8);put((r.phase-1)*4+r.index,1);put(r.copy,1);put(row.ordinal,1);put(row.extras,1);
    }
    const auto mac=signer.ExtensionMac(b);b.insert(b.end(),mac.begin(),mac.end());return b;
}
inline bool Marker(std::span<const std::uint8_t> b){return b.size()>=4&&!std::memcmp(b.data(),"THR4",4);}
template<class Signer> bool Decode(const Signer& signer,std::span<const std::uint8_t> b,Update& result){
    if(!Marker(b)||b.size()<Header+Mac||b[4]>1||b[5]<2||b[5]>8||b[6]>MaxRows||b[7]>63||
       (!b[4]&&b[6])||b.size()!=Header+Stride*b[6]+Mac)return false;
    const auto mac=signer.ExtensionMac(b.first(b.size()-Mac));unsigned diff{};
    for(unsigned i=0;i<Mac;++i)diff|=mac[i]^b[b.size()-Mac+i];
    if(diff)return false;
    unsigned at=8;
    auto word=[&]{Id v{};for(unsigned i=0;i<8;++i)v|=Id{b[at++]}<<(i*8);return v;};
    Update u{};u.room={word(),word(),word(),word()};u.host=b[4]!=0;u.factor=b[5];
    u.path={Path(b[7]&3),Path((b[7]>>2)&3)};u.pending=b[7]>>4;
    for(unsigned i=0;i<u.path.size();++i)
        if((u.pending&(1u<<i))&&(!u.host||u.path[i]!=Path::Stock))return false;
    for(auto path:u.path)if(path==(u.host?Path::Committed:Path::Repeat))return false;
    if(u.path[0]==Path::Stock&&u.path[1]!=Path::Stock)return false;
    if(!u.room||word()!=boss_infected::Theater||!(u.serial=word()))return false;
    for(unsigned i=0;i<b[6];++i){
        Row row{};auto& r=row.request;r.source=word();row.id=word();
        r.phase=1u+b[at]/4;r.index=b[at++]%4;r.copy=b[at++];row.ordinal=b[at++];row.extras=b[at++];
        if(row.extras>2*(u.factor-1)||!u.plan.Push(row)||u.path[r.phase-1]==Path::Ready)return false;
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
    Paths peer{};
    unsigned stoppedFrom{2},pending{};
    Plan committed{};
    std::array<Proof,3> members{};
    bool Agreed(Id now)const{return scope&&room&&!closed&&factor>=2&&factor<=8&&now&&now<until;}
    bool Fresh(Id now)const{return Agreed(now)&&peerAt&&now>=peerAt&&now-peerAt<1800;}
    bool Stopped(unsigned track)const{return closed||track>=stoppedFrom||peer[track]==Path::Stock;}
    bool Final(unsigned track)const{return peer[track]==Path::Stock&&!(pending&(1u<<track));}
    bool Receive(const Update& u,Id now){
        if(!scope||closed||u.room!=room||u.host==host||u.factor!=factor||u.serial<=seen||
           (host&&!Agreed(now)&&u.path[1]!=Path::Stock))return false;
        for(unsigned i=0;i<peer.size();++i)
            if(peer[i]!=Path::Ready&&u.path[i]!=peer[i]&&u.path[i]!=Path::Stock)return false;
        if(!host){
            if(u.plan.count<committed.count)return false;
            for(unsigned i=0;i<committed.count;++i)if(u.plan.rows[i]!=committed.rows[i])return false;
            for(unsigned i=0;i<peer.size();++i)if(Final(i)&&(u.pending&(1u<<i)))return false;
            for(unsigned i=committed.count;i<u.plan.count;++i)if(Final(u.plan.rows[i].request.phase-1))return false;
            committed=u.plan;pending=u.pending;
        }
        peer=u.path;seen=u.serial;peerAt=now;return true;
    }
};
struct State : Peer {
    Id firstMember{};
    Request member{};
    Paths path{};
    // A guest's promise to copy this track survives its request to stop.
    std::array<bool,2> promised{};
    // This source made an original without its signed row, so its own later
    // numbers no longer match the plan. The other sources still follow it.
    std::array<bool,3> unlisted{};
    unsigned successes{},extras{},reserved{},capped{},refused{},timeouts{},spent{},abandoned{};
    Plan local{};
    std::array<Ticket,3> armed{};
    // One unanswered request per threshold. Only polled time counts toward
    // giving up, so a paused script does not lose its place on return.
    struct Pause {Request request{};Id since{},last{},polled{};bool expired{};};
    std::array<Pause,2> waits{};
    static constexpr Id FollowMs=8000,PatienceMs=2500;
    std::array<Receipt,MaxRows> records{};
    unsigned recorded{};
    bool Ready(unsigned phase,Id now)const{
        if(phase<1||phase>2||!Fresh(now))return false;
        const auto t=phase-1;
        return !Stopped(t)&&path[t]==(host?Path::Repeat:Path::Committed)&&peer[t]==(host?Path::Committed:Path::Repeat);
    }
    void Stop(Request r){
        ++refused;
        Stock(path,r.phase-1);
    }
    bool Following(unsigned t)const{return !host&&!closed&&promised[t];}
    bool Needs(unsigned t)const{
        if(!Following(t))return false;
        if(!Final(t))return true;
        for(unsigned i=0;i<committed.count;++i){
            const auto& r=committed.rows[i].request;
            if(r.phase==t+1&&r.copy&&!local.Find(r))return true;
        }
        return false;
    }
    Choice Hold(Request r,Id now){
        const unsigned t=r.phase-1;
        const auto fallback=r.copy?Skip:Construct;
        auto& w=waits[t];
        if(!w.since||w.request!=r||now<w.last)w={r,now,now,0,false};
        w.polled+=(std::min)(now-w.last,Id{34});w.last=now;
        if(now-w.since<PatienceMs)return Wait;
        if(path[t]!=Path::Stock){++timeouts;Stop(r);}
        if(!Following(t)||(!committed.Find(r)&&Final(t)))return fallback;
        // After one full wait, any further silent request gets a short one.
        if(!w.expired&&w.polled<(abandoned?PatienceMs:FollowMs))return Wait;
        if(!w.expired){w.expired=true;++abandoned;}
        // Give up this body only. Every other announced copy keeps its turn.
        if(committed.Find(r))return r.copy?Spend:Construct;
        // No list yet. Release this one enemy. The list can still arrive in
        // time for every other source, so the promise to follow it stands.
        unlisted[Source(r.source)]=true;
        return fallback;
    }
    // A committed copy without a body still owns its number. Use it up, or
    // the next original from this source would wait for it forever.
    template<class Use> Choice SpendCopy(Request r,Id now,Use use){
        const auto* decision=committed.Find(r);
        if(!decision||!use(*decision)){
            const auto again=Hold(r,now);
            return again==Spend?Skip:again;
        }
        const auto row=*decision;const unsigned t=r.phase-1;
        waits[t]={};++spent;
        if(!local.Push(row)||r.copy>=row.extras)return Skip;
        ++r.copy;
        return !Final(t)||committed.Find(r)?Next:Skip;
    }
    Choice Prepare(Id token,Request r,Proof p,Id now){
        const auto fallback=r.copy?Skip:Construct;
        if(!r.Valid()||!token||token!=scope)return fallback;
        if(!firstMember){firstMember=now;member=r;}
        const auto i=Source(r.source);
        const unsigned t=r.phase-1;
        if(local.Find(r))return Skip;
        const auto* decision=host?nullptr:committed.Find(r);
        if(Stopped(t)||!Fresh(now))Stock(path,t);
        // Only the host can close the list. Our own stop asks it to stop
        // adding rows. It says nothing about rows already on their way.
        const bool follow=Following(t)&&(decision||!Final(t));
        if(path[t]==Path::Stock&&!follow)return fallback;
        auto wait=[&]{return Hold(r,now);};
        if(!host&&!decision&&(follow||path[t]==Path::Committed))return wait();
        if(!follow&&!Ready(r.phase,now)){Stop(r);return fallback;}
        unsigned used{};
        for(unsigned n=0;n<local.count;++n)if(local.rows[n].request.source==r.source)++used;
        if(p.busy)return Wait;
        if(!p.current||p.ordinal<used||armed[i])return wait();
        Row row{r,p.ordinal,0,ScriptId(r.source,static_cast<std::uint16_t>(p.ordinal))};
        if(!host){
            if(unlisted[i]&&decision&&decision->ordinal>p.ordinal)return fallback;
            if(!decision||decision->ordinal>p.ordinal)return wait();
            if(decision->ordinal!=p.ordinal||decision->id!=row.id){Stop(r);return fallback;}
            row=*decision;
            if(r.copy){
                if(p.peer==Witness::Terminal)return Spend;
                // Free slots read as zero until all four opening infected
                // are matched. That can be a frame away, so it is a wait too.
                if(p.peer!=Witness::Live||p.existing||p.free<=Originals-successes)return wait();
            }
        }else if(r.copy){
            auto parent=r;parent.copy=0;
            const auto* original=local.Find(parent);
            if(!original||original->extras<r.copy){Stop(r);return Skip;}
            row.extras=original->extras;
        }
        if(r.copy&&(p.existing||p.free<=Originals-successes)){Stop(r);return Skip;}
        if(p.ordinal>=MaxRows){Stop(r);return fallback;}
        waits[t]={};armed[i]={token,row};return Construct;
    }
    bool Allowed(Ticket ticket,Proof p,Id now)const{
        const auto& r=ticket.row.request;
        if(!ticket||!r.Valid()||armed[Source(r.source)]!=ticket||ticket.scope!=scope||closed)return false;
        const auto* row=host?nullptr:committed.Find(r);
        return (host?Ready(r.phase,now):row&&*row==ticket.row&&(Following(r.phase-1)||Ready(r.phase,now)))&&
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
        if(!ticket||ticket.row.request!=request){
            if(!local.Find(request)&&path[request.phase-1]!=Path::Stock)Stop(request);
            return false;
        }
        armed[i]={};
        Receipt* rec{};
        for(unsigned n=0;n<recorded;++n)if(records[n].ticket==ticket)rec=&records[n];
        if(rec)rec->appended=appended;
        // Permission governs starting the constructor. Once it returned and
        // the VM appended that exact body, a later veto cannot undo it.
        const auto t=request.phase-1;
        if(!Ready(request.phase,now))Stock(path,t);
        if(!appended||!rec||!rec->registered||!rec->generation||rec->id!=id||
           rec->type!=Types[i]||id!=ticket.row.id){Stop(request);return false;}
        auto row=ticket.row;
        if(!request.copy&&host&&path[t]==Path::Repeat)row.extras=Budget(factor,successes,reserved,free);
        if(!local.Push(row)){Stop(request);return false;}
        if(!request.copy){
            if(host){
                if(row.extras<(factor-1)*(successes<Opening?2u:1u))++capped;
                reserved+=row.extras;
            }
            ++successes;
        }else ++extras;
        if(host)committed=local;
        if(request.copy>=row.extras)return false;
        if(host)return path[t]==Path::Repeat;
        ++request.copy;
        return !Final(t)||committed.Find(request);
    }
};
class Channel {
    struct Opening {
        Id first{},scope{},peerAt{},at{};
        bool match{};
        const char* firstDecision{"none"};
        const char* decision{"none"};
        bool started{},finished{};
    };
    struct Report {
        boss_setup::Key key{};
        std::array<Opening,2> openings{};
        State state{};
        // The two tracks can use the same stalker or clicker source.
        // An unnumbered second-wave original must not take an earlier
        // copy's occurrence while that copy is still in flight.
        bool EarlierArrivals(unsigned track)const{
            const auto& first=openings[0];
            return track==1&&!state.closed&&!first.finished&&first.scope==state.scope&&
                (state.host?first.started:state.Needs(0));
        }
    };
    // The worker and the VM publish in opposite directions. Neither
    // waits for the other. Only the worker touches wire_.
    Peer wire_{};
    MotionSnapshot<Peer> incoming_;
    Paths advertised_{};
    unsigned advertisedPending_{};
    // The complete host list survives a change of enemy scope. A guest
    // which already holds part of it can only accept the same list or more.
    Plan sealed_{};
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
            if(p.room!=s.room||p.scope!=s.scope||p.attempt!=s.attempt||p.host!=s.host){
                const auto paths=s.path; // a decision can precede the worker's first Link
                s={};s.path=paths;
            }
            static_cast<Peer&>(s)=p;
            if(s.host)s.committed=s.local;
        }else s.until=0;
        const Id result=change(s,local_);
        for(unsigned i=0;i<3;++i)if(prior[i]!=s.armed[i])tickets_[i].Store(s.armed[i]);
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
    // Only this track's guest callback can promise to follow its host.
    // A heartbeat or permission from the other track is insufficient.
    Id Open(boss_setup::Key key,Id scope,Id phase,Id now,boss_setup::Choice choice,bool current,bool closed){
        if(!key||key.sub!=boss_infected::Theater||choice.sub!=key.sub||!choice.agreed||choice.count<=1||
           phase<1||phase>2)return 0;
        return Edit(Pending,[&](State& s,Report& view)->Id{
            if(view.key!=key){view.key=key;view.openings={};s.path={};s.promised={};}
            const unsigned t=static_cast<unsigned>(phase-1);
            auto& o=view.openings[t];
            auto& path=s.path[t];
            const bool match=Key(s)==key;
            const bool bound=match&&scope&&s.scope==scope&&s.room;
            const bool first=!o.first;
            if(first)o={now,scope,bound?s.peerAt:0,now,bound};
            auto finish=[&](const char* why,Id result){
                if(first)o.firstDecision=why;
                o.at=now;o.decision=why;return result;
            };
            auto stock=[&](const char* why){
                Stock(s.path,t);
                if(!closed&&bound&&o.scope==scope&&!o.started&&s.Needs(t)){
                    o.started=true;
                    return finish("finish signed arrivals",o.scope);
                }
                if(!closed&&bound&&!o.started&&view.EarlierArrivals(t))
                    return finish("waiting for earlier arrivals",Pending);
                if(!o.started)o.finished=true;
                return finish(why,0);
            };
            if(path==Path::Stock)return stock("stock");
            if(closed||(match&&s.Stopped(t)))return stock("closed or peer stock");
            const bool ready=bound&&current&&s.factor==choice.count&&s.Fresh(now);
            const bool waiting=now>=o.first&&now-o.first<600;
            if(path!=Path::Ready&&(!ready||o.scope!=scope))return stock("lost proof");
            if(o.started)return scope;
            if(path==Path::Ready){
                if(!waiting)return stock("stock after missed agreement");
                if(!ready)return finish(!bound||!current?"waiting for room":"waiting for peer",Pending);
                if(s.host){
                    if(s.peer[t]!=Path::Committed)return finish("waiting for guest commitment",Pending);
                    path=Path::Repeat;
                }else{path=Path::Committed;s.promised[t]=true;}
                o.scope=scope;
            }
            // After promising to follow, the guest may no longer time
            // out to the original helper on its own. At the deadline the
            // private helper still waits for each signed host append.
            if(path==Path::Committed&&s.peer[t]!=Path::Repeat&&waiting)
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
            advertised_={};advertisedPending_=0;sealed_={};
        }else if(s.scope!=scope){
            if(advertised_!=Paths{}||s.peer!=Paths{})s.closed=true;
            s.scope=scope;
        }
        if(closed||s.factor!=factor)s.closed=true;
        s.until=until;s.birthToken=birthToken;s.members=members;
        incoming_.Store(s);
    }
    bool Requested()const{
        const auto data=outgoing_.Load();
        if(data.key!=Key(wire_))return false;
        for(unsigned i=0;i<2;++i)
            if(data.openings[i].first&&!data.openings[i].finished&&
               (data.state.Following(i)||(data.state.path[i]!=Path::Stock&&!wire_.Stopped(i))))return true;
        return false;
    }
    template<class Signer,class Send> void SendDue(const Signer& signer,Id now,Send send){
        auto& s=wire_;
        Report view{};
        const auto stamp=outgoing_.Read(view);
        if(!stamp&&outgoing_.stamp.load())return;
        if(!s.room||s.factor<2||s.factor>8)return;
        auto path=view.key==Key(s)?view.state.path:Paths{};
        for(unsigned i=0;i<2;++i){
            const auto& o=view.openings[i];
            const bool active=path[i]==Path::Repeat||path[i]==Path::Committed;
            // A script may be between callbacks when its lease expires.
            // Publish a permanent veto before sending another promise.
            if(active&&(o.scope!=s.scope||view.state.room!=s.room||
               (!o.finished&&!s.Fresh(now))||(path[i]==Path::Repeat&&s.peer[i]!=Path::Committed)))
                Stock(path,i);
            if(s.Stopped(i)||path[i]==Path::Stock){
                Stock(path,i);
                if(i<s.stoppedFrom){s.stoppedFrom=i;incoming_.Store(s);}
                break;
            }
        }
        // Publish the veto before sealing the list. Any constructor which
        // passed its final check before that publication must already have
        // published its ticket. Retry a racing VM edit on the next pass.
        if(stamp!=outgoing_.stamp.load())return;
        const bool same=s.host&&view.key==Key(s)&&view.state.room==s.room&&view.state.attempt==s.attempt;
        if(same&&view.state.local.count>sealed_.count)sealed_=view.state.local;
        const bool own=same&&view.state.scope==s.scope;
        unsigned pending{};
        if(own)for(const auto& ticket:view.state.armed)if(ticket){
            const unsigned t=ticket.row.request.phase-1;
            if(path[t]==Path::Stock)pending|=1u<<t;
        }
        if((path[1]!=Path::Stock&&!s.Agreed(now))||
           (s.lastSent&&advertised_==path&&advertisedPending_==pending&&now-s.lastSent<125))return;
        s.lastSent=now;advertised_=path;advertisedPending_=pending;
        send(Encode(signer,{s.room,s.host,++s.serial,s.factor,sealed_,path,pending}));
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
    // Use takes the next local number away from its source without a body.
    struct Uncounted {bool operator()(const State&,const Row&)const{return true;}};
    template<class Current,class Use=Uncounted>
    Id Member(Id token,Request r,Id now,bool before,Id id,Current current,Use use={}){
        return Edit(before?Id{Wait}:Pending,[&](State& s,Report& view)->Id{
            const auto i=Source(r.source);
            if(r.phase<1||r.phase>2||!token||view.key!=Key(s))
                return before&&!r.copy?1:0;
            const unsigned t=r.phase-1;
            auto& o=view.openings[t];
            if(!o.started||o.scope!=token)return before&&!r.copy?1:0;
            if(!r.Valid()){s.Stop(r);return before&&!r.copy?1:0;}
            if(s.scope!=token||s.Stopped(t))Stock(s.path,t);
            auto p=s.members[i];
            const bool live=s.scope==token&&!s.closed&&current(s);
            if(before){
                if(!live){
                    if(s.path[t]!=Path::Stock)s.Stop(r);
                    if(r.copy&&r.index==2)o.finished=true;
                    return r.copy?Skip:Construct;
                }
                auto action=s.Prepare(token,r,p,now);
                if(action==Spend)action=s.SpendCopy(r,now,[&](const Row& row){return use(s,row);});
                if(action==Construct&&!r.copy&&s.armed[i].row.request!=r&&view.EarlierArrivals(t))return Wait;
                if(action==Skip&&r.index==2)o.finished=true;
                return action;
            }
            Receipt rec{};
            if(receipts_[i].stamp.load()&&!receipts_[i].Read(rec))return Pending;
            if(s.armed[i]&&rec.ticket==s.armed[i]&&rec.ticket.row.request==r){
                if(rec.retry&&!id){
                    s.armed[i]={};
                    receipts_[i].Store({});
                    return Wait;
                }
                s.Constructed(rec);
            }
            // Account for the constructor if the worker has not seen it yet.
            if(s.armed[i]&&p.ordinal<=s.armed[i].row.ordinal&&p.free)--p.free;
            const bool more=s.Finish(token,r,id,id!=0,p.free,now);
            if(!more&&r.index==2)o.finished=true;
            return more;
        });
    }
    void Constructed(Receipt r){
        const auto i=Source(r.ticket.row.request.source);
        if(i<3)receipts_[i].Store(r);
    }
    // A veto can arrive after Before and before the synchronous constructor.
    // Recheck the latest worker publication without waiting for another VM edit.
    Choice Validate(Ticket ticket,Proof proof,Id now,Room room,bool host,Id attempt,Id& birthToken)const{
        Peer p{};
        Report report{};
        const auto stamp=incoming_.Read(p);
        const auto sent=outgoing_.Read(report);
        if(proof.busy||!stamp||!sent||incoming_.stamp.load()!=stamp||outgoing_.stamp.load()!=sent)return Wait;
        if(p.scope!=ticket.scope||p.room!=room||p.host!=host||p.attempt!=attempt)return Skip;
        auto& s=report.state;
        if(s.scope!=p.scope||s.room!=room||s.attempt!=attempt||s.host!=host||s.birthToken!=p.birthToken)return Skip;
        static_cast<Peer&>(s)=p;birthToken=p.birthToken;
        if(s.Allowed(ticket,proof,now))return Construct;
        // The host's copy can die or drop out after the reservation. Return
        // to Prepare, which waits for it or uses up its number.
        const auto& r=ticket.row.request;
        return proof.current&&r.copy&&s.Following(r.phase-1)?Wait:Skip;
    }
    bool Constructor(Ticket ticket,Choice choice){
        if(choice==Construct)return true;
        Receipt r{ticket};r.retry=choice==Wait;
        Constructed(r);
        return false;
    }
    State Snapshot()const{return outgoing_.Load().state;}
    Ticket TicketFor(unsigned type)const{return tickets_[type].Load();}
    void Json(std::ostream& out)const{
        auto report=outgoing_.Load();
        auto& s=report.state;
        Peer p{};
        if(incoming_.Read(p)){
            if(Key(p)!=report.key)report={};
            static_cast<Peer&>(s)=p;
            for(unsigned i=0;i<2;++i)if(s.Stopped(i))Stock(s.path,i);
        }
        out<<",\"theaterArrivals\":{\"scope\":"<<s.scope<<",\"factor\":"<<s.factor<<",\"peerTick\":"<<s.peerAt
           <<",\"path\":"<<unsigned(s.path[0])<<",\"peerPath\":"<<unsigned(s.peer[0])
           <<",\"secondPath\":"<<unsigned(s.path[1])<<",\"secondPeerPath\":"<<unsigned(s.peer[1])
           <<",\"attempt\":"<<s.attempt<<",\"closed\":"<<s.closed<<",\"sent\":"<<s.serial
           <<",\"firstPeerTick\":"<<s.firstPeer<<",\"firstPeerDecision\":\""<<s.firstReply
           <<"\",\"firstAccepted\":"<<s.firstAccepted;
        for(unsigned i=0;i<2;++i){
            const auto& o=report.openings[i];
            out<<(i?",\"secondRequest\":":",\"firstRequest\":");
            if(!o.first)out<<"null";
            else out<<"{\"tick\":"<<o.first<<",\"phase\":"<<i+1<<",\"scope\":"<<o.scope
                    <<",\"start\":"<<report.key.start<<",\"attempt\":"<<report.key.attempt<<",\"roomMatch\":"<<o.match
                    <<",\"peerTick\":"<<o.peerAt<<",\"decision\":\""<<o.firstDecision<<"\",\"lastTick\":"<<o.at
                    <<",\"lastDecision\":\""<<o.decision<<"\"}";
        }
        out<<",\"firstMemberTick\":"<<s.firstMember<<",\"firstSource\":"<<s.member.source
           <<",\"originals\":"<<s.successes<<",\"extras\":"<<s.extras<<",\"caps\":"<<s.capped
           <<",\"refused\":"<<s.refused<<",\"timeouts\":"<<s.timeouts
           <<",\"spent\":"<<s.spent<<",\"abandoned\":"<<s.abandoned<<",\"rows\":[";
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
