// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "runner_chase.hpp"
// Two virtual seats run the production producer, NEC7 transport and draw. Only
// the engine's roster/ownership query, pose memory and datagram delivery are supplied.
namespace r79_infected_clips {extern bool boundaryDeath;}
namespace infected_matcher_tests::link {
namespace en=standalone::enemies;
namespace native=en::matcher_native;
namespace root=en::host_root;
namespace anim=standalone::enemy_animation;
using m::Id;
struct Seats {
    native::Map guest{};
    root::Body body{};
    Id render{},now{};
    bool ordinary=true;
    static inline Seats* active{};
    static Id Frame(){return active->render;}
    static bool Receiver(std::uintptr_t actor,native::Current& current,m::Draw& draw){
        auto& seat=*active;
        return native::ReceiverAt(actor,current,draw,seat.now,&root::ForActor,
            [&](const root::Body& body,const native::Map& map,Id,bool* ordinary,bool* terminal){
                Check(body==seat.body&&map==seat.guest&&(en::channel.PeerCapabilities()&nr_enemy::CapAuthority),
                      "live roster and the negotiated host authority identify the draw body");
                *ordinary=seat.ordinary;*terminal=false;
                return seat.ordinary?standalone::host_motion::Owner::Ordinary:standalone::host_motion::Owner::Signed;
            });
    }
    static bool Probe(std::uintptr_t actor,m::Draw& draw,const m::Clip* stock){
        return native::ProbeWith(actor,draw,stock,&Receiver);
    }
};
template<class T,class Buffer>void Put(Buffer& bytes,unsigned offset,T value){
    std::memcpy(bytes.data()+offset,&value,sizeof(value));
}
using Submit=float(*)(void*,bool);
inline void Run(std::uintptr_t copy,unsigned skeleton,void* ctx,Submit draw,m::Clip hostClip){
    const auto previousReady=m::producerReady.exchange(true);
    const auto previousProbe=m::probe;
    const auto previousClock=standalone::ordinary_transition::frameClock.exchange(&Seats::Frame);
    const auto previousCommands=anim::nativeCommands.exchange(true);
    const auto previousHost=anim::host.load();
    const auto previousMode=en::requestHostMotion.exchange(true);
    const auto previousGame=anim::game;
    const auto previousScope=en::scopeVersion.load();
    const auto oldCount=anim::count.load();const auto oldMap=anim::mapped[0];
    Id oldTable{},oldHandle{},oldLook{};unsigned generation{};Id guestId{};
    Check(native_join::native::Read(copy,oldTable)&&native_join::native::Read(copy+0x94,generation)&&
          native_join::native::Read(copy+0xc0,guestId)&&native_join::native::Read(copy+0x80,oldHandle)&&
          native_join::native::Read(copy+0x180,oldLook),"fixture guest identity");
    anim::game=0x140000000ULL;const Id family=anim::game+0x2b9e658;
    std::memcpy(reinterpret_cast<void*>(copy),&family,8);
    alignas(16) std::array<std::uint8_t,0x200> hostBody{};
    const Id hostActor=reinterpret_cast<Id>(hostBody.data());const unsigned hostGeneration=67;
    Put(hostBody,0,family);Put(hostBody,0x94,hostGeneration);
    std::array<Id,2> hostHandle{0,hostActor},guestHandle{0,copy};
    const Id handleAddress=reinterpret_cast<Id>(guestHandle.data());
    std::memcpy(reinterpret_cast<void*>(copy+0x80),&handleAddress,8);
    std::array<Id,2> hostObject{anim::game+0x2bc1860,hostActor},guestObject{anim::game+0x2bc1860,copy};
    const bool selected=hostClip.gait==m::Gait::Selected;
    Check(hostClip.sid&&(selected?hostClip.proof==m::BuildProof::Selected:hostClip.gait==m::Gait::Travel),
          "host published a verified ordinary output for the negotiated route");
    const auto count=[](m::Step which){return m::pipeline[static_cast<unsigned>(which)].load();};
    // Keep the paired life fixed while varying only the link delay. Each lane gets fresh channels and root history.
    // Link reset keeps the roster poll clock. Give each independent fixture two due polls.
    static Id lastRosterPoll{};
    const Id rosterNow=(std::max)(Id{GetTickCount64()},lastRosterPoll+2*encounter_join::EnemyPollMs+3);
    lastRosterPoll=rosterNow;
    const auto view=guest_chase_tests::PairRunner(rosterNow,standalone::runner_swing::Spawner,guestId,58866);
    for(const unsigned delay:{5u,60u}){
        const Id elapsed=Id(delay)*1000;const Id hostBase=0xffffb000ULL,guestBase=17000000000ULL;
        Seats pair{};Seats::active=&pair;pair.render=400;pair.now=guestBase;
        en::scopeVersion=previousScope+delay+1;
        constexpr Id hostBoot=guest_chase_tests::hostBoot,guestBoot=guest_chase_tests::guestBoot;
        const auto scope=en::scopeVersion.load();
        const Id hostId=view.peerId;
        native::Map hostMap{hostActor,hostId,44,view.key.spawner,scope,hostGeneration,view.key.occurrence,guestId,reinterpret_cast<Id>(hostHandle.data())};
        pair.guest={copy,guestId,oldLook,view.key.spawner,scope,generation,view.key.occurrence,hostId,reinterpret_cast<Id>(guestHandle.data())};
        pair.body={view.key,scope,hostBoot,guestBoot,hostId,pair.guest.handle,generation,view.slot,false};
        root::Publish(view.slot,pair.body,guestBase-100000);
        standalone::infected_archetype::registry.Begin(scope);
        standalone::infected_archetype::registry.Observe(scope,view.key.spawner,encounter_start::Sid("infected-runner"));
        auto& rootState=root::slots[view.slot];
        nr_enemy::Link hostLink{hostBoot,guestBoot,view.key.run,view.key.encounter,hostBase/1000-delay,true,true,true};
        auto guestLink=hostLink;guestLink.host=false;guestLink.at=guestBase/1000-delay;
        auto hostChannel=std::make_unique<nr_enemy::Channel>();hostChannel->LinkState(hostLink);
        en::channel.Reset();en::channel.LinkState(guestLink);
        nr_enemy::Signer hostSigner(encounter_join::Digest{}),guestSigner(encounter_join::Digest{});
        nr_enemy::Wire interest{};const auto captureWire=[&](const auto& wire){std::copy(wire.begin(),wire.end(),interest.begin());return true;};
        en::SendMatcherInterest(guestLink,1,guestSigner,captureWire,selected?nr_enemy::Kind::MatcherStateInterest:nr_enemy::Kind::MatcherInterest);
        nr_enemy::Packet arrived{};
        Check(!hostChannel->WantsMatcher(hostLink.at)&&
              en::AcceptMotionPacket(*hostChannel,&hostSigner,true,interest,arrived,hostLink.at+delay)&&
              hostChannel->WantsSelected(hostLink.at+delay)==selected&&hostChannel->WantsMatcher(hostLink.at+delay)&&hostChannel->WantsBoundMotion(hostLink.at+delay),
              "interest traversed a full delayed guest-to-host leg");
        hostChannel->SetCapabilities(nr_enemy::CapAuthority);
        const auto offer=hostSigner.Sign(hostChannel->Offer(1));
        Check(en::AcceptMotionPacket(en::channel,&guestSigner,true,offer,arrived,(guestBase+elapsed)/1000)&&
              (en::channel.PeerCapabilities()&nr_enemy::CapAuthority),"guest negotiated authority over the delayed host-to-guest leg");
        const auto capturedBefore=count(m::Step::HostIntentsCaptured),sentBefore=count(m::Step::HostMotionSent);
        const auto acceptedBefore=count(m::Step::GuestMotionAccepted),drawnBefore=count(m::Step::GuestDrawsAdmitted);
        const auto recoveredBefore=count(m::Step::HostMotionRecoveredCapture),latchedBefore=count(m::Step::GuestDrawSameCapture);
        native::Bytes steering{};Put(steering,0,2.5f);Put(steering,0x20,1.f);steering[0x30]=1;
        Put(steering,0x40,Id{17});Put(steering,0x1b0,1.f);
        anim::host=true;anim::mapped[0]=hostMap;anim::count=1;
        struct Delivery{nr_enemy::Wire bytes{};std::uint32_t capture{};Id arrival{};};
        auto send=[&](unsigned t,unsigned seq,bool produce,bool ordinary=true){
            pair.render=400+seq;
            if(produce)native::ObserveProducer(reinterpret_cast<Id>(hostObject.data()),steering.data(),anim::game+0x1f7f9b3,
                                               &Seats::Receiver,[&]{return hostBase+t;});
            native::PublishAt(hostActor,hostClip,[&](const native::Map& map,Id){
                Check(map==hostMap&&native::Bound(map),"real publisher resolved the producer body");
                return ordinary;
            },[&]{return hostBase+t+300;});
            nr_enemy::Sample sample{};sample.hostBoot=hostBoot;sample.joinBoot=guestBoot;sample.run=view.key.run;sample.encounter=view.key.encounter;
            sample.spawner=view.key.spawner;sample.occurrence=view.key.occurrence;sample.sequence=seq;sample.capturedUs=static_cast<unsigned>(hostBase+t+800);
            sample.sourceId=hostId;sample.targetId=guestId;sample.sourceGeneration=hostGeneration;sample.sourceSkeleton=skeleton;sample.look=44;
            sample.poseReady=true;sample.pose.rotation={0,0,0,1};sample.velocity[0]=2.5f;
            sample.pose.position[0]=2.5f*static_cast<float>(t)/1000000.f;
            const auto sendMs=(hostBase+t+1800)/1000;
            hostChannel->Capture(sample,sendMs-1);
            auto samples=std::make_unique<std::array<nr_enemy::Sample,128>>();
            Check(hostChannel->TakeMotion(*samples,sendMs)==1,"real root publisher produced its due sample");
            nr_enemy::Packet p{nr_enemy::Kind::BoundMotion,true,hostBoot,guestBoot,seq+1ull,view.key.run,view.key.encounter,(*samples)[0]};
            Delivery result{};result.capture=sample.capturedUs;result.arrival=guestBase+t+1800+elapsed;
            en::SendMotionPacket(*hostChannel,hostSigner,p,scope,sendMs,[&](const auto& wire){
                std::copy(wire.begin(),wire.end(),result.bytes.begin());return true;
            });
            if(ordinary)Check(p.matcher.selectedClip==(selected?hostClip.sid:0)&&p.matcher.gait==hostClip.gait,"scoped peer received the negotiated ordinary proof");
            Check(p.kind==(ordinary?nr_enemy::Kind::MatcherMotion:nr_enemy::Kind::BoundMotion),"signed root records ordinary availability");return result;
        };
        const auto a=send(0,1,true),b=send(16667,2,false),c=send(33334,3,true);
        Put(steering,0,-2.5f);const auto changed=send(50001,4,true),plain=send(66668,5,false,false);
        anim::host=false;
        auto receive=[&](const Delivery& entry){
            pair.now=entry.arrival;nr_enemy::Packet packet{};
            Check(en::AcceptMotionPacket(en::channel,&guestSigner,true,entry.bytes,packet,pair.now/1000),"guest authenticated root envelope");
            root::Receive(packet.sample,scope,pair.now,packet.kind==nr_enemy::Kind::MatcherMotion?&packet.matcher:nullptr);
            std::lock_guard guard(rootState.mutex);
            Check(rootState.lastSequence==packet.sample.sequence,"root and matcher accepted on the same life");
            rootState.receiverSkeleton=skeleton;
        };
        auto select=[&](const Delivery& entry,unsigned between=0){
            std::lock_guard guard(rootState.mutex);
            rootState.render.frame=pair.render;rootState.render.owner=standalone::host_motion::Owner::Ordinary;
            rootState.render.choice=rootState.stream.AtCapture(entry.capture+between,pair.now);
            if(between)Check(rootState.render.choice.phase==standalone::host_motion::Phase::Interpolated&&
                             rootState.render.choice.capture==entry.capture+between,"measured playout selects an interpolated root");
            Check(rootState.render.choice.Ready(),"ordinary root playout chose the fixture capture");
        };
        m::probe=&Seats::Probe;pair.render=700;
        receive(a);receive(b);receive(c);receive(changed);
        // The LAN archive showed about 88 ms of root age. Use a buffered local
        // display clock and a target strictly between contiguous host roots.
        pair.now=b.arrival+85000;select(b,2000);
        root::AnimationRefusal(scope,view.key.spawner,view.key.occurrence,guestId,generation,skeleton,0);
        const auto recoveredRig=count(m::Step::GuestRigRecovered);
        native::Bytes local=steering;Put(local,0,0.f);
        native::ObserveProducer(reinterpret_cast<Id>(guestObject.data()),local.data(),anim::game+0x1f7f9b3,&Seats::Receiver,[&]{return pair.now;});
        Check(native::ReadInput(local).desired[0]==2.5f,"real guest producer applied the host steering");
        ++pair.render;pair.now+=16667;select(c,2000);
        auto corrupt=c.bytes;corrupt.back()^=1;
        const auto badMac=count(m::Step::WireBadMac),oldMotion=count(m::Step::WireOldMotion);
        Check(!en::AcceptMotionPacket(en::channel,&guestSigner,true,corrupt,arrived,pair.now/1000)&&
              !en::AcceptMotionPacket(en::channel,&guestSigner,true,c.bytes,arrived,pair.now/1000)&&
              count(m::Step::WireBadMac)==badMac+1&&count(m::Step::WireOldMotion)==oldMotion+1,
              "bad MAC and duplicate have distinct refusal counters");
        Check(std::abs(draw(ctx,false)-41.f)<.001f&&count(m::Step::GuestDrawsAdmitted)==drawnBefore+1,
              "new root sequence on next render admitted the live local job");
        Check(count(m::Step::GuestRigRecovered)>recoveredRig,"a replay refusal erased the diagnostic rig while the bound live rig still matched");
        const auto wrongRig=count(m::Step::GuestRigDifferent);
        {std::lock_guard guard(rootState.mutex);rootState.sourceSkeleton=skeleton+1;}
        Check(draw(ctx,true)==9.f&&count(m::Step::GuestRigDifferent)>wrongRig,"a real nonzero different rig keeps the host draw");
        {std::lock_guard guard(rootState.mutex);rootState.sourceSkeleton=skeleton;}
        native::Current missing{};m::Draw rigCheck{};
        {std::lock_guard lock(rootState.mutex);rootState.sourceSkeleton=0;}
        Check(!Seats::Receiver(copy,missing,rigCheck)&&rigCheck.step==m::Step::GuestRigSourceMissing,"missing source rig fails closed");
        {std::lock_guard lock(rootState.mutex);rootState.sourceSkeleton=skeleton;}
        Id instance{},empty{};std::memcpy(&instance,reinterpret_cast<void*>(copy+nr_replay::InstanceOffset),sizeof(instance));
        std::memcpy(reinterpret_cast<void*>(copy+nr_replay::InstanceOffset),&empty,sizeof(empty));
        const bool admittedWithoutRig=Seats::Receiver(copy,missing,rigCheck);
        std::memcpy(reinterpret_cast<void*>(copy+nr_replay::InstanceOffset),&instance,sizeof(instance));
        Check(!admittedWithoutRig&&rigCheck.step==m::Step::GuestRigLocalMissing,"missing live rig fails closed");
        select(changed);
        Check(draw(ctx,true)==9.f,"changed host steering selected same-draw host replay");
        const auto resume=pair.now;
        pair.now+=m::InputAgeUs+1;Check(draw(ctx,true)==9.f,"expired receive clock selected host replay");
        // Model the plain-root control as a separate delivery after the timeout.
        auto delayedPlain=plain;delayedPlain.arrival=resume+m::InputAgeUs+2000;
        receive(delayedPlain);select(delayedPlain);
        const auto plainBefore=count(m::Step::GuestInputPlainRoot);
        Check(draw(ctx,true)==9.f&&count(m::Step::GuestInputPlainRoot)>plainBefore,"a plain root explicitly cuts the feed");
        Check(count(m::Step::HostMotionRecoveredCapture)==recoveredBefore+1&&
              count(m::Step::GuestDrawSameCapture)==latchedBefore+1,"the admitted draw exercised both cadence boundaries");
        Check(count(m::Step::HostIntentsCaptured)==capturedBefore+3&&count(m::Step::HostMotionSent)==sentBefore+4&&
              count(m::Step::GuestMotionAccepted)==acceptedBefore+4,"both sides counted the full path");
        std::cout<<"PASS infected matcher link "<<delay<<" ms one way ("<<(selected?"selected motion":"legacy gait")<<"): 3 host captures, 4 signed roots accepted, 1 matcher draw, changed, stale and plain inputs replayed\n";
        root::Publish(view.slot,{},pair.now);
        if(selected&&delay==60){
            // Keep the signed replay binding live while the roster retires its entry.
            // Protected must find the still-published body in the fallback bank.
            en::book.Link(0,false);
            const auto previousProtected=m::protectedDraw;
            m::protectedDraw=&native::Protected;
            for(const unsigned slot:{31u,32u,34u,127u}){
                pair.body.slot=slot;auto body=pair.body;
                root::Publish(slot,body,pair.now);
                auto& last=native::actors.back();
                for(auto& row:native::actors){row.Bind({});row.feed.frame=91;row.phases.frame=92;row.protectedFrame=93;}
                native::GuestCover(slot,pair.guest,pair.render);
                if(slot==31)Check(last.Frame(pair.render).cover,"old life took cover");
                r79_infected_clips::boundaryDeath=true;
                Check(draw(ctx,false)==41.f,"one lethal native job through protected callback");
                r79_infected_clips::boundaryDeath=false;
                if(slot==31){
                    Check(last.body==pair.guest&&last.protectedFrame==pair.render&&!last.phases.frame,"protected old life");
                    last.phases.frame=pair.render;
                }
                auto replacement=pair.guest;++replacement.generation;++body.generation;
                std::memcpy(reinterpret_cast<void*>(copy+0x94),&body.generation,sizeof(body.generation));
                root::Publish(slot,body,pair.now+1);
                const auto resolved=root::Resolve(body);
                Check(resolved&&*resolved==replacement,"same slot now resolves the next generation");
                const auto retiring=pair.guest;
                pair.guest=replacement;pair.body=body;
                native::GuestCover(slot,*resolved,pair.render+1);
                if(slot==31)Check(last.body==replacement&&!last.Frame(pair.render).cover&&!last.protectedFrame&&
                    !last.phases.frame&&!last.feed.frame,"automatic binding cleared retiring state");
                native::Protected(copy);
                if(slot==31)Check(last.Frame(pair.render+1).cover&&last.protectedFrame==pair.render,"new life owns its own observations");
                else for(auto& row:native::actors)
                    Check(!row.body.actor&&row.feed.frame==91&&row.phases.frame==92&&row.protectedFrame==93&&
                        std::none_of(row.captures.begin(),row.captures.end(),[](const auto& c){return c.cover;}),
                        "unsupported roster slot changed a matcher row");
                ++pair.render;
                Check(root::Resolve(body)==replacement&&draw(ctx,true)==9.f,
                      "eligible host replay on the still-published replacement");
                root::Publish(slot,{},pair.now+2);
                pair.guest=retiring;pair.body.generation=generation;
                std::memcpy(reinterpret_cast<void*>(copy+0x94),&generation,sizeof(generation));
                for(auto& row:native::actors){row.feed={};row.phases={};row.protectedFrame=0;row.Bind({});}
            }
            m::protectedDraw=previousProtected;
            std::puts("PASS r576 lethal stock draw, protected callback, cover, reuse and replay at slots 31 32 34 127");
        }
        en::channel.Reset();
        for(unsigned slot:{0u,static_cast<unsigned>(view.slot)}){
            auto& actorRow=native::actors[slot];std::lock_guard guard(actorRow.mutex);actorRow.Bind({});
        }
    }
    en::book.Link(0,false);
    anim::mapped[0]=oldMap;anim::count=oldCount;anim::host=previousHost;anim::nativeCommands=previousCommands;
    std::memcpy(reinterpret_cast<void*>(copy+0x80),&oldHandle,8);
    std::memcpy(reinterpret_cast<void*>(copy),&oldTable,8);anim::game=previousGame;
    standalone::infected_archetype::registry.Begin(previousScope);
    en::scopeVersion=previousScope;en::requestHostMotion=previousMode;m::probe=previousProbe;m::producerReady=previousReady;
    standalone::ordinary_transition::frameClock=previousClock;Seats::active=nullptr;
}
}
