#include "infected_body_archive.hpp"
#include "../src/wave_spawns.hpp"
#include "../src/infected_render_evidence.hpp"
#include "../src/ordinary_transition.hpp"
#include <fstream>
namespace body_archive {
void Playback(const char* input,const char* output,bool moves){
    namespace evidence=standalone::infected_render;
    namespace transition=standalone::ordinary_transition;
    struct Stamp {unsigned sequence{},capture{};Id archived{};unsigned frame{},mode{};};
    std::array<std::vector<Stamp>,std::size(Lives)> tape;
    std::ofstream report;
    if(input){
        std::ifstream source(input);unsigned life{};Stamp mark{};
        while(source>>life>>mark.sequence>>mark.capture>>mark.archived){
            Require(life&&life<=tape.size()&&mark.sequence&&mark.archived,"read genuine archived command receipt");
            if(moves)Require(bool(source>>mark.frame>>mark.mode)&&mark.mode<=3,"read relocated draw disposition");
            tape[life-1].push_back(mark);
        }
        Require(source.eof(),"complete archived receipt tape");report.open(output);Require(report.good(),"open native readback file");
    }
    static Id frame=0;const auto savedClock=transition::frameClock.exchange(+[]()->Id{return frame;});
    const auto savedDraw=nr_replay::ordinaryDraw.load();const auto savedJob=nr_census::standaloneEnemyFrame.load();
    cmd::EnableDeathPresentation(0,false); // Install the real commit observer; the synthetic engine has no retail life service.
    using namespace r58_twin_native;
    using enum cmd::Arrival;
    auto ledger=std::make_unique<standalone::wave_spawns::Ledger>();
    unsigned index{};
    for(const auto& life:Lives){
        // Capture a complete list through the production source publisher. Archived
        // receipts retain sequence/clock/hash; the archive has no packet byte tape.
        ++index;
        Set(actor.actor,0x1c0,Address(actor.instance));
        Begin(true,58866);
        mapped.key={0x735300000ULL+Id(index)*2,life.spawner,static_cast<std::uint16_t>(life.ordinal)};
        mapped.id=life.host;mapped.peerId=life.guest;mapped.room={life.hostBoot,life.guestBoot,life.run,life.encounter,1};
        Set(actor.actor,0xc0,mapped.id);
        SetRig(life.hostRig,life.hostRig,false);Set(actor.skel,0x48,2u);
        cmd::SetActors(std::span(&mapped,1),true,mapped.key.scope,Count());cmd::Refresh(mapped.key.scope,Count());
        phase=9.f;cmd::Record packet{};
        Require(!JobDrewHost()&&cmd::Take(0,mapped.key.scope,nr_replay::NowUs(),packet),"source command capture");
        const auto hash=cmd::Fingerprint(packet.payload);
        auto& stamps=tape[index-1];
        if(!moves&&stamps.empty())stamps.push_back(life.sequence?Stamp{life.sequence,life.capture,life.sourceFingerprint}:Stamp{packet.sequence,packet.captureUs,0});
        cmd::SetActors({},true,mapped.key.scope,Count());cmd::Refresh(mapped.key.scope,Count());
        Begin(false,58866);
        mapped.key={0x735300001ULL+Id(index)*2,life.spawner,static_cast<std::uint16_t>(life.ordinal)};
        mapped.id=life.guest;mapped.peerId=life.host;mapped.generation=life.generation;
        mapped.room={life.hostBoot,life.guestBoot,life.run,life.encounter,1};
        standalone::ordinary_binding::Gate gate;
        gate.Open(1);
        if(!input && index==1)mapped.admission={&gate,1};
        const auto body=Construct(life,Control::Normal,actor.actor.data(),ledger.get());
        Require(body.matched&&body.previews==1&&body.finals==1&&body.look==life.hostLeaf&&
                body.skeleton==life.hostRig&&cmd::ReceiverSkeleton(mapped.actor)==body.skeleton,"independent guest asset, visible look, body rig and pairing");
        // Job resource and local clip bank belong to the test animation engine.
        // Its receiver resource remains the one selected by the constructor.
        SetRig(body.skeleton,body.skeleton,false);
        mapped.look=body.look;
        Set(actor.actor,0x180,mapped.look);Set(actor.actor,0xc0,mapped.id);Set(actor.actor,0x94,mapped.generation);
        std::array<Id,2> handle{0,mapped.actor};mapped.nativeHandle=Address(handle);Set(actor.actor,0x80,mapped.nativeHandle);
        auto publish=[&]{cmd::SetActors(std::span(&mapped,1),false,mapped.key.scope,Count());cmd::Refresh(mapped.key.scope,Count());};
        Id instance{},resource{};
        Require(nr_replay::ReadQ(mapped.actor+0x1c0,instance)&&nr_replay::ReadQ(instance+0x28,resource)&&resource,"read the paired native animation resource");
        for(const auto& stamp:stamps){
            ++frame;packet.sequence=stamp.sequence;packet.captureUs=stamp.capture;
            // Each sparse retained clip gets a fresh presentation clock on this same constructed copy.
            mapped.key.scope=0x735300001ULL+frame*2;publish();
            const auto wall=nr_replay::NowUs();
            for(unsigned i=0;i<=6;++i){
                const auto ago=(6-i)*Step;
                Require(root::Push(mapped.key,i+1,packet.captureUs+i*Step,{},Count()-ago/1000,wall-ago),"archived life clock");
            }
            Require(cmd::ReceiveAuthenticated(mapped.key.scope,packet,{},Count())==Stored,"aligned copy accepts production source list");
            publish();
            if(!JobDrewHost(false,false,resource))throw std::runtime_error("guest host-clip commit failed at archive row "+std::to_string(index)+
                ", sequence "+std::to_string(packet.sequence)+", source bytes "+std::to_string(packet.payload.size())+
                ", visible rig "+std::to_string(body.skeleton));
            const auto& good=nr_replay::enemyLastGood[0];std::int64_t at{};
            const auto observed=evidence::journal.Read({mapped.key.scope,life.spawner,life.ordinal},frame,mapped.id,mapped.peerId,mapped.generation);
            Require(good.pick[0]==packet.sequence&&root::Unwrap(mapped.key,packet.captureUs,at)&&good.rootTime==at&&observed.hostJobs&&
                observed.stored.sequence==stamp.sequence&&observed.stored.capture==stamp.capture&&observed.stored.hash==hash&&
                observed.drawn.sequence==stamp.sequence&&observed.drawn.capture==stamp.capture&&observed.drawn.hash==hash,
                "physical job, store and draw retain the source bytes and the unwrapped archive clock");
            if(moves){
                // Replay a known clip through the native job using the recorded endpoint.
                // The tape varies the handle occupant before the next roster publication.
                auto nextBody=actor.actor;
                alignas(16) std::array<std::byte,32> nextControl{};
                const auto old=mapped.actor;
                const auto control=stamp.mode==1?Address(nextControl):Address(actor.control);
                if(stamp.mode==1||stamp.mode==2){
                    Set(nextBody,0x1b8,control);
                    handle[1]=Address(nextBody);
                }
                ++frame;
                const bool peer=JobDrewHost(false,stamp.mode==3,resource,control);
                const auto job=evidence::journal.Read({mapped.key.scope,life.spawner,life.ordinal},frame,mapped.id,mapped.peerId,mapped.generation);
                report<<stamp.frame<<' '<<stamp.mode<<' '<<peer<<' '<<job.hostJobs<<' '<<job.stockJobs<<' '<<job.drawn.sequence<<'\n';
                handle[1]=old;
                continue;
            }
            if(!input && index==1){
                const auto previous=mapped.actor;
                const auto epoch=nr_replay::captureBindings[0].load();
                auto relocated=actor.actor;
                Set(relocated,0x180,mapped.look);Set(relocated,0xc0,mapped.id);
                Set(relocated,0x94,mapped.generation);
                mapped.actor=Address(relocated);handle[1]=mapped.actor;
                ++frame;
                auto& receipt=nr_replay::rx[0].e[0].receivedUs;
                const auto originalReceipt=receipt;
                receipt=nr_replay::NowUs()-251000;
                Require(!JobDrewHost(false,false,resource),"an early draw at a new address still checks the original receipt");
                receipt=originalReceipt;
                Require(JobDrewHost(false,false,resource),"same control follows the living occupant before a roster poll");
                alignas(16) std::array<std::byte,32> control{};
                Set(relocated,0x1b8,Address(control));
                Require(JobDrewHost(false,false,resource,Address(control)),"first job on a relocated control draws the stored clip");
                Require(!JobDrewHost(false,true,resource,Address(control)),"native wound at a relocated control keeps its job");
                Set(relocated,0x94,mapped.generation+1);
                Require(!JobDrewHost(false,false,resource,Address(control)),"reused handle cannot replay the previous life");
                Set(relocated,0x94,mapped.generation);
                gate.Publish(true);
                Require(!JobDrewHost(false,false,resource,Address(control)),"unresolved admission keeps its native job");
                gate.Open(1);
                Set(relocated,0x1b8,Address(actor.control));
                publish();++frame;
                Require(nr_replay::captureBindings[0].load()==epoch &&
                        nr_replay::permission[0].actor.load()==mapped.actor &&
                        !nr_replay::twinReceivers[0].Live(previous,epoch) &&
                        JobDrewHost(false,false,resource) && good.actor==mapped.actor &&
                        good.pick[0]==packet.sequence,"relocated guest draws the retained signed command before another receive");
                handle[1]=previous;mapped.actor=previous;
                Set(actor.actor,0x180,mapped.look);publish();
            }
            if(input)report<<index<<' '<<body.look<<' '<<body.skeleton<<' '<<mapped.generation<<' '<<stamp.archived<<' '
                <<observed.drawn.sequence<<' '<<observed.drawn.capture<<' '<<hash<<' '<<observed.stored.hash<<' '<<observed.drawn.hash<<'\n';
        }
        mapped.ownedHere=true;publish();++packet.sequence;
        Require(cmd::ReceiveAuthenticated(mapped.key.scope,packet,{},Count())==Refused&&!JobDrewHost(false,false,resource),"physical action owns its job");
        cmd::SetActors({},false,mapped.key.scope,Count());cmd::Refresh(mapped.key.scope,Count());
    }
    const auto& life=Lives[0];
    // The archives did not exercise every family. Probe the same adapter for
    // each supported ordinary archetype with an independently resolved guest asset.
    for(const Id archetype:{0xcde3f9e01b8bb326ULL,0x09d4483e35e4fefcULL,0x31b3bea33bf90b83ULL,
                            0x4e4d676d5bb22cc8ULL,0xfc26a7e6d5c71eb0ULL,0xa39a35e992387f55ULL}){
        auto family=life;family.archetype=archetype;
        Require(Construct(family,Control::Normal,actor.actor.data()).matched,"supported ordinary family reserves and verifies its variant");
    }
    for(auto control:{Control::Withheld,Control::Reordered,Control::Duplicate,Control::ChangedScope,Control::Recycled,Control::MissingAsset}){
        const auto result=Construct(life,control,actor.actor.data());
        Require(result.matched==(control==Control::Duplicate),"missing, displaced or invalidated reservation cannot match a body");
        if(control!=Control::Duplicate&&control!=Control::Recycled)Require(!result.previews&&!result.finals,"fallback runs stock preview and final");
    }
    Set(actor.actor,0x1c0,Address(actor.instance));Set(actor.actor,0x80,Id{});SetRig(LocalSkin,LocalSkin,false);
    transition::frameClock=savedClock;nr_replay::ordinaryDraw=savedDraw;nr_census::standaloneEnemyFrame=savedJob;
    if(input){report.flush();Require(report.good(),"save native body and command readback");}
    std::puts("PASS r353 archived construction order, guest asset resolution and independent visible skeleton");
    std::puts("PASS r353 aligned native command source store draw and physical ownership controls");
}
}
