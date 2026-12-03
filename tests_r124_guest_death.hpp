#pragma once

namespace r124_guest_death_tests {
using Id=std::uint64_t;
constexpr Id Spawner=0x74b9395b6091f8aaULL,Runner=0x74d7ad67d7ce60a3ULL;
constexpr Id Host=12401,Guest=12402;
struct Scene : host_hit_fixture::Roster {
    bool paused{},paired{},dead{};
    unsigned calls{};
    bool Paused()const{return paused;}
    ej::EnemyReading ReadEnemy(Id id)const{
        if(id==Runner&&dead)return {false,true};
        auto r=reading;r.health=id==Runner?34.f:70.f;return r;
    }
    ej::PeerDeath PeerDeathState(Id id)const{
        Check(id==Runner,"only the proven runner can enter the death path");
        return paired?ej::PeerDeath::Paired:ej::PeerDeath::Ready;
    }
    bool Die(Id id){Check(id==Runner&&!dead,"one death for the selected runner");++calls;dead=true;return true;}
};
inline void Test(bool beforeBinding,bool retire){
    Scene scene;
    auto book=std::make_unique<ej::EnemyBook>();
    book->Configure(ej::Role::Host,true,ej::EnemyFollow::Off);book->HostAuthority(true);
    book->Link(124,true);book->EnterStandaloneEncounter();
    for(unsigned i=0;i<5;++i)book->Spawned(Spawner,77,i==4?Runner:31000+i,1000);
    const auto frame=[&](Id now){scene.now=now;book->AfterStandaloneFrame(scene,ej::VmCallSite,1);};
    frame(1000);
    ej::EnemyPage live;
    Check(book->Build(1001,true,Host,Guest,live)&&live.count==5&&live.entries[4].occurrence==4,"same runner occurrence as r121");
    live.role=ej::Role::Join;live.sender=Guest;live.receiver=Host;
    book->Receive(live,1010);
    if(!beforeBinding)frame(1220);
    auto fact=live;fact.guestDeaths=true;fact.count=1;fact.entries={};++fact.serial;
    auto& e=fact.entries[0];e.spawner=Spawner;e.occurrence=4;e.id=Runner;e.deathTarget=Runner;e.flags=ej::EnemyDead;
    ej::EnemyPage decoded;
    Check(ej::DecodeEnemies(ej::EncodeEnemies(fact),decoded)&&decoded==fact,"complete guest proof");
    for(unsigned fault=0;fault<8;++fault){
        auto bad=fact;auto& item=bad.entries[0];
        switch(fault){
        case 0:++bad.sender;break;case 1:++bad.receiver;break;case 2:++bad.seq;break;case 3:++bad.epoch;break;
        case 4:++item.id;break;case 5:++item.deathTarget;break;case 6:++item.occurrence;break;case 7:++item.spawner;break;
        }
        book->Receive(bad,1221);
    }
    Check(book->Local(Runner).peerAlive&&!book->Local(Runner).guestDeathReported,"foreign boot, room and actor IDs cannot claim a kill");
    scene.paused=true;
    book->Receive(fact,1230);book->Receive(fact,1231);
    frame(1450);
    const auto row=book->Local(Runner);
    Check(row.peerKilled&&row.guestDeathReported&&row.alive&&row.health==34&&!scene.calls,"the guest report advances only the bound peer state during pause");
    auto stale=live;stale.serial=3;
    book->Receive(stale,1451);book->Receive(fact,1452);
    Check(book->Local(Runner).guestDeathReported&&!book->Local(Runner).peerAlive,"reordered live roster preserves confirmed death");
    auto other=stale;other.serial=4;other.entries[4].flags=ej::EnemyDead;++other.entries[4].id;
    book->Receive(other,1453);
    auto friendly=stale;friendly.serial=5;friendly.entries[4].flags=ej::EnemyDead|ej::EnemyFriendly;
    book->Receive(friendly,1454);
    Check(book->Local(Runner).peerId==Runner&&book->Local(Runner).guestDeathReported,
          "a delayed different corpse or faction cannot replace the bound guest's positive death");
    if(retire){
        book->Link(125,true);book->EnterStandaloneEncounter();
        book->Spawned(Spawner,77,Runner,8000);
        book->Receive(fact,8000);scene.paused=false;frame(8100);
        Check(!book->Local(Runner).guestDeathReported&&!scene.calls,"a later run can reuse the script ID");
        return;
    }
    frame(8000);scene.paused=false;scene.paired=true;frame(8250);
    Check(!scene.calls&&book->Local(Runner).alive,"the host's own paired action survives the guest report");
    scene.paired=false;frame(8500);frame(8750);book->Receive(fact,8800);frame(9000);
    const auto killed=book->Local(Runner);
    Check(killed.killed&&book->MirroredGuestKill(killed,Runner)&&scene.calls==1,"resume after the hit timeout applies exactly one native death");
    std::vector<ej::EnemyEvent> events;book->Drain(events);
    std::vector<Id> received,checked;
    for(const auto& item:events){
        if(item.kind==ej::EnemyEventKind::GuestProof){Check(item.value==1&&item.id==Runner,"proof preceded the ordinary dead roster");received.push_back(item.tick);}
        if(item.kind==ej::EnemyEventKind::GuestProofChecked)checked.push_back(item.tick);
    }
    Check(received==std::vector<Id>{1230}&&checked==std::vector<Id>{8250},"first receipt and first unpaused eligibility use the same host clock");
}
inline void Units(){
    Test(false,false);Test(true,false);Test(false,true);
    std::cout<<"PASS r124 r121 last runner, proof before or after binding, held host and scoped native death\n";
}
}

