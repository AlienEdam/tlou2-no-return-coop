#pragma once

namespace r77_throw_tests {
namespace gc=standalone::guest_combat;
namespace enemies=standalone::enemies;
constexpr auto room=r35_bullet_tests::scope;
struct Fixture {
    r35_bullet_tests::Fixture actors{true};
    NavigationActor projectile{4,75},stranger{5,79};
    std::array<native::Handle,2> seats{actors.player.handle,{}};
    gc::WeaponAttack contact{};
    std::uint64_t now=GetTickCount64();
    unsigned launches{},responses{};
    bool checkHealth{};
    static inline Fixture* current{};
    Fixture(){
        current=this;
        native::game=reinterpret_cast<std::uintptr_t>(seats.data())-0x41227b0;
        native::Write(projectile.Address()+0xc0,std::uint64_t{9001});
        native::Write(stranger.Address()+0xc0,std::uint64_t{9101});
        gc::copies.Select(room);
        const auto victim=gc::Identify(actors.actors[0].Address());
        nr_enemy::View row{{room.run,room.encounter,19,923,victim.id,0},now,true,true,true,false,true,0,100.f,31408};
        gc::copies.Remember(room,row,victim);
        actors.channel.Link(room,false,now);
        enemies::channel.LinkState({room.hostBoot,room.guestBoot,room.run,room.encounter,now,true,false,true});
        nr_enemy::Packet offer{nr_enemy::Kind::Offer,true,room.hostBoot,room.guestBoot,1,room.run,room.encounter};
        offer.capabilities=nr_enemy::CapAuthority;
        Check(enemies::channel.Receive(offer,now),"fresh host offer for the isolated guest");
        native_join::shared.actorAllowed=true;enemies::worldActive=true;gc::activeGuest=true;
        gc::originalThrow=&Launch;
        contact.Put(0,r31_bullet_tests::Image+gc::HitEvent);contact.Put(0x18,0u);
        contact.Put(0x110,std::array<float,4>{-65.98f,1.33f,118.15f,1.f});
        contact.Put(0x120,std::array<float,4>{.85f,-.19f,-.50f,0.f});
    }
    static std::uintptr_t __fastcall Launch(std::uint64_t,std::uintptr_t,const void*,const void*,const void*,
            std::uint64_t,std::uint64_t,bool,std::uint64_t,std::uint64_t,bool,bool,bool){
        ++current->launches;return current->projectile.Address();
    }
    static std::uint8_t __fastcall Respond(void*,void*){
        auto& f=*current;++f.responses;
        if(f.checkHealth){
            const auto hp=f.actors.Hp(0);
            Check(gc::effectiveContact.Get()&&gc::effectiveContact.Get()->reactionItem&&!gc::effectiveContact.Get()->reportable,
                  "the exact local world impact is presentation only");
            Check(gc::CaptureDebit(room,f.seats[0],hp,12.f,f.now)&&gc::CapturePrediction(room,f.seats[0],hp,12.f,f.now)&&
                  gc::CaptureSet(room,f.seats[0],hp,0,f.now),"a nested reaction cannot charge damage or kill the enemy");
            Check(!gc::CaptureSet(room,f.seats[0],hp,110,f.now)&&!gc::CaptureSet(room,f.seats[0],f.actors.Hp(1),0,f.now),
                  "a heal and a different target retain their own handling");
        }
        return 73;
    }
    void Throw(std::uint64_t item,std::uintptr_t owner){
        const auto count=launches;
        Check(gc::ThrowHook(gc::Throwable,owner,nullptr,nullptr,nullptr,0,item,true,0,0,false,false,false)==projectile.Address()&&
              launches==count+1,"each stock release returns its own projectile once");
        now=GetTickCount64();
    }
    bool Hit(native::Handle source,std::uint64_t item,float amount,std::uint64_t at){
        contact.Put(8,source);contact.Put(0x20,item);contact.Put(0x40,amount);
        responses=0;
        const auto value=gc::RunContact(gc::copies,actors.channel,room,seats[0],r31_bullet_tests::Image,
            reinterpret_cast<std::uintptr_t>(contact.data.data()),actors.actors[0].Address(),at,&Respond);
        Check((value==73&&responses==1)||(!value&&!responses),"original response return and call count");
        return responses!=0;
    }
};
inline void Run(){
    Fixture f;
    const auto brick=gc::Sid("brick"),bottle=gc::Sid("bottle");
    for(const auto item:{brick,bottle}){
        const auto other=item==brick?bottle:brick;
        f.Throw(item,f.stranger.Address());
        Check(!f.Hit(f.projectile.handle,item,0,f.now)&&!f.Hit(f.projectile.handle,other,0,f.now),
              "a reused projectile now belonging to another player loses its previous authorization");
        f.Throw(item,f.actors.player.Address());
        const auto local=gc::Identify(f.actors.player.Address());
        Check(gc::copies.OwnsProjectile(room,local,f.projectile.handle,f.now,item)&&
              !gc::copies.OwnsProjectile(room,local,f.projectile.handle,f.now),"a brick or bottle cannot certify damaging projectile hits");
        f.checkHealth=true;
        Check(f.Hit(f.projectile.handle,item,0,f.now),"the locally thrown object reaches the native response");
        f.checkHealth=false;
        Check(!f.Hit(f.projectile.handle,other,0,f.now)&&!f.Hit(f.projectile.handle,item,15,f.now)&&
              !f.Hit(f.stranger.handle,item,0,f.now)&&!f.Hit(f.projectile.handle,item,0,f.now+30001),
              "item, source, nominal damage and projectile lifetime must match");
        f.contact.Put(0x18,1u);
        Check(!f.Hit(f.projectile.handle,item,0,f.now),"a melee event cannot claim a thrown-object reaction");
        f.contact.Put(0x18,0u);
        auto stale=f.projectile.handle;++stale.generation;
        Check(!f.Hit(stale,item,0,f.now)&&f.Hit(f.actors.player.handle,item,0,f.now),
              "a recycled handle is refused and a direct local player contact still works");
    }
    int health{};
    Check(native::Read(f.actors.Hp(0)+0x40,health)&&health==100&&f.actors.channel.queued==0&&
          gc::trackedImpactItems==2&&gc::impactItemReactions==2,"both physical reactions preserve health, kill and damage authority");
    f.now=GetTickCount64();
    enemies::channel.LinkState({room.hostBoot,room.guestBoot,room.run,room.encounter,f.now,true,true,true});
    nr_enemy::Packet offer{nr_enemy::Kind::Offer,false,room.hostBoot,room.guestBoot,2,room.run,room.encounter};
    offer.capabilities=nr_enemy::CapAuthority;
    Check(enemies::channel.Receive(offer,f.now),"fresh guest offer for the host throw");
    gc::Link(f.now);
    const auto host=gc::Identify(f.actors.player.Address());
    for(const auto item:{brick,bottle}){
        f.Throw(item,f.actors.player.Address());
        Check(gc::copies.OwnsProjectile(room,host,f.projectile.handle,f.now,item),"physical host release certifies the exact item and generation");
        f.Throw(item,f.stranger.Address());
        Check(!gc::copies.OwnsProjectile(room,host,f.projectile.handle,f.now,item),"a different owner revokes the host projectile identity");
    }
    // The event writer used a different item word. Only the journal may
    // correlate it with the most recent stock allocation, including its owner.
    f.contact.Put(8,f.projectile.handle);f.contact.Put(0x20,std::uint64_t{0});f.contact.Put(0x40,15.f);
    const auto diagnostic=gc::ObserveThrownContact(reinterpret_cast<std::uintptr_t>(f.contact.data.data()),f.actors.actors[0].Address());
    Check(diagnostic.evidence.item==bottle&&!diagnostic.key&&!diagnostic.evidence.physical,"untracked replacement records the new owner without authority");
    gc::FinishThrownContact(diagnostic);
    auto recycled=f.projectile.handle;++recycled.generation;f.contact.Put(8,recycled);
    const auto unrelated=gc::ObserveThrownContact(reinterpret_cast<std::uintptr_t>(f.contact.data.data()),f.actors.actors[0].Address());
    Check(!unrelated.evidence.outcome,"another projectile generation cannot supply diagnostic provenance");
    const auto trace=standalone::thrown_impact_trace::Json();
    Check(trace.find("factory tracked")!=trace.npos&&trace.find("factory untracked")!=trace.npos&&
          trace.find("\"host\":1")!=trace.npos,"host and guest factory provenance is reported");
    std::cout<<"PASS r77 guest brick and bottle contacts, original response, protected health, item and source ownership\n";
}
}
