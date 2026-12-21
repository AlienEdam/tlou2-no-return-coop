// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "limb_read_probe.hpp"
#include "../src/limb_status.hpp"
#include "../src/host_wounds.hpp"
#include "../src/lib/method6/enemy/anim_replay_core.hpp"
#include <chrono>
#include <fstream>

namespace limb_wound_tests {
namespace w=r41_wound_tests;
namespace h=standalone::hits;
namespace gc=standalone::guest_combat;
namespace lr=standalone::limb_record;
struct World:w::Fixture {
    World():Fixture(false){}
    unsigned age{},checks{};
    lr::Id shots{},bodies{},events{};
    bool Current(const h::Event& e){
        constexpr h::Time start=9000;
        const nr_enemy::Link link{w::room.hostBoot,w::room.guestBoot,w::room.run,w::room.encounter,start,true,false,true};
        ++checks;
        Check(lr::shots.total==shots&&lr::snapshots.total==bodies&&lr::events.total==events,
              "no limb work before the final link recheck");
        return gc::GuestWoundWorld::CurrentAt(e,link,start+(writes?age:499));
    }
};
inline void Run(){
    auto world=std::make_unique<World>();
    const auto enabled=lr::enabled.load();const auto until=lr::until.load();
    const auto oldImage=std::exchange(lr::image,w::image);
    std::array<native::Handle,2> seats{};
    const auto oldGame=std::exchange(native::game,std::uintptr_t(seats.data())-0x41227b0);
    gc::GuestWoundTarget target{*world,w::image,static_cast<gc::HealthDamage>(World::Debit)};
    for(unsigned age:{499,500,501}){
        const auto hit=w::Event(0,70,40,age);
        std::array<unsigned,7> baseline{};
        for(bool record:{false,true}){
            limb_read_tests::CombatMode combatMode(record);
            lr::enabled=record;
            world->checks=world->writes=0;world->age=age;world->Set(0,70);
            world->shots=lr::shots.total;world->bodies=lr::snapshots.total;world->events=lr::events.total;
            h::Progress p{};
            const auto result=target.Settle(hit,p);
            const bool applied=age<=500;
            Check(world->checks==3&&world->writes==1&&world->Value(0)==40&&p.issued&&
                  result==(applied?h::Result::Applied:h::Result::Retry),"settle one host bullet at the link boundary");
            const std::array<unsigned,7> actual{unsigned(result),unsigned(p.issued),unsigned(p.wound.state),
                std::bit_cast<unsigned>(p.wound.before),std::bit_cast<unsigned>(p.wound.after),world->writes,
                std::bit_cast<unsigned>(world->Value(0))};
            if(!record)baseline=actual;
            else Check(!std::memcmp(actual.data(),baseline.data(),sizeof(actual)),"equal settlement decision bytes");
            if(!applied){
                Check(lr::snapshots.total==world->bodies&&lr::shots.total==world->shots,"no unconfirmed limb sample");
                world->age=1;
                Check(target.Settle(hit,p)==h::Result::Applied&&world->writes==1&&world->checks==4,
                      "fresh link confirms original debit without a second write");
            }
            Check(lr::shots.total==world->shots+record&&lr::snapshots.total==world->bodies+record&&
                  lr::events.total==world->events+record,"one body and one HP record only after confirmation");
            if(record){
                lr::Snapshot body{};lr::Event event{};
                const auto n=world->bodies+1,i=world->events+1;
                Check(lr::snapshots.cells[n%lr::snapshots.cells.size()].Load(body,n)&&
                      lr::events.cells[i%lr::events.cells.size()].Load(event,i)&&
                      body.point==lr::Point::After&&body.state.hp==40&&body.ref==world->shots+1&&
                      event.ref==body.ref&&event.serial==hit.serial&&event.kind==lr::Kind::Signed&&
                      event.before==70&&event.after==40,"confirmed body and measured HP belong to the same bullet");
            }
            std::cout<<"bullet age "<<age<<" recorder "<<record<<" applied "<<applied<<" writes "<<world->writes
                     <<" hp "<<world->Value(0)<<" bytes "<<sizeof(actual)<<" samples "<<lr::snapshots.total-world->bodies<<'\n';
        }
    }
    lr::enabled=enabled;lr::until=until;lr::image=oldImage;native::game=oldGame;
    std::puts("PASS r709 host bullet confirms at 500 ms and retries at 501 ms with one debit and equal decision bytes");
}
}


namespace limb_loss_tests {
namespace lr=standalone::limb_record;
namespace fx=standalone::hit_visuals;
namespace wound=standalone::enemy_wound_native;
namespace hits=standalone::hits;
namespace hw=standalone::host_wounds;
using Id=std::uint64_t;
inline void Require(bool b,const char* msg){if(!b)throw std::runtime_error(msg);}
template<class T> void Put(Id p,const T& v){std::memcpy(reinterpret_cast<void*>(p),&v,sizeof(v));}
struct Fixture {
    std::array<Id,1536> bytes{};
    std::array<Id,2> handle{};
    std::array<Id,24> hp{},draw{},group{},collection{},rig{},resource{},asset{};
    std::array<Id,0x390*8/8> parts{};
    std::array<Id,0x40*8/8> sockets{};
    Id a=Id(bytes.data()),ac=Id(this);
    lr::Body who{};
    explicit Fixture(Id id=9001,unsigned generation=41){
        handle[1]=a;Put(a+0x80,Id(handle.data()));Put(a+0x94,generation);Put(a+0xc0,id);
        Put(a+0x1b8,ac);Put(a+0x1b0,Id(draw.data()));Put(a+0x610,Id(hp.data()));Put(a+0x1f0,Id(group.data()));
        Put(a+0x2c00,Id(collection.data()));Put(a+0x1c0,Id(rig.data()));Put(Id(rig.data())+0x28,Id(resource.data()));
        Put(Id(resource.data())+0x34,123u);Put(a+0x12c,1.f);
        Put(Id(hp.data()),lr::image+0x2fc1050);Health(40);
        draw[1]=Id(parts.data());Put(Id(draw.data())+0x14,8u);Put(Id(draw.data())+0x48,0x010101u);
        group[0]=8;group[1]=Id(sockets.data());
        for(unsigned i=0;i<8;++i){
            const auto row=Id(parts.data())+0x390ull*i;
            Put(row+0x28,Id(444+i));Put(row+0x384,0x010001u);Put(Id(sockets.data())+0x40ull*i+0x20,Id(700+i));
        }
        who=lr::ident::BodyOf(a);Require(bool(who),"actor fixture");
    }
    void Health(int value){Put(Id(hp.data())+0x40,value);}
    lr::Shot Shot(unsigned family=1,bool host=true)const{
        return {{who,0,111,host?who.id:8888,host?8888:who.id,1,2,3,family,host},0,0,71,0,91,92,-1,host};
    }
};
struct Game {
    float hp;bool dead;
    hw::Reading Read(const hits::Event&,const hits::Stamp&,bool=false){return {hw::State::Alive,{1,22,33,44},hp,dead};}
    bool Lower(const hits::Event& e,const hw::Reading&){hp=e.health.after;return true;}
};
inline void Replay(const char* path,const char* output,const char* mode){
    const bool recording=std::string_view(mode)=="on";lr::enabled=recording;standalone::interactions::enabled=recording;
    std::ifstream in(path);std::ofstream out(output,std::ios::binary);Require(in&&out,"open replay");
    unsigned count{},hpChecks{},blood{},applied{},kind{},host{},gen{},severity{},changed{},secondary{};
    Id actor{},serial{},weapon{},joint{},effect{},table{},previousRef{},expected{};
    std::array<Id,4> previous{};
    float before{},after{};
    const auto emit=[&](auto value){out.write(reinterpret_cast<const char*>(&value),sizeof(value));};
    while(in>>kind>>host>>actor>>gen>>serial>>weapon>>joint>>before>>after>>effect>>table>>severity>>changed>>secondary){
        Fixture f(actor,gen);auto shot=f.Shot(1,host!=0);
        shot.serial=serial;shot.weapon=weapon;shot.joint=joint;
        f.Health(int(before));
        auto ref=lr::Start(shot,f.a,0);
        Require(bool(ref)==recording,"observer activation");
        // The saved file groups adjacent components by life and signed shot.
        // Unsigned contacts have no key and must always open a fresh entry.
        const std::array<Id,4> key{host,actor,gen,serial};
        const bool anotherComponent=serial&&key==previous;
        if(!anotherComponent)++expected;
        if(recording)Require(anotherComponent?ref==previousRef:ref==expected,"shot component grouping");
        previous=key;previousRef=ref;
        wound::Fields injury{};injury.weapon=weapon;injury.effect=effect;injury.joint=joint;injury.table=table;
        wound::Levels prior{},levels{};
        for(auto& raw:levels){unsigned grade{};Require(bool(in>>grade),"region grade");raw=grade<<16;}
        fx::Packet packet{};packet.key={{1,2,1,2},{111,3,shot.life.guestId,shot.life.hostId},serial,gen,host!=0};
        packet.impact.weapon=weapon;packet.impact.joint=joint;packet.impact.family=fx::Family::Infected;
        packet.impact.hp={before,after};packet.total=1;
        if(!kind){
            const bool selected=wound::Observed(injury,prior,levels,static_cast<unsigned char>(severity),secondary!=0);
            emit(selected);emit(injury.changedRegions);emit(injury.severity);emit(injury.secondary);
            Require(injury.changedRegions==changed,"saved wound grade mask");
            packet.part=fx::Captured(injury);
            lr::Note({ref,0,0,lr::Kind::Applied,serial,joint,effect,table,before,after,-1,int(severity),0,0,changed});
            Put(f.a+0x1a40,levels);
        }else{
            standalone::enemy_wound_blood::Fields spray{};
            spray.kind=standalone::enemy_wound_blood::Kind::Spray;
            spray.group=standalone::enemy_wound_blood::Sid("blood-dismember-limbs");
            packet.part=fx::Captured(spray);
        }
        const auto bytes=fx::Encode(packet);
        emit(unsigned(bytes.size()));out.write(reinterpret_cast<const char*>(bytes.data()),std::streamsize(bytes.size()));
        lr::Delivery(packet,"received",-1,-1);
        unsigned route{};
        const auto verdict=fx::RenderComponent(packet,[&](const auto&){route=1;return fx::Decision::Presented;},
            [&](const auto&){route=2;return fx::Decision::Presented;},[&](const auto&){route=3;return fx::Decision::Refused;});
        emit(route);emit(verdict.state);Require(route==(kind?1u:2u),"blood never requests injury");
        if(kind)++blood;
        if(before>after&&after>=0&&serial){
            hits::Event e{packet.key.scope,serial,packet.key.target,before-after,hits::Cause::MeasuredBullet};
            e.health={before,after};e.hostContact={weapon,e.amount};
            hits::Progress progress{};Game game{before,after==0};
            auto result=hw::Settle(e,progress,game);
            emit(result);emit(game.hp);emit(progress.issued);emit(progress.wound.state);emit(progress.wound.before);emit(progress.wound.after);
            ++hpChecks;if(result==hits::Result::Applied)++applied;
        }
        f.Health(int(after));lr::SnapshotAt(ref,f.a,lr::Point::After);
        lr::Delivery(packet,"presented",after,after);++count;
    }
    Require(in.eof()&&out.good()&&count&&hpChecks&&hpChecks==applied,"complete replay and settlement");
    Require(lr::shots.total.load()==(recording?expected:0),"replay produced expected observations");
    if(recording)std::ofstream(std::string(output)+".json")<<lr::Json();
    std::printf("PASS limb replay %s %u inputs, %u blood controls, %u HP settlements, %llu recorded\n",
        mode,count,blood,hpChecks,static_cast<unsigned long long>(lr::shots.total.load()));
}
inline Id __fastcall SelectorStub(Id out,Id,Id){
    Put(out+0x18,static_cast<unsigned char>(2));SetLastError(231);return out;
}
inline void Run(){
    lr::enabled=true;
    Fixture f;
    const auto ref=lr::Start(f.Shot(),f.a,f.a);
    Require(ref&&lr::Find(f.a).ref==ref&&lr::WireRef(0,111,3,9001,41)==ref,"identity");
    Require(!lr::WireRef(0,111,3,9001,42)&&!lr::WireRef(0,111,4)&&!lr::WireRef(1,111,3),"life fence");
    auto before=lr::Sample(f.a,f.who,GetTickCount64());
    Require(before.hp==40&&before.model.known==7&&before.model.rows[0].primary==1&&before.model.joints[7]==707,"safe model reads");
    Put(Id(f.parts.data())+0x384,0x010000u);Put(f.a+0x1a40,2u<<16);f.Health(1);
    auto after=lr::Sample(f.a,f.who,GetTickCount64());
    Require(after.hp==1&&!after.model.rows[0].primary&&after.grades[0]==2&&after.model!=before.model,"independent part and region change");
    lr::SnapshotAt(ref,f.a,lr::Point::After);
    lr::Note({ref,0,0,lr::Kind::Signed,7,92,0,0,40,1});
    std::array<unsigned char,0x48> selected{};
    const auto original=wound::selectOriginal;
    wound::selectOriginal=SelectorStub;
    lr::Capture key{};
    key.Bind(f.Shot(),f.a);
    const auto samples=lr::snapshots.total.load();
    const auto returned=wound::SelectHook(Id(selected.data()),0,f.a);
    const auto error=GetLastError();
    Require(lr::snapshots.total==samples&&lr::events.total==1,"nested selector only stages result values");
    key.End();wound::selectOriginal=original;
    Require(lr::snapshots.total==samples+1&&!lr::Current(f.a),"one post-contact sample after selector return");
    Require(returned==Id(selected.data())&&selected[0x18]==2&&error==231,"selector result unchanged");
    lr::Event result{};
    Require(lr::events.cells[3].Load(result,3)&&result.kind==lr::Kind::Returned&&result.result==-1&&!result.component,
        "selector returned, severity and contents unknown without a gameplay read");
    Put(f.a+0x94,42u);Require(!lr::Find(f.a).ref&&lr::Sample(f.a,f.who,0).hp<0,"recycled actor");
    Put(f.a+0x94,41u);
    Put(Id(f.draw.data())+0x14,513u);Require(!(lr::Inspect(f.a).known&1),"oversized draw table");
    Put(Id(f.draw.data())+0x14,8u);
    Require(!lr::Inspect(0).known&&!lr::Loaded(nullptr),"unreadable state");
    using namespace nr_clip_packages;
    unsigned i{};while(i<EntryCount&&std::string_view(Names[Packages[i]])!="anim-inf-legless")++i;
    Require(i<EntryCount,"legless package");
    // A local package lookup must distinguish an absent bank from an unreadable
    // registry. A late load needs no new request or change to the clip table.
    Id registry[64]{},buckets[2]{},node[4]{},bank[10]{},manager=Id(registry);
    for(auto off:{0x78u,0x110u}){Put(Id(registry)+off,Id(buckets));Put(Id(registry)+off+0x90,1u);}
    auto& address=standalone::human_clip::managerAddress;
    const auto old=address.exchange(Id(&manager));
    Require(lr::Loaded("anim-inf-legless")==1,"absent legless bank");
    buckets[0]=Id(node);node[2]=standalone::human_clip::BankKey("anim-inf-legless");node[3]=Id(bank);bank[8]=11;
    Require(lr::Loaded("anim-inf-legless")==2,"loaded legless bank");
    manager=0;Require(!lr::Loaded("anim-inf-legless"),"unknown legless bank");
    address=old;
    const Id clip=Clips[i];
    using namespace nr_census;
    std::array<unsigned,10> words{nr_census::MakeCmd(OpHeader,2),1,nr_census::MakeCmd(OpClip,6),Namespaces[i],unsigned(clip),unsigned(clip>>32),
        0,std::bit_cast<unsigned>(11.25f),nr_census::MakeCmd(OpTerm,2),0};
    lr::List l{};l.Decode(words.data(),10,false);
    Require(l.count==1&&l.clips[0].package==Packages[i]&&l.clips[0].id==clip&&l.clips[0].phase==words[7],"source, ID, package and phase");
    auto bad=words;bad[2]=0;lr::List truncated{};truncated.Decode(bad.data(),10,false);Require(truncated.skipped==1,"bad command size");
    nr_replay::Table tx{},rx{};std::vector<std::uint8_t> payload;
    Require(nr_replay::BuildTable(words.data(),10,tx)&&nr_replay::Encode(words.data(),10,tx,true,payload,true),"encode");
    std::array<unsigned,nr_replay::PlayerMaxDwords> decoded{};unsigned n{};
    Require(!nr_replay::Decode(payload.data(),payload.size(),rx,decoded.data(),n,true)&&n==10&&
        !std::memcmp(decoded.data(),words.data(),sizeof(words)),"decode exact");
    Put(Id(f.asset.data())+0x18,clip);Put(Id(f.asset.data())+0x50,Namespaces[i]);
    Put(Id(words.data()+4),Id(f.asset.data()));
    std::array<Id,2> cursor{Id(words.data()),Id(10)<<32};
    Id resource=Id(f.resource.data());
    lr::Job job{lr::Find(f.a),0,17,12345,0,true,true};
    lr::Built(job,Id(&resource),Id(cursor.data()),true);
    lr::Row row{};Require(lr::frames.cells[1].Load(row,1)&&row.list.clips[0].id==clip&&row.stage==lr::Stage::PeerDraw,"resolved peer draw");
    lr::MissMap<78> missing{};
    std::array<unsigned,78> source{};
    for(unsigned k=0;k<13;++k){
        const unsigned at=k*6;
        std::memcpy(source.data()+at,decoded.data()+2,24);
        missing.Mark(at,true,19,345,11);
    }
    Require(!job.count&&!job.overflow,"no operands saved in the resolver");
    missing.Save(job,source.data());
    Require(lr::frames.total==1&&job.count==12&&job.overflow==1,"missing package work deferred and bounded");
    lr::Built(job,Id(&resource),Id(cursor.data()),true);
    Require(lr::frames.cells[2].Load(row,2)&&row.stage==lr::Stage::Missing&&row.sequence==19&&
        row.reason==2&&row.list.clips[0].package==Packages[i],"missing package resolved after draw");
    auto watch=job.watch;Require(!lr::Live(watch,watch.tick+lr::Window),"six second expiry");
    Fixture human(9002,62);
    const auto humanRef=lr::Start(human.Shot(2,false),human.a,0);
    lr::SnapshotAt(humanRef,human.a,lr::Point::After);
    Require(humanRef&&lr::Find(human.a).ref==humanRef,"human guest watch");
    auto status=lr::Json();
    Require(status.find("anim-inf-legless")!=std::string::npos&&status.find("not seen during hit")!=std::string::npos&&
        status.find("entered")!=std::string::npos&&
        status.find("peer draw")!=std::string::npos&&status.find(std::to_string(f.who.entry))==std::string::npos,"status and privacy");
    for(unsigned k=0;k<96;++k)lr::Start(human.Shot(2,false),human.a,0);
    Require(!lr::Find(f.a).ref,"overwritten watch");
    for(unsigned k=1;k<13;++k)l.Add(clip,Namespaces[i],UINT_MAX,UINT_MAX);
    Require(l.count==12&&l.skipped==1,"bounded layers");
    for(unsigned k=0;k<8300;++k)lr::frames.Add({k,UINT64_MAX,UINT64_MAX,lr::Stage::PeerDraw,UINT_MAX,UINT_MAX,2,7,2,clip,UINT64_MAX,l});
    unsigned retained{};lr::frames.Each([&](Id,const auto&){++retained;});
    Require(retained==4096,"bounded frames");
    status=lr::Json();Require(status.size()<lr::MaxBytes&&status.find("overflow")==std::string::npos,"status limit");
    constexpr auto storage=sizeof(lr::frames)+sizeof(lr::events)+sizeof(lr::snapshots)+sizeof(lr::shots)+sizeof(lr::transit)+
        sizeof(lr::motions)+sizeof(lr::watches)+sizeof(lr::lastSample)+sizeof(lr::poses);
    std::printf("PASS r709 limb history, parts, sockets, life checks, package, draw and overflow. Arrays %zu bytes. Stress JSON %zu bytes\n",storage,status.size());
}
}
