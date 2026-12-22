// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "combat_observation.hpp"
#include "bite_down.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <span>
#include <sstream>
#include "local_observation_time.hpp"
#include "injury_evidence.hpp"
#include "native_melee_action.hpp"
#include "role_asset.hpp"
#include "roots.hpp"
#include <string_view>

namespace standalone::grab_replay {
using Id=std::uint64_t;
inline bool enabled{};
inline constexpr unsigned Capability=0xc1,StandingCapability=0xf1;
inline bool standingPlayback{};
inline std::atomic<Id> standingPeer{};
inline constexpr Id standingMove=8083828409592569798ULL;
inline constexpr std::array<Id,2> standingClips{11386280692515484533ULL,7550877424118519227ULL};
inline std::atomic<Id> peerScope{};
inline bool Shared(Id scope){return enabled&&scope&&peerScope.load()==scope;}
inline bool OwnerSelection(Id scope){return Shared(scope)||(bite_down::enabled&&scope);}
inline bool StandingShared(Id scope){
    return standingPlayback&&Shared(scope)&&standingPeer.load()==scope;
}
// Accept the legacy sampler grace on input only. It buys no rescue time.
constexpr unsigned MarginMs=180,AcquireMs=450,MaxClipMs=30000;
enum class End : unsigned char { None, Complete, Bound, Kill, Stun, Disconnect, Travel, Replaced, Missing, Failed, OtherDown, Stale, Paused, Held, Scene, Inactive, Rescue, Owner };
inline const char* Reason(End e){
    constexpr const char* names[]{"playing","complete","clip bound","attacker killed","attacker stunned","disconnect",
        "travel","cast changed","missing clip or alignment","play declined","second patient","stale","pause or unreadable pause","session held","scene unavailable","world inactive","rescue accepted","owner context unavailable"};
    return names[static_cast<unsigned>(e)];
}
// The player's clip is always first. Only occurrence keys and stock IDs cross the wire.
struct Move {
    Id action{},spawner{},ownerEnemy{},otherEnemy{};
    std::array<Id,2> clips{};
    std::uint16_t occurrence{};
    bool Valid()const{return action&&spawner&&ownerEnemy&&otherEnemy&&clips[0]&&clips[1]&&clips[0]!=clips[1];}
    bool operator==(const Move&)const=default;
};
template<class Pair,class Local>
bool VerifiedPair(const Pair& p,Id binding,Id scope,const Local& local){
    const auto& a=p.physical;const auto& b=p.partner;
    return binding&&scope&&p.binding==binding&&p.version==scope&&!p.detached&&local&&
        a.actor.id==local.id&&a.actor.handle.slot==local.entry&&a.actor.handle.generation==local.generation&&
        a.body&&b.body&&a.body!=b.body&&a.component&&b.component&&a.component!=b.component;
}
struct Cast {
    Move move{};
    Id playerSlot{},enemySlot{};
    unsigned playerGeneration{},enemyGeneration{};
    victim_roots::Lineage lineage{};
    bool struggle{},rosterBusy{},successor{};
    Id victimAction{}; // Local only. The victim and attacker can have different move names.
    Id patientAction{},holderAction{},patientGeneration{},holderGeneration{},patientBody{},holderBody{};
    bool operator==(const Cast&)const=default;
    bool HitByGrabber(const injuries::Source& hit,bool host)const{
        return struggle&&lineage.Valid()&&lineage.step!=UINT32_MAX&&hit.hit&&
            std::string_view(hit.route)=="physical hit"&&hit.spawner==move.spawner&&hit.ordinal==move.occurrence&&
            hit.hostId==(host?move.ownerEnemy:move.otherEnemy)&&hit.guestId==(host?move.otherEnemy:move.ownerEnemy);
    }
    bool SamePair(const Cast& next)const{
        return playerSlot==next.playerSlot&&playerGeneration==next.playerGeneration&&
            enemySlot==next.enemySlot&&enemyGeneration==next.enemyGeneration&&
            move.spawner==next.move.spawner&&move.occurrence==next.move.occurrence&&
            move.ownerEnemy==next.move.ownerEnemy&&move.otherEnemy==next.move.otherEnemy;
    }
};
// Separate from the short playback journal: a long wait must not evict
// detection, role confirmation or handback. No actor pointers are serialized.
struct StockCheck {
    injuries::Row sample{};
    Id sequence{};
    const char* context{};
    const char* result{};
    bool deferred{},requested{};
    const char* readback{"not sampled"};
    void Json(std::ostream& o)const{
        const auto& s=sample;
        o<<"{\"n\":"<<sequence<<",\"at\":"<<s.at<<",\"hit\":"<<s.damage.hit<<",\"victim\":"<<s.player
         <<",\"episode\":"<<s.episode<<",\"scope\":"<<s.scope<<",\"binding\":"<<s.binding
         <<",\"attacker\":"<<s.enemy<<",\"victimMove\":"<<s.victimMove<<",\"attackerMove\":"<<s.attackMove
         <<",\"victimGeneration\":"<<s.victimGeneration<<",\"attackerGeneration\":"<<s.enemyGeneration
         <<",\"victimActionGeneration\":"<<s.victimActionGeneration<<",\"attackerActionGeneration\":"<<s.enemyActionGeneration
         <<",\"victimStep\":"<<s.victimStep<<",\"attackerStep\":"<<s.enemyStep<<",\"category\":"<<s.category
         <<",\"victimClip\":"<<s.victimClip<<",\"attackerClip\":"<<s.enemyClip
         <<",\"ownerContext\":\""<<context<<"\",\"result\":\""<<result<<"\",\"deferred\":"<<deferred
         <<",\"proneRequested\":"<<requested<<",\"proneReadback\":\""<<readback<<"\"}";
    }
};
inline evidence::History<StockCheck,256> stockChecks;
inline Id RecordCheck(StockCheck row){
    stockChecks.Edit([&]{
        row.sequence=Id(stockChecks.count)+1;
        stockChecks.rows[stockChecks.count++%stockChecks.rows.size()]=row;
    });
    return row.sequence;
}
inline void RecordPose(Id sequence,bool held,bool requested,const char* readback){
    if(!sequence)return;
    stockChecks.Edit([&]{
        auto& row=stockChecks.rows[(sequence-1)%stockChecks.rows.size()];
        if(row.sequence!=sequence)return;
        row.deferred=held;row.requested=requested;row.readback=readback;
    });
}
// Reuse the selection diagnostics without opening a new protected injury.
struct TraceSelection {
    injuries::Row* saved{injuries::pending};
    static inline thread_local const Cast* expected{};
    const Cast* prior{expected};
    explicit TraceSelection(injuries::Row& sample,const Cast* hold=nullptr){injuries::pending=&sample;expected=hold;}
    ~TraceSelection(){injuries::pending=saved;expected=prior;}
};
inline const char* Refusal(const Cast& prior,const Cast& next,bool selected,const char* gate){
    if(!selected&&!next.struggle&&!next.rosterBusy)return gate;
    if(prior.playerSlot!=next.playerSlot)return "victim slot changed";
    if(prior.playerGeneration!=next.playerGeneration)return "victim generation changed";
    if(prior.enemySlot!=next.enemySlot)return "attacker slot changed";
    if(prior.enemyGeneration!=next.enemyGeneration)return "attacker generation changed";
    if(prior.move.ownerEnemy!=next.move.ownerEnemy)return "attacker identity changed";
    if(next.rosterBusy)return "roster busy with different action";
    if(prior.move.spawner!=next.move.spawner)return "spawner changed";
    if(prior.move.occurrence!=next.move.occurrence)return "occurrence changed";
    if(prior.move.otherEnemy!=next.move.otherEnemy)return "peer attacker changed";
    if(next.struggle&&prior.move.action!=next.move.action)return "struggle move changed";
    if(prior.lineage.id!=next.lineage.id)return "lineage changed";
    if(prior.lineage.context!=next.lineage.context)return "lineage context changed";
    if(next.struggle)return "struggle step changed";
    if(!next.move.Valid())return "incomplete finisher";
    return "not the next lineage step";
}
struct Cue {
    Move move{};
    Id episode{};
    unsigned length{},elapsed{};
    End end{};
    bool standing{};
    bool Active()const{return episode&&end==End::None;}
    bool Playing()const{return Active()&&length;}
    bool Valid()const{
        if(!episode||end>End::Stale)return false;
        if(end!=End::None)return move==Move{}&&!length&&!elapsed;
        if(standing&&(!length||move.action!=standingMove||move.clips!=standingClips||elapsed>=length))return false;
        return move.Valid()&&(length?length>200&&length<=MaxClipMs&&elapsed<length+MarginMs:elapsed<AcquireMs);
    }
};
// A prepared frame owns no layer or body. At injury the two generations,
// placement and durations become immutable, together with the injury ID.
struct Bite {
    Id hold{},player{},hit{},at{};
    unsigned patient{},holder{},patientAction{},holderAction{};
    victim_roots::Lineage lineage{};
    std::array<float,2> seconds{};
    r97_roots::Pose reference{};
    bool operator==(const Bite&)const=default;
    unsigned Length()const{return static_cast<unsigned>(std::ceil(1000.f*(std::max)(seconds[0],seconds[1])));}
};
using RoleFits=std::array<paired_down::RoleAsset,2>;
struct Request {
    Cue cue{};
    Cast cast{};
    Id scope{},binding{},received{};
    bool local{};
    Id senderBinding{};
    Bite bite{};
    RoleFits localFit{}; // VM comparison keys only, never part of the signed bite.
    bool SameMove(const Request& b)const{
        return senderBinding==b.senderBinding&&local==b.local&&scope==b.scope&&binding==b.binding&&
            cue.episode==b.cue.episode&&cue.move==b.cue.move;
    }
    bool Same(const Request& b)const{
        return SameMove(b)&&cue.standing==b.cue.standing&&(!cue.standing||bite==b.bite);
    }
};
inline void ObserveGrip(const char* event,const Cast& c,Id scope,Id binding,Id player,Id observed,Id hit){
    if(!history_log::On())return;
    history_log::Keep(history_log::Bite,event,
        "scope binding player enemy observed hit hold spawner ordinal peer patientBody holderBody patientLife holderLife patientAction holderAction patientAllocation holderAllocation lineage step context",
        {scope,binding,player,c.move.ownerEnemy,observed,hit,c.move.action,c.move.spawner,c.move.occurrence,c.move.otherEnemy,
         obs::Tag(c.patientBody),obs::Tag(c.holderBody),c.playerGeneration,c.enemyGeneration,obs::Tag(c.patientAction),
         obs::Tag(c.holderAction),c.patientGeneration,c.holderGeneration,obs::Tag(c.lineage.id),c.lineage.step,c.lineage.context});
}
inline void ObserveRole(const Request& r,unsigned role,const char* event,Id stage,Id detail=0){
    obs::Note(obs::Bite,event,"scope binding episode hit local move enemy role stage detail",
        {r.scope,r.binding,r.cue.episode,r.bite.hit,r.local,r.cue.move.action,r.cue.move.ownerEnemy,role,stage,detail});
}
// Only the extra playback diagnostics follow both history switches.
inline void ObservePlayback(const Request& r,unsigned role,const char* event,Id stage){
    if(history_log::On())ObserveRole(r,role,event,stage);
}
template<class Cursor>
inline void ObserveScan(const Request& r,unsigned role,Id actor,Id body,Id pass,bool complete,const Cursor& c){
    obs::Note(obs::Bite,"sampler","scope binding episode hit local role actor bodyTag clip pass complete present instanceTag samplerTag artTag dataTag phaseBits",
        {r.scope,r.binding,r.cue.episode,r.bite.hit,r.local,role,actor,obs::Tag(body),r.cue.move.clips[role],pass,complete,
         bool(c),c?obs::Tag(c->instance):0,c?obs::Tag(c->sampler):0,c?obs::Tag(c->art):0,c?obs::Tag(c->data):0,c?c->phase:-1.f});
}
struct WaitCheck {
    Request request{};
    const char* refusal{};
    End reason{End::Replaced};
};
inline void (*prime)(void*,Id){};
inline bool (*capture)(Id scope,bool host,Id playerSlot,Id playerId,unsigned generation,Cast&){};
// Signed extension of the rescue heartbeat. It shares the existing serial,
// binding, body incarnations, episode ordering and signature with the down.
constexpr size_t Extra=6*8+2+8+1+8;
template<class Bytes> void Write(Bytes bytes,const Cue& cue){
    size_t p{};
    const auto put=[&](Id v,unsigned n){for(unsigned i=0;i<n;++i)bytes[p++]=static_cast<std::uint8_t>(v>>(8*i));};
    const auto& m=cue.move;
    for(auto v:{m.action,m.spawner,m.ownerEnemy,m.otherEnemy,m.clips[0],m.clips[1]})put(v,8);
    put(m.occurrence,2);put(cue.length,4);put(cue.elapsed,4);put(static_cast<unsigned>(cue.end>End::Stale?End::Travel:cue.end),1);put(cue.episode,8);
}
inline bool Read(std::span<const std::uint8_t> bytes,Cue& cue){
    if(bytes.size()!=Extra)return false;
    size_t p{};
    const auto get=[&](unsigned n){Id v{};for(unsigned i=0;i<n;++i)v|=Id{bytes[p++]}<<(8*i);return v;};
    auto& m=cue.move;
    for(auto* v:{&m.action,&m.spawner,&m.ownerEnemy,&m.otherEnemy,&m.clips[0],&m.clips[1]})*v=get(8);
    m.occurrence=static_cast<std::uint16_t>(get(2));
    cue.length=static_cast<unsigned>(get(4));cue.elapsed=static_cast<unsigned>(get(4));
    cue.end=static_cast<End>(get(1));cue.episode=get(8);return cue.Valid();
}
enum class Event { Detected, Start, End, Cleanup, Waiting, Layer };
enum class Layer : unsigned { Borrowed, Issued, Missing, Unobserved, Visible };
enum class FitResult { Wait, Clear, Refuse };
enum class Cleanup : unsigned { Unverified, Retry, Requested, Replaced, Expired, Gone, Borrowed, CancelDispatched, CancelFailed, Unresolved, Absent };
struct Instance {
    Id actor{},slot{},body{},instance{},sampler{},art{},data{};
    unsigned generation{};
    float phase{};
    bool borrowed{};
    Id retryAt{};
    bool unconfirmed{},retryable{},replaced{},retained{};
    Id clip{},command{},started{};
    paired_down::RoleAsset asset{};
    bool Owns(Id track,Id name,Id now)const{
        return !borrowed&&command&&instance&&instance==track&&clip==name&&started<=now;
    }
    bool Same(Id track,Id player,Id observedArt,Id storage,float progress)const{
        return instance&&instance==track&&sampler==player&&art==observedArt&&data==storage&&progress+.001f>=phase;
    }
};
struct Row {
    Id at{},episode{},scope{};
    Move move{};
    unsigned length{},offset{};
    Event event{};
    End reason{};
    bool local{};
    Id sequence{};
    const char* detail{};
};
inline std::array<std::atomic<Row>,32> history{};
inline std::atomic<Id> reserved{},written{};
inline void PublishRow(Row row){
    auto& slot=history[(row.sequence-1)%history.size()];
    auto old=slot.load();
    // A delayed producer must never overwrite a newer lap of the ring.
    while(old.sequence<row.sequence){
        if(slot.compare_exchange_weak(old,row)){
            auto count=written.load();
            while(count<row.sequence&&!written.compare_exchange_weak(count,row.sequence)){}
            return;
        }
    }
}
inline void Note(Id now,const Request& r,Event event,End why=End::None,unsigned length=0,unsigned offset=0,const char* detail=nullptr){
    PublishRow({now,r.cue.episode,r.scope,r.cue.move,length,offset,event,why,r.local,reserved.fetch_add(1)+1,detail});
    history_log::Keep(history_log::Bite,"presentation","scope binding episode hit move enemy now local standing event end length offset",
        {r.scope,r.binding,r.cue.episode,r.bite.hit,r.cue.move.action,r.cue.move.ownerEnemy,now,r.local,r.cue.standing,event,why,length,offset},
        detail?detail:Reason(why));
}
inline std::string Status(){
    std::ostringstream out;out<<"[";bool first=true;
    const auto count=written.load();
    for(auto i=count-(std::min<Id>)(count,history.size());i<count;++i){
        const auto r=history[i%history.size()].load();if(r.sequence!=i+1||!r.episode)continue;
        if(!first)out<<',';
        first=false;
        const bool role=r.event==Event::Cleanup||r.event==Event::Layer;
        out<<"{\"at\":"<<r.at<<",\"scope\":"<<r.scope<<",\"episode\":"<<r.episode<<",\"localVictim\":"<<r.local
           <<",\"event\":\""<<(r.event==Event::Start?"start":r.event==Event::End?"end":r.event==Event::Cleanup?"cleanup":r.event==Event::Waiting?"waiting for successor":r.event==Event::Layer?"layer":"detected")
           <<"\",\"reason\":\""<<(r.detail?r.detail:r.event==Event::End?Reason(r.reason):"")<<"\",\"action\":"<<r.move.action
           <<",\"spawner\":"<<r.move.spawner<<",\"occurrence\":"<<r.move.occurrence<<",\"ownerEnemy\":"<<r.move.ownerEnemy
           <<",\"otherEnemy\":"<<r.move.otherEnemy<<",\"victimClip\":"<<r.move.clips[0]<<",\"attackerClip\":"<<r.move.clips[1]
           <<(role?",\"role\":":",\"lengthMs\":")<<r.length;
        if(r.event==Event::Layer){
            constexpr const char* states[]{"borrowed","issued","missing","unobserved","visible and contributing"};
            out<<",\"layer\":\""<<states[r.offset]<<"\"}";
        }else out<<(role?",\"cleanupResult\":":",\"offsetMs\":")<<r.offset<<"}";
    }
    return out.str()+"]";
}
struct Window {
    Cast cast{};
    Id episode{},detected{};
    unsigned length{};
    End end{};
    RoleFits localFit{};
    bool Active()const{return episode&&end==End::None;}
    bool Playing()const{return Active()&&length;}
    Id Limit()const{return detected+(length?length:AcquireMs);}
    Cue Packet(Id now)const{
        if(!Active())return {{},episode,0,0,end};
        return {cast.move,episode,length,static_cast<unsigned>(LocalObservationAge(now,detected)),End::None};
    }
};
// Borrow stock tracks. A new command must bind or cancel before yielding the VM.
template<class Scan,class Play,class Cancel>
bool StartRole(Instance& token,Scan scan,Play play,Cancel cancel){
    bool complete{};
    const auto prior=scan(complete);
    if(!complete){token.retryable=true;return false;}
    bool submitted{};
    const bool accepted=prior||play(submitted);
    if(!accepted&&!submitted){token.retryable=true;return false;}
    const auto current=prior?prior:scan(complete);
    if(!accepted||!complete||!current||!current->instance||!current->sampler){
        if(!prior){
            token.unconfirmed=true;
            // A failed dispatch may be retried only here, before yielding
            // the VM and only if there is still no conflicting sampler.
            if(!cancel()&&!scan(complete)&&complete)cancel();
        }
        return false;
    }
    token.instance=current->instance;token.sampler=current->sampler;
    token.art=current->art;token.data=current->data;token.phase=current->phase;
    token.borrowed=bool(prior);return true;
}
template<class Scan,class Stop>
Cleanup StopRole(Instance& token,Id now,Scan scan,Stop stop){
    if(token.borrowed)return Cleanup::Borrowed;
    if(token.unconfirmed){
        // No later same-name sampler proves ownership. Watch through the
        // cleanup budget, but never send another name-based stop here.
        bool known{};
        const auto sample=scan(known);
        return known&&!sample?Cleanup::Absent:Cleanup::Unresolved;
    }
    if(!token.instance)return Cleanup::Unverified;
    bool complete{};const auto c=scan(complete);
    if(!complete)return Cleanup::Retry;
    if(!c)return Cleanup::Gone;
    if(!token.Same(c->instance,c->sampler,c->art,c->data,c->phase))return Cleanup::Replaced;
    token.phase=c->phase;
    if(now<token.retryAt)return Cleanup::Requested;
    // Dispatch is not proof. Allow the blend to finish, then reissue only
    // against a fresh, exact instance. Never extend the rescue hold.
    if(!stop())return Cleanup::Retry;
    token.retryAt=now+100;
    return Cleanup::Requested;
}
// Independent roles share one absolute presentation limit.
struct Playback {
    Request request{};
    Id deadline{};
    unsigned mask{},ended{},unobserved{};
    std::array<float,2> seconds{};
    std::array<Instance,2> issued{};
    std::array<Id,2> until{};
    Id confirmBy{};
    unsigned confirmed{};
    bool takeover{};
    // Commit both roles together, including a stock role already confirmed or
    // borrowed before the other command needed retention. Never rewrite a receipt.
    bool FitCommands(const Move& move,const auto& actors,const auto& bodies,const RoleFits& assets){
        auto pair=issued;
        for(unsigned i=0;i<2;++i){
            const auto& fit=assets[i];
            if(!fit||fit.requested!=move.clips[i])return false;
            auto& prior=pair[i];
            const auto& who=actors[i];
            if(prior.actor){
                if(prior.actor!=who.id||prior.slot!=who.handle.slot||prior.generation!=who.handle.generation||
                   prior.body!=bodies[i]||prior.clip!=fit.requested||(prior.asset&&prior.asset!=fit)||
                   (prior.sampler&&(prior.art!=fit.art||prior.data!=fit.data||
                                    (!prior.asset&&prior.clip!=fit.name))))return false;
            }else{
                prior.actor=who.id;prior.slot=who.handle.slot;prior.generation=who.handle.generation;
                prior.body=bodies[i];
            }
            prior.clip=fit.requested;
            prior.asset=fit;
        }
        issued=pair;
        return true;
    }
    void TakeOver(const Request& stock){
        request=stock;takeover=mask!=0;
        for(unsigned i=0;i<2;++i)if((mask&(1u<<i))&&!issued[i].borrowed)issued[i].retained=true;
    }
    unsigned Length()const{return static_cast<unsigned>(std::ceil(1000.f*(std::max)(seconds[0],seconds[1])));}
    template<class Play> End Begin(Id now,Id delay,Play play){
        for(float d:seconds)if(!(d>.2f&&d<30.f))return End::Missing;
        const auto span=request.local?Length():(std::min)(Length(),request.cue.length);
        if(delay>=span)return End::Stale;
        deadline=now+span-delay;
        for(unsigned i=0;i<2;++i){
            if(mask&(1u<<i))continue;
            const float at=(std::min)(1.f,static_cast<float>(delay)*.001f/seconds[i]);
            if(!play(i,at)||!issued[i].instance){
                if(issued[i].unconfirmed)mask|=1u<<i;
                return End::Failed;
            }
            mask|=1u<<i;
        }
        return End::None;
    }
    template<class Phase> End Poll(Id now,Phase phase){
        if(now>=deadline)return End::Bound;
        for(unsigned i=0;i<2;++i)if(!(ended&(1u<<i))){
            const auto p=phase(i);
            // No phase may mean an unreadable scan. Report it once, never replay.
            if(!p&&!(unobserved&(1u<<i))){
                unobserved|=1u<<i;
                Note(now,request,Event::Layer,End::None,i,static_cast<unsigned>(Layer::Unobserved));
            }
            if(p&&*p>=1.f)ended|=1u<<i;
        }
        return ended==3?End::Complete:End::None;
    }
    template<class Fade> void Stop(Fade fade){
        const auto old=mask;mask=0;
        for(unsigned i=0;i<2;++i)if(old&(1u<<i))fade(i);
    }
};

// The VM alone issues presentation calls. A signed repeat updates the age
// but cannot start another pair. The owner alone decides when rescue opens.
struct Driver {
    Playback play{};
    struct Pending {Request request{};Instance issued{};unsigned role{};Id until{};Cleanup last{};unsigned observations{};};
    std::array<Pending,4> pending{};
    bool Cleaning(bool stock=false)const{
        for(const auto& p:pending)if(p.until&&(!stock||!p.request.cue.standing))return true;
        return false;
    }
    template<class Api> void Clean(Api& api,Id now){
        for(auto& p:pending)if(p.until){
            const bool expired=now>=p.until;
            const auto result=expired?(p.issued.unconfirmed?Cleanup::Unresolved:Cleanup::Expired):
                api.Fade(p.role,p.request,p.issued);
            // Keep the first attempt and each change of result. Repeated
            // unreadable frames must not evict detection, start and end.
            if(!p.observations++||p.last!=result)
                Note(now,p.request,Event::Cleanup,End::None,p.role,static_cast<unsigned>(result));
            p.last=result;
            if(expired||(result!=Cleanup::Retry&&result!=Cleanup::Requested&&
                         result!=Cleanup::Unresolved&&result!=Cleanup::Absent))p={};
        }
    }
    void Retire(unsigned i,Id now){
        for(auto& p:pending)if(!p.until){p={play.request,play.issued[i],i,now+AcquireMs};return;}
        Note(now,play.request,Event::Cleanup,End::None,i,static_cast<unsigned>(Cleanup::Expired));
    }
    template<class Api,class Channel> void Stop(Api& api,Channel& channel,Id now,End why){
        if(!play.request.cue.episode)return;
        why=channel.StopVisual(play.request,now,why);
        const auto& r=play.request;
        history_log::Keep(history_log::Bite,"playback exit","scope binding episode hit move local standing mask retry end",
            {r.scope,r.binding,r.cue.episode,r.bite.hit,r.cue.move.action,r.local,r.cue.standing,play.mask,play.issued[0].retryable,why},Reason(why));
        if constexpr(requires{api.Unwatch();})if(play.request.cue.standing)api.Unwatch();
        play.Stop([&](unsigned i){Retire(i,now);});
        Clean(api,now);
        if(!play.request.local||play.request.cue.standing)Note(now,play.request,Event::End,why,play.Length());
        play={};
    }
    #include "standing_playback.inl"
    template<class Api,class Channel> bool Tick(Api& api,Channel& channel,Id now,Id transit,End interrupt=End::None){
        Clean(api,now);
        End reason{};
        // Recheck outside the channel lock on every owner frame.
        WaitCheck proof{};
        if(interrupt==End::None&&(!play.request.cue.episode||play.request.cue.standing)){
            proof.request=channel.Waiting(now);
            if(proof.request.local)proof.refusal=api.WaitRefusal(proof.request,proof.reason);
        }
        auto next=channel.Visual(now,reason,interrupt,proof);
        // Stock takes the existing submissions, including any waiting for a sampler.
        if constexpr(requires{api.Unwatch();}){
            if(standingPlayback&&!next.cue.Active()&&interrupt==End::None)next=channel.Fallback(now);
            if(play.request.cue.standing&&!next.cue.standing&&next.cue.Active()&&
               next.SameMove(play.request)){
                api.Unwatch();play.TakeOver(next);
            }
        }
        if(play.request.cue.episode&&!play.request.Same(next)){
            Stop(api,channel,now,interrupt!=End::None?interrupt:reason==End::None?End::Replaced:reason);
        }
        if(!next.cue.Active()||(!next.local&&!next.cue.length))return false;
        if(bite_down::enabled&&next.local){
            // The game already owns this move. Never issue a pair, take
            // placement, start a camera, or charge time for observing it.
            bite_down::Frame frame{};
            if constexpr(requires{api.LocalBite(next);})
                if(interrupt==End::None)frame=api.LocalBite(next);
            channel.LocalBite(next,now,frame,interrupt);
            return false;
        }
        if(!play.request.cue.episode){
            play.request=next;
            if(!next.local)Note(now,next,Event::Detected);
        }
        if(interrupt==End::None)interrupt=api.Check(next,play.mask!=0&&!play.takeover,play.issued[0].retryable);
        if(interrupt!=End::None){Stop(api,channel,now,interrupt);return false;}
        if(next.cue.standing){
            if constexpr(requires{api.Unwatch();})return StandingTick(api,channel,next,now,transit);
            else{Stop(api,channel,now,End::Missing);return false;}
        }
        if(play.mask&&!play.takeover){
            const auto result=play.Poll(now,[&](unsigned i){return api.Phase(i,next,play.issued[i]);});
            if(result==End::None||(!next.local&&result==End::Complete))return true;
            Stop(api,channel,now,result);return false;
        }
        // Both VMs use injury-relative phase.
        const Id delay=next.cue.elapsed+(next.local?0:transit+LocalObservationAge(now,next.received));
        if(Cleaning(true)){Stop(api,channel,now,End::Failed);return false;}
        // Stock can reopen the pair after a missed scan or allocation.
        if(play.issued[0].retryable&&api.OrdinarySource()){ObservePlayback(next,0,"ordinary source pending",delay);return false;}
        if(!api.Prepare(next,play.seconds,delay)){
            // A local retry must leave the ordinary rescue UI and input live.
            if(delay<AcquireMs)return !next.local;
            Stop(api,channel,now,End::Missing);return false;
        }
        bool missed{};
        if constexpr(requires{api.Unwatch();})if(play.takeover){
            for(unsigned i=0;i<2;++i)if(play.mask&(1u<<i)){
                auto& token=play.issued[i];
                bool complete{};
                if(api.SampleStanding(i,next,token,now,&complete))continue;
                if(token.replaced||now>=play.confirmBy){
                    Stop(api,channel,now,token.replaced?End::Replaced:End::Missing);return false;
                }
                if(!next.local)return true;
                if(!i&&!complete){token.retryable=true;return false;}
                missed=true;break;
            }
            // Our layers prove continuity only. Stock must independently own both actions.
            if(next.local&&!missed&&!api.StillHeld(next,api.actors[0])){
                Stop(api,channel,now,End::Replaced);return false;
            }
            play.takeover=false;
        }
        play.request=next;
        const bool retrying=play.issued[0].retryable;
        const auto started=missed?End::Failed:play.Begin(now,delay,[&](unsigned i,float phase){
            auto& token=play.issued[i];
            const bool retry=token.retryable;
            const bool ok=api.Play(i,next,phase,play,retrying);
            const auto state=!ok||!token.instance?Layer::Missing:token.borrowed?Layer::Borrowed:Layer::Issued;
            if(!token.retained&&(!retry||!token.retryable))Note(now,next,Event::Layer,End::None,i,static_cast<unsigned>(state));
            return ok;
        });
        // Only the patient can retry an unsubmitted stock start.
        if(started==End::Failed&&next.local&&next.cast.successor&&!play.mask&&play.issued[0].retryable){
            ObservePlayback(next,0,"retry scheduled",delay);
            play.deadline=0;return false;
        }
        if constexpr(requires{api.Unwatch();}){
            // Keep the issued roles when stock could not confirm the pair.
            if(started==End::Failed&&(missed||play.issued[0].retained||play.issued[1].retained)){
                channel.StopVisual(next,now,started);
                const auto fill=channel.Fallback(now);
                if(fill.cue.standing&&fill.SameMove(next)){
                    play.request=fill;
                    return StandingTick(api,channel,fill,now,transit,true);
                }
            }
        }
        if(started!=End::None){Stop(api,channel,now,started);return false;}
        if(next.local&&!channel.StartVisual(next,now,play.Length())){
            Stop(api,channel,now,End::Replaced);return false;
        }
        Note(now,next,Event::Start,End::None,play.Length(),static_cast<unsigned>(delay));return true;
    }
};
inline Request occupied{};
inline bool cleaning{};
inline bool presenting{}; // serialized VM only
inline bool (*service)(void*,End){};
}
