// SPDX-License-Identifier: GPL-3.0-only
// Twelve Weeks 461f22bc, NEVT_FIRE_SHOT and the player ProcessWeapon path in tools/ext/t2r-ext.c.
#pragma once
#include "player_shot_events.hpp"
#include "retail_pins.hpp"
#include "equipment_observation.hpp"
#include "tw_player_locator.hpp"
#include "enemy_evaluation_fiber.hpp"
#include "melee_audio.hpp"
#include "player_shot_sound.hpp"
#include <optional>

namespace standalone::player_fire_twelve_weeks {
namespace shot=player_shots;
namespace actor=r15_audio::identity;
namespace mem=native_join::native;
namespace pins=tw_player_inputs::detail;
using Ptr=std::uintptr_t;
using Id=std::uint64_t;
using Pin=pins::Pin;
inline constexpr Pin Fire{"player ProcessWeapon fire",0x1182940,0x97,0xa3d86a029a349067ULL};
inline constexpr Pin Canonical{"Twelve Weeks FIRE_SHOT origin and generation check",0x1182d46,0x46,0xd216bf6afce3d49aULL};
inline constexpr Pin WorldJoint{"stock world muzzle or silencer joint",0x1185b30,0xbb,0xef1ddf76fa7d9bcfULL};
inline constexpr Pin WorldJointCall{"canonical shot requests the world muzzle joint",0x11829c4,0x28,0xece016029655b78fULL};
inline constexpr Pin ClearPending{"native commit retires the queued shot",0x11835dd,0x83,0x17b91cf7b53cd72aULL};
inline constexpr Pin Dispatch{"immediate dispatch and clip debit",0x1182e45,0x49,0xff0fe52df6d7a49aULL};
inline constexpr Pin EmitCall{"ignored return from the stock physics emitter",0x118382a,0x2e,0x26f13b408094ae95ULL};
inline constexpr Pin Debit{"spend one round on the current weapon",0x117f850,0x35,0x8961768e85172160ULL};
inline constexpr Pin ClipStep{"clip subtraction and last-round branch",0x117f905,0x25,0x6c019ed6db0123b7ULL};
inline constexpr Pin Init{"character fire arguments",0x467800,0x104,0x74d16abfa3767c92ULL};
inline constexpr Pin Cast{"ProcessWeapon type cast",0x1184b30,0x29,0xe5a898858f4e71f1ULL};
inline constexpr Pin Special{"separate continuous-fire weapon path",0x11856d0,0x5b,0x6b1e0ae11591701fULL};
inline constexpr Pin Silencer{"actual gun suppressor selection",0x1189d10,0x66,0x0b2410716154e7fcULL};
inline constexpr Pin Ammo{"equipped weapon ammunition",0x1185160,0x40,0x2cbd690a8570029aULL};
inline constexpr Pin CueSettings{"sound settings on this weapon",0x1164100,0x26,0x5f0b4f34e8f6b04eULL};
inline constexpr Pin Bank{"ammo and suppressor specific player cue",0x1184256,0x59,0x0b8f347415109a8bULL};
inline constexpr Pin HeldType{"player type check on actual holder",0x118431a,0x2f,0x40be2cb5fc5c9de6ULL};
inline constexpr Pin BankSelection{"stock player mix selection",0x118444c,0x48,0x84c87e0b9f6f9d6eULL};
inline constexpr Pin Wear{"suppressor wear and timestamp",0x1182ed6,0x25,0x6183495c429222feULL};
inline constexpr Ptr Projectile=0x118cef0,Commit=retail::human_replication::CommitShot.rva;
using FireFn=void(__fastcall*)(Ptr,Ptr);
using DebitFn=void(__fastcall*)(Ptr);
inline FireFn stockFire{};
inline DebitFn stockDebit{};
inline std::atomic<bool> projectileGuardInstalled{};

inline bool Verify(Ptr base){
    if(!pin_match::Matches(base,retail::human_replication::CopyShot)||
       !pin_match::Matches(base,retail::human_replication::CommitShot))return false;
    for(const auto& pin:{Fire,Canonical,WorldJoint,WorldJointCall,ClearPending,Dispatch,EmitCall,Debit,ClipStep,Init,Cast,Special,Silencer,Ammo,CueSettings,Bank,HeldType,BankSelection,Wear})
        if(!pins::Matches(base,pin))return false;
    return tw_player_locator::MatchImagePointers(base,[base](Ptr code){
        for(const auto off:{0x2da3df0,0x2dae510}){
            Ptr f{},c{},p{},joint{};
            if(!actor::Read(base+off+0xc38,f)||!actor::Read(base+off+0xc68,c)||!actor::Read(base+off+0xc70,p)||!actor::Read(base+off+0xc58,joint)||
               f!=code+Fire.rva||c!=code+Commit||p!=code+Projectile||joint!=code+WorldJoint.rva)return false;
        }
        return true;
    });
}
struct Gun {
    shot::Context context{};shot::BodyPair pair{};actor::Body who{};
    Ptr actor{},gun{};Id weapon{},ammo{};unsigned style{};
    bool Peer()const{return who==pair.remote;}
};
inline bool PlayerType(Ptr p){
    unsigned bit{};Ptr table{};Id flags{};
    return actor::Read(mem::game+0x4122508,bit)&&bit<4096&&actor::Read(p+0x40,table)&&table&&
           actor::Read(table+0x28+8*(bit/64),flags)&&((flags>>(bit%64))&1);
}
struct Details {Id ammo{};unsigned style{};bool continuous{};};
inline bool GunDetails(Ptr gun,Details& d){
    using Convert=Ptr(__fastcall*)(Ptr);
    using GetId=Id*(__fastcall*)(Ptr,Id*);
    using Query=bool(__fastcall*)(Ptr);
    __try{
        if(reinterpret_cast<Convert>(mem::game+Cast.rva)(gun)!=gun)return false;
        Id result{};
        auto* current=reinterpret_cast<GetId>(mem::game+Ammo.rva)(gun,&result);
        if(current!=&result)return false;
        d.ammo=result;
        d.style=reinterpret_cast<Query>(mem::game+Silencer.rva)(gun)?3u:1u;
        d.continuous=reinterpret_cast<Query>(mem::game+Special.rva)(gun);
        return true;
    }__except(NR_FREEZE_FILTER(114, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool SamePlace(const Gun& g,Id now){
    const auto scope=shot::channel.Current(now);
    return scope.Fresh(now)&&scope.Same(g.context)&&scope.binding==g.context.binding&&shot::channel.Bodies(now)==g.pair;
}
inline bool SameHolder(const Gun& g){
    if(actor::Resolve(g.who)!=g.actor)return false;
    const auto item=equipment::Selected({g.who.entry,g.who.generation},g.actor);
    Ptr inv{};
    return item.valid&&!item.switching&&item.object==g.gun&&item.id==g.weapon&&
        actor::Read(g.gun+0x4b0,inv)&&inv&&actor::Handle(inv+0x10)==g.who;
}
inline std::optional<Gun> Bound(Ptr gun,actor::Body who,Id now){
    if(!shot::channel.Enabled()||!gun||!who)return {};
    Gun g;g.context=shot::channel.Current(now);g.pair=shot::channel.Bodies(now);g.gun=gun;g.who=who;
    if(!g.context.Fresh(now)||!g.pair||(who!=g.pair.local&&who!=g.pair.remote))return {};
    g.actor=actor::Resolve(who);
    const auto other=actor::Resolve(who==g.pair.local?g.pair.remote:g.pair.local);
    if(!g.actor||!other||g.actor==other||!PlayerType(g.actor))return {};
    Ptr vt{},fire{},emit{},commit{},joint{};Details details;
    if(!actor::Read(gun+0x840,g.weapon)||!g.weapon||g.weapon==shot::FlamethrowerItem||shot::IsThrownItem(g.weapon)||!SameHolder(g)||
       !actor::Read(gun,vt)||!actor::Read(vt+0xc38,fire)||fire!=mem::game+Fire.rva||
       !actor::Read(vt+0xc70,emit)||emit!=mem::game+Projectile||!actor::Read(vt+0xc68,commit)||commit!=mem::game+Commit||
       !actor::Read(vt+0xc58,joint)||joint!=mem::game+WorldJoint.rva||
       !GunDetails(gun,details)||details.continuous)return {};
    g.ammo=details.ammo;g.style=details.style;return g;
}
inline shot::Event Source(const Gun& g,Ptr args){
    shot::Event e;e.kind=shot::Kind::Fire;e.cue=g.weapon;e.joint=g.ammo;e.style=static_cast<std::uint8_t>(g.style);
    std::uint8_t has{};shot::Vec v{};
    if(actor::Read(args+0x10,has)&&has&&actor::Read(args,v)&&shot::Bounded(v,100000.f)){e.destination=v;e.origin|=4;}
    if(actor::Read(g.gun+0xf30,has)&&has&&actor::Read(g.gun+0xf40,v)&&shot::Bounded(v,20000.f)&&shot::Squared(v)>.0001f){
        e.direction=v;e.origin|=8;
    }
    return e;
}
inline bool CopyWorld(shot::Event& e,native_join::Body world){
    world.v[3]=1.f; // A pose read through an attached parent can carry any w.
    if(!native_join::ValidBody(world))return false;
    std::copy_n(world.v.begin(),3,e.start.begin());e.origin|=1;
    std::array<float,4> q{};std::copy_n(world.v.begin()+4,4,q.begin());
    if(shot::UnitRotation(q)){e.rotation=q;e.origin|=2;}
    return true;
}
inline void Origin(shot::Event& e,Ptr gun){
    if((e.origin&3)==3||!mem::game)return;
    // The upstream wire labels +f10/+f20 ori/org, then ignores them. Retail stores a
    // gun-relative offset and rotation there. Its 0xc58 muzzle/silencer joint is in world space.
    using Joint=native_join::Body*(__fastcall*)(Ptr,native_join::Body*);
    alignas(16) native_join::Body world{};
    __try{if(reinterpret_cast<Joint>(mem::game+WorldJoint.rva)(gun,&world)==&world)CopyWorld(e,world);}
    __except(NR_FREEZE_FILTER(115, EXCEPTION_EXECUTE_HANDLER)){}
}
inline bool SameShot(const shot::Event& a,const shot::Event& b){
    if(a.cue!=b.cue||(a.joint&&b.joint&&a.joint!=b.joint)||(a.style&&b.style&&a.style!=b.style))return false;
    if((a.origin&b.origin&4)!=0){
        const shot::Vec diff{a.destination[0]-b.destination[0],a.destination[1]-b.destination[1],a.destination[2]-b.destination[2]};
        if(shot::Squared(diff)>1.f)return false;
    }
    return true;
}
struct Credits {
    struct Row {shot::Context context{};actor::Body who{};Ptr gun{};shot::Event event{};Id at{};bool network{},rendered{};};
    std::array<Row,64> rows{};unsigned cursor{};
    std::optional<bool> Take(const Gun& g,const shot::Event& e,Id now,bool network){
        Row* best{};
        for(auto& r:rows){
            if(!r.at||r.network!=network||r.who!=g.who||r.gun!=g.gun||!r.context.Same(g.context)||
               r.context.binding!=g.context.binding||LocalObservationAge(now,r.at)>180||!SameShot(r.event,e))continue;
            if(!best||r.at<best->at)best=&r;
        }
        if(!best)return {};
        const bool played=best->rendered;*best={};return played;
    }
    void Add(const Gun& g,const shot::Event& e,Id now,bool network,bool shown){
        rows[cursor++%rows.size()]={g.context,g.who,g.gun,e,now,network,shown};
    }
};
inline Credits credits;
struct ActiveFires {
    struct Row {Gun g{};shot::Event e{};Id token{};bool wire{},matched{};};
    std::array<Row,32> rows{};Id serial{};
    Id Begin(const Gun& g,const shot::Event& e,bool wire){
        Row* open{};
        for(auto& row:rows){
            if(!row.token){if(!open)open=&row;continue;}
            if(row.g.gun!=g.gun||row.g.who!=g.who)continue;
            if(!wire&&row.wire&&!row.matched&&row.g.context.binding==g.context.binding&&
               row.g.context.Same(g.context)&&SameShot(row.e,e))row.matched=true;
            return 0;
        }
        if(!open||serial==UINT64_MAX)return 0;
        const auto token=++serial;*open={g,e,token,wire,false};return token;
    }
    bool Release(Id token){
        for(auto& row:rows)if(token&&row.token==token){
            const bool matched=row.matched;row={};return matched;
        }
        return false;
    }
};
inline ActiveFires activeFires;
inline std::mutex peerFires;
// The stock character fire can run engine work. Keep the mutex only around the
// credit/reservation update. A shifted engine fiber must never unlock another thread's mutex.
struct Claim {
    Id token{};std::optional<bool> covered{};
    void Begin(const Gun& g,const shot::Event& e,bool wire,Id now){
        std::lock_guard guard(peerFires);
        covered=credits.Take(g,e,now,!wire);
        if(!covered)token=activeFires.Begin(g,e,wire);
    }
    void Finish(const Gun& g,const shot::Event& e,Id now,bool wire,bool shown){
        if(!token)return;
        std::lock_guard guard(peerFires);
        if(!activeFires.Release(token))credits.Add(g,e,now,wire,shown);
        token=0;
    }
    ~Claim(){if(token){std::lock_guard guard(peerFires);activeFires.Release(token);}}
};
struct Scope {
    Gun holder{};mutable shot::Event event{};bool wire{};
    mutable unsigned stopped{},debits{},sound{},muzzle{};mutable bool entered{};
    mutable Ptr pendingSound{};mutable unsigned pendingGeneration{};
    mutable Id worldSource{},deferredCue{};
    bool tagTrails{};unsigned generation{};Ptr parameters{};mutable bool committing{};
};
inline r21_enemy_evaluation::FiberValues<Scope> scopes;
#include "player_discharge.inl"
inline std::atomic<Id> owners{},submitted{},projectiles{},clipDebits{},actualSound{},actualMuzzle{},already{},silent{},forcedCues{},gearWait{};
inline bool Observed(const Scope& s){return s.sound||s.muzzle;}
inline bool Subject(const Scope& s,Ptr gun,Ptr body){
    return s.holder.Peer()&&s.holder.gun==gun&&s.holder.actor==body;
}
inline void ObservedMuzzle(Ptr gun,Ptr body){
    if(!scopes.Any())return;
    if(const auto* s=scopes.Current();s&&Subject(*s,gun,body)){++s->muzzle;++actualMuzzle;}
}
inline void OwnerWorld(Ptr gun,Ptr body,const native_join::Body& world){
    if(!scopes.Any())return;
    if(const auto* scope=scopes.Current();scope&&!scope->holder.Peer()&&scope->holder.gun==gun&&scope->holder.actor==body)
        CopyWorld(scope->event,world);
}
inline void ObservedSound(Ptr body,r20_melee_audio::SoundState state,Ptr token,unsigned generation){
    if(!scopes.Any())return;
    if(const auto* s=scopes.Current();s&&s->holder.Peer()&&s->holder.actor==body){
        if(state==r20_melee_audio::SoundState::Ready){++s->sound;++actualSound;}
        else if(state==r20_melee_audio::SoundState::Pending&&token&&generation){s->pendingSound=token;s->pendingGeneration=generation;}
    }
}
inline bool AuthoredMuzzle(Ptr gun,Ptr body,native_join::Body& pose){
    if(!scopes.Any())return false;
    const auto* s=scopes.Current();
    if(!s||!s->wire||!Subject(*s,gun,body)||!(s->event.origin&3))return false;
    if(s->event.origin&1)std::copy_n(s->event.start.begin(),3,pose.v.begin());
    if(s->event.origin&2)std::copy_n(s->event.rotation.begin(),4,pose.v.begin()+4);
    return native_join::ValidBody(pose);
}
// Only the signed replica's verified physical gun may use its player audio bank here. The
// stock selector picks +0x68 for suppressed shots or the +0x58 ammo table for ordinary shots.
inline Id PlayerCueFromSettings(Ptr settings,Id ammo,unsigned style){
    if(!settings)return 0;
    Id value{};
    if(style==3)return actor::Read(settings+0x68,value)?value:0;
    Ptr table{},list{};int count{};
    if(style!=1||!actor::Read(settings+0x58,table)||!table||!actor::Read(table,count)||count<1||count>128||
       !actor::Read(table+8,list)||!list)return 0;
    for(int i=0;i<count;++i){std::array<Id,2> entry{};
        if(!actor::Read(list+16*i,entry))return 0;
        if(entry[0]==ammo&&entry[1])return entry[1];
        if(!entry[0])value=entry[1];
    }
    return value;
}
inline Id ActualPlayerCue(Ptr gun,Id ammo,unsigned style){
    using Settings=Ptr(__fastcall*)(Ptr);
    Ptr settings{};__try{settings=reinterpret_cast<Settings>(mem::game+CueSettings.rva)(gun);}
    __except(NR_FREEZE_FILTER(116, EXCEPTION_EXECUTE_HANDLER)){return 0;}
    return PlayerCueFromSettings(settings,ammo,style);
}
inline std::optional<Id> AtConstructor(Ptr site,Ptr ownerHandle,Id original){
    if((site!=0x1184570&&site!=0x1184873)||!scopes.Any())return {};
    const auto* s=scopes.Current();
    if(!s||!s->wire||!s->holder.Peer()||!SameHolder(s->holder))return {};
    // R8 is a ProcessHandle for the gun. Both stock constructors bind their sound to it in mode 2.
    mem::Handle h{};
    if(!actor::Read(ownerHandle,h)||mem::Resolve(h)!=s->holder.gun)return {};
    const auto player=ActualPlayerCue(s->holder.gun,s->holder.ammo,s->holder.style);
    const Id source=player?player:original;
    const Id cue=player_shot_sound::ReplicaCue(source,s->event.objectId!=0);
    gunfire_audio::journal.Note({s->holder.weapon,source,cue,gunfire_audio::Route::ReplicaConstructor,
        player?gunfire_audio::Bank::Selected:gunfire_audio::Bank::Missing,s->holder.style,original},gunfire_audio::Result::Selected);
    s->worldSource=s->event.objectId&&player&&player_shot_sound::WorldOnly(player)?player:0;
    if(player&&player!=original)++forcedCues;
    return cue;
}
// Only a matching stock discharge can request this fallback. Do not create
// another process inside the spawn hook or release a listener-centred mix.
inline bool DeferWorld(const Scope& s,Ptr gun,Ptr body,Id cue){
    if(!s.wire||!Subject(s,gun,body)||!cue||cue!=s.worldSource||!(s.event.origin&1)||
       !shot::Bounded(s.event.start,100000.f))return false;
    s.deferredCue=cue;
    return true;
}
// Emit is downstream from the genuine gun report and upstream of projectile, hitscan and splash.
// The stock enclosing 0xc68 caller explicitly ignores the return and proceeds with its art.
inline bool Emitting(Ptr gun,Ptr body,Ptr args,Id now){
    if(!shot::channel.Enabled()&&!scopes.Any())return false;
    const auto who=actor::Handle(args+0x40);
    if(const auto* s=scopes.Current();s&&s->holder.gun==gun&&s->holder.actor==body&&s->holder.who==who&&args==gun+0xdb0){
        if(!s->wire&&s->entered)Origin(s->event,gun);
        if(!s->holder.Peer())return false;
        ++s->stopped;++projectiles;return true;
    }
    // An animation can independently submit the same replica's weapon. Its gameplay projectile also
    // belongs to the owner. This covers a stock deferred emission after the cosmetic call returned.
    const auto pair=shot::channel.Bodies(now);
    if(!pair||who!=pair.remote||actor::Resolve(who)!=body||args!=gun+0xdb0)return false;
    const auto g=Bound(gun,who,now);
    if(!g||!g->Peer())return false;
    ++projectiles;return true;
}
inline void __fastcall DebitHook(Ptr gun){
    const auto incoming=GetLastError();
    if(scopes.Any()){
        const auto* s=scopes.Current();
        if(s&&s->holder.Peer()&&s->holder.gun==gun){++s->debits;++clipDebits;SetLastError(incoming);return;}
    }
    SetLastError(incoming);stockDebit(gun);
}
struct Call {Scope* scope{};Ptr args{};};
inline void __fastcall Forward(void* payload){
    const auto& call=*static_cast<Call*>(payload);
    if(scopes.Current()!=call.scope)return;
    auto& scope=*call.scope;const auto& g=scope.holder;
    const auto incoming=GetLastError();
    scope.parameters=call.args;
    const bool numbered=!scope.wire&&scope.event.objectId&&g.who==g.pair.local;
    const bool armed=numbered&&Armed(g.gun);
    scope.entered=true;SetLastError(incoming);stockFire(g.gun,call.args);
    const auto after=GetLastError();
    if(numbered){
        const auto slot=g.gun+ParametersOffset;
        // Stock may finish populating the record after its parameter copy.
        // Never overwrite a different shot queued by a nested call.
        if(Armed(g.gun)&&Chosen(scope).Current(GetTickCount64())){
            const auto saved=records.Find(slot,GetTickCount64());
            if((!saved.choice&&!armed)||saved.choice.number==scope.event.objectId)
                records.Save(slot,Chosen(scope));
        }else records.Forget(slot,scope.event.objectId);
        SetLastError(after);
    }
    if(scope.wire&&!scope.stopped){
        // 0xc38 normally calls 0xc68 immediately when the gun shares the current update
        // stamp. Otherwise it leaves the copied parameters pending. Finish that precise
        // shot here on the same fiber. The stock commit consumes gun+0xd9c before Emit.
        std::uint8_t pending{};
        if(actor::Read(g.gun+0xd9c,pending)&&pending==1&&actor::Handle(g.gun+0xdb0+0x40)==g.who&&SameHolder(g)){
            reinterpret_cast<CommitFn>(mem::game+Commit)(g.gun,g.actor,true);
        }
    }
}
inline void __fastcall Hook(Ptr gun,Ptr args){
    const auto incoming=GetLastError();
    if(!shot::channel.Enabled()){SetLastError(incoming);stockFire(gun,args);return;}
    const auto now=GetTickCount64();const auto g=Bound(gun,actor::Handle(args+0x40),now);
    if(!g){SetLastError(incoming);stockFire(gun,args);return;}
    Scope scope{*g,Source(*g,args)};Call call{&scope,args};
    BeginDischarge(scope,args);
    Claim claim;
    if(g->Peer()){
        claim.Begin(*g,scope.event,false,now);
        if(!claim.token){++already;SetLastError(incoming);return;}
    }
    SetLastError(incoming);scopes.Within(&scope,Forward,&call);
    const auto after=GetLastError();
    if(!scope.entered){SetLastError(incoming);stockFire(gun,args);return;}
    if(SamePlace(*g,GetTickCount64())&&SameHolder(*g)){
        if(!(scope.event.origin&1))Origin(scope.event,gun);
        if(g->Peer())claim.Finish(*g,scope.event,now,false,Observed(scope));
        else if(shot::channel.Publish(g->context,scope.event,now))++owners;
    }
    SetLastError(after);
}
struct alignas(16) Args {std::array<std::uint8_t,0x200> data{};};
inline bool BuildArgs(Args& args,const Gun& g,const shot::Event& event){
    using Build=void(__fastcall*)(void*,Ptr,int);
    __try{reinterpret_cast<Build>(mem::game+Init.rva)(&args,g.actor,0);}
    __except(NR_FREEZE_FILTER(117, EXCEPTION_EXECUTE_HANDLER)){return false;}
    const auto ptr=reinterpret_cast<Ptr>(&args);
    if(actor::Handle(ptr+0x40)!=g.who)return false;
    if(event.origin&4){
        const std::array<float,4> target{event.destination[0],event.destination[1],event.destination[2],event.destination[1]};
        std::memcpy(args.data.data(),target.data(),sizeof(target));args.data[0x10]=1;
    }
    return true;
}
struct WearValues {std::int32_t count{};Id at{};};
inline bool ReadWear(Ptr gun,WearValues& w){return actor::Read(gun+0xcc0,w.count)&&actor::Read(gun+0xcc8,w.at);}
inline void RestoreWear(const Gun& g,const WearValues& previous){
    WearValues now{};
    if(!SameHolder(g)||!ReadWear(g.gun,now)||now.count>previous.count||now.count<0)return;
    if(now.count!=previous.count)mem::Write(g.gun+0xcc0,previous.count);
    if(now.at!=previous.at)mem::Write(g.gun+0xcc8,previous.at);
}
struct LaunchLatch {std::uint8_t armed{};std::array<float,4> velocity{};};
inline bool SetLaunch(Ptr gun,const shot::Event& event,LaunchLatch& previous){
    if(!actor::Read(gun+0xf30,previous.armed)||!actor::Read(gun+0xf40,previous.velocity))return false;
    if(!(event.origin&8))return mem::Write(gun+0xf30,std::uint8_t{0});
    const std::array<float,4> v{event.direction[0],event.direction[1],event.direction[2],0.f};
    if(!mem::Write(gun+0xf40,v))return false;
    if(mem::Write(gun+0xf30,std::uint8_t{1}))return true;
    mem::Write(gun+0xf40,previous.velocity);return false;
}
inline void FinishRequest(const Gun& g,const LaunchLatch& original){
    if(!SameHolder(g))return;
    mem::Write(g.gun+0xf40,original.velocity);mem::Write(g.gun+0xf30,original.armed);
    // A native fault must not arm a later trigger pull on this replica. Preflight
    // requires that there was no pending shot on entry.
    std::uint8_t pending{};
    if(actor::Read(g.gun+0xd9c,pending)&&pending==1&&actor::Handle(g.gun+0xdb0+0x40)==g.who)
        mem::Write(g.gun+0xd9c,std::uint8_t{0});
}
inline bool SafeForward(Scope& scope,Args& args){
    Call call{&scope,reinterpret_cast<Ptr>(&args)};
    __try{scopes.Within(&scope,Forward,&call);return scope.entered;}
    __except(NR_FREEZE_FILTER(118, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool Compatible(const shot::Event& e,Id weapon,Id ammo,unsigned style){
    return e.cue==weapon&&(!e.joint||e.joint==ammo)&&(!e.style||e.style==style);
}
inline shot::Presentation PendingSound(const shot::SoundAttempt& attempt){
    Ptr p{},back{};unsigned gen{};std::int64_t state{-1};
    if(!attempt.entry||!attempt.generation||!actor::Read(attempt.entry+8,p)||!p||!actor::Read(p+0x80,back)||back!=attempt.entry||
       !actor::Read(p+0x94,gen)||gen!=attempt.generation||!actor::Read(p+0x668,state))return shot::Presentation::Dropped;
    const auto result=r20_melee_audio::Readiness(state,true);
    return result==r20_melee_audio::SoundState::Ready?shot::Presentation::Played:
        result==r20_melee_audio::SoundState::Pending?shot::Presentation::Pending:shot::Presentation::Dropped;
}
inline shot::Presentation Present(const shot::Event& e,const shot::BodyPair& bodies,shot::SoundAttempt& attempt,Id now){
    using Result=shot::Presentation;
    if(e.kind!=shot::Kind::Fire||!shot::Valid(e)||!bodies||!projectileGuardInstalled.load())return Result::Dropped;
    const auto peer=actor::Resolve(bodies.remote);
    if(!peer||!actor::Resolve(bodies.local)||shot::channel.Bodies(now)!=bodies)return Result::Pending;
    if(attempt.bank){
        const auto state=PendingSound(attempt);
        if(state==Result::Played)++actualSound;
        return state;
    }
    const auto gear=equipment::Selected({bodies.remote.entry,bodies.remote.generation},peer);
    if(!gear.valid||gear.switching||gear.id!=e.cue||!gear.object){++gearWait;return Result::Pending;}
    const auto g=Bound(gear.object,bodies.remote,now);
    if(!g||!g->Peer()||g->pair!=bodies||!Compatible(e,g->weapon,g->ammo,g->style)){++gearWait;return Result::Pending;}
    attempt.observedWeapon=g->weapon;
    Claim claim;claim.Begin(*g,e,true,now);
    if(claim.covered){++already;return *claim.covered?Result::Played:Result::Dropped;}
    if(!claim.token)return Result::Pending;
    Args args;WearValues wear{};LaunchLatch latch{};std::uint8_t pending{};
    if(!stockFire||!ReadWear(g->gun,wear)||!BuildArgs(args,*g,e)||!actor::Read(g->gun+0xd9c,pending)||pending||
       !SamePlace(*g,GetTickCount64())||!SameHolder(*g)||!SetLaunch(g->gun,e,latch))return Result::Pending;
    // Never enter the force-fire arm twice. No global input or local-seat inventory native runs.
    attempt.bank=1;Scope scope{*g,e,true};const auto incoming=GetLastError();
    const bool entered=SafeForward(scope,args);
    FinishRequest(*g,latch);
    if(scope.entered){++submitted;RestoreWear(*g,wear);}
    if(entered&&scope.stopped&&scope.deferredCue&&!scope.sound&&!scope.pendingSound&&
       SamePlace(*g,GetTickCount64())&&SameHolder(*g))r15_audio::PresentFireSound(scope);
    const bool shown=entered&&Observed(scope);
    gunfire_audio::journal.Note({attempt.observedWeapon,0,0,gunfire_audio::Route::Fire,gunfire_audio::Bank::Unknown,e.style,0,e.cue},
        scope.sound?gunfire_audio::Result::Ready:scope.pendingSound?gunfire_audio::Result::Pending:
        scope.muzzle?gunfire_audio::Result::MuzzleOnly:gunfire_audio::Result::NoLayer);
    if(scope.entered)claim.Finish(*g,e,now,true,shown);
    if(!shown&&entered&&scope.pendingSound){
        attempt.entry=scope.pendingSound;attempt.generation=scope.pendingGeneration;
        SetLastError(incoming);return Result::Pending;
    }
    if(!shown)++silent;
    SetLastError(incoming);return shown?Result::Played:Result::Dropped;
}
inline std::string StatusFields(){
    return ",\"twFireCaptured\":"+std::to_string(owners.load())+",\"twFireEntered\":"+std::to_string(submitted.load())+
        ",\"twFireProjectilesSuppressed\":"+std::to_string(projectiles.load())+",\"twFireClipDebitsSuppressed\":"+std::to_string(clipDebits.load())+
        ",\"twFireSoundObserved\":"+std::to_string(actualSound.load())+",\"twFireMuzzleObserved\":"+std::to_string(actualMuzzle.load())+
        ",\"twFireStockCovered\":"+std::to_string(already.load())+",\"twFireNoObservedLayer\":"+std::to_string(silent.load())+
        ",\"twFireCueSelections\":"+std::to_string(forcedCues.load())+",\"twFireEquipmentWait\":"+std::to_string(gearWait.load());
}
}

