#pragma once
#include "../src/human_root_rules.hpp"

namespace r354_tests {
using namespace standalone;
inline void Launches(){
    using namespace r68_shots;
    auto pair=std::make_unique<Pair>();
    const es::Target archer{13448542003767115297ull,3587078271708018876ull,3587078271708018876ull,0};
    pair->host.target=pair->guest.target=archer;pair->host.npc.id=archer.hostId;pair->guest.npc.id=archer.guestId;
    pair->Prime();const auto h=Pair::H+2,g=Pair::G+2;
    const auto host=Pair::Link(true,h),guest=Pair::Link(false,g);
    auto j=std::make_unique<es::Journal>();es::Channel tx(*j),rx(*j);
    const auto sign=[&](auto a){return pair->signer.Mac(a);};
    const auto verify=[&](auto a,auto mac){auto hash=sign(a);return std::equal(hash.begin(),hash.end(),mac.begin(),mac.end());};
    const auto ticket=[&](const auto& b){return pair->p1.authority.HostShot(host,Pair::HostScope,b,h);};
    const auto local=[&](const auto& t,auto proof){return pair->p2.authority.GuestShot(guest,Pair::GuestScope,t,proof,g);};
    unsigned calls=0,p2=0;
    for(unsigned order:{13,20,21,22,23,24,25,26}){
        auto s=Observed(order!=20,order);s.weapon=5504489051358066051ull;
        // The historical trace has no velocity or transform. Supply distinct finite controls.
        const es::Launch launch{{float(order),2,9},{3,float(order),5},{0,0,0,1},1};
        s.launch=launch;auto reject=s;reject.launch->velocity[1]=NAN;
        Check(!tx.Publish(host,Pair::HostScope,h,pair->host,reject,ticket(pair->host),true)&&
              !tx.Publish(host,Pair::HostScope,h,pair->host,s,ticket(pair->host),false),"unmeasured or unnegotiated launch refused");
        const auto id=tx.Publish(host,Pair::HostScope,h,pair->host,s,ticket(pair->host),true);
        Check(id==calls+1,"one numbered launch");
        tx.Send(host,Pair::HostScope,h,sign,[&](auto data){
            rx.Receive(data,guest,Pair::GuestScope,g,verify,local,false);
            Check(!rx.Front(guest,Pair::GuestScope,g),"legacy receiver refuses extension");
            auto changed=std::vector<std::uint8_t>(data.begin(),data.end());changed.back()^=1;
            rx.Receive(changed,guest,Pair::GuestScope,g,verify,local,true);
            Check(!rx.Front(guest,Pair::GuestScope,g),"unsigned release refused");
            for(unsigned copy=0;copy<3;++copy)rx.Receive(data,guest,Pair::GuestScope,g,verify,local,true);
        },ticket);
        auto e=rx.Front(guest,Pair::GuestScope,g);
        Check(e&&e->serial==id&&e->shot.player==s.player&&e->shot.launch&&e->shot.launch->position==launch.position&&
              e->shot.launch->rotation==launch.rotation&&e->shot.launch->velocity==launch.velocity&&e->shot.launch->scale==1,"signed release unchanged at local binding");
        Check(rx.Consume(guest,Pair::GuestScope,id,g)&&!rx.Consume(guest,Pair::GuestScope,id,g),"one local discharge entry per receipt");
        es::Vec localVelocity{0,1,0},original=localVelocity;bool armed=false;
        Check(es::WithLaunch([&]{localVelocity=e->shot.launch->velocity;armed=true;return true;},[]{return true;},[&]{
            Check(armed&&localVelocity==launch.velocity,"receiving native call sees the signed velocity");++calls;return true;
        },[&]{localVelocity=original;armed=false;})&&!armed&&localVelocity==original,"one stock launch and restoration");
        p2+=s.player==es::Player::Guest;
        rx.Send(guest,Pair::GuestScope,g,sign,[&](auto a){tx.Receive(a,host,Pair::HostScope,h,verify,local);},ticket);
    }
    Check(calls==8&&p2==7,"archive release and target population");
    // Two counterfactual first failures for the same recorded release. Neither was measured by the old plugin.
    j->Add({host,archer,0,5504489051358066051ull,0,es::Player::Guest,"host-fired-without-relay",0,true,1,es::Gate::GunMethod,es::Gate::Velocity});
    j->Add({host,archer,1,5504489051358066051ull,0,es::Player::Host,"host-emitted",0,true,1,es::Gate::Settings,es::Gate::None,
        es::Launch{{1,2,3},{1,4,0},{0,0,0,1},1}});
    const auto report=j->Json();
    Check(report.find("\"firstHostPredicate\":\"gun method\",\"launchPredicate\":\"launch velocity\"")!=std::string::npos&&
          report.find("\"firstHostPredicate\":\"gun settings\",\"launchPredicate\":\"none\"")!=std::string::npos,
          "separate first host predicate survives generic refusal or publication");
    std::puts("PASS r354 eight NPC release identities and both targets round-trip with finite fixture velocities and zero duplicate entries");
}
inline void Death(){
    using namespace finisher_tests;
    auto c=contacts[0];c.hostBoot=8104786139760119744ull;c.guestBoot=9302716240514312032ull;
    c.run=2;c.encounter=1;c.spawner=492604962505519556ull;c.occurrence=0;c.guestId=c.hostId=9494768692265860641ull;
    c.generation=c.guestGeneration=89009;c.serial=5;c.hp=c.loss=100;c.wire=0;c.occupied=Physical::Released;
    const auto prior=tf::lookup;auto* previous=Host::active;
    struct Restore {decltype(tf::lookup) lookup;Host* host;~Restore(){tf::lookup=lookup;Host::active=host;}} restore{prior,previous};
    auto f=std::make_unique<Host>(c);auto& e=f->e;
    auto shot=terminal_replay_tests::Run4Bullet();shot.scope=e.scope;shot.target=e.target;shot.serial=5;shot.amount=1020;shot.health={100,0};
    shot.bullet.weapon=2480600429267913356ull;shot.bullet.direction={-.909304f,-.087185f,.406897f};
    shot.bullet.world=h::BulletWorld{{145.120132f,70.0476f,-64.239716f,70.093002f},-.042472f,1,0};
    shot.blow={shot.bullet.weapon,0,{},{},h::BlowCause::Gun,h::BlowDetail::MissingPart};
    e=shot;Check(h::Valid(e),"archived terminal bullet");
    h::Progress p{};p.victim=f->bound.stamp;p.service.received=f->now-1;f->bound.stamp.component+=128;
    h::RelocatedShots pending;auto entered=p;entered.issued=true;
    pending.Remember(e,entered,f->Row(),f->bound.stamp);Check(!pending.Next(e.scope),"post-entry is never recoverable");
    pending.Remember(e,p,f->Row(),f->bound.stamp);auto retained=pending.Next(e.scope);Check(bool(retained),"same life retained");
    auto reserve=[&](auto bound,float hp,bool ready,bool prior){return tf::ReserveRelocatedHuman(*f->book,*retained,f->Row(),bound,hp,ready,prior,f->now);};
    Check(reserve(f->bound,100,true,true)==h::Result::Retry,"waits for matching numbered notice");
    f->Notice(5);auto other=f->bound;++other.stamp.generation;
    Check(reserve(other,100,true,true)==h::Result::Retry&&reserve(f->bound,100,true,false)==h::Result::Retry&&
          reserve(f->bound,0,true,true)==h::Result::Retry&&reserve(f->bound,100,false,true)==h::Result::Retry,"life, prior handle, HP and safe-handoff gates");
    Check(reserve(f->bound,100,true,true)==h::Result::Applied,"one r352 durable claim");
    pending.Finish(*retained);f->Poll();
    for(unsigned i=1;i<821;++i){++f->now;f->Notice(5);f->Poll();}
    f->now+=ej::EnemyPollMs+1;f->Poll();
    Check(f->writes==1&&f->deaths==1&&f->advances==1&&f->hp==0&&f->Row().killed,"one native presentation and one roster credit through 821 notices");
    std::puts("PASS r354 guest bullet five and 821 notices settle one same-life human death and one credit");
}
inline void RootAndLayers(){
    using namespace human_root_rules;
    struct Pose{std::array<float,4> position,rotation;};
    Pose body{{164.214218f,62.382313f,-61.294247f,1},{0,0,0,1}};
    Pose rig{{167.861176f,62.086422f,-62.042675f,1},{0,0,0,1}},accepted{{164.22319f,62.381317f,-61.303619f,1},{0,0,0,1}};
    std::uint64_t spent{};Check(Available(32350,32351,500,521)&&!Available(32349,32351,500,521),"only current or next rendered frame");
    Check(!Spend(spent,32351,true,true)&&!Spend(spent,32351,false,false)&&Spend(spent,32351,false,true)&&!Spend(spent,32351,false,true),"one unsuperseded original-life setter");
    Apply(body,accepted);rig=body;Check(body.position==accepted.position&&rig.position==accepted.position,"model stock matrix propagates the accepted setter");
    namespace m=enemy_motion;
    auto evidence=std::make_unique<m::Journal>();const m::Room room{8104786139760119744ull,9302716240514312032ull,2,1};
    evidence->SetRoom(room);m::Draw d{};d.actor={room,71,73,79,0,92490,m::Human,false,111,113,117,119};
    d.frame=32350;d.us=500000;d.visible=d.alive=true;d.body=d.rig=m::Point{164.204941f,62.383339f,-61.284542f};evidence->Observe(d);
    m::WriterCall w{};w.actor=evidence->WatchedRig(117);w.firstFrame=w.lastFrame=32351;w.beginUs=501000;w.endUs=501010;
    w.site=m::RootLocalSetter;w.replaced=true;w.before=*d.body;
    w.after={body.position[0],body.position[1],body.position[2]};w.submitted=w.after;w.humanOrigin="authorized human correction";evidence->Writer(w);
    w.site=m::ActorMatrixStore;w.replaced=false;w.matrix=true;w.endUs=501200;evidence->Writer(w);
    d.frame=32351;d.us=502000;d.body=d.rig=w.after;evidence->Observe(d);
    std::string journal;evidence->Drain([&](const auto& row){journal+=row;return true;});
    Check(journal.find("\"setterMatched\":1,\"matrixMatched\":1,\"drawMatched\":1,\"drawnStep\":0.")!=std::string::npos,"completed draw and both writer readbacks join to the accepted frame");
    namespace hl=human_layers;hl::Layers base{},material{};
    base.known=material.known=true;base.n=material.n=1;base.items[0]={17,5,1,23};material.items[0]={18,14,1,30};
    auto mixed=hl::Combine(base,material,.25f,false);hl::Result r{};r.actual=mixed;r.sequence=89;r.completed=r.peer=true;
    Check(mixed.n==2&&mixed.items[0].weight==.75f&&hl::Compare(r,mixed)==hl::Outcome::Matching,"evaluated material weights and phase");
    r.actual.items[1].phase+=4;Check(hl::Compare(r,mixed)==hl::Outcome::Different,"matching packet can produce different material phase");
    r.peer=false;Check(hl::Compare(r,mixed)==hl::Outcome::Native,"native owner");r.required=true;Check(hl::Compare(r,mixed)==hl::Outcome::Missing,"required fallback");
    r.completed=false;Check(hl::Compare(r,mixed)==hl::Outcome::Unavailable,"missing completion is never a matching draw");
    namespace cov=human_state::native;
    constexpr cov::Ptr image=0x140000000ull;std::array<std::uint8_t,0x130> cover{},methods{};
    const cov::Ptr leaf=image+0x1d79ae0;std::memcpy(methods.data()+0xc8,&leaf,sizeof(leaf));
    std::array<float,8> locator{1,2,3,1,0,0,0,1};std::memcpy(cover.data()+0xd0,locator.data(),sizeof(locator));
    cov::Anchor resource{};const auto read=[&]{cov::ReadCoverPose(image,reinterpret_cast<cov::Ptr>(cover.data()),reinterpret_cast<cov::Ptr>(methods.data()),resource);};
    read();Check(resource.located&&resource.pose==locator,"static cover resource and facing independent of body or parent");
    resource={};methods[0xc8]^=1;read();Check(!resource.located,"unknown resource getter remains unavailable");
    std::puts("PASS r354 frame 32351 single setter and evaluated base material phase weight fallback and ownership");
}
inline void Run(){Launches();Death();RootAndLayers();}
}
