#pragma once
#include "lib/method6/enemy/runner_combat.hpp"
#include "voice_rows.hpp"
#include <windows.h>
#include <initializer_list>
#include <ostream>
#include <iomanip>
#include <sstream>
#include <vector>

namespace standalone::speech {
using U=std::uint64_t;
using nr_runner::Sid;
inline constexpr U Grabbed=Sid("buddy-grabbed-by-enemy"),Help=Sid("buddy-grabbed-need-help"),
    Desperate=Sid("buddy-grabbed-desperate"),Save=Sid("player-saves-buddy"),Running=Sid("buddy-running-to-save-player");
inline unsigned Stage(U event){
    if(event==Grabbed)return 1;
    if(event==Help)return 7; // Ambiguous until the actual loop is identified.
    if(event==Desperate)return 3;
    if(event==Save)return 5;
    return event==Running?6:0;
}
inline constexpr const char* stages[]{"hold","grab","first help","desperate","late help","save","AI approach","help unknown"};
struct Key {
    U hostBoot{},guestBoot{},scope{},run{},encounter{},grab{},attempt{},request{},episode{};
    unsigned stage{};
    bool host{},victimHost{};
};
struct Field {const char* name;U value;};
struct Record {
    Key key{};
    U serial{},frame{},tick{},qpc{};
    const char* event{};
    const char* reason{};
    std::array<Field,13> fields{};
};
inline void (*soloRecord)(const Record&){};
// Playback uses this state. The trace option only controls the saved file.
inline std::atomic<bool> enabled{true},ready{},recordFile{};
inline std::atomic<U> frame{},drops{},overwrites{},written{},saveErrors{},readErrors{},ambiguous{},evicted{};
inline std::atomic<unsigned> failedSite{};
inline std::atomic_flag busy{};
inline Key context{};
struct Submission {Key key;std::array<U,7> args;};
inline thread_local const Submission* submitted{};

// The two players keep their seats even when their actors or controllers
// change. A stop must survive a busy trace and a missing struggle sample.
struct RescueQuiet {
    std::array<std::atomic<U>,2> until{};
    // A late callback can signal only the script ticket for the hold it matched.
    struct Watch {
        std::atomic<U> room{},token{},spawner{},host{},guest{},part{},ticket{};
        template<class Grab> void Follow(U scope,const Grab& g){
            ++ticket;room=scope;token=g.token;spawner=g.target.spawner;host=g.target.host;guest=g.target.guest;
            part=2*g.target.occurrence+U(g.variant);++ticket;
        }
    } watch[2];
    std::array<std::atomic<U>,2> rescue{};
    template<class Grab> void Event(U scope,const Grab& g,U now,bool confirmed){
        if(!g.token)return;
        const auto seat=g.victimHost;auto& w=watch[seat];const U tag=w.ticket.load();
        if(confirmed&&w.room){
            if((tag&1)||scope!=w.room||g.token!=w.token||g.target.spawner!=w.spawner||
               g.target.host!=w.host||g.target.guest!=w.guest||2*g.target.occurrence+U(g.variant)!=w.part||tag!=w.ticket)return;
        }
        Stop(seat,now);
        if(confirmed)rescue[seat]=tag?tag:1;
    }
    void Stop(bool victimHost,U now,bool confirmed=false){
        auto& end=until[victimHost];
        const U next=now+3000;
        auto prior=end.load();
        while(prior<next&&!end.compare_exchange_weak(prior,next)){}
        if(confirmed)rescue[victimHost]=true;
    }
    // Only the idle script thread samples the link. Its connected flag can
    // change with peer freshness even when the network scope stays the same.
    U lastScope{};
    bool lastConnected{};
    void ObserveConnection(U scope,bool connected,U now){
        if(scope==lastScope&&connected==lastConnected)return;
        lastScope=scope;
        lastConnected=connected;
        // An offer can expire before the timeout. Neither seat needs a cast.
        Stop(false,now);
        Stop(true,now);
    }
    bool Allowed(bool victimHost,U now)const{return now>=until[victimHost].load();}
};
inline RescueQuiet quiet;

// Snapshot the affected seats before replacing or erasing their identities.
// The caller holds its usual lock. An empty record has no victim. A change
// alone never counts as proof that the stock struggle ended.
struct RescueSeat {
    bool host,active;
    template<class Grab> RescueSeat(const Grab& g):host(g.victimHost),active(g.token!=0){}
};
template<class Apply> decltype(auto) ChangeRescue(U now,std::initializer_list<RescueSeat> seats,Apply apply){
    for(auto seat:seats)if(seat.active)quiet.Stop(seat.host,now);
    return apply();
}

inline bool RescueStop(std::string_view event){
    return event=="mapped combo rose"||event=="mapped press before queue"||
        event=="pending rescue pose refreshed"||event=="press joined host rescue"||
        event=="press covered by existing rescue"||event=="rescue refused"||
        event=="hold ended"||event=="accepted rescue"||event=="owner released"||event=="rescue authorized"||
        event=="signed release"||event=="signed start placement"||event=="signed final placement"||
        event=="physical victim accepted host rescue"||event=="physical victim released presentation"||
        event=="physical helper presented signed rescue start"||event=="helper released presentation"||
        event=="replica applied signed rescue start"||event=="rescue approach stopped"||
        event=="owner evaluated roles"||event=="helper evaluated roles";
}
template<class Message> void ObserveRescue(U scope,const Message& m,std::string_view event,U now){
    using Step=decltype(m.step);
    if(m.step!=Step::Started&&m.step!=Step::Phase&&m.step!=Step::Released&&m.step!=Step::Cancel)return;
    if(event=="signed send"){
        // The sender repeats its last release indefinitely. Only the first
        // send of each publication is a new event. Lanes retry independently.
        struct Sent {U room{},sequence{};};
        static thread_local std::array<Sent,4> sent{};
        auto& last=sent[Lane(m.step)];
        if(last.room==scope&&last.sequence==m.sequence)return;
        last={scope,m.sequence};
    }else if(event!="signed receive"&&event!="older sequence")return;
    quiet.Event(scope,m.id.grab,now,m.step!=Step::Cancel);
}

// Stock calls and playback have no reliable grab token. The longest sampled
// English distress captions were nine words. Allow four seconds from each
// request or playback observation. The two help windows use the same event.
inline constexpr U LineWindow=4000;
inline U LineKind(U event){
    if(event==voice_rows::PlayerGrab||event==Grabbed||event==Sid("vox-event-friendly-grabbed"))return Grabbed;
    if(event==Desperate||event==Sid("vox-event-friendly-grabbed-desperate"))return Desperate;
    if(event==voice_rows::Struggle||event==Help||event==Sid("vox-event-friendly-grabbed-need-help")||
       event==Sid("vox-event-friendly-grabbed-need-help-abby"))return Help;
    return 0;
}
// The boot identifies the player occupying this seat. Connection flags,
// network scope and the other player's boot do not identify the victim.
struct Victim {
    U boot{},run{},encounter{};
    bool operator==(const Victim&)const=default;
    explicit operator bool()const{return boot&&run&&encounter;}
};
template<class Link> Victim VictimOf(const Link& link,bool host){
    return {host?link.hostBoot:link.joinBoot,link.run,link.encounter};
}
struct RecentLines {
    Victim victim{};
    // Script thread only. Ignore the previous struggle's observations, but
    // preserve stock calls that arrived in the gap before the next binding.
    U retiredThrough{};
    struct Line {U speaker{},kind{},until{};};
    std::array<Line,32> lines{};
    // A contended trace must still record a short veto without waiting.
    // A hash collision here can only skip an added line for the same kind.
    std::array<std::array<std::atomic<U>,32>,3> missed{};
    auto& Bucket(U speaker,U kind){
        return missed[kind==Grabbed?0:kind==Help?1:2][speaker%32];
    }
    void Miss(U speaker,U event,U now){
        if(const auto kind=LineKind(event);kind&&speaker)Bucket(speaker,kind)=now+LineWindow;
    }
    // Called under the trace guard. A duplicate check never consumes or
    // extends the prior evidence. Reserve our own call before entering stock.
    bool Note(U speaker,U event,U now,bool ours=false,bool reserve=true){
        const auto kind=LineKind(event);
        if(!speaker||!kind)return false;
        const U cutoff=ours&&retiredThrough?(std::max)(now,retiredThrough+LineWindow):now;
        if(ours&&Bucket(speaker,kind).load()>cutoff)return false;
        Line* free{};
        for(auto& line:lines){
            if(line.until<=cutoff){free=&line;continue;}
            if(line.speaker==speaker&&line.kind==kind){
                if(ours)return false;
                line.until=(std::max)(line.until,now+LineWindow);return true;
            }
        }
        if(!reserve)return true;
        if(!free){if(!ours)Miss(speaker,event,now);return false;}
        *free={speaker,kind,now+LineWindow};return true;
    }
    void Reset(){
        lines={};retiredThrough=0;
        for(auto& kind:missed)for(auto& tick:kind)tick=0;
    }
};
// Stock callbacks may know only the speaker name. Keep the evidence for
// both possible victims and check only the bound victim when adding a line.
struct SpeakerGuards {
    std::array<RecentLines,2> seat{};
    void Note(U speaker,U event,U now){for(auto& guard:seat)guard.Note(speaker,event,now);}
    void Miss(U speaker,U event,U now){for(auto& guard:seat)guard.Miss(speaker,event,now);}
};
inline SpeakerGuards recentLines{},playerLines{};
inline SpeakerGuards& Observations(U event){
    return event==voice_rows::PlayerGrab||event==voice_rows::Struggle?playerLines:recentLines;
}

inline U serial{},nextRequest{},nextEpisode{};
inline std::atomic<U> effortScope{};
struct AddedLine {
    U request{},speaker{},since{},process{};
    unsigned generation{};
    bool Busy(U id,U now)const{
        return request&&speaker==id&&now>=since&&now-since<3*LineWindow;
    }
    void Start(U id,U body,unsigned gen,U now){
        if(request==id&&!process){process=body;generation=gen;since=now;}
    }
    void End(U id){if(request==id)*this={};}
};
inline std::array<AddedLine,2> addedLines{};
inline std::array<Record,4096> rows{};
inline std::atomic<U> recentUntil{};
struct Guard {
    DWORD error=GetLastError();
    bool held=enabled.load(std::memory_order_relaxed)&&!busy.test_and_set(std::memory_order_acquire);
    Guard(){if(!held&&enabled.load(std::memory_order_relaxed))++drops;}
    ~Guard(){if(held)busy.clear(std::memory_order_release);SetLastError(error);}
};
inline void Emit(Key k,const char* event,std::initializer_list<Field> fields={},const char* reason=nullptr){
    LARGE_INTEGER q{};QueryPerformanceCounter(&q);
    auto& row=rows[serial%rows.size()];
    if(serial>=rows.size())++overwrites;
    row={k,++serial,frame.load(std::memory_order_relaxed),GetTickCount64(),static_cast<U>(q.QuadPart),event,reason};
    size_t n=0;
    for(auto f:fields){if(n==row.fields.size()){++drops;break;}row.fields[n++]=f;}
    if(soloRecord&&k.request&&!k.grab)soloRecord(row);
    written.store(serial,std::memory_order_release);
}
// Only the script thread produces final decisions. Keep the key until its
// next idle frame when the recorder owns the guard. Never retry playback.
inline std::atomic<U> busyDecisions{},busyResults{};
struct DecisionGuard : Guard {
    struct Missed {Key key;bool result;const char* reason;};
    static inline std::array<Missed,8> pending{};
    static inline unsigned count{};
    explicit DecisionGuard(Key k,bool result=false,const char* reason=nullptr){
        if(held){
            for(unsigned i=0;i<count;++i){
                const auto& m=pending[i];
                Emit(m.key,m.result?"voice queue":"silent rescue",{},m.reason?m.reason:"speech guard busy");
            }
            count=0;
        }else if(enabled&&k.stage){
            ++(result?busyResults:busyDecisions);
            if(count<pending.size())pending[count++]={k,result,reason};
        }
    }
    static void Retry(){if(count)DecisionGuard retry(Key{});}
};
inline void Skip(Key k,const char* reason){
    DecisionGuard guard(k,false,reason);
    if(guard.held)Emit(k,"silent rescue",{},reason);
}
struct Hold {
    Key key{};
    U attacker{},victim{},helper{},last{},age{},flags{},known{},generation{},action{};
    std::array<U,4> samples{};
    bool closed{};
};
inline std::array<Hold,16> holds{};
inline U nextHold{};
inline Hold& NewHold(Key k,U attacker,U victim,U now){
    auto& h=holds[nextHold++%holds.size()];
    if(h.last&&!h.closed&&now-h.last<30000)++evicted;
    if(!k.grab)k.episode=++nextEpisode;
    h={k,attacker,victim,0,now};
    return h;
}
inline Hold* Find(U grab,U victim,U attacker,U now){
    Hold* best{};
    for(auto& h:holds){
        if(!h.last||h.key.scope!=context.scope||now-h.last>30000)continue;
        if(grab?h.key.grab!=grab:(!victim||h.victim!=victim||(attacker&&h.attacker!=attacker)))continue;
        if(!best||best->last<h.last)best=&h;
    }
    return best;
}
template<class Link> void Context(const Link& link,U scope){
    effortScope.store(scope);
    Guard lock;if(!lock.held)return;
    if(context.scope!=scope||context.hostBoot!=link.hostBoot||context.guestBoot!=link.joinBoot||
       context.run!=link.run||context.encounter!=link.encounter){
        holds={};addedLines={};recentUntil=0;
    }
    for(bool host:{false,true}){
        const auto victim=VictimOf(link,host);
        for(auto* group:{&recentLines,&playerLines}){
            auto& lines=group->seat[host];
            if(victim&&lines.victim!=victim){lines.Reset();lines.victim=victim;}
        }
    }
    context={link.hostBoot,link.joinBoot,scope,link.run,link.encounter};
    context.host=link.host;
}
template<class Grab,class Cast> void Bind(const Grab& g,const Cast& c,U episode,U actionGeneration){
    Guard lock;if(!lock.held)return;
    const auto now=GetTickCount64();
    auto* h=Find(g.token,0,0,now);
    const auto a=c.Ids();const auto b=c.Gens();
    if(h&&!h->closed&&h->key.victimHost==g.victimHost&&h->victim==a[1]&&h->attacker==a[2]&&h->generation==b[1]&&h->helper==a[0]){
        h->last=now;return;
    }
    auto k=context;k.grab=g.token;k.victimHost=g.victimHost;k.episode=episode;
    auto& v=NewHold(k,a[2],a[1],now);v.helper=a[0];v.generation=b[1];v.action=actionGeneration;
    Emit(k,"bound hold",{{"attacker",a[2]},{"attackerGen",b[2]},{"victim",a[1]},{"victimGen",b[1]},
        {"helper",a[0]},{"helperGen",b[0]},{"victimPhysical",k.host==g.victimHost},{"actionGen",actionGeneration},
        {"spawner",g.target.spawner},{"occurrence",g.target.occurrence},{"hostLife",g.target.host},{"guestLife",g.target.guest}});
}
template<class Attempt> void Milestone(const char* name,U scope,const Attempt& id,U value,const char* reason){
    const std::string_view what(name);
    if(RescueStop(what))quiet.Event(scope,id.grab,GetTickCount64(),
        what=="accepted rescue"||what=="owner released"||what=="rescue authorized"||
        what=="signed release"||what=="physical victim accepted host rescue");
    if(!id.grab.token)return;
    Guard lock;if(!lock.held)return;
    auto k=context;k.scope=scope;k.grab=id.grab.token;k.victimHost=id.grab.victimHost;
    auto* h=Find(k.grab,0,0,GetTickCount64());
    if(what=="accepted rescue"||what=="rescue authorized"||what=="signed release")k.attempt=id.press;
    if(h&&h->key.scope==scope&&h->key.victimHost==k.victimHost){
        if(what=="accepted rescue"||what=="rescue authorized"||what=="physical helper presented signed rescue start")
            h->key.attempt=id.press;
        if(what=="hold ended"||what=="owner released"||what=="helper released presentation")h->closed=true;
        k=h->key;
    }
    Emit(k,name,{{"press",id.press},{"value",value}},reason);
}
template<class Link,class Message> void Packet(const Link& l,U scope,const Message& m,const char* event,U age){
    ObserveRescue(scope,m,event,GetTickCount64());
    Guard lock;if(!lock.held)return;
    Key k{l.hostBoot,l.joinBoot,scope,l.run,l.encounter,m.id.grab.token};k.host=l.host;k.victimHost=m.id.grab.victimHost;
    const auto step=static_cast<unsigned>(m.step);
    if(step>=5&&step<=7)k.attempt=m.id.press;
    Emit(k,event,{{"sequence",m.sequence},{"step",step},{"press",m.id.press},{"ageMs",age},
        {"hostDecision",m.hostDecision},{"spawner",m.id.grab.target.spawner},{"occurrence",m.id.grab.target.occurrence}});
}
inline void Counts(std::ostream& o){
    o<<"\"enabled\":"<<enabled.load()<<",\"ready\":"<<ready.load()<<",\"failedSite\":"<<failedSite.load()
     <<",\"total\":"<<written.load()<<",\"dropped\":"<<drops.load()<<",\"overwritten\":"<<overwrites.load()
     <<",\"readErrors\":"<<readErrors.load()<<",\"ambiguous\":"<<ambiguous.load()<<",\"evicted\":"<<evicted.load()
     <<",\"busyDecisions\":"<<busyDecisions.load()<<",\"busyResults\":"<<busyResults.load()
     <<",\"saveErrors\":"<<saveErrors.load();
}
// Only the existing report writer allocates, formats or writes to disk.
// Copy one short page per try so readers never hold the producer gate across I/O.
inline std::string Snapshot(){
    const U end=written.load(std::memory_order_acquire),first=end>rows.size()?end-rows.size():0;
    std::vector<Record> copy(static_cast<size_t>(end-first));
    for(U i=first;i<end;){
        if(busy.test_and_set(std::memory_order_acquire))return {};
        const U last=(std::min)(i+32,end);
        for(;i<last;++i)copy[i-first]=rows[i%rows.size()];
        busy.clear(std::memory_order_release);
    }
    LARGE_INTEGER freq{};QueryPerformanceFrequency(&freq);
    std::ostringstream o;o<<"{\"rescueSpeech\":{";Counts(o);
    o<<",\"through\":"<<end<<",\"qpcFrequency\":"<<freq.QuadPart<<",\"events\":[";
    U expected=first;
    for(const auto& r:copy){
        if(r.serial!=++expected)return {};
        const auto& k=r.key;
        if(expected!=first+1)o<<',';
        o<<"{\"n\":"<<r.serial<<",\"event\":"<<std::quoted(r.event)<<",\"frame\":"<<r.frame<<",\"ms\":"<<r.tick
         <<",\"qpc\":"<<r.qpc<<",\"hostBoot\":"<<k.hostBoot<<",\"guestBoot\":"<<k.guestBoot<<",\"host\":"<<k.host
         <<",\"run\":"<<k.run<<",\"encounter\":"<<k.encounter<<",\"scope\":"<<k.scope<<",\"grab\":"<<k.grab
         <<",\"victimHost\":"<<k.victimHost<<",\"episode\":"<<k.episode<<",\"acceptedAttempt\":"<<k.attempt
         <<",\"requestId\":"<<k.request<<",\"stage\":\""<<stages[k.stage]<<'"';
        if(r.reason)o<<",\"reason\":"<<std::quoted(r.reason);
        for(const auto& f:r.fields)if(f.name)o<<",\""<<f.name<<"\":"<<f.value;
        o<<'}';
    }
    o<<"]}}";return o.str();
}
// Called on the script thread, after the cast, stage and exit gates.
struct Direct {
    U body{},generation{},component{},listener{},listenerComponent{},listenerVoice{},listenerGeneration{},seed{};
    voice_rows::Choice line{};
    U entry{},watch{};
    const char* defer{};
};
enum class Verdict {Waiting,Accepted,Refused,Retry,Lost};
void DrainFailed();
Verdict EffortVerdict(const Direct&,U scope,U now);
bool SelectDirect(Direct& d,const Key& key);
bool SubmitDirect(Direct& d,Key key,bool physical,const char* (*refusal)(const Key&,bool&));
bool Prepare(U image);
void Loop(U frameAddress,U code,unsigned pc);
}
