#pragma once
namespace finisher_life_tests {
using namespace paired_melee_hit_tests;
namespace en=standalone::enemies;
namespace fixture=r194_tests;

inline void Notices(){
    const Id at=fixture::KnifeAt;
    for(bool first:{false,true})for(bool swapped:{false,true}){
        fixture::Fixture f;
        f.book->HostAuthority(true,ej::GuestDeathAuthority::PlayerLethal);
        const unsigned slot=swapped?1:0;
        const auto row=f.book->TrialAt(slot);
        const auto wound=[&](float before,float after,bool protectedHit,Id tick){
            Require(f.book->NoteGuestDamage(row,fixture::Host,fixture::Guest,row.peerId,fixture::Gen(slot),
                before,after,tick,protectedHit),"same body and protected outcome");
        };
        wound(35,20,false,at-80);
        wound(20,5,true,at-31);
        auto notice=f.Proof(slot);
        if(first){f.PeerDead(slot,at);f.book->Receive(notice,at);}
        wound(5,1,true,at);
        if(!first){f.PeerDead(slot,at);f.book->Receive(notice,at);}
        f.scene.reading.health=1;
        for(unsigned i=0;i<=150;++i){
            if(i&&i<22)f.book->Receive(notice,at+200*i);
            f.Frame(at+200*i);
            Require(!f.scene.calls[slot]&&f.book->TrialAt(slot).alive&&
                !f.book->SelectionFor(row.key.id).Closed(),"51820 capped hits earn no death even at low HP");
        }
        const Id fresh=at+30001;
        Require(f.book->NotePlayerLethal(row,fixture::Host,fixture::Guest,row.peerId,
            {18,fresh,fixture::Gen(slot)},fresh),"new lethal hit accepted");
        Require(f.book->SelectionFor(row.key.id).Closed(),"accepted hit closes before the next poll");
        Require(f.book->ConfirmHostDeath(row.key,fresh+1),"fresh native death");
        f.book->Receive(notice,fresh+2);f.Frame(fresh+300);
        Require(!f.scene.calls[slot]&&f.book->TrialAt(slot).killed,"no second settlement");
    }
    std::puts("PASS r638 51820 both notice orders, 22 notices over 30 seconds, new lethal closes once");
}

inline void Windows(){
    gate::State state;
    const h::Target target{5454861603677196160ULL,3,14514632695649751820ULL,14514632695649751820ULL};
    state.Route(11,false);
    gate::Windows rows{};rows[0]={target,41703140,true};
    state.Receive(11,1,rows);
    state.HostStage(11,target,16,21,false,true,41702921,41702921);
    Require(state.HostContact(11,target,41702937)&&state.Find(11,false,target.guestId,41702937).target==target,
        "51820 host parry arrived before lethal selection");
    state.Receive(11,2,{});state.Receive(11,1,rows);
    Require(!state.Find(11,false,target.guestId,41702937).target&&
        state.LastOwner(11,false,target.guestId,41703141).ownerHost,"empty snapshot and expired window keep the owner");
    state.HostStage(11,target,15,22,true,false,41702950,41702950);
    Require(state.HostContact(11,target,41702960)!=0,"stale END cannot release the successor");
    state.HostStage(11,target,16,23,true,false,41703000,41703000);
    state.HostStage(11,target,16,21,false,true,41703001,41703001);
    Require(!state.HostContact(11,target,41703002)&&!state.LastOwner(11,false,target.guestId,41703002).target,
        "matching END clears the hold and delayed duplicate cannot renew");
    state.HostStage(11,target,17,24,false,true,41703100,41703100);
    Require(state.HostContact(11,target,41703599)&&!state.HostContact(11,target,41703600),"bounded lost END");
    state.Route(0,false);Require(!state.HostContact(11,target,41703101),"disconnect releases live owner");
    state.Route(12,true);
    state.Edge(12,target,false,1,277,gate::Stage::Pair,1000,1000);
    state.Snapshot(12,3000);
    Require(state.LastOwner(12,true,target.hostId,3000).target==target&&
        !state.LastOwner(12,true,target.hostId,3250).target,"expired host lane has bounded grace");
    std::puts("PASS r638 ownership gap, stale END, reordered duplicate, timeout and disconnect");
}

inline void Retries(){
    auto& book=en::book;
    const bool oldHost=gc::activeHost,oldGuest=gc::activeGuest,practice=native_join::practiceProfile.exchange(false);
    unsigned run=700;
    for(bool host:{false,true})for(unsigned target:{80031u,64213u}){
        impact_release_tests::Contact c(host,0);c.s.NpcAction({});
        gc::activeHost=host;gc::activeGuest=!host;
        const auto id=c.pair.defender.id,body=c.pair.defenderBody;
        alignas(16) std::array<std::byte,0x58> local{};
        const auto pool=Address(local);
        Put(body+0x610,pool);Put(pool,mem::game+gc::HealthVtable);Put(pool+0x4c,100);
        StartHealth(pool,target==80031?10.f:1.f);
        const auto role=host?ej::Role::Host:ej::Role::Join;
        book.Configure(role,true,ej::EnemyFollow::Off);book.HostAuthority(true);
        book.Link(++run,true);book.EnterStandaloneEncounter();
        const Id death=target==64213?41545640:host?444894687:41726718;
        book.Spawned(c.row.key.spawner,88,id,death-500);
        standalone::infected_archetype::registry.Begin(run);
        standalone::infected_archetype::registry.Observe(run,c.row.key.spawner,target==64213?
            nr_runner::Sid("infected-runner"):nr_runner::Sid("infected-stalker"));
        const auto life=book.SelectionFor(id);
        std::array<Id,40> def{};std::array<Id,10> args{};
        def[0]=target==64213||!host?8444789596249382189ULL:2619084863358152740ULL;
        def[2]=nr_runner::Sid("melee-player-finisher-with-intro");
        args[0]=Address(def);Put(Address(args)+8,mem::Seat(0));Put(Address(args)+24,c.pair.defender.handle);
        Require(life.version&&!life.Closed()&&!gate::Selection(Address(args)),"ordinary free living target");
        StartHealth(pool,0);
        Require(gate::Selection(Address(args))&&book.SelectionFor(id).Closed(),"native zero closes before poll");
        const auto room=en::scopeVersion.load();
        gate::state.Route(room,host);
        const h::Target key{c.row.key.spawner,0,id,id};
        gate::Windows windows{};windows[0]={key,GetTickCount64()+250,!host};
        if(!host)gate::state.Receive(room,1,windows);
        else gate::state.Edge(room,key,false,1,337,gate::Stage::Pair,death,death);
        const unsigned tries=target==64213?6:5;
        for(unsigned i=0;i<tries;++i)Require(gate::Selection(Address(args)),"retry on closed body");
        if(host)gate::state.Death(room,key);else gate::state.Receive(room,2,{});
        Require(gate::Selection(Address(args)),"same tick refusal then window removal");
        StartHealth(pool,10);
        def[0]=nr_runner::Sid("unknown-two-role-action");
        Require(gate::Selection(Address(args)),"different family cannot reopen");
        alignas(16) std::array<std::byte,0x100> moved{};
        const auto destination=Address(moved),slot=c.pair.defender.handle.slot;
        Put(destination+0x80,slot);Put(destination+0x94,c.pair.defender.handle.generation);
        Put(destination+0xc0,id);Put(slot+8,destination);
        Require(mem::Resolve(c.pair.defender.handle)==destination&&gate::Selection(Address(args)),
            "closed occurrence follows a moved body with the same handle");
        Put(slot+8,body);
        gate::state.Route(0,false);
        book.Link(0,false);book.Link(++run,true);book.EnterStandaloneEncounter();
        book.Spawned(c.row.key.spawner,88,id,death+1000);
        book.CloseObserved(life,id,death+1001);
        Require(!book.SelectionFor(id).Closed()&&!gate::Selection(Address(args)),"reused ID rejects old life closure");
        book.Link(0,false);
    }
    gc::activeHost=oldHost;gc::activeGuest=oldGuest;native_join::practiceProfile=practice;
    std::puts("PASS r638 80031 and 64213 both seats, repeated sync, same tick clear, moved body, new life");
}
inline void Run(){Windows();Notices();Retries();}
}
