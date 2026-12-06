#pragma once
#include <Windows.h>
#include "contact_melee_types.hpp"
#ifdef NR_NATIVE_COMBAT_R1
#include "types.hpp"
#include "bullet_impact.hpp"
#endif
#include <array>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <bit>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace nr_combat_capture {
enum class Kind { Target,AlwaysAttack,DefaultAttack,DontAttack,ForceTarget,DamageDispatch,HealthDamage,HealthSet };
inline const char* Name(Kind k){switch(k){case Kind::Target:return "target_sample";case Kind::AlwaysAttack:return "request_always_attack";
case Kind::DefaultAttack:return "request_default_attack";case Kind::DontAttack:return "request_dont_attack";
case Kind::ForceTarget:return "force_target_request";case Kind::HealthDamage:return "native_health_damage";case Kind::HealthSet:return "native_health_set";default:return "damage_dispatch";}}
struct Identity {std::uint64_t id{};unsigned generation{};explicit operator bool()const{return id&&generation;}bool operator==(const Identity&)const=default;};
template<class T> inline bool Read(std::uintptr_t at,T& value){
    if(at<0x10000||at>UINTPTR_MAX-sizeof(value))return false;
    __try{std::memcpy(&value,reinterpret_cast<const void*>(at),sizeof(value));return true;}__except(NR_FREEZE_FILTER(17, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline Identity Body(std::uintptr_t actor){
    Identity b;unsigned char flags{};unsigned again{};
    if(!actor||(actor&7)||!Read(actor+0xc,flags)||(flags&1)||!Read(actor+0x94,b.generation)
        ||!Read(actor+0xc0,b.id)||!Read(actor+0x94,again)||again!=b.generation)return {};return b;
}
inline Identity Handle(std::uintptr_t where){
    std::uintptr_t handle{},actor{};unsigned generation{};
    if(!Read(where,handle)||!handle||!Read(where+8,generation)||!generation||!Read(handle+8,actor))return {};
    const auto b=Body(actor);return b.generation==generation?b:Identity{};
}
#ifdef NR_NATIVE_COMBAT_R1
struct ActorRef {std::uintptr_t entry{};Identity identity{};};
inline ActorRef Ref(std::uintptr_t actor){
    ActorRef r;r.identity=Body(actor);std::uintptr_t resolved{};
    if(!r.identity||!Read(actor+0x80,r.entry)||!r.entry||!Read(r.entry+8,resolved)||resolved!=actor)return {};return r;
}
inline std::uintptr_t Resolve(ActorRef r){
    std::uintptr_t actor{},back{};
    if(!r.entry||!r.identity||!Read(r.entry+8,actor)||Body(actor)!=r.identity||!Read(actor+0x80,back)||back!=r.entry)return 0;return actor;
}
struct HealthSample {float value{},maximum{};bool valid{};};
inline HealthSample Health(ActorRef ref,std::uintptr_t base,std::uintptr_t expectedComponent=0){
    const auto actor=Resolve(ref);std::uintptr_t component{};std::array<std::uint8_t,0x58> bytes{};
    if(!actor||!Read(actor+0x610,component)||(expectedComponent&&component!=expectedComponent)||!Read(component,bytes)||Resolve(ref)!=actor)return {};
    if(expectedComponent){std::uintptr_t current{};if(!Read(actor+0x610,current)||current!=expectedComponent)return {};}
    const auto value=[&]<class T>(unsigned at){T out{};std::memcpy(&out,bytes.data()+at,sizeof(T));return out;};
    if(value.template operator()<std::uintptr_t>(0)!=base+0x2fc1050||value.template operator()<float>(0x3c)!=0)return {};
    const auto fraction=value.template operator()<float>(0x44);
    const auto total=std::int64_t(value.template operator()<int>(0x4c))+value.template operator()<int>(0x50)+value.template operator()<int>(0x54);
    const auto stored=value.template operator()<int>(0x40);
    if(total<=0||total>1000000||stored<0||!std::isfinite(fraction)||fraction<0||fraction>=1)return {};
    return {float((std::min)(std::int64_t(stored),total))+fraction,float(total),true};
}
#endif
struct Context {unsigned run{},encounter{},book{};bool host{};};
struct Record {
    Kind kind{};Context context{};std::uint64_t sequence{},at{},spawner{},target{},eventType{},nativeCaller{};
    Identity actor{},source{};unsigned occurrence{},nativeMode{},dispatchReturn{};int targetSlot{-1};
    float requestedAmount{},sampledHealth{};bool amountKnown{},healthKnown{},suppressed{};
#ifdef NR_NATIVE_COMBAT_R1
    std::uint64_t weaponSid{};unsigned attackType{};bool meleePresentation{},meleeKnown{},healthPairKnown{},bulletHead{};
    nr_impact::Contact bulletContact{};
    float healthBefore{},healthAfter{};
#endif
};
class Capture {
    SRWLOCK lock_=SRWLOCK_INIT;std::array<Record,512> queue_{};std::size_t head_{},size_{};Context context_{};
    std::uint64_t sequence_{};
public:
    static constexpr std::uint64_t Limit=16384;
    std::atomic<std::uint64_t> dropped{},captured{},written{},writeFailures{};std::atomic<bool> damageHook{};
    void ContextState(Context context){AcquireSRWLockExclusive(&lock_);context_=context;ReleaseSRWLockExclusive(&lock_);}
    void Push(Record record){
        if(!record.actor)return;
        if(!TryAcquireSRWLockExclusive(&lock_)){++dropped;return;}
        if(size_==queue_.size()||sequence_==Limit){++dropped;ReleaseSRWLockExclusive(&lock_);return;}
        record.sequence=++sequence_;record.at=GetTickCount64();record.context=context_;
        queue_[(head_+size_)%queue_.size()]=record;++size_;++captured;ReleaseSRWLockExclusive(&lock_);
    }
    void Resolver(std::uintptr_t pc,void* actor){
        Record r;
        switch(pc){case 0x64519e:r.kind=Kind::AlwaysAttack;break;case 0x64530d:r.kind=Kind::DefaultAttack;break;
        case 0x64541e:r.kind=Kind::DontAttack;break;case 0x6388fc:r.kind=Kind::ForceTarget;break;default:return;}
        r.actor=Body(reinterpret_cast<std::uintptr_t>(actor));Push(r);
    }
    void Drain(std::vector<Record>& out){
        out.reserve(out.size()+64);
        AcquireSRWLockExclusive(&lock_);const auto count=(std::min)(size_,std::size_t(64));
        // Worker reserves before acquiring this lock. No game callback allocates.
        for(std::size_t i=0;i<count;++i){out.push_back(queue_[head_]);head_=(head_+1)%queue_.size();--size_;}
        ReleaseSRWLockExclusive(&lock_);
    }
    std::string Json()const{return "{\"candidate\":\"Enemy-Combat-Candidate-dev14\",\"nativeAttackReplay\":false,\"authoritativeDamage\":false,\"damageHook\":"
        +std::string(damageHook?"true":"false")+",\"captured\":"+std::to_string(captured.load())+",\"written\":"+std::to_string(written.load())
        +",\"dropped\":"+std::to_string(dropped.load())+",\"writeFailures\":"+std::to_string(writeFailures.load())
        +",\"pid\":"+std::to_string(GetCurrentProcessId())+",\"limit\":"+std::to_string(Limit)+"}";}
};
inline Capture capture;
// dev4: hits on the friend's copy here (player slot 1) that some other actor caused, for P1 to send to the friend's PC.
// In the Combined dev12 captures every enemy hit on a player was this script-derived event with a known amount and
// dispatch result 1; the player's own shots on enemies returned 0. Anything else is not sent.
// dev6: most enemy hits are a second class, 0x2c518d8 (gunfire, fire, heavy hits); both keep the amount at +0x40
// (solo probe: health fell by amount x 0.5 for both). 0x2c518d8 answers 0 even when the damage lands, so the answer
// no longer gates a hit; notApplied now only counts those answers.
inline constexpr std::uintptr_t PlayerSlots=0x41227b0,HitEvent=0x2b39e80,HitEvent2=0x2c518d8;
inline bool AmountEvent(std::uint64_t type){return type==HitEvent||type==HitEvent2;}
inline std::uintptr_t game{};
inline thread_local const Record* currentDamage{};
inline thread_local unsigned replayedDamage{}; // 0 native, 1 normal host damage, 2 verified host grab finisher
struct CurrentDamage {
    const Record* previous{currentDamage};
    explicit CurrentDamage(const Record& r){currentDamage=&r;}
    ~CurrentDamage(){currentDamage=previous;}
};
struct ReplayedDamage {
    unsigned previous{replayedDamage};
    explicit ReplayedDamage(bool grab){replayedDamage=grab?2u:1u;}
    ~ReplayedDamage(){replayedDamage=previous;}
};
using CheckExecution=bool(*)(std::uintptr_t,Identity);
inline std::atomic<CheckExecution> confirmExecution{};
struct HitRecord {Identity source{};float amount{};std::uint64_t at{};bool grab{};};
class HitCapture {
    SRWLOCK lock_=SRWLOCK_INIT;std::array<HitRecord,64> queue_{};std::size_t head_{},size_{};
public:
    std::atomic<bool> enabled{};
    std::atomic<std::uint64_t> captured{},dropped{},fromPlayers{},notApplied{},unknownAmount{};
    void Push(HitRecord h){
#ifdef NR_NATIVE_COMBAT_R1
        const auto confirm=confirmExecution.load();
        if(confirm&&currentDamage&&currentDamage->eventType!=HitEvent&&h.source&&currentDamage->source==h.source){
            std::uintptr_t handle{},actor{};if(Read(game+PlayerSlots+16,handle)&&handle)Read(handle+8,actor);
            if(actor&&Body(actor)==currentDamage->actor)h.grab=confirm(actor,h.source);
        }
#endif
        if(!TryAcquireSRWLockExclusive(&lock_)){++dropped;return;}
        if(size_==queue_.size()){++dropped;ReleaseSRWLockExclusive(&lock_);return;}
        queue_[(head_+size_)%queue_.size()]=h;++size_;++captured;ReleaseSRWLockExclusive(&lock_);
    }
    unsigned Drain(std::array<HitRecord,64>& out){
        AcquireSRWLockExclusive(&lock_);const auto count=static_cast<unsigned>(size_);
        for(unsigned i=0;i<count;++i){out[i]=queue_[head_];head_=(head_+1)%queue_.size();}size_=0;ReleaseSRWLockExclusive(&lock_);return count;
    }
};
inline HitCapture hits;
// r4: health damage that lands on the P2 copy inside the current dispatch (same thread), so
// melee events without a readable amount still carry the exact landed amount.
inline thread_local float copyDamage{};inline thread_local std::uint64_t copyDamageAt{};
inline std::atomic<std::uint64_t> hitsFromHealth{},copyHealthDamage{};
using Dispatch=std::uint8_t(__fastcall*)(void*,void*);
inline std::atomic<Dispatch> originalDispatch{};
#ifdef NR_NATIVE_COMBAT_R1
// Actual player identity survives nested synchronous damage callbacks, even on the shared HUD bank.
inline const std::atomic<bool>* viewPaired{};
inline bool OnlineView(){return viewPaired&&viewPaired->load(std::memory_order_relaxed);}
inline thread_local int damageView=-1;
inline std::atomic<std::uint64_t> lastLocalDamage{},lastPeerDamage{};
inline std::atomic<unsigned> peerAtLocalHp{};
inline std::atomic<std::uint64_t> peerAtLocalActor{};
inline ActorRef LocalPlayerRef(){
    std::uintptr_t h{},a{};if(!Read(game+PlayerSlots,h)||!h||!Read(h+8,a))return {};
    const auto ref=Ref(a);return ref.identity==Handle(game+PlayerSlots)?ref:ActorRef{};
}
inline void MarkDamageView(int which,std::uint64_t t){
    if(which==0){lastLocalDamage=t;return;}
    if(which!=1)return;
    const auto ref=LocalPlayerRef();const auto health=Health(ref,game);
    peerAtLocalHp=health.valid?std::bit_cast<unsigned>(health.value):UINT_MAX;
    peerAtLocalActor=ref.identity.id;lastPeerDamage=t;
}
struct DamageViewScope{
    int previous{damageView};
    DamageViewScope()=default;
    explicit DamageViewScope(std::uint64_t target,bool loss){
        if(OnlineView()&&target&&Handle(game+PlayerSlots+16).id==target){
            damageView=1;if(loss)MarkDamageView(1,GetTickCount64());
        }
    }
    ~DamageViewScope(){damageView=previous;}
};
inline bool RemoteIndicator(int view,std::uint64_t t){
    if(view==1||damageView==1)return true;
    if(view!=0||damageView==0)return false;
    const auto peer=lastPeerDamage.load(),mine=lastLocalDamage.load();
    if(!peer||t<peer||t-peer>100||(mine&&t>=mine&&t-mine<=100))return false;
    const auto ref=LocalPlayerRef();const auto hp=Health(ref,game);
    return ref.identity.id&&ref.identity.id==peerAtLocalActor.load()&&hp.valid&&std::bit_cast<unsigned>(hp.value)==peerAtLocalHp.load();
}
#endif
inline void ConsiderHit(const Record& r,std::uint8_t answer){
    const float landed=copyDamage;const auto landedAt=copyDamageAt;copyDamage=0;copyDamageAt=0;
    if(!hits.enabled.load(std::memory_order_relaxed)||!r.actor||!r.source)return;
    const auto copy=Handle(game+PlayerSlots+16);if(!copy||copy!=r.actor)return;
    if(r.source==Handle(game+PlayerSlots)||r.source==copy){++hits.fromPlayers;return;}
    if(!AmountEvent(r.eventType)||!r.amountKnown||!(r.requestedAmount>0)||r.requestedAmount>1000){
        const auto now=GetTickCount64();
        if(landed>0&&landed<=1000&&landedAt&&now>=landedAt&&now-landedAt<=50){++hitsFromHealth;hits.Push({r.source,landed,now});return;}
        ++hits.unknownAmount;return;}
    if(answer!=1)++hits.notApplied;
    hits.Push({r.source,r.requestedAmount,GetTickCount64()});
}
using Interceptor=bool(*)(const Record&);
inline std::atomic<Interceptor> interceptor{};
#ifdef NR_NATIVE_COMBAT_R1
// One native event may synchronously dispatch another hit. Keep the shooter and
// effective damage attached to the exact invocation that authorized prediction.
struct LocalBullet {
    void* component{};nr_enemy::Key key{};nr_enemy::Link link{};ActorRef victim{};
    float hp{},requested{},effective{};bool hasEffective{},queried{},lethal{},indirect{};Identity shooter{};std::uint64_t weapon{};
    std::array<float,4> contactPoint{};
    nr_impact::Contact hostContact{};bool head{};
};
inline thread_local LocalBullet* bullet{};
using BulletObserver=void(*)(const LocalBullet&);
inline std::atomic<BulletObserver> bulletObserver{};
using ReadEnemyRoot=bool(*)(std::uintptr_t,nr_impact::Root&);
inline std::atomic<ReadEnemyRoot> bulletRoot{};
// The local stock script constructs the same full bullet-event type on its own
// stack. Carry only the retail head bit into that one dispatch.
struct ImpactHead {
    static inline thread_local ImpactHead* active{};
    ActorRef victim{};bool head{},used{};ImpactHead* previous{};
    ImpactHead(ActorRef ref,bool isHead):victim(ref),head(isHead),previous(active){active=this;}
    ~ImpactHead(){active=previous;}
    static bool Apply(std::uintptr_t caller,std::uint64_t type,std::uintptr_t actor,std::uintptr_t event){
        auto* self=active;
        if(!self||!self->head||self->used||caller!=0x64cc98||type!=HitEvent||Resolve(self->victim)!=actor||!actor)return false;
        self->used=true;
        __try{*reinterpret_cast<unsigned char*>(event+0x9b4)|=8u;return true;}
        __except(NR_FREEZE_FILTER(18, EXCEPTION_EXECUTE_HANDLER)){return false;}
    }
};
inline bool RootFor(ActorRef ref,nr_impact::Root& out){
    const auto reader=bulletRoot.load(std::memory_order_acquire);
    const auto actor=Resolve(ref);
    return actor&&reader&&reader(actor,out)&&Resolve(ref)==actor&&nr_impact::ValidRoot(out);
}
struct BulletScope {
    LocalBullet value{};LocalBullet* previous{bullet};
    BulletScope(){bullet=&value;}
    ~BulletScope(){const auto err=GetLastError();bullet=previous;if(value.component&&!value.link.host)if(auto notify=bulletObserver.load(std::memory_order_acquire))notify(value);SetLastError(err);}
};
using ContactObserver=void(*)(const Record&);
inline std::atomic<ContactObserver> contactObserver{};
#endif
inline bool BulletHeadFlag(std::uintptr_t caller,std::uintptr_t event){
    std::uint8_t flags{};
    return caller==0x11a0af3&&Read(event+0x9b4,flags)&&(flags&8u)!=0;
}
inline std::uint8_t __fastcall DispatchHook(void* event,void* victim){
    const auto incoming=GetLastError();Record r;r.kind=Kind::DamageDispatch;r.actor=Body(reinterpret_cast<std::uintptr_t>(victim));
    const auto at=reinterpret_cast<std::uintptr_t>(event);r.source=Handle(at+8);std::uintptr_t vtable{};
    if(Read(at,vtable)&&vtable>=game&&vtable-game<0xb000000)r.eventType=vtable-game;
    // Only this script-derived event's amount field has been established. Other
    // event classes stay opaque; dispatchReturn is NOT confirmed health damage.
    if(AmountEvent(r.eventType)&&Read(at+0x40,r.requestedAmount)&&std::isfinite(r.requestedAmount)
        &&r.requestedAmount>=0&&r.requestedAmount<=1000000)r.amountKnown=true;
#ifdef NR_NATIVE_COMBAT_R1
    // This native bullet call passes its full AttackInfo to Dispatch. Shorter script/melee events have no hit flags here.
    const auto caller=reinterpret_cast<std::uintptr_t>(_ReturnAddress())-game;
    ImpactHead::Apply(caller,r.eventType,reinterpret_cast<std::uintptr_t>(victim),at);
    r.bulletHead=BulletHeadFlag(caller,at);
    if(r.eventType==HitEvent&&bulletRoot.load(std::memory_order_relaxed))
        nr_impact::ReadSingle(caller,at,[](auto p,auto& v){return Read(p,v);},r.bulletContact);
    BulletScope localBullet;
    DamageViewScope restore;
    if(OnlineView()&&r.actor){
        const auto mine=Handle(game+PlayerSlots),copy=Handle(game+PlayerSlots+16);
        if(mine&&copy&&mine!=copy){damageView=r.actor==mine?0:r.actor==copy?1:-1;
            if(r.amountKnown&&r.requestedAmount>0)MarkDamageView(damageView,GetTickCount64());}
    }
    if(AmountEvent(r.eventType))Read(at+0x20,r.weaponSid);
    r.meleePresentation=r.eventType==HitEvent2&&Read(at+0x18,r.attackType)&&r.attackType==1&&
        Read(at+0x20,r.weaponSid)&&r.amountKnown&&r.requestedAmount>0&&r.requestedAmount<=1000;
    r.meleeKnown=r.meleePresentation&&nr_contact::KnownWeapon(r.weaponSid);
    const auto victimRef=r.meleePresentation?Ref(reinterpret_cast<std::uintptr_t>(victim)):ActorRef{};
    const auto before=r.meleePresentation?Health(victimRef,game):HealthSample{};
#endif
    const CurrentDamage damage(r);
    if(const auto intercept=interceptor.load(std::memory_order_acquire);intercept&&intercept(r)){
        r.suppressed=true;capture.Push(r);SetLastError(incoming);return 0;
    }
    SetLastError(incoming);const auto answer=originalDispatch.load(std::memory_order_acquire)(event,victim);const auto outgoing=GetLastError();
#ifdef NR_NATIVE_COMBAT_R1
    if(r.meleePresentation&&before.valid){const auto after=Health(victimRef,game);
        if(after.valid&&after.value<=before.value){r.healthPairKnown=true;r.healthBefore=before.value;r.healthAfter=after.value;
            if(const auto observer=contactObserver.load(std::memory_order_acquire))observer(r);}}
#endif
    r.dispatchReturn=answer;capture.Push(r);ConsiderHit(r,answer);SetLastError(outgoing);return answer;
}
inline std::string Json(const Record& r){
    const auto n=[](auto value){return std::to_string(value);};
    return "{\"seq\":"+n(r.sequence)+",\"tick\":"+n(r.at)+",\"kind\":\""+Name(r.kind)+"\",\"run\":"+n(r.context.run)
        +",\"encounter\":"+n(r.context.encounter)+",\"book\":"+n(r.context.book)+",\"host\":"+(r.context.host?"true":"false")
        +",\"actorId\":"+n(r.actor.id)+",\"generation\":"+n(r.actor.generation)+",\"spawner\":"+n(r.spawner)+",\"occurrence\":"+n(r.occurrence)
        +",\"targetId\":"+n(r.target)+",\"targetLocalSlot\":"+n(r.targetSlot)+",\"sourceId\":"+n(r.source.id)+",\"sourceGeneration\":"+n(r.source.generation)
        +",\"eventTypeRva\":"+n(r.eventType)+",\"nativeCallerRva\":"+n(r.nativeCaller)+",\"dispatchReturn\":"+n(r.dispatchReturn)+",\"nativeMode\":"+n(r.nativeMode)
        +",\"suppressed\":"+(r.suppressed?"true":"false")+",\"requestedAmount\":"+(r.amountKnown?n(r.requestedAmount):"null")+",\"sampledHealth\":"+(r.healthKnown?n(r.sampledHealth):"null")
        +",\"attackType\":"+n(r.attackType)+",\"weaponSid\":"+n(r.weaponSid)+",\"meleeKnown\":"+(r.meleeKnown?"true":"false")
        +",\"healthBefore\":"+(r.healthPairKnown?n(r.healthBefore):"null")+",\"healthAfter\":"+(r.healthPairKnown?n(r.healthAfter):"null")+"}";
}
}
