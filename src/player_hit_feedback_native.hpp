#pragma once
#include "deadly_bite_hooks.hpp"
#include "player_hit_feedback.hpp"
#include "impact_trace.hpp"
#include "victim_camera_view.hpp"
#include "retail_pins.hpp"
#include "rescue_trace.hpp"
#include "melee_trace_calls.hpp"
#include "partner_melee_camera.hpp"
#include "player_hit_screen_pins.hpp"
#include "victim_roots_native.hpp"
#include "tw_player_root_owner.hpp"

namespace standalone::player_feedback {
namespace mem=native_join::native;
using Pin=encounter_start_pin::Target;
inline constexpr std::array Pins{
    Pin{"stock player hit response",0xb7e290,48,0xfd43a27e18dfeb3aULL},
    Pin{"damage dispatch and player response",0xb7c7a2,44,0xe440bc1c4d691835ULL},
    Pin{"directional damage HUD",0xf1b070,54,0x927303eb11189921ULL},
    Pin{"player hit selects HUD bank and player locator",0xb7f1d8,44,0x65b1a5729efa4d25ULL},
    Pin{"stock melee action tick",0xee1030,48,0xc045cea3aa7eacc8ULL},
    Pin{"tick keeps its own action",0xee10b5,35,0x6f7ca3811bbc3c69ULL},
    Pin{"melee script can submit player effects",0xee24df,31,0xf571082d32648346ULL},
    Pin{"post-processing push",0x1477f50,60,0x94079cdea68fbfbaULL},
    Pin{"script forwards post-processing arguments",0xd52ff5,38,0x7fe8fe1d25225b71ULL},
    Pin{"gameplay camera shake",0x1f23310,39,0x4cc766d70b1c6ab8ULL},
    Pin{"current health with regeneration",0x1fec030,48,0x27f3263ceafe702dULL},
    Pin{"set stock health",0x1fecf70,46,0x397bf37350a5c5d2ULL},
    Pin{"current player for this game context",0xdabea0,0x87,0x5987fea7657ee89fULL},
    Pin{"look up this action's participant",0xedcb90,0x65,0xe957e7654ec1161fULL}
};
using HitFn=std::uintptr_t(__fastcall*)(std::uintptr_t,std::uintptr_t,std::uintptr_t,std::uintptr_t);
using TickFn=void(__fastcall*)(std::uintptr_t,std::uintptr_t,float,float,float,std::uint8_t);
using IndicatorFn=void(__fastcall*)(std::uintptr_t,std::uintptr_t,std::uintptr_t,float,std::uint8_t);
using PostFn=std::uintptr_t(__fastcall*)(Id,float,float,float,std::uint16_t,std::uint8_t,std::uint8_t,std::uint32_t);
// The shake entry takes a camera index, two native arguments, a cue and eight stack slots.
// Several stack slots contain floats. Passing the original slot bits preserves all variants.
using ShakeFn=std::uintptr_t(__fastcall*)(Id,Id,Id,Id,Id,Id,Id,Id,Id,Id,Id,Id);
inline HitFn stockHit{};inline TickFn stockTick{};inline IndicatorFn stockIndicator{};
inline PostFn stockPost{};inline ShakeFn stockShake{};
struct Players {
    Id scope{};nr_enemy::Link link{};
    guest_combat::Actor physical{},partner{};
    std::uintptr_t local{},remote{};
};
inline bool Active(){
    return !native_join::practiceProfile&&enemies::worldActive.load(std::memory_order_relaxed)&&
        native_join::shared.actorAllowed.load(std::memory_order_relaxed);
}
inline bool Current(const Players& p){
    if(!p.scope||!p.local||!p.remote||p.local==p.remote||!r97_melee::SameRoute(p.link,p.scope,GetTickCount64()))return false;
    return p.physical.handle==mem::Seat(0)&&p.partner.handle==mem::Seat(1)&&p.physical.Matches(p.local)&&p.partner.Matches(p.remote)&&
        animation::OwnedEncounterPartner(p.partner.handle,p.remote,p.link.run);
}
inline Players Seats(){
    if(!Active())return {};
    Players p{};p.scope=enemies::scopeVersion.load();p.link=enemies::CurrentLink();
    p.local=mem::Player(0);p.remote=mem::Player(1);p.physical=guest_combat::Identify(p.local);p.partner=guest_combat::Identify(p.remote);
    return Current(p)?p:Players{};
}
#include "player_hit_screen.inl"
struct Subject {Owner owner{Owner::Unknown};Id hit{};};
struct HitFrame {
    Players players{};Owner owner{Owner::Unknown};Id id{},partnerLife{};
    std::uintptr_t event{},body{},component{};Amount amount{};
    const HitFrame* parent{};Record record{};
    Id humanProjectileWeapon{};
    victim_roots::Pair runnerPair{};unsigned runnerSlot{victim_roots::Slots};
    victim_roots::PhysicalContactEvidence* contactAtHit{};
};
struct ActionFrame {std::uintptr_t action{};};
inline r21_enemy_evaluation::FiberValues<HitFrame> activeHit;
inline r21_enemy_evaluation::FiberValues<ActionFrame> activeAction;
inline std::atomic<Id> nextHit{};
inline Id ContactSelectionInHit(const victim_roots::OwnerContactDecision& decision){
    const auto* h=activeHit.Any()?activeHit.Current():nullptr;
    if(!h||!h->contactAtHit||h->players.scope!=decision.scope||h->runnerPair!=decision.pair)return 0;
    if(!h->contactAtHit->firstSelection)h->contactAtHit->firstSelection=decision.gate;
    h->contactAtHit->lastSelection=decision.gate;
    return h->id;
}
inline PriorHealth healthHistory;
inline Owner ContextOwner(const Players& p){
    if(!r17_perception::CanUseProcessManager(mem::game))return Owner::Unknown;
    using Get=std::uintptr_t(__fastcall*)();
    __try{return ForBody(reinterpret_cast<Get>(mem::game+Pins[12].rva)(),p.local,p.remote);}
    __except(NR_FREEZE_FILTER(119, r15_context::NativeException(GetExceptionCode()))){return Owner::Unknown;}
}
inline Owner ActionOwner(const Players& p){
    const auto* frame=activeAction.Any()?activeAction.Current():nullptr;
    if(!frame||!frame->action)return Owner::Unknown;
    using Find=std::uintptr_t(__fastcall*)(std::uintptr_t,std::uintptr_t);
    const auto find=reinterpret_cast<Find>(mem::game+Pins[13].rva);
    __try{
        const bool local=find(frame->action,p.local)!=0;
        const bool partner=!local&&find(frame->action,p.remote)!=0;
        return ForAction(local,partner);
    }__except(NR_FREEZE_FILTER(120, r15_context::NativeException(GetExceptionCode()))){return Owner::Unknown;}
}
inline Subject Resolve(const Players& p,std::uintptr_t locator){
    const auto* hit=activeHit.Any()?activeHit.Current():nullptr;
    const auto explicitOwner=locator?ForBody(locator,p.local+0x100,p.remote+0x100):Owner::Unknown;
    const bool live=hit&&hit->players.scope==p.scope&&hit->players.physical==p.physical&&hit->players.partner==p.partner;
    const auto hitOwner=live?hit->owner:Owner::Unknown;
    const auto action=explicitOwner==Owner::Unknown&&hitOwner==Owner::Unknown?ActionOwner(p):Owner::Unknown;
    const auto owner=EffectOwner(explicitOwner,hitOwner,action,[&]{return ContextOwner(p);});
    return Current(p)?Subject{owner,live&&owner==hitOwner?hit->id:0}:Subject{};
}
#include "impact_roles.inl"
#include "impact_native.inl"
inline bool Suppress(Kind kind,Id cue,std::uintptr_t locator=0,Subject* resolved=nullptr){
    if(!Active())return false;
    const auto p=Seats();if(!p.scope)return false;
    const auto subject=Resolve(p,locator);if(resolved)*resolved=subject;
    Record r{};r.link=p.link;r.hit=subject.hit;r.cue=cue;r.kind=kind;r.owner=subject.owner;r.skipped=subject.owner==Owner::Partner;
    journal.Add(r);return r.skipped;
}
inline int ReadHealth(const HitFrame& h){
    std::uintptr_t c{},table{};
    if(!h.component||!Current(h.players)||!mem::Read(h.body+0x610,c)||h.component!=c||
       !mem::Read(c,table)||table!=mem::game+guest_combat::HealthVtable)return -1;
    using Read=int(__fastcall*)(std::uintptr_t);
    __try{return reinterpret_cast<Read>(mem::game+Pins[10].rva)(c);}
    __except(NR_FREEZE_FILTER(121, r15_context::NativeException(GetExceptionCode()))){return -1;}
}
inline bool RestoreHealth(const HitFrame& h,int expected,int value){
    if(value<=0||expected<=0||h.owner!=Owner::Partner||!guest_combat::originalSet||ReadHealth(h)!=expected)return false;
    __try{guest_combat::originalSet(reinterpret_cast<void*>(h.component),value);}
    __except(NR_FREEZE_FILTER(122, r15_context::NativeException(GetExceptionCode()))){return false;}
    return ReadHealth(h)==value;
}
inline void IdentifySource(HitFrame& h){
    mem::Handle handle{};
    if(!h.event||!mem::Read(h.event+8,handle))return;
    const auto body=mem::Resolve(handle);
    if(!body||body==h.players.local||body==h.players.remote)return;
    const auto actor=guest_combat::Identify(body);
    const auto v=enemies::FindLocal(actor.id);
    if(!r97_melee::Bound(v)||v.key.id!=actor.id||v.key.run!=h.players.link.run||v.key.encounter!=h.players.link.encounter||
       actor.handle.generation!=handle.generation||!actor.Matches(body)||mem::Resolve(handle)!=body)return;
    auto& r=h.record;r.attackerHost=r.link.host?v.key.id:v.peerId;r.attackerGuest=r.link.host?v.peerId:v.key.id;
    r.spawner=v.key.spawner;r.occurrence=v.key.occurrence;
    if(!r.link.host&&h.owner==Owner::Physical&&enemy_animation::Family(body)==2){
        Id type{},weapon{};unsigned attack{};
        if(mem::Read(h.event,type)&&type==mem::game+guest_combat::HitEvent&&
           mem::Read(h.event+0x18,attack)&&attack==0&&mem::Read(h.event+0x20,weapon))
            h.humanProjectileWeapon=weapon;
    }
    if(!r.link.host&&h.owner==Owner::Physical&&infected_archetype::Runner(v.key.spawner)){
        h.runnerPair={v.key,v.peerId,actor,h.players.physical,body,h.body};h.runnerSlot=v.slot;
    }
}
inline const Amount* EnclosingAmount(const HitFrame& h){
    for(auto* f=h.parent;f;f=f->parent)if(f->event==h.event&&f->players.scope==h.players.scope&&f->players.physical==h.players.physical&&f->players.partner==h.players.partner&&f->amount.known)return &f->amount;
    return nullptr;
}
struct HitCall {HitFrame* frame{};std::uintptr_t second{},fourth{},result{};DWORD error{};};
inline void __fastcall RunHit(void* raw){
    auto& call=*static_cast<HitCall*>(raw);auto& h=*call.frame;
    if(activeHit.Current()!=&h||!Current(h.players)){
        SetLastError(call.error);call.result=stockHit(h.body,call.second,h.event,call.fourth);return;
    }
    auto& r=h.record;r.began=GetTickCount64();r.hpBefore=ReadHealth(h);
    auto eventRow=impact::Begin(impact::Site::Hit,0xb7e290);eventRow.anchor=h.event;eventRow.hit=h.id;
    const auto victim=h.owner==Owner::Physical?h.players.physical:h.players.partner;
    eventRow.cast.ids[1]=victim.id;eventRow.cast.slots[1]=victim.handle.slot;
    eventRow.cast.generations[1]=victim.handle.generation;
    mem::Handle attacker{};
    if(h.event&&mem::Read(h.event+8,attacker)){
        eventRow.cast.ids[0]=guest_combat::Identify(mem::Resolve(attacker)).id;
        eventRow.cast.slots[0]=attacker.slot;eventRow.cast.generations[0]=attacker.generation;
    }
    impact::Save(eventRow,h.owner==Owner::Partner,true);
    injuries::Damage damage({h.owner==Owner::Physical?"physical hit":"partner hit",h.id,
        r.attackerHost,r.attackerGuest,r.spawner,static_cast<injuries::Id>(r.occurrence)});
    const auto recordHit=[&]{
        if(h.owner!=Owner::Partner)rescue_trace::hits.Add({h.id,h.players.scope,r.attackerHost,r.spawner,
            static_cast<unsigned>(r.occurrence),r.hpBefore,r.hpAfter,r.skipped});
    };
    float incoming{};
    if(r.spawner&&mem::Read(h.event+0x40,incoming)&&
       PatientHitResponse(coop_revive_health::PatientContactTarget(h.body,r.began),r.spawner,r.attackerHost,r.attackerGuest,incoming)){
        r.original=incoming;r.presented=0;r.amountKnown=true;r.skipped=true;r.hpAfter=r.hpBefore;
        r.finished=r.began;journal.Add(r);recordHit();
        ++coop_revive_health::patientResponses;
        call.result=0;SetLastError(call.error);return;
    }
    if(h.runnerPair.enemy){
        r.ownerContact=victim_roots::ReadContactAtHit(h.runnerPair,h.runnerSlot,h.players.link,h.players.scope,r.began);
        h.contactAtHit=&r.ownerContact;
    }
    if(h.owner==Owner::Partner){
        const auto target=healthHistory.Before({h.players.scope,h.players.partner,h.body,h.component},r.hpBefore);
        if(target&&RestoreHealth(h,r.hpBefore,target))r.restored=target;
    }
    const auto read=[&](float& x){return h.event&&mem::Read(h.event+0x40,x);};
    const auto write=[&](float x){return h.event&&mem::Write(h.event+0x40,x);};
    // Also bracket the entire reaction in case a writer bypasses the
    // virtual health methods. Nested debits publish their more specific row first.
    const coop_revive_health::PartnerWrite reaction(h.owner==Owner::Partner?h.component:0,
        std::numeric_limits<float>::quiet_NaN(),partner_health::Operation::Reaction,h.body,h.id);
    call.result=PresentHit(h.amount,h.owner,EnclosingAmount(h),read,write,[&]{
        SetLastError(call.error);return stockHit(h.body,call.second,h.event,call.fourth);
    });
    r.original=h.amount.original;r.presented=h.amount.presented;r.amountKnown=h.amount.known;
    const auto after=GetLastError();
    if(Current(h.players)){
        r.hpAfter=ReadHealth(h);r.finished=GetTickCount64();journal.Add(r);recordHit();
        if(h.humanProjectileWeapon&&!EnclosingAmount(h)){
            const auto outcome=r.hpAfter<0||r.hpBefore<0?"projectile-hp-unreadable":
                r.hpAfter<r.hpBefore?"projectile-hp-applied":"projectile-no-hp-drop";
            const auto* parent=enemy_shots::contactSource.Get();
            const auto serial=parent&&parent->scope==h.players.scope&&parent->weapon==h.humanProjectileWeapon&&
                guest_combat::Identify(parent->shooter).id==r.attackerGuest?parent->serial:0;
            enemy_shots::journal.CountItem(h.humanProjectileWeapon,outcome);
            enemy_shots::journal.Add({r.link,{r.spawner,r.attackerHost,r.attackerGuest,static_cast<std::uint16_t>(r.occurrence)},serial,
                h.humanProjectileWeapon,0,enemy_shots::Player::Guest,outcome,0,false,0,{},{},{},r.hit,r.hpBefore,r.hpAfter});
        }
    }
    SetLastError(after);
}
inline std::uintptr_t HitImplementation(std::uintptr_t body,std::uintptr_t source,std::uintptr_t event,std::uintptr_t extra){
    const auto error=GetLastError();
    if(!Active()){SetLastError(error);return stockHit(body,source,event,extra);}
    HitFrame h{};h.players=Seats();h.owner=ForBody(body,h.players.local,h.players.remote);
    if(h.owner==Owner::Unknown){
        // A nested unclassified hit may not inherit its parent's personal cue.
        struct Unknown {Id body,source,event,extra,result;DWORD error;};
        Unknown nested{body,source,event,extra,0,error};
        activeHit.Within(nullptr,[](void* raw){
            personal::active.Within(nullptr,[](void* data){
                auto& u=*static_cast<Unknown*>(data);SetLastError(u.error);u.result=stockHit(u.body,u.source,u.event,u.extra);
            },raw);
        },&nested);
        return nested.result;
    }
    h.id=++nextHit;h.event=event;h.body=body;mem::Read(body+0x610,h.component);
    if(h.owner==Owner::Partner){
        const auto life=animation::retained.load();
        if(life&&life->partner==h.players.partner.handle&&life->local==h.players.physical.handle){
            h.partnerLife=life->serial;
        }
    }
    h.parent=activeHit.Any()?activeHit.Current():nullptr;h.record.link=h.players.link;
    h.record.kind=Kind::Hit;h.record.owner=h.owner;h.record.hit=h.id;IdentifySource(h);
    const int subject=melee_trace::Subject(body);if(subject>=0)melee_trace::bodies[subject].component=h.component;
    melee_trace::CurrentData(melee_trace::PlayerHit,melee_trace::Detail,20,{body,source,event,h.id,static_cast<unsigned>(h.owner)});
    HitCall call{&h,source,extra,0,error};activeHit.Within(&h,&RunHit,&call);return call.result;
}
inline std::uintptr_t __fastcall Hit(std::uintptr_t body,std::uintptr_t source,std::uintptr_t event,std::uintptr_t extra){
    namespace mt=::standalone::melee_trace;
    mt::Call edge(mt::PlayerHit,body,source,event,extra,_ReturnAddress(),-1);
    const auto result=HitImplementation(body,source,event,extra);
    if(human_melee_trace::enabled.load(std::memory_order_relaxed)){
        human_melee_trace::ErrorGuard guard;
        mt::HumanContact(body,event,human_melee_trace::Probe::PlayerHit);
    }
    return edge.Result(result);
}
struct TickCall {
    ActionFrame frame{};std::uintptr_t entry{};float current{},prior{},blend{};std::uint8_t flag{};DWORD error{};
};
inline void __fastcall RunTick(void* raw){
    const auto& t=*static_cast<TickCall*>(raw);
    SetLastError(t.error);stockTick(t.frame.action,t.entry,t.current,t.prior,t.blend,t.flag);
}
inline void TickImplementation(std::uintptr_t action,std::uintptr_t entry,float current,float prior,float blend,std::uint8_t flag){
    const auto error=GetLastError();
    // An already injured owner can outlive the link. Preserve the exact
    // stock event source for a synchronous quiet kill on that fiber.
    if(!Active()&&!(bite_down::enabled&&coop_revive_health::watchPatientComponent.load())){
        SetLastError(error);stockTick(action,entry,current,prior,blend,flag);return;
    }
    // Resolve participants only if this particular stock action actually submits a screen effect.
    TickCall call{{action},entry,current,prior,blend,flag,error};activeAction.Within(&call.frame,&RunTick,&call);
}
inline void __fastcall Tick(std::uintptr_t action,std::uintptr_t entry,float current,float prior,float blend,std::uint8_t flag){
    human_melee_trace::Dispatch trace(action);
    namespace mt=::standalone::melee_trace;
    mt::Call edge(mt::Dispatch,action,entry,mt::Bits(current,prior),mt::Bits(blend,float(flag)),_ReturnAddress(),-1);
    const auto successor=grapple_rescue::successors::Identify(action,entry);
    deadly_bite::Dispatch(action,entry,[&]{TickImplementation(action,entry,current,prior,blend,flag);});
    grapple_rescue::successors::FinishVisit(successor);
}
inline void __fastcall Indicator(std::uintptr_t bank,std::uintptr_t event,std::uintptr_t locator,float strength,std::uint8_t flag){
    const auto error=GetLastError();Subject who{};const bool skip=Suppress(Kind::Indicator,0,locator,&who);
    auto r=impact::Begin(impact::Site::Hud,reinterpret_cast<Id>(_ReturnAddress())-mem::game);
    r.target=bank;r.anchor=locator;r.cue=event;r.scale=strength;r.skipped=skip;r.seat=unsigned(who.owner);r.hit=who.hit;
    impact::Save(r,skip,true);SetLastError(error);
    if(!skip)stockIndicator(bank,event,locator,strength,flag);
}
inline std::uintptr_t PostFrom(Id caller,Id setting,float amount,float fade,float duration,std::uint16_t layer,std::uint8_t a,std::uint8_t b,std::uint32_t mode){
    const auto error=GetLastError();
    const auto owner=screen::Authored(caller,setting);
    Subject who{owner};const bool skip=owner==Owner::Partner||(owner==Owner::Unknown&&Suppress(Kind::Post,setting,0,&who));
    auto r=impact::Begin(impact::Site::Post,caller-mem::game);
    r.cue=setting;r.scale=amount;r.skipped=skip;r.seat=unsigned(who.owner);
    impact::Save(r,skip&&screen::Personal(setting),screen::Personal(setting));SetLastError(error);
    return skip?0:stockPost(setting,amount,fade,duration,layer,a,b,mode);
}
inline std::uintptr_t __fastcall Post(Id setting,float amount,float fade,float duration,std::uint16_t layer,std::uint8_t a,std::uint8_t b,std::uint32_t mode){
    return PostFrom(reinterpret_cast<Id>(_ReturnAddress()),setting,amount,fade,duration,layer,a,b,mode);
}
inline std::uintptr_t __fastcall Shake(Id camera,Id anchor,Id parameters,Id cue,Id a,Id b,Id c,Id d,Id e,Id f,Id g,Id h){
    const auto error=GetLastError();
    if(!Active()){
        auto bypass=impact::Begin(impact::Site::Shake,reinterpret_cast<Id>(_ReturnAddress())-mem::game);
        bypass.cue=cue;bypass.index=unsigned(camera);bypass.anchor=anchor;bypass.reason=impact::Reason::Unrelated;
        bypass.scale=std::bit_cast<float>(unsigned(a));SetLastError(error);
        const auto value=stockShake(camera,anchor,parameters,cue,a,b,c,d,e,f,g,h);
        bypass.result=value;bypass.known=true;impact::Save(bypass);return value;
    }
    auto row=impact::Begin(impact::Site::Shake,reinterpret_cast<Id>(_ReturnAddress())-mem::game);
    row.request=++impact::ring.requests;row.cue=cue;row.anchor=anchor;row.target=parameters;
    row.scale=std::bit_cast<float>(unsigned(a));row.index=unsigned(camera);
    const auto players=personal::Capture();
    if(players.scope&&impact::ring.enabled)row.context=unsigned(ContextOwner(players));
    row.reason=personal::ResolveCue(row,false);
    row.skipped=row.reason==impact::Reason::Partner;
    if(players.scope){
        Record record{};record.link=players.link;record.kind=Kind::Shake;record.cue=cue;record.hit=row.hit;
        record.owner=row.skipped?Owner::Partner:row.reason==impact::Reason::Local?Owner::Physical:Owner::Unknown;
        record.skipped=row.skipped;journal.Add(record);
    }
    SetLastError(error);
    const auto result=row.skipped?0:stockShake(camera,anchor,parameters,cue,a,b,c,d,e,f,g,h);
    row.result=result;row.known=!row.skipped;impact::Save(row,row.subject==personal::Remote,true);return result;
}
inline bool Verify(std::uintptr_t base){
    for(const auto& pin:Pins)if(!enemies::Matches(base,pin))return false;
    return tw_player_locator::MatchImagePointers(base,[base](auto origin){
        std::uintptr_t s{},g{},hud{};
        return mem::Read(base+guest_combat::HealthVtable+0x58,s)&&s==origin+Pins[11].rva&&
            mem::Read(base+guest_combat::HealthVtable+0xb8,g)&&g==origin+Pins[10].rva&&
            mem::Read(base+0x2d29af8,hud)&&hud==origin+Pins[2].rva;
    });
}
inline partner_health::Hit PartnerHit(Id life){
    const auto* h=activeHit.Any()?activeHit.Current():nullptr;
    return h&&life&&h->partnerLife==life&&h->owner==Owner::Partner?partner_health::Hit{h->id,h->event}:partner_health::Hit{};
}
inline bool Prepare(std::uintptr_t base){
    coop_revive_health::partnerHitId=&PartnerHit;
    if(!Verify(base)||!activeHit.Prepare()||!activeAction.Prepare())return false;
    screen::ready.store(screen::Verified(base)&&screen::active.Prepare(),std::memory_order_release);
    victim_roots::currentContactHit=&ContactSelectionInHit;
    const auto hook=[base](unsigned index,auto replacement,auto& original){
        return MH_CreateHook(reinterpret_cast<void*>(base+Pins[index].rva),reinterpret_cast<void*>(replacement),
            reinterpret_cast<void**>(&original))==MH_OK;
    };
    return personal::Prepare(base)&&hook(0,&Hit,stockHit)&&hook(2,&Indicator,stockIndicator)&&hook(4,&Tick,stockTick)&&
        hook(7,&Post,stockPost)&&hook(9,&Shake,stockShake);
}
}
