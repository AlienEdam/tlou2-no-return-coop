#pragma once
#include "shield_state.hpp"
#include "enemy_weapons_native.hpp"
#include "enemy_shot_params.hpp"
#include "enemy_evaluation_fiber.hpp"
#include "player_fire_twelve_weeks.hpp"
#include "human_fire_native.hpp"

namespace standalone::enemy_shots {
namespace mem=native_join::native;
using Ptr=std::uintptr_t;
using Actor=guest_combat::Actor;
using Pin=encounter_start_pin::Target;
inline constexpr Pin EmitSite{"firearm projectile emission",0x118cef0,84,0xd20e2c1311c35353ULL};
inline constexpr Pin AttemptSite{"enemy fire at target",0x4e2be0,115,0x4305b0154fa46bedULL};
inline constexpr auto CopySite=retail::human_replication::CopyShot;
inline constexpr auto CommitSite=retail::human_replication::CommitShot;
inline constexpr Pin Settings{"resolve firearm settings",0x1161a40,35,0xac4826949ffe891cULL};
inline constexpr Pin NativeAim{"NPC supplies target handle and aim point",0x4e48fb,37,0xcd7727693f930e9dULL};
inline constexpr Pin VictimSite{"world bullet dispatch to victim",0x11a0ac0,56,0x564c4a7f1b98104eULL};
using EmitFn=Ptr(__fastcall*)(Ptr,Ptr,Ptr,Ptr,float);
using AttemptFn=Ptr(__fastcall*)(Ptr,Ptr,Ptr,std::uint8_t);
using CopyFn=Ptr(__fastcall*)(Ptr,const void*);
using CommitFn=void(__fastcall*)(Ptr,Ptr,bool);
inline EmitFn stockEmit{};inline AttemptFn stockAttempt{};
struct Context {
    Link link{};Id scope{};Binding binding{};Actor npc{};Ptr shooter{},gun{};
    Id weapon{};std::array<Ptr,2> seats{};bool localHuman{},aiHandoff{};
};
inline bool Ordinary(){return !native_join::practiceProfile&&native_join::shared.actorAllowed&&enemies::worldActive;}
inline bool GunMethod(Ptr gun){
    Ptr table{},method{};return mem::game&&mem::Read(gun,table)&&table>=mem::game+0x2a8c000&&table<=mem::game+0x35407d4-0xc70&&
        mem::Read(table+0xc68,method)&&method==mem::game+CommitSite.rva;
}
inline std::optional<Context> Bound(Ptr shooter,Id now,bool needGun,Gate* failure=nullptr,bool projectile=false,bool issuedHandoff=false){
    const auto fail=[&](Gate reason)->std::optional<Context>{if(failure)*failure=reason;return {};};
    if(!shooter)return fail(Gate::Shooter);
    if(!Ordinary())return fail(Gate::Authority);
    if(!enemy_weapons::Supported(shooter)&&!(projectile&&enemy_animation::Family(shooter)==2))return fail(Gate::ShooterType);
    Context c;c.scope=enemies::scopeVersion.load();c.link=enemies::CurrentLink();
    if(!c.link.Fresh(now))return fail(Gate::Authority);
    c.npc=guest_combat::Identify(shooter);c.shooter=shooter;
    const auto view=enemies::FindActor(c.npc);const auto target=r15_awareness::Paired(view,c.link);
    unsigned slot{};enemy_animation::Map map{};
    if(!c.npc.Matches(shooter))return fail(Gate::Generation);
    const bool human=enemy_animation::Family(shooter)==2;
    const auto life=ShooterLife(view,c.link,projectile||(human&&!c.link.host),[&]{
        return enemy_death::retail::ReadBound(mem::game,shooter,c.npc.id,c.npc.handle.generation)==enemy_death::Life::Alive;
    });
    if(life!=Gate::None)return fail(life);
    if(!target||view.key.id!=c.npc.id)return fail(Gate::LocalId);
    c.localHuman=human&&!c.link.host&&r97_commands::LocalHumanOwner(c.scope,target.spawner,target.ordinal,now,&c.aiHandoff);
    const bool mapped=enemy_animation::Find(shooter,0,0,slot,map);
    const auto gate=MapGate(mapped?&map:nullptr,view,c.scope,c.npc.handle.generation,c.localHuman||projectile||(human&&!c.link.host&&issuedHandoff));
    if(gate!=Gate::None)return fail(gate);
    if(projectile&&!human)return fail(Gate::ShooterType);

    c.seats={mem::Player(0),mem::Player(1)};
    const auto first=guest_combat::Identify(c.seats[0]),second=guest_combat::Identify(c.seats[1]);
    c.binding={target,view.key.book,r20_awareness::Identity(c.npc),r20_awareness::Identity(first),r20_awareness::Identity(second)};
    if(!c.binding.Valid(c.link.host)||!first.Matches(mem::Player(0))||!second.Matches(mem::Player(1)))return fail(Gate::SeatBinding);
    if(!animation::OwnedEncounterPartner(mem::Seat(1),c.seats[1],c.link.run))return fail(Gate::Partner);
    if(needGun){
        const auto get=reinterpret_cast<enemy_weapons::GetObject>(mem::game+enemy_weapons::HeldMethod.rva);
        if(!enemy_weapons::TryObject(get,shooter,c.gun)||!c.gun)return fail(Gate::Gun);
        if(projectile){
            Ptr table{},emit{},joint{};
            if(!mem::Read(c.gun,table)||table<mem::game+0x2a8c000||table>mem::game+0x35407d4-0xc78||
               !mem::Read(table+0xc70,emit)||emit!=mem::game+EmitSite.rva||
               !mem::Read(table+0xc58,joint)||joint!=mem::game+player_fire_twelve_weeks::WorldJoint.rva)return fail(Gate::ProjectileMethod);
        }else if(!GunMethod(c.gun))return fail(Gate::GunMethod);
        if(!mem::Read(c.gun+0x840,c.weapon)||!c.weapon)return fail(Gate::WeaponId);
        if(!projectile&&!enemy_weapons::CallObject(reinterpret_cast<enemy_weapons::GetObject>(mem::game+Settings.rva),c.gun))return fail(Gate::Settings);
        if(enemy_weapons::CallObject(get,shooter)!=c.gun)return fail(Gate::HeldChanged);
    }
    if(!c.npc.Matches(shooter))return fail(Gate::Generation);
    if(!Ordinary()||enemies::scopeVersion.load()!=c.scope)return fail(Gate::Authority);
    return c;
}
inline std::optional<Vec> Position(Ptr body){
    Vec v{};return enemies::PlayerPosition(body,v)?std::optional<Vec>(v):std::nullopt;
}
struct Replay {Context context{};Id origin{},serial{};mutable unsigned emissions{};const Launch* launch{};};
inline std::optional<Launch> ReadLaunch(const Context& c,Ptr args,Ptr release,float scale,Gate& failure){
    using namespace player_fire_twelve_weeks;
    shot::Event e=Source(Gun{{},{},{},c.shooter,c.gun,c.weapon},args);
    if(!(e.origin&8)){failure=Gate::Velocity;return {};}
    Origin(e,c.gun);
    Vec position{};
    if(!(e.origin&2)||!mem::Read(release,position)){failure=Gate::Release;return {};}
    Launch v{position,e.direction,e.rotation,scale};
    if(!v.Valid()){failure=Gate::Release;return {};}
    return v;
}
inline r21_enemy_evaluation::FiberValues<Replay> replay;
// Observe the actual emission even when the existing replay binding rejects this human or its gun.
inline void ObserveHumanEmission(Ptr gun,Ptr body,Ptr args,Id now,bool hostRecorded,Gate first,Gate refused){
    if(!gun||!body||!args||!Ordinary()||enemy_animation::Family(body)!=2)return;
    const auto scope=enemies::scopeVersion.load();const auto link=enemies::CurrentLink();
    if(!link.Fresh(now))return;
    const auto actor=guest_combat::Identify(body);
    const auto view=enemies::FindActor(actor);
    const auto target=r15_awareness::Paired(view,link);
    mem::Handle source{},aimed{};Id weapon{};
    if(!target||view.slot>=enemy_motion::emissions.size()||!actor.Matches(body)||
       !mem::Read(args+0x40,source)||source.slot!=actor.handle.slot||source.generation!=actor.handle.generation||mem::Resolve(source)!=body)return;
    const auto frame=enemies::WaveFrame();
    if(!frame||scope!=enemies::scopeVersion.load())return;
    enemy_motion::emissions[view.slot].store({scope,actor.id,frame,actor.handle.generation});
    if(!link.host||hostRecorded||!mem::Read(args+0x50,aimed)||!mem::Read(gun+0x840,weapon)||!weapon)return;
    const auto victim=mem::Resolve(aimed);
    auto player=Player::World;
    if(victim&&victim==mem::Player(0))player=Player::Host;
    else if(victim&&victim==mem::Player(1))player=Player::Guest;
    if(scope==enemies::scopeVersion.load()&&actor.Matches(body)&&r15_awareness::Paired(enemies::FindActor(actor),link)==target){
        journal.HostEmission({link,target,0,weapon,0,player,"host-fired-without-relay",0,true,1,first,refused},
            now,view.key.book,actor.handle.generation);
        journal.CountItem(weapon,Name(refused==Gate::None?first:refused));
    }
}
inline Ptr __fastcall Emit(Ptr gun,Ptr body,Ptr args,Ptr output,float scale){
    const auto error=GetLastError();const auto now=GetTickCount64();
    shield_trace::Call shotCall(body,0,nullptr,"emission attempt");
    Id shotSerial{};
    const auto emit=[&]{
        SetLastError(error);const auto result=stockEmit(gun,body,args,output,scale);
        shotCall.End(1,shotSerial);return result;
    };
    if(player_fire_twelve_weeks::Emitting(gun,body,args,now)){shotCall.End(2);SetLastError(error);return 0;}
    Gate first{},refused{};
    const auto* issued=replay.Current();
    const bool signedHandoff=issued&&issued->context.localHuman&&issued->context.shooter==body&&issued->context.gun==gun;
    if(signedHandoff)shotSerial=issued->serial;
    auto c=Bound(body,now,true,&first,false,signedHandoff);
    if(const auto* frame=replay.Current();frame&&frame->context.shooter==body&&frame->context.gun==gun&&
       !frame->context.link.host&&enemy_animation::Family(body)==2){
        if(!c||c->scope!=frame->context.scope||c->binding!=frame->context.binding||c->weapon!=frame->context.weapon||
           c->gun!=gun||frame->emissions||!r15_awareness::channel.authority.GuestShotOwner(c->link,c->scope,c->binding,frame->origin,now)){
            shotCall.End(3,frame->serial);SetLastError(error);return 0;
        }
        ++frame->emissions;
        ObserveHumanEmission(gun,body,args,now,true,Gate::None,Gate::None);
        shotSerial=frame->serial;return emit();
    }
    bool recorded=false;
    if(c&&gun!=c->gun)first=Gate::Emitter;
    if(c&&gun==c->gun){
        if(c->link.host){
            Parameters stock;Shot shot;
            if(!mem::Read(args,stock))first=Gate::Parameters;
            else if(ReadShot(stock,c->weapon,body,c->npc.handle.generation,c->seats,mem::Resolve,Position,shot,&first)){
                const bool capable=r97_melee::playerDodges.SupportsNpcLaunch(c->scope);
                if(capable&&enemy_animation::Family(body)==2){
                    Gate reason{};
                    const auto held=Bound(body,now,true,&reason,true);
                    if(held&&held->gun==gun)shot.launch=ReadLaunch(*held,args,output,scale,reason);
                }
                const auto proof=r15_awareness::channel.authority.HostShot(c->link,c->scope,c->binding,now);
                const auto id=channel.Publish(c->link,c->scope,now,c->binding,shot,proof,capable);
                shotSerial=id;
                if(shot.launch)journal.CountItem(c->weapon,id?"published":Name(Gate::Queue));
                journal.HostEmission({c->link,c->binding.target,id,c->weapon,0,shot.player,id?"host-emitted":"host-unpublished",0,true,1,
                    id?Gate::None:Gate::Queue,Gate::None,shot.launch},now,c->binding.book,c->npc.handle.generation);
                recorded=true;
            }
        }else if(const auto* frame=replay.Current();frame&&frame->context.scope==c->scope&&frame->context.binding==c->binding&&frame->context.gun==gun){
            shotSerial=frame->serial;++frame->emissions;recorded=true;
        }else if(enemy_animation::Family(body)==2&&
                 r15_awareness::channel.authority.GuestWeapon(c->link,c->scope,c->binding,now)==c->weapon){
            journal.CountItem(c->weapon,"independent discharge suppressed");shotCall.End(4);SetLastError(error);return 0;
        }
    }
    if(!recorded&&enemy_animation::Family(body)==2){
        auto local=Bound(body,now,true,&refused,true);
        if(local&&gun!=local->gun){refused=Gate::Emitter;local.reset();}
        if(local){
            const auto& owner=*local;
            if(!owner.link.host&&r97_melee::playerDodges.SupportsNpcLaunch(owner.scope)&&
               r15_awareness::channel.authority.GuestWeapon(owner.link,owner.scope,owner.binding,now)){
                journal.CountItem(owner.weapon,"independent launch suppressed");shotCall.End(5);
                SetLastError(error);return 0;
            }
            const auto launch=ReadLaunch(owner,args,output,scale,refused);
            if(launch){
                const bool capable=r97_melee::playerDodges.SupportsNpcLaunch(owner.scope);
                Parameters stock;Shot shot;
                if(!capable)refused=Gate::Capability;
                else if(!mem::Read(args,stock))refused=Gate::Parameters;
                else if(ReadShot(stock,owner.weapon,body,owner.npc.handle.generation,owner.seats,mem::Resolve,Position,shot,&refused,launch)){
                    if(owner.link.host){
                        const auto proof=r15_awareness::channel.authority.HostShot(owner.link,owner.scope,owner.binding,now);
                        const auto serial=channel.Publish(owner.link,owner.scope,now,owner.binding,shot,proof,capable);
                        shotSerial=serial;refused=serial?Gate::None:Gate::Queue;
                        journal.HostEmission({owner.link,owner.binding.target,serial,owner.weapon,0,shot.player,serial?"host-emitted":"host-unpublished",
                            0,true,1,first,refused,launch},now,owner.binding.book,owner.npc.handle.generation);
                        journal.CountItem(owner.weapon,serial?"published":Name(refused));recorded=true;
                    }
                }
            }
        }
    }
    human_fire::Weapon(body,args,shotSerial);
    ObserveHumanEmission(gun,body,args,now,recorded,first,refused);
    return emit();
}
inline Ptr __fastcall Attempt(Ptr body,Ptr target,Ptr options,std::uint8_t flags){
    const auto error=GetLastError();const auto now=GetTickCount64();
    const auto c=Bound(body,now,true);
    const bool owned=c&&!c->link.host&&r15_awareness::channel.authority.GuestWeapon(c->link,c->scope,c->binding,now);
    shield_trace::Call attempt(body,0,nullptr,"gun attempt");
    SetLastError(error);const auto result=owned?0:human_fire::Attempt(stockAttempt,body,target,options,flags);
    attempt.End(owned?6:1);return result;
}
inline bool LocalCollision(Ptr shooter,Ptr event,Ptr caller,Id now){
    Id weapon{};unsigned attack{};
    if(!mem::Read(event+0x20,weapon)||!mem::Read(event+0x18,attack)||attack||!weapon)return false;
    const auto c=Bound(shooter,now,false);
    return LocalPlayerContact(Ordinary(),c.has_value(),caller,attack,weapon);
}
// Local playback may fire through its own animation. The drawn AI handoff may not
// fire through a fight that began since its list was prepared.
inline bool MayDischarge(const Context& c,Ptr shooter,Id now,Gate* failure){
    if(c.localHuman&&!c.aiHandoff)return true;
    const auto view=enemies::FindActor(c.npc);
    return c.aiHandoff?enemy_weapons::HandoffClear(c.npc,shooter,view,c.scope,now,failure):
                       enemy_weapons::Eligible(c.npc,shooter,view,c.scope,now,failure);
}
inline bool InOwnMelee(const guest_combat::Actor& shooter){
    const auto body=mem::Player(0);const auto self=guest_combat::Identify(body);
    if(!self.id)return false;
    const auto live=player_dodge::StageController(self,body);
    std::array<mem::Handle,2> roles{};
    return live&&live->instance&&mem::Read(live->instance+0x1108,roles)&&OwnMelee(roles,self.handle,shooter.handle);
}
struct Call {Replay frame{};const Parameters* args{};Player player{};mem::Handle victim{};Id claimedAt{};bool entered{};Gate failure{};};
inline bool StockCopy(Ptr gun,const Parameters& params){
    const auto destination=gun+0xdb0;
    __try{return reinterpret_cast<CopyFn>(mem::game+CopySite.rva)(destination,&params)==destination;}
    __except(NR_FREEZE_FILTER(62, r15_context::NativeException(GetExceptionCode()))){return false;}
}
inline void StockFire(Ptr gun,Ptr npc){
    __try{reinterpret_cast<CommitFn>(mem::game+CommitSite.rva)(gun,npc,true);}
    __except(NR_FREEZE_FILTER(63, r15_context::NativeException(GetExceptionCode()))){}
}
// The fourth stock emitter argument is the release point, copied by the caller
// from its world locator. Stock consumes the armed velocity before constructing flight.
inline bool StockLaunch(Ptr gun,Ptr body,const Parameters& params,Ptr origin,float scale){
    __try{stockEmit(gun,body,reinterpret_cast<Ptr>(&params),origin,scale);return true;}
    __except(NR_FREEZE_FILTER(63,r15_context::NativeException(GetExceptionCode()))){return false;}
}
template<class Current>
bool NativeLaunch(const Context& c,const Parameters& params,const Launch& launch,Current current){
    using namespace player_fire_twelve_weeks;
    shot::Event value{};value.origin=8;value.direction=launch.velocity;
    LaunchLatch prior{};
    alignas(16) std::array<float,4> origin{launch.position[0],launch.position[1],launch.position[2],1.f};
    const auto held=[&]{
        const auto get=reinterpret_cast<enemy_weapons::GetObject>(mem::game+enemy_weapons::HeldMethod.rva);
        Id item{};
        return c.npc.Matches(c.shooter)&&enemy_weapons::CallObject(get,c.shooter)==c.gun&&
            mem::Read(c.gun+0x840,item)&&item==c.weapon;
    };
    return WithLaunch([&]{return SetLaunch(c.gun,value,prior);},held,[&]{
        if(!current())return false;
        journal.CountItem(c.weapon,"native launch entries");
        if(!StockLaunch(c.gun,c.shooter,params,reinterpret_cast<Ptr>(origin.data()),launch.scale)||!held())return false;
        std::uint8_t armed{};std::array<float,4> consumed{};
        return mem::Read(c.gun+0xf30,armed)&&!armed&&mem::Read(c.gun+0xf40,consumed)&&consumed==std::array<float,4>{};
    },[&]{
        const bool vector=mem::Write(c.gun+0xf40,prior.velocity);
        const bool armed=mem::Write(c.gun+0xf30,prior.armed);
        LaunchLatch after{};
        const bool restored=vector&&armed&&mem::Read(c.gun+0xf40,after.velocity)&&mem::Read(c.gun+0xf30,after.armed)&&
            prior.velocity==after.velocity&&prior.armed==after.armed;
        journal.CountItem(c.weapon,restored?"velocity restored":"velocity restore unconfirmed");
    });
}
inline void __fastcall Commit(void* opaque){
    auto& call=*static_cast<Call*>(opaque);const auto& c=call.frame.context;
    const auto current=[&]{
        const auto fresh=Bound(c.shooter,GetTickCount64(),true,&call.failure,call.frame.launch!=nullptr);
        if(!fresh)return false;
        if(fresh->scope!=c.scope)call.failure=Gate::Authority;
        else if(fresh->binding!=c.binding)call.failure=Gate::Generation;
        else if(fresh->gun!=c.gun)call.failure=Gate::HeldChanged;
        else if(fresh->weapon!=c.weapon)call.failure=Gate::ExpectedWeapon;
        else if(call.player!=Player::World&&mem::Resolve(call.victim)!=fresh->seats[enemy_awareness::LocalSeat(false,static_cast<unsigned>(call.player))])call.failure=Gate::SeatTarget;
        else if(!MayDischarge(*fresh,c.shooter,GetTickCount64(),&call.failure))return false;
        else if(replay.Current()!=&call.frame)call.failure=Gate::ReplayContext;
        else if(!r15_awareness::channel.authority.GuestShotOwner(fresh->link,fresh->scope,fresh->binding,call.frame.origin,GetTickCount64()))call.failure=Gate::Authority;
        return call.failure==Gate::None;
    };
    // An authenticated human event stays queued through a transient pre-entry refusal.
    // Once stock can act, even an unconfirmed return is terminal for that serial.
    const auto claim=[&]{
        if(call.claimedAt)return true;
        const auto now=GetTickCount64();
        if(!channel.Consume(c.link,c.scope,call.frame.serial,now,nullptr)){call.failure=Gate::Queue;return false;}
        call.claimedAt=now;return true;
    };
    if(call.frame.launch){
        if(!current())return;
        if(!r97_melee::playerDodges.SupportsNpcLaunch(c.scope)){call.failure=Gate::Capability;return;}
        ContactContext source{c.scope,c.shooter,c.weapon,call.frame.serial};
        const auto prior=contactSource.Set(&source);
        shield_trace::Call launch(c.shooter,0,nullptr,"launch attempt",call.frame.serial);
        const bool launched=NativeLaunch(c,*call.args,*call.frame.launch,[&]{
            if(!current()||!claim())return false;
            call.entered=true;return true;
        });
        launch.End(launched?7:call.entered?8:9,call.frame.serial);
        contactSource.Set(prior);
        if(launched)++call.frame.emissions;
        else if(call.failure==Gate::None)call.failure=Gate::Velocity;
        return;
    }
    Issue(*call.args,current,[&](const Parameters& p){
            if(StockCopy(c.gun,p))return true;
            call.failure=Gate::ParameterCopy;return false;
        },
        [&]{
            if(!claim())return;
            call.entered=true;ContactContext source{c.scope,c.shooter,c.weapon,call.frame.serial};
            const auto prior=contactSource.Set(&source);
            StockFire(c.gun,c.shooter);
            contactSource.Set(prior);
        });
}
inline void Pump(Id now){
    static std::atomic_flag busy=ATOMIC_FLAG_INIT;
    if(!Ordinary()||busy.test_and_set(std::memory_order_acquire))return;
    struct End {std::atomic_flag& flag;~End(){flag.clear(std::memory_order_release);}} end{busy};
    const auto l=enemies::CurrentLink();const auto scope=enemies::scopeVersion.load();
    if(l.host||!l.Fresh(now))return;
    for(unsigned n=0;n<8;++n){
        const auto e=channel.Front(l,scope,now);if(!e)return;
        const auto& b=e->binding;
        if(!r15_awareness::channel.authority.GuestShotOwner(l,scope,b,e->proof.origin,now)){
            channel.Failed(*e,Gate::Authority);
            if(channel.Consume(l,scope,e->serial,now,"binding-retired"))
                journal.Add({l,b.target,e->serial,e->shot.weapon,0,e->shot.player,"binding-retired"});
            continue;
        }
        const auto shooter=mem::Resolve({b.npc.slot,b.npc.generation});
        Gate failure{};
        auto c=Bound(shooter,now,true,&failure,e->shot.launch.has_value());
        if(c)failure=ReplayBinding(c->binding,c->scope,c->weapon,*e,scope);
        if(failure!=Gate::None){
            channel.Failed(*e,failure);
            const auto view=enemies::FindLocal(b.npc.id);
            if(!shooter||!view.key||r15_awareness::Paired(view,l)!=b.target||(c&&c->binding!=b)){
                if(channel.Consume(l,scope,e->serial,now,"binding-retired"))
                    journal.Add({l,b.target,e->serial,e->shot.weapon,0,e->shot.player,"binding-retired"});
                continue;
            }
            return;
        }
        // Only the signed weapon event can pass the local owner's animation fence.
        // This path acquires no AI, animation, movement or melee lease.
        if(!MayDischarge(*c,shooter,now,&failure)){
            channel.Failed(*e,failure);return;
        }
        const auto& s=e->shot;
        mem::Handle target{};
        if(s.player!=Player::World){
            const auto seat=enemy_awareness::LocalSeat(false,static_cast<unsigned>(s.player));
            target=guest_combat::Identify(c->seats[seat]).handle;
            if(!target.slot||mem::Resolve(target)!=c->seats[seat]){channel.Failed(*e,Gate::SeatTarget);return;}
        }
        if(s.player==Player::Guest&&enemy_animation::Family(shooter)==2&&InOwnMelee(c->npc)){
            if(!channel.Consume(l,scope,e->serial,now,"in-own-melee"))return;
            journal.Add({l,b.target,e->serial,s.weapon,0,s.player,"in-own-melee"});
            continue;
        }
        Call call;call.frame.context=*c;call.frame.origin=e->proof.origin;call.frame.serial=e->serial;
        call.player=s.player;call.victim=target;
        Parameters params;call.args=&params;
        if(!mem::Read(c->gun+0xdb0,params)){channel.Failed(*e,Gate::Parameters);return;}
        float moved{};const auto aim=Aim(s,s.hasAnchor?Position(c->seats[0]):std::nullopt,moved);
        const auto launch=Restore(params,s,aim,c->npc.handle,target);
        call.frame.launch=launch?&*launch:nullptr;
        if(enemy_animation::Family(shooter)!=2){
            const auto nowAtDispatch=GetTickCount64();
            if(!channel.Consume(l,scope,e->serial,nowAtDispatch,nullptr))return;
            call.claimedAt=nowAtDispatch;
        }
        replay.Within(&call.frame,Commit,&call);
        if(!call.claimedAt){
            channel.Failed(*e,call.failure==Gate::None?Gate::ReplayContext:call.failure);return;
        }
        const auto consumedAt=call.claimedAt;
        const bool emitted=call.frame.emissions!=0;
        if(c->localHuman)journal.Add({l,b.target,e->serial,s.weapon,0,s.player,"local combat signed service",0,emitted,call.frame.emissions});
        const auto reason=call.frame.emissions>1?"multiple-emissions":emitted?"guest-emitted":call.entered?"commit-without-emission":"stock-unavailable";
        if(call.failure!=Gate::None)journal.Failed(e->service.token,call.failure);
        journal.Finish(e->service.token,LocalObservationAge(consumedAt,e->at),reason,call.frame.emissions);
        if(s.launch)journal.CountItem(s.weapon,emitted?"launched":Name(call.failure==Gate::None?Gate::ReplayContext:call.failure));
        journal.Add({l,b.target,e->serial,s.weapon,0,s.player,reason,moved,emitted,call.frame.emissions,Gate::None,call.failure,s.launch});
    }
}
inline bool Verify(Ptr image){
    for(const auto& pin:retail::human_fire::Pins)if(!pin_match::Matches(image,pin))return false;
    for(const auto& pin:{retail::human_replication::ReleasePoint,retail::human_replication::LaunchLatch,CopySite,CommitSite})
        if(!pin_match::Matches(image,pin))return false;
    for(const auto& p:{EmitSite,AttemptSite,Settings,NativeAim,VictimSite})if(!enemies::Matches(image,p))return false;
    return tw_player_locator::MatchImagePointers(image,[image](Ptr code){
        for(const auto table:{0x2da3df0,0x2dae510}){Ptr fn{};if(!mem::Read(image+table+0xc68,fn)||fn!=code+CommitSite.rva)return false;}
        return true;
    });
}
}
