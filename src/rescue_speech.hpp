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

template<class Grab,class Hold> bool Continues(const Grab& prior,const Hold& hold,const Grab& next,const Hold& h,U last,U now){
    if(!prior||prior.target!=next.target||prior.victimHost!=next.victimHost||hold.generation!=h.generation)return false;
    const bool fallback=hold.episode==prior.token||h.episode==next.token;
    return hold.episode==h.episode||(fallback&&now>=last&&now-last<=500);
}

// Tap only the authenticated host stream at the existing packet observer.
// One current offer. Phase, start and release can silence it, never prove a save.
template<class Message> struct HostCues {
    static constexpr U QuietMs=3000;
    std::atomic_flag writing{};
    struct Victim {
        U closed{},quietUntil{},current{};
        // Like DialogHistory, never evict a token and let it start over.
        std::array<U,256> muted{};
        unsigned count{};
        bool Muted(U token)const{
            for(unsigned i=0;i<count;++i)if(muted[i]==token)return true;
            return count==muted.size();
        }
        void Silence(U token){
            if(token&&!Muted(token))muted[count++]=token;
        }
        void Offer(U token,U now){
            current=token;
            // A refresh after the deadline cannot revive a silenced grab.
            if(now<quietUntil)Silence(token);
        }
    };
    std::array<Victim,2> victims{};
    U scope{},latest{},closed{};
    Message offer{};
    // token: the grab the stop names; extra: an older named grab merged into
    // this slot. offerToken/offerAt: an offer that arrived while busy, kept
    // with its original receipt time so the quiet window still applies.
    struct Stop {U room{},sequence{},at{},token{},extra{},offerToken{},offerAt{};};
    struct Slot {std::atomic_flag busy{};Stop stop{};};
    // One signed stream per seat. A spare slot lets the producer publish
    // even while the reader is draining the first slot. Never wait on it.
    std::array<std::array<Slot,2>,2> pending{};
    void Defer(bool host,Stop next){
        for(auto& slot:pending[host]){
            if(slot.busy.test_and_set(std::memory_order_acquire))continue;
            auto& old=slot.stop;
            if(next.offerToken){
                // Keep the first receipt across renewals. A different token
                // can use the spare slot without displacing that evidence.
                if(next.room>old.room)old={next.room};
                if(next.room==old.room&&old.offerToken&&old.offerToken!=next.offerToken){
                    slot.busy.clear(std::memory_order_release);
                    continue;
                }
                if(next.room==old.room&&!old.offerToken){
                    old.offerToken=next.offerToken;old.offerAt=next.offerAt;
                }
            }else if(next.room>old.room||(next.room==old.room&&next.sequence>old.sequence)){
                const U keep=next.room==old.room?(old.token==next.token?old.extra:old.token):0;
                const U offerToken=next.room==old.room?old.offerToken:0,offerAt=next.room==old.room?old.offerAt:0;
                old=next;old.extra=keep;old.offerToken=offerToken;old.offerAt=offerAt;
            }
            slot.busy.clear(std::memory_order_release);
            return;
        }
        ++drops;
    }
    void ObserveStop(unsigned seat,Stop stop){
        auto& victim=victims[seat];
        if(stop.room!=scope||stop.sequence<=victim.closed)return;
        victim.closed=stop.sequence;
        closed=(std::max)(closed,stop.sequence);
        victim.quietUntil=(std::max)(victim.quietUntil,stop.at+QuietMs);
        // An offer can arrive before a lower numbered start or release.
        victim.Silence(victim.current);
        // The grab the stop itself names stays muted even if another token
        // is current, so a later fresh offer for it cannot ask for help.
        victim.Silence(stop.token);victim.Silence(stop.extra);
    }
    bool Pending(){
        bool complete=true;
        for(unsigned seat=0;seat<2;++seat)for(auto& slot:pending[seat]){
            if(slot.busy.test_and_set(std::memory_order_acquire)){complete=false;continue;}
            if(slot.stop.room<=scope){
                if(slot.stop.sequence)ObserveStop(seat,slot.stop);
                if(slot.stop.offerToken&&slot.stop.room==scope&&slot.stop.offerAt<victims[seat].quietUntil)
                    victims[seat].Silence(slot.stop.offerToken);
                slot.stop={};
            }
            slot.busy.clear(std::memory_order_release);
        }
        return complete;
    }
    void Observe(U room,const Message& m,U now,U age){
        using Step=decltype(m.step);
        const bool stop=m.step==Step::Started||m.step==Step::Phase||m.step==Step::Released;
        if(!room||!m.hostDecision||(!stop&&(m.step!=Step::Offer||!m.hostHold)))return;
        const auto& g=m.id.grab;
        if(writing.test_and_set(std::memory_order_acquire)){
            if(stop)Defer(g.victimHost,{room,m.sequence,now,g.token});
            else Defer(g.victimHost,{room,0,0,0,0,g.token,now});
            return;
        }
        if(room>scope){scope=room;latest=closed=0;offer={};victims={};}
        if(room==scope){
            Pending();
            if(stop)ObserveStop(g.victimHost,{room,m.sequence,now,g.token});
            else if(m.sequence>latest&&m.sequence>closed){
                victims[g.victimHost].Offer(g.token,now);
                latest=m.sequence;offer=m;offer.received=now;offer.age=static_cast<unsigned>((std::min<U>)(age,UINT32_MAX));
            }
        }
        writing.clear(std::memory_order_release);
    }
    Message Read(U room,U now,U limit){
        Message m{};
        if(writing.test_and_set(std::memory_order_acquire))return m;
        const auto& g=offer.id.grab;
        const auto& victim=victims[g.victimHost];
        if(Pending()&&scope==room&&offer.sequence>closed&&offer.Fresh(now,limit)&&
           now>=victim.quietUntil&&!victim.Muted(g.token))m=offer;
        writing.clear(std::memory_order_release);
        return m;
    }
};
template<class Message> inline HostCues<Message> cues;

// Stock calls and playback have no reliable grab token. The longest sampled
// English distress captions were nine words. Allow four seconds from each
// request or playback observation. The two help windows use the same event.
inline constexpr U LineWindow=4000;
inline U LineKind(U event){
    if(event==Grabbed||event==Sid("vox-event-friendly-grabbed"))return Grabbed;
    if(event==Desperate||event==Sid("vox-event-friendly-grabbed-desperate"))return Desperate;
    if(event==Help||event==Sid("vox-event-friendly-grabbed-need-help")||
       event==Sid("vox-event-friendly-grabbed-need-help-abby"))return Help;
    return 0;
}
struct RecentLines {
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
    bool Note(U speaker,U event,U now,bool ours=false){
        const auto kind=LineKind(event);
        if(!speaker||!kind)return false;
        if(ours&&Bucket(speaker,kind).load()>now)return false;
        Line* free{};
        for(auto& line:lines){
            if(line.until<=now){free=&line;continue;}
            if(line.speaker==speaker&&line.kind==kind){
                if(ours)return false;
                line.until=(std::max)(line.until,now+LineWindow);return true;
            }
        }
        if(!free){if(!ours)Miss(speaker,event,now);return false;}
        *free={speaker,kind,now+LineWindow};return true;
    }
    void Reset(){
        lines={};
        for(auto& kind:missed)for(auto& tick:kind)tick=0;
    }
};
inline RecentLines recentLines{};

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
        holds={};recentUntil=0;recentLines.Reset();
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
