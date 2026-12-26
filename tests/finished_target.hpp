#pragma once
namespace finished_target_tests {
using namespace paired_melee_hit_tests;
namespace en=standalone::enemies;
constexpr Id chest=nr_runner::Sid("switchblade-chest-finisher-sync");
constexpr Id light=nr_runner::Sid("abby-1h-blunt-light-1");
constexpr Id shield=nr_runner::Sid("meatshield-abby-pistol-whip-finisher");
inline bool Swing(mem::Handle handle){
    std::array<Id,40> def{};std::array<Id,10> args{};
    def[0]=light;args[0]=Address(def);
    Put(Address(args)+8,mem::Seat(0));Put(Address(args)+24,handle);
    return gate::Selection(Address(args));
}
// The partner opened the melee. Our own swing registers a pair here too.
inline void Fight(impact_release_tests::Contact& c,bool host,Id pool,const nr_enemy::View& v){
    namespace fo=standalone::fight_owner;
    namespace ph=gc::paired_hit;
    const auto actor=c.pair.defender;const auto body=c.pair.defenderBody;
    const auto scope=en::scopeVersion.load();const auto now=GetTickCount64();
    const h::Target target{v.key.spawner,v.key.occurrence,host?v.peerId:actor.id,host?actor.id:v.peerId};
    const auto own=host?ph::Owner::Host:ph::Owner::Guest,partner=host?ph::Owner::Guest:ph::Owner::Host;
    const auto stage=[&](bool sender,Id episode,bool finisher,bool ended,Id at){
        fo::book.Stage(scope,target,sender,episode,finisher,ended,at,now);
    };
    const auto debit=std::exchange(gc::originalHealth,&Debit);
    stock=Stock::Debit;
    gc::WeaponAttack attack{};
    attack.Put(0,mem::game+gc::HitEvent2);attack.Put(8,mem::Seat(0));attack.Put(0x18,1u);
    attack.Put(0x20,h::SwitchbladeWeapon);attack.Put(0x40,50.f);
    gc::PhysicalBlow hit{};hit.incomingTarget=body;hit.incomingEvent=Address(attack.data);
    auto* prior=gc::physicalBlow.Set(&hit);
    const auto strike=[&]{gc::HealthHookImplementation(reinterpret_cast<void*>(pool),50.f,0,0,0,0,nullptr);};
    c.Play(0,0);
    StartHealth(pool,10);
    Require(!SelectPair(actor.handle,chest),"alone, our own finisher is allowed");
    strike();Require(FullHealth(pool)<=0,"alone, our own swing still kills");
    stage(!host,11,false,false,now-200);stage(host,21,false,false,now-100);
    Require(ph::PairedFloor(body,own).outside&&!ph::PairedFloor(body,partner).outside,"the first player keeps the fight");
    Require(!ph::PairedFloor(body,own,true).outside,"a finisher the other PC already allowed counts on both");
    StartHealth(pool,10);strike();
    Require(FullHealth(pool)==1,"our swing stops at one HP");
    strike();Require(FullHealth(pool)==1,"a repeat takes nothing");
    Require(SelectPair(actor.handle,chest)&&!Swing(actor.handle),"no finisher for us, a swing is still allowed");
    stage(!host,11,true,false,now-50);
    Require(Swing(actor.handle)&&SelectPair(actor.handle,chest),"nothing starts while the partner finishes");
    stage(!host,11,true,true,now-20);
    Require(!Swing(actor.handle)&&SelectPair(actor.handle,chest)&&ph::PairedFloor(body,own).outside,"a combo gap keeps the last point");
    gc::physicalBlow.Set(prior);gc::originalHealth=debit;
    fo::book.Stage(~Id{},target,host,1,false,false,now,now);
    StartHealth(pool,1);
    Require(!ph::PairedFloor(body,own).fight&&!SelectPair(actor.handle,chest),"a finished fight frees the enemy");
    c.s.NpcAction({});
}
inline void Physical(impact_release_tests::Contact& c,bool host,Id pool,Id at){
    auto& book=en::book;
    const auto actor=c.pair.defender;
    const auto handle=actor.handle;
    const auto body=c.pair.defenderBody;
    Roster game;game.body=body;game.now=at+201;game.reading.health=1;
    const unsigned run=host?781:782;
    book.HostAuthority(true,ej::GuestDeathAuthority::PlayerLethal);
    book.Link(run,true);book.EnterStandaloneEncounter();book.Spawned(c.row.key.spawner,88,actor.id,at);
    book.AfterStandaloneFrame(game,ej::VmCallSite,1);
    ej::EnemyPage page{};
    Require(book.Build(game.now,true,101,202,page),"initial page");
    std::swap(page.sender,page.receiver);page.role=host?ej::Role::Join:ej::Role::Host;
    book.Receive(page,game.now);game.now+=201;book.AfterStandaloneFrame(game,ej::VmCallSite,1);
    const auto v=book.SelectionView(actor.id);
    Require(v.alive&&v.paired&&!gc::FinishedTarget(actor.id)&&!Swing(handle),"living target");
    Fight(c,host,pool,v);
    ++page.serial;page.entries[0].flags=ej::EnemyDead;
    if(host){
        book.ObserveHostGeneration(v,handle.generation,game.now);
        c.Play(0,0);World world{body,pool,actor};h::Progress p{};
        h::Event hit{{101,202,run,1},5,{v.key.spawner,0,v.peerId,actor.id},1,h::Cause::MeasuredMelee};
        hit.health={1,0};
        Require(gc::ResolveGuestMelee(hit,p,world)==h::Result::Applied&&p.pairedDebit&&!p.issued&&
                !world.admissions&&FullHealth(pool)==1,"outside hit gives no kill");
        c.s.NpcAction({});
        page.guestDeaths=true;page.entries[0].deathTarget=actor.id;
        book.Receive(page,game.now+1);
        Require(!gc::FinishedTarget(actor.id)&&!Swing(handle)&&!SelectPair(handle,shield)&&!SelectPair(handle,chest),
                "uncredited guest notice after release leaves the survivor available");
        Require(book.AcceptTerminalFinisher(v,101,202,6,handle.generation,game.now+2)==ej::EnemyBook::TerminalCredit::New,
                "separate accepted lethal hit");
    }else{
        StartHealth(pool,0);gc::NotePartnerFinish(v,{v.key.book,handle.generation,handle.slot,pool});
        Require(!gc::FinishedTarget(actor.id),"no host death page");
        StartHealth(pool,1);Require(!Swing(handle)&&!SelectPair(handle,chest),"corrected survivor");
        book.Receive(page,game.now+1);
    }
    Require(gc::FinishedTarget(actor.id)&&Swing(handle)&&SelectPair(handle,chest)&&SelectPair(handle,shield)&&
            SelectPair(handle,nr_runner::Sid("switchblade-chest-finisher"),false),"new attacks miss before native zero");
    Require(FullHealth(pool)==1&&!SelectPair(handle,chest,true,1)&&
        !SelectPair(handle,standalone::grapple_rescue::Moves[0].sync),"no debit, replay or rescue interference");
    alignas(16) std::array<std::byte,0x620> moved{};
    const auto other=Address(moved);
    Put(other+0x80,handle.slot);Put(other+0x94,handle.generation);Put(other+0xc0,actor.id);Put(handle.slot+8,other);
    Require(gc::FinishedTarget(actor.id)&&Swing(handle),"same handle after relocation");
    auto next=handle;++next.generation;Put(other+0x94,next.generation);
    Require(!gc::FinishedTarget(actor.id)&&!Swing(next),"recycled generation");
    Put(handle.slot+8,body);
    book.Link(0,false);Require(!gc::FinishedTarget(actor.id),"unlinked room");
    std::puts(host?"PASS r686 no kill at one HP, then accepted lethal hit blocks new host attacks":
                   "PASS r686 only the host death page blocks new guest attacks, relocation and reuse");
}
}
