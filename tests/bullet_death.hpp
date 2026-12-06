#pragma once

namespace r33_bullet_death_tests {
namespace h=standalone::hits;
// The amount, HP, weapon, contact and target are from PC1/LAN shot 4.
inline const h::Event shot{
    {6551243929788201041ULL,10716150568575394252ULL,1,1},4,
    {0x4bb38fba3a18cf80ULL,1,0xc96e5788ed795672ULL,0xc96e5788ed795672ULL},
    1020.f,h::Cause::Bullet,0,
    {0x226cdcf298320a8cULL,{.016591f,1.367332f,.497131f},{.773854f,-.047028f,.631616f}}};

struct Dispatch : host_hit_fixture::Game {
    h::BulletApplication bulletApplication{};
    Dispatch(){
        observed.health=66.f;
        bulletApplication.entered=bulletApplication.returned=bulletApplication.stockEvent=true;
        bulletApplication.anonymousAtEntry=bulletApplication.guestSource=true;
        bulletApplication.stockAmount=shot.amount;bulletApplication.stockWeapon=shot.bullet.weapon;
    }
    bool Issue(const h::Event&,const h::Observation&,unsigned amount){
        Check(amount==1020,"the live shot retains its raw damage");
        ++writes;return true;
    }
};

inline void ReceiptCases(){
    using R=h::Result;using H=h::Health;
    auto finish=[](std::optional<std::uint64_t> serial,auto change){
        Dispatch game;h::HostResolver resolver;h::Progress p;
        change(game);
        Check(resolver.Step(shot,p,game)==R::Retry&&p.issued,"the original shot returned with 66 HP still visible");
        game.observed.mirroredGuestShot=serial;
        ++game.observed.otherDebits;game.observed.state=H::Killed;
        auto result=resolver.Step(shot,p,game);
        Check(game.writes==1&&game.confirms==1&&p.bullet.killed,"world death is confirmed with one shot dispatch");
        return result;
    };
    const auto keep=[](Dispatch&){};
    Check(finish(4,keep)==R::Applied,"a verified numbered guest death acknowledges the correct shot");
    Check(finish(0,keep)==R::Refused&&finish(5,keep)==R::Refused&&finish(std::nullopt,keep)==R::Refused,
          "unnumbered and mismatched guest deaths and an unrelated P1 kill cannot award this shot");
    Check(finish(4,[](auto& g){g.bulletApplication.stockWeapon=0;})==R::Refused&&
          finish(4,[](auto& g){g.bulletApplication.guestSource=false;})==R::Refused&&
          finish(4,[](auto& g){g.bulletApplication.returned=false;})==R::Refused&&
          finish(4,[](auto& g){g.bulletApplication.stockAmount=34;})==R::Refused,
          "a numbered proof cannot supply missing shooter, weapon, amount, or handler return");
    Dispatch game;h::HostResolver resolver;h::Progress progress;
    Check(resolver.Step(shot,progress,game)==R::Retry,"the issued hit awaits readback");
    game.observed.mirroredGuestShot=4;game.observed.health=0;++game.observed.otherDebits;
    Check(resolver.Step(shot,progress,game)==R::Retry&&!game.confirms&&!progress.bullet.killed,
          "the roster's death command and zero HP still require a positive killed readback");
    game.observed.state=H::Killed;game.terminalReady=false;
    Check(resolver.Step(shot,progress,game)==R::Retry,"a failed world confirmation stays pending");
    game.terminalReady=true;
    auto changed=game;++changed.observed.victim.generation;
    Check(resolver.Step(shot,progress,changed)==R::Refused,"a recycled target cannot inherit the pending receipt");
    changed=game;changed.observed.mirroredGuestShot.reset();auto copy=progress;
    Check(resolver.Step(shot,copy,changed)==R::Refused,"loss of the terminal pair cannot be used to claim its kill");
    Check(resolver.Step(shot,progress,game)==R::Applied&&game.writes==1,"successful readback never issues a second hit");
    h::Progress late;
    Check(resolver.Step(shot,late,game)==R::Refused&&game.writes==1,"a shot that never reached the game cannot claim an earlier death");
}

inline void RosterAndWire(bool proofFirst){
    auto host=std::make_unique<ej::EnemyBook>(),guest=std::make_unique<ej::EnemyBook>();
    r29_death_tests::Game a,b;
    const auto poll=[](ej::EnemyBook& book,r29_death_tests::Game& game){
        game.now+=ej::EnemyPollMs+1;book.AfterStandaloneFrame(game,ej::VmCallSite,1);
    };
    const auto spawn=[&](ej::EnemyBook& book,ej::Role role){
        book.Configure(role,true,ej::EnemyFollow::Off);book.HostAuthority(true);book.Link(shot.scope.run,true);book.EnterStandaloneEncounter();
        book.Spawned(shot.target.spawner,91,51,300);
        book.Spawned(shot.target.spawner,92,shot.target.hostId,301);
    };
    spawn(*host,ej::Role::Host);spawn(*guest,ej::Role::Join);
    poll(*host,a);poll(*guest,b);
    ej::EnemyPage hp,gp,proof,received;
    Check(host->Build(a.now,true,shot.scope.hostBoot,shot.scope.guestBoot,hp)&&
          guest->Build(b.now,true,shot.scope.guestBoot,shot.scope.hostBoot,gp,&proof),"both living rosters are published");
    host->Receive(gp,a.now);guest->Receive(hp,b.now);poll(*host,a);poll(*guest,b);
    const auto view=[&]{return host->TrialView(shot.target.spawner,1);};
    const auto partner=guest->TrialView(shot.target.spawner,1);
    guest->NoteBullet(partner.key,shot.target.hostId,4,b.now,ej::BulletPhase::Begin);
    guest->NoteBullet(partner.key,shot.target.hostId,4,b.now,ej::BulletPhase::Lethal);
    b.reading={false,true};poll(*guest,b);
    Check(guest->Build(b.now,true,shot.scope.guestBoot,shot.scope.hostBoot,gp,&proof)&&
          ej::DecodeEnemies(ej::EncodeEnemies(proof),received),"the guest transmits its actual death page");
    auto numbered=std::find_if(received.entries.begin(),received.entries.begin()+received.count,
        [](const auto& row){return row.occurrence==1;});
    Check(numbered!=received.entries.begin()+received.count&&numbered->bulletSerial==4,"the guest death names the exact shot");
    // The other occurrence is fixture setup and has its own separate proof.
    received.entries[0]=*numbered;received.count=1;
    h::Channel channel;ej::Digest secret{};secret[3]=8;channel.Pair(secret);channel.Link(shot.scope,true,10);
    const auto key=ej::Hmac(secret,join_flow::Text("Standalone-r23-guest-enemy-hit"));
    const auto request=h::Encode<h::BulletDatagram>(key,h::Kind::Request,shot,0);
    h::HostResolver resolver;Dispatch game;
    const auto drain=[&](h::Time now){channel.Drain(now,[&](const h::Event& e,h::Progress& p){
        game.observed.mirroredGuestShot=host->MirroredGuestShot(view(),e.target.guestId);
        return resolver.Step(e,p,game);
    });};
    const auto receiveProof=[&]{host->Receive(received,a.now);host->Receive(gp,a.now);host->Receive(received,a.now);};
    if(proofFirst)receiveProof();
    channel.Receive(request,10);drain(10);
    Check(game.writes==1&&!channel.applied,"one original dispatch with unchanged HP stays pending");
    host->NoteBullet(view().key,shot.target.guestId,4,a.now,ej::BulletPhase::HostApplied);
    if(!proofFirst)receiveProof();
    a.state=ej::PeerDeath::Paired;poll(*host,a);
    Check(!a.calls&&!host->MirroredGuestShot(view(),shot.target.guestId),"the local paired move holds the numbered death");
    a.state=ej::PeerDeath::Ready;poll(*host,a);
    Check(a.calls==1&&host->MirroredGuestShot(view(),shot.target.guestId)==4&&!view().killed,
          "the roster remembers which guest proof caused the native command before readback");
    auto stale=view();++stale.key.book;
    Check(!host->MirroredGuestShot(stale,shot.target.guestId)&&!host->MirroredGuestShot(view(),shot.target.guestId+1),
          "a different guest or enemy book has no claim on this death");
    ++game.observed.otherDebits;drain(80);
    Check(!channel.applied&&!channel.refused,"competing health activity during the terminal command waits for native death");
    poll(*host,a);Check(view().killed,"the host independently observes the enemy as dead");
    game.observed.state=h::Health::Killed;drain(160);
    unsigned replies{};
    const auto ack=[&](h::Bytes bytes){
        h::Kind kind{};h::Event decoded{};unsigned age{};
        Check(h::Decode(key,bytes,kind,decoded,age)&&kind==h::Kind::Applied&&decoded==shot,"the signed reply is for shot 4 only");++replies;
    };
    channel.Flush(160,ack);channel.Receive(request,180);drain(180);channel.Flush(180,ack);
    Check(replies==2&&channel.applied==1&&game.writes==1&&a.calls==1&&
          channel.HealthReceiptsJson(true).find("\"mirroredDeathShot\":4")!=std::string::npos,
          "retransmission recovers the original receipt without a second bullet, death, or wave action");
}
inline void Run(){ReceiptCases();RosterAndWire(true);RosterAndWire(false);}
}
