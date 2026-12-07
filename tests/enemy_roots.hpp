#pragma once
#include "../src/enemies.hpp"

namespace enemy_root_fixture {
namespace root=standalone::enemy_roots;
namespace en=standalone::enemies;
inline root::Pose At(float x){root::Pose p;p.position[0]=x;return p;}
inline root::Sample Motion(float x,std::uint32_t sequence,root::Clock capturedMs){
    return {At(x),71,0,sequence,static_cast<std::uint32_t>(1000*capturedMs)};
}
inline void OriginalRootTimeline(){
    namespace rt=standalone::r97_roots;
    const rt::Key key{2,0x1234,3};
    rt::Pose first{},next{};first.position[0]=10;next.position[0]=12;
    Check(rt::Push(key,1,0xffffc000u,first,1000,1000000),"P2 can buffer an authenticated host root before it has a local enemy");
    Check(rt::Push(key,2,0x00003d00u,next,1032,1032000),"the true r97 timeline unwraps the host microsecond counter");
    std::int64_t t0{},t1{};rt::Clock clock{};rt::Display shown{};
    Check(rt::Unwrap(key,0xffffc000u,t0)&&rt::Unwrap(key,0x00003d00u,t1)&&t1-t0==32000&&rt::Timing(key,clock),
          "animation lists use the same unwrapped host times as the root");
    Check(rt::Sample(key,1066000,shown)&&std::fabs(shown.pose.position[0]-11.f)<.01f&&shown.clock.first==clock.first,
          "the first guest body can use the host position and facing midway between the two r97 samples");
    Check(!rt::Push(key,1,0xffffc000u,first,1066,1066000)&&!rt::Sample({key.scope,key.spawner,4},1066000,shown),
          "an older datagram or another occurrence cannot move this actor");
    Check(!rt::Sample(key,1500000,shown),"the r97 stream expires a stalled movement clock");
    const rt::Key nextRun{3,key.spawner,3};
    Check(rt::Push(nextRun,1,12000,first,2000,2000000)&&!rt::Timing(key,clock)&&
          !rt::Push(key,3,0x0000ba00u,next,2010,2010000),"changing run discards the previous motion stream");
}
inline void AuthenticatedCommands(){
    namespace wire=standalone::command_wire;
    standalone::r97_commands::Record sent{},delivered{};
    sent.spawner=91;sent.ordinal=2;sent.sequence=42;sent.captureUs=0xffff0010u;sent.payload={0x31,0x16,0x99};
    encounter_join::Digest secret{};secret[3]=93;nr_enemy::Signer auth(secret);
    nr_enemy::Link host{11,12,3,4,2000,true,true,true};
    auto guest=host;guest.host=false;
    const auto sign=[&](auto bytes){return auth.Mac(bytes);};
    const auto verify=[&](auto bytes,auto mac){
        const auto expected=sign(bytes);
        return mac.size()==expected.size()&&std::equal(expected.begin(),expected.end(),mac.begin());
    };
    std::vector<std::uint8_t> data;auto tx=[&](auto bytes){data.assign(bytes.begin(),bytes.end());return true;};
    auto stored=0u;auto receive=[&](const auto& item){++stored;delivered=item;return true;};
    Check(wire::Emit(sent,host,sign,tx)&&wire::Read(data,guest,2010,verify,receive)&&stored==1&&
          delivered.spawner==sent.spawner&&delivered.ordinal==sent.ordinal&&delivered.captureUs==sent.captureUs&&
          delivered.sequence==sent.sequence&&delivered.payload==sent.payload,"the standalone forwards one authenticated native job with its original sender time and enemy identity");
    const auto valid=data;data.back()^=1;
    Check(wire::Read(data,guest,2010,verify,receive)&&stored==1,"tampered animation jobs cannot reach the native decoder");
    auto wrong=guest;++wrong.joinBoot;
    Check(wire::Read(valid,wrong,2010,verify,receive)&&wire::Read(valid,host,2010,verify,receive)&&
          wire::Read(valid,guest,2600,verify,receive)&&wire::Read(std::span(valid).first(5),guest,2010,verify,receive)&&stored==1,
          "a different peer, host direction, stale route or truncated animation job cannot reach native replay");
}
inline void StockMoveMessages(){
    namespace melee=standalone::r97_melee;
    nr_enemy::Link host{77,88,12,1,2000,true,true,true};auto guest=host;guest.host=false;
    encounter_join::Digest secret{};secret[1]=93;nr_enemy::Signer auth(secret);
    const auto sign=[&](auto bytes){return auth.Mac(bytes);};
    const auto verify=[&](auto bytes,auto mac){const auto expected=sign(bytes);return std::equal(expected.begin(),expected.end(),mac.begin(),mac.end());};
    for(unsigned direction=0;direction<2;++direction){
        const auto from=direction?host:guest,to=direction?guest:host;melee::Messages sender,receiver;
        melee::Move m{0,49,567,891,0x1234567,0x345678,2,direction==1},seen{};
        std::vector<std::uint8_t> bytes;auto tx=[&](auto w){bytes.assign(w.begin(),w.end());return true;};
        Check(sender.Publish(8,2000,m),"a distinct locally observed stock move queues");
        sender.Send(from,8,2000,sign,tx);const auto first=bytes;
        auto bad=bytes;bad.back()^=0x10;
        Check(bad.size()==124&&receiver.Receive(bad,to,9,2010,verify)&&!receiver.Take(9,2010,seen),"an altered native move cannot be dispatched");
        Check(receiver.Receive(first,from,9,2010,verify)&&!receiver.Take(9,2010,seen),"a reflected move cannot be dispatched on the claiming seat");
        receiver.Receive(first,to,9,2010,verify);receiver.Receive(first,to,9,2011,verify);
        Check(receiver.Take(9,2012,seen)&&seen.hostId==m.hostId&&seen.guestId==m.guestId&&seen.name==m.name&&
             seen.npcAttacks==m.npcAttacks&&seen.alignment==m.alignment&&!receiver.Take(9,2012,seen),"the same move plays once with both measured participant identities");
        receiver.Send(to,9,2012,sign,tx);Check(bytes.size()==72,"stock move has a signed receipt");
        sender.Receive(bytes,from,8,2013,verify);bytes.clear();sender.Send(from,8,2060,sign,tx);Check(bytes.empty(),"the receipt ends retries");
        auto next=to;++next.encounter;receiver.Receive(first,next,10,2070,verify);
        Check(!receiver.Take(10,2070,seen),"a previous encounter cannot start an action in a new room");
    }
}
inline void SignedUnpairedRoot(){
    namespace rt=standalone::r97_roots;namespace ea=standalone::enemy_animation;
    const auto now=GetTickCount64();
    // An earlier synthetic run used scopes 2 and 3.
    while(en::scopeVersion.load()<=3)en::Clear();
    en::Clear();en::Configure(false);
    encounter_join::Digest secret{};secret[7]=91;en::Pair(secret);
    en::channel.LinkState({91,92,3,1,now,true,false,true});
    encounter_join::Address peer{};peer.value.sin_family=AF_INET;
    peer.value.sin_port=htons(28773);peer.value.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    nr_enemy::Sample sample{};sample.hostBoot=91;sample.joinBoot=92;sample.run=3;sample.encounter=1;
    sample.sequence=1;sample.spawner=41;sample.look=603;sample.poseReady=true;sample.capturedUs=1234567;
    sample.pose.position={-12,2,42};sample.pose.rotation={0,1,0,0};
    const nr_enemy::Packet motion{nr_enemy::Kind::Observation,true,91,92,2,3,1,sample};
    nr_enemy::Signer signer(secret);const auto packet=signer.Sign(motion);
    const rt::Key key{en::scopeVersion.load(),41,0};rt::Clock clock{};rt::Display placement{};
    auto bad=packet;bad.back()^=1;
    Check(en::Receive(bad,peer.value,peer,now)&&!rt::Timing(key,clock),"tampered first root cannot pre-position an enemy");
    auto other=peer.value;other.sin_port=htons(28779);
    Check(en::Receive(packet,other,peer,now)&&!rt::Timing(key,clock),"first root must arrive from the paired endpoint");
    Check(en::Receive(packet,peer.value,peer,now)&&rt::Sample(key,ea::Micros(),placement)&&
          placement.pose.position[2]==42&&placement.pose.rotation==sample.pose.rotation,
          "real standalone receive preserves the host's full first transform before a guest encounter actor exists");
    en::Clear();
}
inline void Convergence(){
    root::Follow state;bool warp{};auto body=At(0),goal=At(16.7f);
    auto shown=state.Next(body,goal,Motion(16.7f,1,1000),1000,warp);
    Check(shown.position[0]==0&&!warp,"the actual guest spawn is the first displayed point");
    for(unsigned i=1;i<=65;++i){
        const auto now=1000+16u*i;
        const auto previous=shown;
        // The local animation system repeatedly puts a different raw root in the body.
        shown=state.Next(At(-12),goal,Motion(16.7f,1+i,now),now,warp);
        Check(!warp&&shown.position[0]>=previous.position[0]&&root::Distance(previous,shown)<=.577f&&shown.position[0]<=16.7f,
              "a large initial discrepancy closes monotonically with a finite step and no stale native rewind");
        state.Verified(shown);
    }
    Check(shown.position==goal.position,"the full 16.7 metre error disappears within one second");
    const auto moving=At(16.81f);
    shown=state.Next(shown,moving,{},2056,warp);
    Check(shown.position==moving.position,"ordinary locomotion reaches the current signed position in one draw");
    for(unsigned i=1;i<=6;++i){
        auto still=state.Next(At(99),moving,{},2056+16u*i,warp);
        Check(still.position==moving.position,"a stopped host produces no rebound or oscillation");
    }
    root::Pose held{};
    Check(state.Missing(At(-6),2168,held)&&held.position==moving.position,
          "a momentary gap between visual and coarse motion holds the actual last placement");
    Check(!state.Missing(At(4),2300,held),"an old signed position cannot extend a short local hold");
    auto reacquired=state.Next(At(4),goal,{},2316,warp);
    Check(!warp&&reacquired.position[0]>=4.f&&reacquired.position[0]<4.6f,"fresh packets rejoin from the verified local fallback");
    auto stalled=state.Next(At(9),goal,{},3432,warp);
    Check(!warp&&stalled.position[0]==9.f,"a long scheduling stall cannot turn elapsed wall time into a teleport");
    for(unsigned i=1;i<=35;++i){
        auto next=state.Next(At(9),goal,{},3432+200u*i,warp);
        Check(!warp&&root::Distance(stalled,next)<=.651f&&next.position[0]>=stalled.position[0],
              "repeated 5 Hz animation jobs make bounded progress from the previously displayed result");
        stalled=next;
    }
    Check(stalled.position==goal.position,"sparse callbacks cannot restart the same correction forever");
    root::Follow uneven;auto now=root::Clock{9000};shown=uneven.Next(At(0),goal,{},now,warp);
    for(unsigned i=0;i<90;++i){
        now+=i%2?122:16;const auto old=shown;shown=uneven.Next(At(0),goal,{},now,warp);
        Check(shown.position[0]>=old.position[0],"an unchanged native pre-replay root cannot rewind alternating slow and fast callbacks");
    }
    Check(shown.position==goal.position,"uneven presentation reaches the true host position");
}
inline void MeleeAndReplacement(){
    root::Follow state;bool warp{};
    state.Next(At(2),At(2),Motion(2,1,1000),1000,warp);
    auto own=At(18.7f);own.rotation={0,1,0,0};state.Local(own,1400);
    auto shown=state.Next(At(2),At(2),Motion(2,2,1370),1416,warp);
    Check(!warp&&shown.position[0]>18.f&&shown.rotation[1]>.98f,
          "the first post-melee draw keeps position and facing continuous with P2's actual last melee frame");
    for(unsigned i=1;i<=64;++i){
        const auto now=1416+16u*i;
        shown=state.Next(At(18.7f),At(2),Motion(2,2+i,now),now,warp);
    }
    Check(shown.position==At(2).position&&std::fabs(shown.rotation[3])>.999f,"an ended melee grip fully releases to P1");
    en::RootHistory history;en::Track t;t.key={3,1,1,71,111,0};
    standalone::enemy_animation::Map m;m.actor=0x10000;m.id=111;m.generation=7;m.scope=8;
    history.Select(t,m,3000);history.follow.Local(At(-50),3000);
    ++m.generation;history.Select(t,m,3016);
    shown=history.follow.Next(At(35),At(36),{},3016,warp);
    Check(shown.position[0]==35&&!warp,"a recycled native generation starts from its own current root");
    ++t.key.book;history.Select(t,m,3032);
    shown=history.follow.Next(At(-4),At(30),{},3032,warp);
    Check(shown.position[0]==-4&&!warp,"a replacement enemy book cannot reuse an old presentation");
    ++t.ownership;history.Select(t,m,3048);
    shown=history.follow.Next(At(8),At(30),{},3048,warp);
    Check(shown.position[0]==8&&!warp,"a released and reacquired body drops the previous lease even with identical actor and book IDs");
}
inline void HostRelocations(){
    root::Follow state;bool warp{};
    state.Next(At(2),At(2),Motion(2,1,1000),1000,warp);
    auto shown=state.Next(At(2),At(19),Motion(19,2,1050),1050,warp);
    Check(!warp&&shown.position[0]<3.3f,"one distant packet cannot move P2 across the level");
    state.Next(shown,At(2),Motion(19,2,1050),1066,warp);
    Check(!warp,"a duplicate host root does not independently confirm a relocation");
    shown=state.Next(shown,At(2),Motion(19.2f,3,1100),1100,warp);
    Check(warp&&std::fabs(shown.position[0]-19.2f)<.001f,"a relocated P1 root confirmed by a succeeding distinct sample transfers once");
    shown=state.Next(shown,At(2),Motion(2,1,1000),1116,warp);
    Check(!warp&&std::fabs(shown.position[0]-19.2f)<.001f,"a stale pose and an old motion packet cannot undo a confirmed host relocation");
    root::HostMotion spike;
    Check(!spike.Observe(Motion(2,1,2000),2000)&&!spike.Observe(Motion(19,2,2050),2050)&&
          !spike.Observe(Motion(2,3,2100),2100)&&!spike.Observe(Motion(2.1f,4,2150),2150),
          "one remote position outlier cannot establish either leg as a host teleport");
    root::HostMotion sparse;
    Check(!sparse.Observe(Motion(2,1,3000),4000)&&!sparse.Observe(Motion(19,2,3600),4001)&&
          !sparse.Observe(Motion(19.1f,3,3650),4002),"delayed normal travel arriving in a 2 ms network burst is not a host warp");
    root::HostMotion replacement;replacement.Observe(Motion(2,1,4000),4000);replacement.Observe(Motion(19,2,4050),4050);
    auto foreign=Motion(19.1f,3,4100);++foreign.ordinal;
    Check(!replacement.Observe(foreign,4100),"a different signed spawn cannot confirm another enemy's discontinuity");
}
inline void InfectedRelocations(){
    using Actor=enemy_fixture::InfectedActor;
    namespace anim=standalone::enemy_animation;
    // These eleven magnitudes are the retained r98 guest peaks on eleven native bodies.
    // The synthetic chase supplies directions and draw times that the journal did not keep.
    constexpr std::array<unsigned,11> gapsMm{166,305,207,275,711,994,1808,1979,3126,7593,5720};
    enemy_fixture::InfectedRenderClock render;
    std::array<std::uintptr_t,2> sharedHandle{};
    const auto start=GetTickCount64();
    const auto scope=en::scopeVersion.load();
    const auto read=anim::readNativeRoot;
    const auto write=en::writeNativeRoot;
    anim::readNativeRoot=Actor::Read;en::writeNativeRoot=Actor::Write;
    anim::activeScope=scope;anim::active=true;en::worldActive=true;
    std::vector<std::unique_ptr<Actor>> bodies;
    en::Track previous{};
    anim::Map oldMap{};
    std::uint64_t serial=100;
    const auto carries=en::infectedPlacementCarries.load();
    const bool previousCommands=anim::nativeCommands.exchange(true);
    static en::ClickerPerformer performerState;
    static anim::Map expectedPerformer;
    const auto oldPerformer=en::readClickerPerformer.exchange(+[](const anim::Map& current,unsigned slot){
        return slot==0&&current==expectedPerformer?performerState:en::ClickerPerformer::Unknown;
    });

    for(unsigned i=0;i<=gapsMm.size();++i){
        auto& body=*bodies.emplace_back(std::make_unique<Actor>(true));
        render.frame=i+1000;
        sharedHandle[1]=Actor::Address(body.body);
        Actor::Put(body.body,0x80,Actor::Address(sharedHandle));
        Actor::Put(body.body,0,anim::game+0x2b9e658);
        const auto now=start+16*i;
        en::Track track{};
        Check(nr_enemy::RawBinding(Actor::Address(body.body),track.binding),"current guest runner has its own native controllers");
        track.key={1,1,1,71,track.binding.id,0};track.peerId=912;track.version=scope;
        track.observed=now;track.acquisition={0,1};track.ordinaryInfected=anim::Family(track.binding.actor)==1;
        const auto* prior=track.BindFrom(std::span(&previous,i?1u:0u),now,serial);
        if(i){
            Check(prior==&previous&&track.ownership==101&&track.boundAt==start&&track.firstMotionSequence==1&&
                  track.firstMotionUs==2000,"one continuously leased runner retains its authenticated sample boundary");
        }else{
            Check(!prior&&track.ownership==101,"first acquisition starts a new track");
            track.firstMotionSequence=1;track.firstMotionUs=2000;
        }
        const auto target=At(.032f*i);
        auto native=target;
        if(i)native.position[0]-=.001f*gapsMm[i-1];
        Actor::Write(body.body.data(),&native);
        body.Evaluated(native);
        const auto map=anim::Mapping(track.binding,track.key,scope,track.peerId);
        std::array<anim::Map,anim::Slots> maps{};maps[0]=map;
        anim::MapActors(maps,1,false);
        en::tracks[0]=track;en::trackCount=1;en::publishedRoots=1;
        if(i){
            const auto before=bodies[i-1]->Position();
            Check(!en::PresentRoot(oldMap,&target,now)&&en::RootMatches(before,bodies[i-1]->Position()),
                  "a queued job for the old runner allocation cannot touch either body");
        }
        expectedPerformer=map;
        for(const auto state:{en::ClickerPerformer::Unknown,en::ClickerPerformer::Committed}){
            performerState=state;
            Check(!en::PresentRoot(map,&target,now)&&en::RootMatches(body.Position(),native),
                  "an unreadable or committed performer retains its native first draw");
        }
        performerState=en::ClickerPerformer::Free;
        Check(en::PresentRoot(map,&target,now),"the resolved runner can present from its own evaluated rig");
        const auto shown=body.Position();
        if(root::Distance(native,target)<=1.f)
            Check(en::RootMatches(shown,target),"ordinary sub-metre placement still reaches the moving host in one draw");
        else Check(root::Distance(native,shown)<=1.f&&root::Distance(shown,target)<root::Distance(native,target),
                   "a relocated runner closes from the new body's evaluated rig within the frame budget");
        previous=track;oldMap=map;
    }
    Check(en::infectedPlacementCarries.load()-carries==gapsMm.size(),"each displayed move is counted once");

    auto changed=previous;changed.binding.actor+=32;changed.observed+=16;
    const auto fresh=[&](en::Track next){
        next.ownership=0;next.boundAt=0;next.firstMotionSequence=0;next.firstMotionUs=0;
        std::uint64_t epoch=previous.ownership;
        Check(!next.BindFrom(std::span(&previous,1),next.observed,epoch)&&next.ownership==previous.ownership+1&&
              next.boundAt==next.observed&&!next.firstMotionSequence,"different or stale binding starts with its own samples");
    };
    auto t=changed;++t.acquisition.serial;fresh(t);t=changed;++t.acquisition.slot;fresh(t);
    t=changed;++t.peerId;fresh(t);t=changed;++t.key.book;fresh(t);t=changed;++t.key.occurrence;fresh(t);
    t=changed;++t.version;fresh(t);t=changed;++t.binding.generation;fresh(t);t=changed;++t.binding.look;fresh(t);
    t=changed;++t.binding.id;fresh(t);t=changed;t.binding.behavior=0;fresh(t);
    t=previous;++t.binding.behavior;fresh(t);t=changed;t.ordinaryInfected=false;fresh(t);
    t=changed;t.observed=0;fresh(t);t=changed;t.observed=previous.observed-1;fresh(t);
    t=changed;t.observed+=nr_enemy::LinkFreshMs;fresh(t);
    auto& history=en::rootHistory[0];
    auto relocated=oldMap;relocated.actor=changed.binding.actor;
    const auto late=changed.observed+nr_enemy::LinkFreshMs;
    history.Select(changed,relocated,late);
    bool warp{};
    Check(history.follow.Next(At(8),At(2),{},late,warp).position==At(8).position,
          "a newly visible allocation after a long gap starts from the native draw");

    anim::active=false;en::worldActive=false;en::publishedRoots=0;en::trackCount=0;
    en::tracks[0]={};anim::MapActors({},0,false);
    anim::readNativeRoot=read;en::writeNativeRoot=write;
    en::readClickerPerformer=oldPerformer;anim::nativeCommands=previousCommands;
    std::cout<<"PASS r100 infected placement across 11 native body changes and identity controls\n";
}
struct WaveGame {
    std::uint64_t now{1000};unsigned teleports{},deaths{};
    std::uint64_t Tick()const{return now;}bool Faulted()const{return false;}bool Paused()const{return false;}
    std::uint64_t Faction(std::uint64_t id)const{return id==encounter_join::PlayerSymbol?1:2;}
    encounter_join::EnemyReading ReadEnemy(std::uint64_t)const{
        encounter_join::EnemyReading r;r.alive=r.located=true;r.health=90;r.x=18;return r;
    }
    encounter_join::PeerDeath PeerDeathState(std::uint64_t)const{return encounter_join::PeerDeath::Ready;}
    bool Die(std::uint64_t){++deaths;return true;}void SetHealth(std::uint64_t,float){}
    bool MoveTo(std::uint64_t,std::uint64_t){++teleports;return true;}
    bool WalkTo(std::uint64_t,float,float,float)const{return false;}
    bool LeashTo(std::uint64_t,float,float,float)const{return false;}
    bool OnScreen(float,float,float)const{return true;}
};
inline void SpawnPlacement(){
    namespace ej=encounter_join;
    WaveGame game;ej::EnemyBook book;book.Configure(ej::Role::Join,true,ej::EnemyFollow::Off);
    book.Link(3,true);book.EnterStandaloneEncounter();book.Spawned(71,55,501,game.now);
    ej::EnemyPage page;page.sender=1;page.receiver=2;page.role=ej::Role::Host;page.seq=3;page.epoch=1;page.count=1;page.total=1;
    auto& e=page.entries[0];e.spawner=71;e.location=77;e.id=601;e.flags=ej::EnemyAlive;e.x=1.3f;e.health=90;
    auto poll=[&]{game.now+=ej::EnemyPollMs+1;++page.serial;book.Receive(page,game.now);book.AfterStandaloneFrame(game,ej::VmCallSite,1);};
    for(unsigned i=0;i<12;++i)poll();
    const auto view=book.TrialView(71,0);
    Check(view.paired&&view.alive&&view.peerId==601&&game.teleports==0,
          "two different natural spawn locators with the same ordinal never teleport the standalone guest back to a static marker");
    e.flags=ej::EnemyDead;poll();
    Check(game.deaths==1,"suppressing a spawn relocation preserves confirmed host death authority");
}
}
inline void EnemyRootContinuityUnits(){
    enemy_root_fixture::OriginalRootTimeline();enemy_root_fixture::AuthenticatedCommands();enemy_root_fixture::StockMoveMessages();enemy_root_fixture::SignedUnpairedRoot();enemy_root_fixture::Convergence();enemy_root_fixture::MeleeAndReplacement();
    enemy_root_fixture::HostRelocations();enemy_root_fixture::InfectedRelocations();enemy_root_fixture::SpawnPlacement();
}
