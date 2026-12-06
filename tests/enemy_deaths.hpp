#pragma once

namespace r29_death_tests {
struct Game : host_hit_fixture::Roster {
    ej::PeerDeath state{ej::PeerDeath::Ready};
    unsigned calls{};
    ej::PeerDeath PeerDeathState(std::uint64_t)const{return state;}
    bool Die(std::uint64_t){++calls;reading={false,true};return true;}
};
inline void Run(){
    namespace query=standalone::melee_query;
    Check(query::Pairs({3,50,71,true},50,71)&&query::Pairs({3,71,50,true},50,71),"both directions of a local paired move own this body");
    Check(!query::Pairs({3,50,72,true},50,71)&&!query::Pairs({3,71,60,true},50,71)&&!query::Pairs({0,50,71,true},50,71)&&
          !query::Pairs({3,50,71,false},50,71),"other players, other enemies, and ended or unreadable moves do not identify this pair");
    constexpr std::uint64_t spawner=77,guestId=9001,hostId=31442;
    ej::EnemyBook host,guest;Game h,g;
    auto start=[&](ej::EnemyBook& book,ej::Role role,std::uint64_t id){
        book.Configure(role,true,ej::EnemyFollow::Off);book.HostAuthority(true);book.Link(8,true);book.EnterStandaloneEncounter();
        book.Spawned(spawner,91,id,300);
    };
    const auto poll=[](ej::EnemyBook& book,Game& game){
        game.now+=ej::EnemyPollMs+1;book.AfterStandaloneFrame(game,ej::VmCallSite,1);
    };
    start(host,ej::Role::Host,hostId);start(guest,ej::Role::Join,guestId);
    poll(host,h);poll(guest,g);
    ej::EnemyPage hostPage,plain,proof,decoded;
    Check(host.Build(h.now,true,111,222,hostPage),"host publishes its enemy");
    Check(guest.Build(g.now,true,222,111,plain,&proof)&&!proof.count,"a living guest publishes no terminal proof");
    host.Receive(plain,h.now);guest.Receive(hostPage,g.now);
    g.reading.health=0.f;poll(guest,g);
    Check(guest.Build(g.now,true,222,111,plain,&proof)&&!proof.count,"a living zero-HP enemy produces no kill");
    host.Receive(plain,h.now);poll(host,h);
    Check(h.calls==0&&host.TrialView(spawner,0).health==50.f,"guest health cannot lower host HP");
    g.reading={false,false};poll(guest,g);
    Check(guest.Build(g.now,true,222,111,plain,&proof)&&!proof.count,"disappearance without native killed state produces no proof");
    g.reading.killed=true;poll(guest,g);
    Check(guest.Build(g.now,true,222,111,plain,&proof)&&proof.count==1,"confirmed guest death produces a separate fact");
    Check(ej::DecodeEnemies(ej::EncodeEnemies(plain),decoded)&&decoded==plain,"original roster stays wire compatible");
    Check(ej::DecodeEnemies(ej::EncodeEnemies(proof),decoded)&&decoded==proof&&decoded.entries[0].deathTarget==hostId,"death proof round-trips with both native IDs");
    for(unsigned bad=0;bad<4;++bad){
        auto changed=proof;
        if(bad==0)changed.entries[0].deathTarget=0;
        if(bad==1)changed.role=ej::Role::Host;
        if(bad==2)changed.entries[0].flags=ej::EnemyGone;
        if(bad==3)changed.entries[0].health=5.f;
        Check(!ej::DecodeEnemies(ej::EncodeEnemies(changed),decoded),"malformed or wrong-role proof cannot become a kill");
    }
    host.Receive(plain,h.now);
    for(unsigned bad=0;bad<6;++bad){
        auto changed=proof;
        if(bad==0)++changed.entries[0].id;
        if(bad==1)++changed.entries[0].deathTarget;
        if(bad==2)++changed.entries[0].occurrence;
        if(bad==3)++changed.seq;
        if(bad==4)++changed.epoch;
        if(bad==5)++changed.sender;
        host.Receive(changed,h.now);poll(host,h);
    }
    Check(!h.calls,"a regular guest dead flag and misbound proofs never mutate the host");
    poll(guest,g);
    Check(guest.Build(g.now,true,222,111,plain,&proof)&&proof.count==1,"loss is repaired by normal roster retransmission");
    h.state=ej::PeerDeath::Paired;
    host.Receive(proof,h.now);host.Receive(proof,h.now);host.Receive(plain,h.now);
    for(unsigned i=0;i<8;++i)poll(host,h);
    h.state=ej::PeerDeath::Unavailable;poll(host,h);
    Check(!h.calls,"the hold survives retransmission, multiple retry slots and an unreadable transition");
    h.state=ej::PeerDeath::Ready;poll(host,h);
    Check(!host.ReserveHostHitDeath(host.TrialView(spawner,0),guestId,h.now),"a late finisher cannot reissue the roster's terminal native during readback");
    poll(host,h);
    host.Receive(proof,h.now);poll(host,h);
    Check(h.calls==1&&host.MirroredGuestKill(host.TrialView(spawner,0),guestId),"one native death lands when the actual paired move releases");
    {
        using namespace standalone::hits;
        HostResolver resolver;Progress progress;host_hit_fixture::Game observed;
        observed.observed.state=Health::MirroredGuestKill;
        Event finish{{111,222,8,1},1,{spawner,0,guestId,hostId},0,Cause::Finisher};
        Check(resolver.Step(finish,progress,observed)==Result::Applied&&!observed.writes,"the separate finisher receives a receipt for its already confirmed guest kill");
        finish.cause=Cause::Contact;finish.amount=12.f;
        Check(resolver.Step(finish,progress,observed)==Result::Refused&&!observed.writes,"a terminal receipt cannot invent an unrelated nonlethal debit");
    }
    {
        ej::EnemyBook other;Game settling;
        start(other,ej::Role::Host,hostId);poll(other,settling);
        other.Receive(plain,settling.now);
        const auto victim=other.TrialView(spawner,0);
        Check(!other.ReserveHostHitDeath(victim,guestId+1,settling.now)&&other.ReserveHostHitDeath(victim,guestId,settling.now),
              "only the correct finisher can reserve the host's native transition");
        other.Receive(proof,settling.now);
        poll(other,settling);poll(other,settling);
        Check(!settling.calls,"the peer death cannot issue again while the first native finisher is settling");
        settling.reading={false,true};poll(other,settling);
        Check(other.TrialView(spawner,0).killed&&!settling.calls,"native readback completes the finisher-first ordering with no second call");
    }
    {
        auto waiting=std::make_unique<ej::EnemyBook>();Game missing;
        start(*waiting,ej::Role::Host,hostId);poll(*waiting,missing);
        auto numbered=proof;numbered.entries[0].bulletSerial=37;
        const auto wire=ej::EncodeEnemies(numbered);
        Check(wire[4]==ej::GuestBulletDeathsVersion&&ej::DecodeEnemies(wire,decoded)&&decoded==numbered,"a bullet death binds its full event serial to the exact guest and host NPCs");
        auto invalid=ej::EncodeEnemies(proof);invalid[4]=ej::GuestBulletDeathsVersion;
        Check(!ej::DecodeEnemies(invalid,decoded),"an extended death page must identify at least one real shot");
        waiting->Receive(plain,missing.now);waiting->Receive(numbered,missing.now);
        const auto first=missing.now;
        const auto row=waiting->TrialView(spawner,0);
        Check(!waiting->ReserveHostHitDeath(row,guestId,missing.now,38),"a different signed shot cannot claim the expected impact");
        while(missing.now+ej::EnemyPollMs+1<first+ej::GuestBulletWaitMs){
            waiting->Receive(numbered,missing.now);poll(*waiting,missing);
        }
        Check(!missing.calls,"loss of the referenced shot keeps its native death pending for the signed hit lifetime");
        poll(*waiting,missing);poll(*waiting,missing);
        Check(missing.calls==1,"a missing bullet can never strand an independently confirmed enemy death");
    }
    Check(host.Build(h.now,true,111,222,hostPage),"host echoes its independently measured death");
    guest.Receive(hostPage,g.now);poll(guest,g);
    Check(guest.Build(g.now,true,222,111,plain,&proof)&&!proof.count&&!g.calls,"host confirmation stops repeating the guest kill without echoing it");
}
}
