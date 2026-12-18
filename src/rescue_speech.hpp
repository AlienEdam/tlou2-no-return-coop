#pragma once
#include "lib/method6/enemy/runner_combat.hpp"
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
    std::array<Field,12> fields{};
};
inline std::atomic<bool> enabled{true},ready{};
inline std::atomic<U> frame{},drops{},overwrites{},written{},saveErrors{},readErrors{},ambiguous{},evicted{};
inline std::atomic<unsigned> failedSite{};
inline std::atomic_flag busy{};
inline Key context{};
struct Submission {Key key;std::array<U,7> args;};
inline thread_local const Submission* submitted{};

// Tap only the authenticated host stream at the existing packet observer.
// One current offer. Phase, start and release can silence it, never prove a save.
template<class Message> struct HostCues {
    std::atomic_flag writing{};
    std::array<std::atomic<U>,2> missedStop{};
    U scope{},latest{},closed{};
    Message offer{};
    decltype(Message{}.id.grab) stopped{};
    void Observe(U room,const Message& m,U now,U age){
        using Step=decltype(m.step);
        const bool stop=m.step==Step::Started||m.step==Step::Phase||m.step==Step::Released;
        if(!room||!m.hostDecision||(!stop&&(m.step!=Step::Offer||!m.hostHold)))return;
        if(writing.test_and_set(std::memory_order_acquire)){
            if(stop)missedStop[m.id.grab.victimHost]=m.id.grab.token;
            return;
        }
        if(room>scope){scope=room;latest=closed=0;offer={};stopped={};missedStop[0]=missedStop[1]=0;}
        if(room==scope){
            if(stop){
                if(m.sequence>closed){closed=m.sequence;stopped=m.id.grab;}
                if(offer.id.grab==m.id.grab)offer={};
            }else if(m.sequence>latest&&m.sequence>closed&&m.id.grab!=stopped){
                latest=m.sequence;offer=m;offer.received=now;offer.age=static_cast<unsigned>((std::min<U>)(age,UINT32_MAX));
            }
        }
        writing.clear(std::memory_order_release);
    }
    Message Read(U room,U now,U limit){
        Message m{};
        if(writing.test_and_set(std::memory_order_acquire))return m;
        if(scope==room&&offer.sequence>closed&&offer.Fresh(now,limit)&&
           missedStop[offer.id.grab.victimHost]!=offer.id.grab.token)m=offer;
        writing.clear(std::memory_order_release);
        return m;
    }
};
template<class Message> inline HostCues<Message> cues;

// A missed stock request has no reliable grab identity. Veto that stage
// for this encounter, including both help windows if the loop is unknown.
inline std::atomic<unsigned> uncertainStock{};
inline void MissedStock(unsigned stage){
    if(stage==7)uncertainStock.fetch_or((1u<<2)|(1u<<4));
    else if(stage>=1&&stage<=4)uncertainStock.fetch_or(1u<<stage);
}
struct StockRequests {
    struct Call {U scope{},token{},speaker{};unsigned stage{};bool victimHost{};};
    std::array<Call,32> calls{};
    unsigned next{};
    void Note(const Key& k,U speaker,U listener){
        if(!k.scope||!speaker||listener||!((k.stage>=1&&k.stage<=4)||k.stage==7))return;
        auto& row=calls[next++%calls.size()];
        if(row.scope==k.scope)MissedStock(row.stage);
        row={k.scope,k.grab,speaker,k.stage,k.victimHost};
    }
    // Bind at the first local observation, independently of negotiation.
    // A later offer can never move a bound request to a different grab.
    void Bind(U room,U token,bool victimHost,U victim){
        for(auto& call:calls){
            if(call.scope!=room||call.speaker!=victim||call.token)continue;
            call.token=token;call.victimHost=victimHost;
        }
    }
    unsigned Take(U room,U token,bool victimHost,U victim,float elapsed){
        unsigned mask=uncertainStock.load();
        for(auto& call:calls){
            if(call.scope!=room||call.speaker!=victim)continue;
            if(call.token&&(call.token!=token||call.victimHost!=victimHost))continue;
            // Without a stock loop label, the desperate threshold separates
            // the two help windows, even just before late help comes due.
            const auto stage=call.stage==7?(elapsed>=11.5f?4u:2u):call.stage;
            mask|=1u<<stage;
            // An unresolved request can veto a call but cannot be spent.
            if(call.token)call={};
        }
        return mask;
    }
};
inline StockRequests stock{};

inline U serial{},nextRequest{},nextEpisode{};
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
    written.store(serial,std::memory_order_release);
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
    Guard lock;if(!lock.held)return;
    if(context.scope!=scope||context.hostBoot!=link.hostBoot||context.guestBoot!=link.joinBoot||
       context.run!=link.run||context.encounter!=link.encounter){
        holds={};recentUntil=0;stock={};uncertainStock=0;
    }
    context={link.hostBoot,link.joinBoot,scope,link.run,link.encounter};
    context.host=link.host;
}
template<class Grab,class Cast> void Bind(const Grab& g,const Cast& c,U episode,U actionGeneration){
    Guard lock;if(!lock.held)return;
    const auto now=GetTickCount64();
    auto* h=Find(g.token,0,0,now);
    const auto a=c.Ids();const auto b=c.Gens();
    stock.Bind(context.scope,g.token,g.victimHost,a[1]);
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
    if(!id.grab.token)return;
    Guard lock;if(!lock.held)return;
    auto k=context;k.scope=scope;k.grab=id.grab.token;k.victimHost=id.grab.victimHost;
    auto* h=Find(k.grab,0,0,GetTickCount64());
    const std::string_view what(name);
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
    if(m.hostDecision&&std::string_view(event)==(l.host?"signed send":"signed receive"))
        cues<Message>.Observe(scope,m,GetTickCount64(),age);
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
bool Prepare(U image);
void Loop(U frameAddress,U code,unsigned pc);
}
