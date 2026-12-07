#pragma once
#include "../src/relocated_lethal.hpp"
#include <filesystem>
#include <fstream>

namespace relocated_lethal_tests {
namespace h=standalone::hits;
using Id=std::uint64_t;
struct Birth {unsigned serial{};Id spawner{};unsigned occurrence{};Id host{},guest{};bool hostDead{},guestDead{};};
struct Evidence {h::Event shot{};unsigned generation{},notices{};Id first{},last{},expired{};std::vector<Birth> births;};
struct Scene:host_hit_fixture::Roster {
    std::vector<Birth> births;
    std::vector<bool> dead;
    Id victim{};unsigned gen{},calls{};
    ej::EnemyReading ReadEnemy(Id id)const{
        for(unsigned i=0;i<births.size();++i)if(births[i].host==id)return dead[i]?ej::EnemyReading{false,true}:reading;
        return {};
    }
    template<class Current> ej::DeathAttempt MirrorPeerDeath(Id id,Id,const ej::DeathAction&,Current current){
        Check(id==victim,"only the signed victim may enter native death");
        if(!current(false,gen)||!current(true,gen))return {};
        for(unsigned i=0;i<births.size();++i)if(births[i].host==id){Check(!dead[i],"one native settlement");dead[i]=true;}
        ++calls;return {false,true};
    }
};
inline void Replay(const Evidence& x,bool noticeFirst,bool local=false){
    const auto& e=x.shot;
    auto book=std::make_unique<ej::EnemyBook>();
    book->Configure(ej::Role::Host,true,ej::EnemyFollow::Off);book->HostAuthority(true,ej::GuestDeathAuthority::PlayerLethal);
    book->Link(e.scope.run,true);book->EnterStandaloneEncounter();
    Scene scene;scene.births=x.births;scene.dead.resize(x.births.size());scene.victim=e.target.hostId;scene.gen=x.generation;
    const auto frame=[&](Id now){scene.now=now;book->AfterStandaloneFrame(scene,ej::VmCallSite,1);};
    for(const auto& b:x.births){
        auto k=book->NaturalSpawn(b.spawner).key;
        Check(k.occurrence==b.occurrence&&book->RecordSpawn(k,77,b.host,ej::WaveSpawnRecipe,false,x.first-2000,false,0,true,x.generation),
              "one signed occurrence registered");
    }
    frame(x.first-1900);
    ej::EnemyPage page{};
    for(unsigned batch=0;batch<2;++batch){
        const Id now=x.first-1700+batch*300;
        Check(book->Build(now,true,e.scope.hostBoot,e.scope.guestBoot,page),"roster page");
        std::swap(page.sender,page.receiver);page.role=ej::Role::Join;
        for(unsigned i=0;i<page.count;++i){
            auto& entry=page.entries[i];auto it=std::find_if(x.births.begin(),x.births.end(),[&](const Birth& b){return b.host==entry.id;});
            Check(it!=x.births.end(),"signed peer birth");entry.id=it->guest;
        }
        book->Receive(page,now);frame(now+180);
    }
    for(unsigned i=0;i<x.births.size();++i){
        const auto& b=x.births[i];auto r=book->Local(b.host);
        Check(r.paired&&r.peerId==b.guest&&r.key.occurrence==b.occurrence,"one matching combat binding per birth");
        book->ObserveHostGeneration(r,x.generation,x.first-800);
        if(b.hostDead){scene.dead[i]=true;Check(book->ConfirmHostDeath(r.key,x.first-750),"archived host death");}
    }
    const auto row=[&]{return book->Local(e.target.hostId);};
    const auto current=row();Check(current.alive&&!current.killed,"surviving original host occurrence");
    h::Progress progress{};progress.service.received=x.first-100;progress.victim={current.key.book,x.generation,0x1110,0x2220};
    auto fresh=progress.victim;fresh.component=0x3330;
    h::RelocatedShots queue;
    const auto remember=[&]{queue.Remember(e,progress,row(),fresh);};
    page.count=1;page.guestDeaths=true;page.entries={};auto& n=page.entries[0];
    n.spawner=e.target.spawner;n.occurrence=e.target.occurrence;n.id=e.target.guestId;n.deathTarget=e.target.hostId;n.flags=ej::EnemyDead;n.bulletSerial=e.serial;
    const auto notice=[&](Id tick){++page.serial;ej::EnemyPage decoded{};Check(ej::DecodeEnemies(ej::EncodeEnemies(page),decoded),"numbered notice codec");book->Receive(decoded,tick);};
    if(!noticeFirst){remember();auto waiting=queue.Next(e.scope);
        Check(waiting&&!waiting->Credit(*book,row(),fresh,70,true,x.first-50),"measured hit alone cannot credit");}
    notice(x.first);
    if(noticeFirst){Check(!queue.Next(e.scope),"notice alone cannot credit");remember();}
    remember();auto proof=queue.Next(e.scope);Check(proof.has_value(),"unissued measured terminal report survives binding change");
    auto wrong=row();++wrong.reportedShot;
    auto reused=fresh;++reused.generation;
    Check(!proof->Credit(*book,wrong,fresh,70,true,x.expired)&&!proof->Credit(*book,row(),reused,70,true,x.expired)&&
          !proof->Credit(*book,row(),fresh,70,false,x.expired)&&!proof->Credit(*book,row(),fresh,0,true,x.expired)&&
          !proof->Credit(*book,row(),progress.victim,70,true,x.expired),"unrelated notice, recycled actor, paired action, local lethal and unchanged binding");
    // The archive retains first/last time and total. Interpolate repeat times;
    // service the expired hit between receipts without moving the local clock backwards.
    const auto settle=[&]{
        if(local){
            Check(book->ConfirmHostDeath(current.key,x.expired),"local native death already counted");
            for(unsigned i=0;i<x.births.size();++i)if(x.births[i].host==scene.victim)scene.dead[i]=true;
            Check(!proof->Credit(*book,row(),fresh,70,true,x.expired+1),"guest cannot take a local kill");
        }else{
            Check(proof->Credit(*book,row(),fresh,70,true,x.expired+1),"exact proofs join after the original hit expired");
        }
        queue.Finish(*proof);Check(!queue.Next(e.scope),"duplicate hit has a single pending witness");
    };
    bool settled=false;
    for(unsigned i=1;i<x.notices;++i){
        const auto tick=x.first+(x.last-x.first)*i/(x.notices-1);
        if(!settled&&tick>x.expired+1){settle();settled=true;}
        notice(tick);
    }
    Check(settled,"reconciliation took place between the captured first and last notices");
    frame(x.last+200);frame(x.last+500);frame(x.last+850);
    unsigned dead{},alive{};
    for(const auto& b:x.births){
        const auto r=book->Local(b.host);
        Check(r.killed==b.guestDead,"host matches archived guest outcome per occurrence");
        dead+=r.killed;alive+=r.alive;
    }
    Check(dead==10&&alive==5&&scene.calls==(local?0u:1u),"one host settlement or local credit across all 402 notices");
}
inline void Run(const std::filesystem::path& dir){
    if(dir.empty())return;
    Evidence x;auto& e=x.shot;e.cause=h::Cause::Bullet;
    std::ifstream hit(dir/"shot.tsv");h::BulletWorld world{};
    hit>>e.scope.hostBoot>>e.scope.guestBoot>>e.scope.run>>e.scope.encounter>>e.serial>>e.target.spawner>>e.target.occurrence>>
        e.target.hostId>>e.target.guestId>>e.amount>>e.health.before>>e.health.after>>e.bullet.weapon;
    for(auto& v:world.point)hit>>v;for(auto& v:e.bullet.direction)hit>>v;
    hit>>world.directionW>>world.kind>>world.zone>>x.generation>>x.first>>x.last>>x.notices>>x.expired;e.bullet.world=world;
    std::ifstream roster(dir/"roster.tsv");Birth b{};
    while(roster>>b.serial>>b.spawner>>b.occurrence>>b.host>>b.guest>>b.hostDead>>b.guestDead)x.births.push_back(b);
    Check(hit&&roster.eof()&&x.births.size()==15&&h::Valid(e)&&e.serial==2&&e.target.occurrence==3&&
          e.health.before==70&&!e.health.after&&x.notices==402&&x.expired>x.first+h::LifeMs,"archived measured shot and host expiry");
    Replay(x,false);Replay(x,true);Replay(x,true,true);
    std::puts("PASS r300 measured shot 2 across a binding change joins 402 notices once and settles ten of fifteen in both arrival orders");
}
}
