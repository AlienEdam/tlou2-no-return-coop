#pragma once
#include "enemy_weapons_native.hpp"
#include "enemy_shot_params.hpp"
#include "enemy_evaluation_fiber.hpp"
#include "player_fire_twelve_weeks.hpp"

namespace standalone::enemy_shots {
namespace mem=native_join::native;
using Ptr=std::uintptr_t;
using Actor=guest_combat::Actor;
using Pin=encounter_start_pin::Target;
inline constexpr Pin EmitSite{"firearm projectile emission",0x118cef0,84,0xd20e2c1311c35353ULL};
inline constexpr Pin AttemptSite{"enemy fire at target",0x4e2be0,115,0x4305b0154fa46bedULL};
inline constexpr Pin CopySite{"stock copy of firearm parameters",0x117db50,647,0x370e7cb5a1e94ccfULL};
inline constexpr Pin CommitSite{"stock firearm discharge",0x1183570,125,0x643fdba6929921c4ULL};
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
    Id weapon{};std::array<Ptr,2> seats{};
};
inline bool Ordinary(){return !native_join::practiceProfile&&native_join::shared.actorAllowed&&enemies::worldActive;}
inline bool GunMethod(Ptr gun){
    Ptr table{},method{};return mem::game&&mem::Read(gun,table)&&table>=mem::game+0x2a8c000&&table<=mem::game+0x35407d4-0xc70&&
        mem::Read(table+0xc68,method)&&method==mem::game+CommitSite.rva;
}
inline std::optional<Context> Bound(Ptr shooter,Id now,bool needGun){
    if(!shooter||!Ordinary()||!enemy_weapons::Supported(shooter))return {};
    Context c;c.scope=enemies::scopeVersion.load();c.link=enemies::CurrentLink();
    if(!c.link.Fresh(now))return {};
    c.npc=guest_combat::Identify(shooter);c.shooter=shooter;
    const auto view=enemies::FindLocal(c.npc.id);const auto target=r15_awareness::Paired(view,c.link);
    unsigned slot{};enemy_animation::Map map{};
    if(!target||!c.npc.Matches(shooter)||!enemy_animation::Find(shooter,0,0,slot,map)||map.scope!=c.scope||
       map.id!=c.npc.id||map.generation!=c.npc.handle.generation||map.spawner!=target.spawner||
       map.occurrence!=target.ordinal||map.peerId!=view.peerId)return {};
    c.seats={mem::Player(0),mem::Player(1)};
    const auto first=guest_combat::Identify(c.seats[0]),second=guest_combat::Identify(c.seats[1]);
    c.binding={target,view.key.book,r20_awareness::Identity(c.npc),r20_awareness::Identity(first),r20_awareness::Identity(second)};
    if(!c.binding.Valid(c.link.host)||!first.Matches(mem::Player(0))||!second.Matches(mem::Player(1))||
       !animation::OwnedEncounterPartner(mem::Seat(1),c.seats[1],c.link.run))return {};
    if(needGun){
        const auto get=reinterpret_cast<enemy_weapons::GetObject>(mem::game+enemy_weapons::HeldMethod.rva);
        if(!enemy_weapons::TryObject(get,shooter,c.gun)||!c.gun||!GunMethod(c.gun)||!mem::Read(c.gun+0x840,c.weapon)||!c.weapon||
           !enemy_weapons::CallObject(reinterpret_cast<enemy_weapons::GetObject>(mem::game+Settings.rva),c.gun)||
           enemy_weapons::CallObject(get,shooter)!=c.gun)return {};
    }
    if(!c.npc.Matches(shooter)||!Ordinary()||enemies::scopeVersion.load()!=c.scope)return {};
    return c;
}
inline std::optional<Vec> Position(Ptr body){
    Vec v{};return enemies::PlayerPosition(body,v)?std::optional<Vec>(v):std::nullopt;
}
struct Replay {Context context{};Id origin{};mutable unsigned emissions{};};
inline r21_enemy_evaluation::FiberValues<Replay> replay;
// Observe the actual emission even when the existing replay binding rejects this human or its gun.
inline void ObserveHumanEmission(Ptr gun,Ptr body,Ptr args,Id now,bool hostRecorded){
    if(!gun||!body||!args||!Ordinary()||enemy_animation::Family(body)!=2)return;
    const auto scope=enemies::scopeVersion.load();const auto link=enemies::CurrentLink();
    if(!link.Fresh(now))return;
    const auto actor=guest_combat::Identify(body);
    const auto view=enemies::FindLocal(actor.id);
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
    if(scope==enemies::scopeVersion.load()&&actor.Matches(body)&&r15_awareness::Paired(enemies::FindLocal(actor.id),link)==target)
        journal.Add({link,target,0,weapon,0,player,"host-fired-without-relay",0,true,1});
}
inline Ptr __fastcall Emit(Ptr gun,Ptr body,Ptr args,Ptr output,float scale){
    const auto error=GetLastError();const auto now=GetTickCount64();
    if(player_fire_twelve_weeks::Emitting(gun,body,args,now)){SetLastError(error);return 0;}
    bool hostRecorded=false;
    if(auto c=Bound(body,now,true);c&&gun==c->gun){
        if(c->link.host){
            Parameters stock;Shot shot;
            if(mem::Read(args,stock)&&ReadShot(stock,c->weapon,c->shooter,c->npc.handle.generation,c->seats,mem::Resolve,Position,shot)){
                const auto ticket=r15_awareness::channel.authority.HostShot(c->link,c->scope,c->binding,now);
                const auto id=channel.Publish(c->link,c->scope,now,c->binding,shot,ticket);
                journal.Add({c->link,c->binding.target,id,c->weapon,0,shot.player,id?"host-emitted":"host-unpublished",0,true,1});
                hostRecorded=true;
            }
        }else if(const auto* frame=replay.Current();frame&&frame->context.scope==c->scope&&frame->context.binding==c->binding&&frame->context.gun==gun){
            ++frame->emissions;
        }
    }
    ObserveHumanEmission(gun,body,args,now,hostRecorded);
    SetLastError(error);return stockEmit(gun,body,args,output,scale);
}
inline Ptr __fastcall Attempt(Ptr body,Ptr target,Ptr options,std::uint8_t flags){
    const auto error=GetLastError();const auto now=GetTickCount64();
    const auto c=Bound(body,now,true);
    const bool owned=c&&!c->link.host&&r15_awareness::channel.authority.GuestWeapon(c->link,c->scope,c->binding,now);
    SetLastError(error);return owned?0:stockAttempt(body,target,options,flags);
}
inline bool LocalCollision(Ptr shooter,Ptr event,Ptr caller,Id now){
    Id weapon{};unsigned attack{};
    if(!mem::Read(event+0x20,weapon)||!mem::Read(event+0x18,attack)||attack||!weapon)return false;
    const auto c=Bound(shooter,now,false);
    return LocalPlayerContact(Ordinary(),c.has_value(),caller,attack,weapon);
}
struct Call {Replay frame{};const Parameters* args{};bool entered{};};
inline bool StockCopy(Ptr gun,const Parameters& params){
    const auto destination=gun+0xdb0;
    __try{return reinterpret_cast<CopyFn>(mem::game+CopySite.rva)(destination,&params)==destination;}
    __except(NR_FREEZE_FILTER(62, r15_context::NativeException(GetExceptionCode()))){return false;}
}
inline void StockFire(Ptr gun,Ptr npc){
    __try{reinterpret_cast<CommitFn>(mem::game+CommitSite.rva)(gun,npc,true);}
    __except(NR_FREEZE_FILTER(63, r15_context::NativeException(GetExceptionCode()))){}
}
inline void __fastcall Commit(void* opaque){
    auto& call=*static_cast<Call*>(opaque);const auto& c=call.frame.context;
    const auto current=[&]{
        const auto fresh=Bound(c.shooter,GetTickCount64(),true);
        return fresh&&fresh->scope==c.scope&&fresh->binding==c.binding&&fresh->gun==c.gun&&
            fresh->weapon==c.weapon&&replay.Current()==&call.frame&&
            r15_awareness::channel.authority.GuestShotOwner(fresh->link,fresh->scope,fresh->binding,call.frame.origin,GetTickCount64());
    };
    Issue(*call.args,current,[&](const Parameters& p){return StockCopy(c.gun,p);},
        [&]{call.entered=true;StockFire(c.gun,c.shooter);});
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
            if(channel.Consume(l,scope,e->serial,now))
                journal.Add({l,b.target,e->serial,e->shot.weapon,0,e->shot.player,"binding-retired"});
            continue;
        }
        const auto shooter=mem::Resolve({b.npc.slot,b.npc.generation});
        auto c=Bound(shooter,now,true);
        if(!c||c->binding!=b||c->scope!=scope||c->weapon!=e->shot.weapon){
            const auto view=enemies::FindLocal(b.npc.id);
            if(!shooter||!view.key||r15_awareness::Paired(view,l)!=b.target||(c&&c->binding!=b)){
                if(channel.Consume(l,scope,e->serial,now))
                    journal.Add({l,b.target,e->serial,e->shot.weapon,0,e->shot.player,"binding-retired"});
                continue;
            }
            return;
        }
        if(!enemy_weapons::Eligible(c->npc,shooter,enemies::FindLocal(b.npc.id),scope,now))return;
        const auto& s=e->shot;
        mem::Handle target{};
        if(s.player!=Player::World){
            const auto seat=enemy_awareness::LocalSeat(false,static_cast<unsigned>(s.player));
            target=guest_combat::Identify(c->seats[seat]).handle;
            if(!target.slot||mem::Resolve(target)!=c->seats[seat])return;
        }
        Call call;call.frame.context=*c;call.frame.origin=e->proof.origin;
        Parameters params;call.args=&params;
        if(!mem::Read(c->gun+0xdb0,params))return;
        float moved{};const auto aim=Aim(s,s.hasAnchor?Position(c->seats[0]):std::nullopt,moved);
        Restore(params,s,aim,c->npc.handle,target);
        // Consume before entering stock. A fault after the projectile was created must never fire it a second time.
        if(!channel.Consume(l,scope,e->serial,GetTickCount64()))return;
        replay.Within(&call.frame,Commit,&call);
        const bool emitted=call.frame.emissions!=0;
        journal.Add({l,b.target,e->serial,s.weapon,0,s.player,call.frame.emissions>1?"multiple-emissions":emitted?"guest-emitted":call.entered?"commit-without-emission":"stock-unavailable",moved,emitted,call.frame.emissions});
    }
}
inline bool Verify(Ptr image){
    for(const auto& p:{EmitSite,AttemptSite,CopySite,CommitSite,Settings,NativeAim,VictimSite})if(!enemies::Matches(image,p))return false;
    return tw_player_locator::MatchImagePointers(image,[image](Ptr code){
        for(const auto table:{0x2da3df0,0x2dae510}){Ptr fn{};if(!mem::Read(image+table+0xc68,fn)||fn!=code+CommitSite.rva)return false;}
        return true;
    });
}
}
