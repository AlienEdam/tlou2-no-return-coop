#pragma once
#include "gunshot_observer_draw.hpp"
#include "gunshot_visuals.hpp"
#include "../src/grapple_rescue_wire.hpp"
#include "../src/player_shot_surface.hpp"

namespace gunshot_routing_tests {
using namespace standalone;
using gunshot_visual_tests::Check;
using Id=std::uint64_t;
namespace combat=r267_wound_contact_tests;
namespace surface=player_shot_surface;
namespace blood=enemy_wound_blood;
namespace injury=enemy_wound_native;
namespace reaction=clicker_reaction;
namespace rescue=grapple_rescue;

inline bool observedSelector{};
inline std::uintptr_t __fastcall StockSelector(std::uintptr_t out,std::uintptr_t hit,std::uintptr_t actor){
    const auto* owner=injury::observing.Get();
    const auto* source=enemy_wound_surface::Current();
    observedSelector=owner&&source&&owner->hit==hit&&owner->actor==actor&&source->victim==actor&&
        owner->shooter==source->shooter&&owner->trace&&owner->trace==source->trace;
    return out;
}
inline void NpcSelector(bool host){
    auto room=std::make_unique<combat::Room>(host,nullptr);
    combat::Trial trial{*room,0,51};
    const auto actor=room->victims[0].Address(),shooter=room->owner.Address();
    const auto hit=reinterpret_cast<std::uintptr_t>(trial.event->data.data());
    std::array<native_join::native::Handle,2> seats{room->owner.handle,{}};
    // Keep pose lookup outside the stock fixture. Selection ownership survives an unreadable pose.
    combat::mem::Write(actor+0x108,0x10001u);
    const auto priorImage=injury::image;
    injury::image=reinterpret_cast<std::uintptr_t>(seats.data())-0x41227b0;
    const auto original=injury::selectOriginal;injury::selectOriginal=StockSelector;
    const auto local=injury::ident::BodyOf(shooter),victim=injury::ident::BodyOf(actor);
    const auto token=gunshot_trace::journal.Begin({combat::room,combat::Room::Target(0),local,victim,
        combat::revolver,GetTickCount64(),{},{},0,host});
    gunshot_trace::Frame contact{token,hit,shooter,actor,combat::revolver,local,victim};
    auto* previous=gunshot_trace::active.Set(&contact);
    for(const auto caller:{injury::FromAttack,retail::gunshot::NpcWoundReturn,retail::gunshot::NpcWoundReturn+1}){
        observedSelector=false;
        Check(injury::SelectFrom(77,hit,actor,injury::image+caller)==77&&
              observedSelector==(caller!=retail::gunshot::NpcWoundReturn+1),"stock wound and blood scopes require a verified firearm caller");
        Check(!injury::observing.Get()&&!enemy_wound_surface::Current(),"selector restores both fiber scopes");
    }
    gunshot_trace::active.Set(previous);injury::selectOriginal=original;injury::image=priorImage;
}

inline void Wall(bool host){
    using namespace tests_r262_enemy_wound_surface;
    namespace shots=player_shots;
    Actor owner(21,111),partner(45,222);
    const auto now=GetTickCount64();
    shots::Context ctx;ctx.link={41,94,1,1,now,true,host,true};ctx.scene=native_join::Scene::Encounter;
    ctx.place={0x39ac2,0x125bb,12};ctx.rules=172;ctx.localLook=11;ctx.remoteLook=22;ctx.peerIncarnation=1;
    const shots::BodyPair bodies{surface::id::BodyOf(Address(owner.data)),surface::id::BodyOf(Address(partner.data))};
    shots::channel.SetContext(ctx,now);shots::channel.SetBodies(bodies,now);
    std::array<Ptr,2> alias{0,Address(owner.data)};
    const surface::NativeHandle physical{Address(alias),bodies.local.generation};
    surface::NativeHit hit{};hit.shooter=hit.target=physical;
    hit.weapon=combat::revolver;hit.effectClass=1;hit.point={10,2,5,1};hit.travel={0,0,1,0};hit.basis={0,0,0,1};
    alignas(16) std::array<std::byte,0x90> input{};const auto params=Address(input);
    Store(params+0x58,physical);Store(params+0x68,physical);Store(params+0x10,hit.point);Store(params+0x30,hit.travel);
    surface::Quad point{10,2,4.98f,1},normal{0,0,-1,0},face{.3f,.7f,.8f,.7f};
    std::array<float,2> uv{.25f,.75f};
    auto pellet=surface::LocalSource(Address(hit),hit.weapon,now);pellet.point=hit.point;
    Check(bool(pellet),"local pellet accepts a stock alias for the physical shooter");
    auto* previous=surface::activePellet.Set(&pellet);
    surface::Source delivered;shots::Event event;
    const auto take=[&]{return surface::Capture(Address(hit),0x7226f312cd1575ecULL,false,55,&point,&normal,
        false,&face,uv.data(),nullptr,now,delivered,event);};
    for(const auto caller:{surface::SurfaceReturn,retail::gunshot::MaterialReturn}){
        surface::TrackQuery(caller,params,hit.weapon,1,false,now);
        Check(take()&&event.kind==shots::Kind::Surface&&event.start==surface::XYZ(point)&&!take(),
              "each pinned world query joins its resolved material exactly once");
    }
    Store(params+0x48,physical);surface::TrackQuery(surface::SurfaceReturn,params,hit.weapon,1,false,now);
    Check(!take(),"a direct actor victim cannot enter the stationary path");
    surface::activePellet.Set(previous);shots::channel.SetContext({},now);
}

inline void Stagger(bool forward){
    const Id settled=forward?449353640:448833281;
    // The first right-stagger packet was lost in r299. Its delivery here is a fixture input.
    const Id received=settled+(forward?375:16);
    auto key=gunshot_observer_tests::Wound(false);
    key.scope={10867097801988699753ULL,9757876634751518359ULL,forward?3u:2u,1};
    key.serial=forward?4:2;
    auto owner=gunshot_observer_tests::Owner();
    owner.symbol=forward?416287019957668597ULL:435441612028947928ULL;
    owner.onset=forward?350661203:350140906;owner.firstTick=owner.onset+15;
    owner.firstPhase=forward?.00367592f:.00399672f;owner.firstFrame=forward?58718:31133;
    owner.generation=forward?292850:139742;
    owner.impactLocal=forward?std::array<float,3>{.0613627f,1.53105f,.288292f}:
                               std::array<float,3>{-.00204729f,1.60341f,.203423f};
    encounter_join::Digest secret{};secret[1]=17;
    const auto signingKey=encounter_join::Hmac(secret,join_flow::Text("Standalone-r23-guest-enemy-hit"));
    const auto packet=reaction::Encode(signingKey,key,owner);
    Check(!rescue::Marker(packet)&&!enemies::Receive(packet,{},{},received),
          "socket fast drain keeps the 176-byte guest stagger for the hit channel");
    auto ch=std::make_unique<hits::Channel>();ch->Pair(secret);ch->Link(key.scope,true,received);
    const auto epoch=enemies::scopeVersion.load();
    infected_archetype::registry.Begin(303);infected_archetype::registry.Observe(303,key.target.spawner,infected_archetype::Sid("infected-clicker"));
    const unsigned localGeneration=forward?354697:177909;
    reaction::ledger.Wound(key,true,90,localGeneration,50,{},0,settled,true);
    reaction::ledger.Settled(key,true);
    const auto wrongKey=reaction::Encode(secret,key,owner);
    Check(ch->Receive(wrongKey,received)&&!reaction::ledger.CanStart(key,owner.symbol,localGeneration),
          "a matching header with the wrong signature cannot start a layer");
    Check(ch->Receive(packet,received)&&ch->Receive(packet,received+1)&&
          reaction::ledger.CanStart(key,owner.symbol,localGeneration),"normal pump authenticates the selection and its duplicate");
    r238_tests::Game game{key.target.hostId,owner.symbol};
    reaction::Playback play;
    const Id render=forward?65581:33; // Supplied observer samples. Neither r299 observer rendered the selected clip.
    Id contribution{};
    for(Id tick:{received+1,received+16}){
        if(tick==received+16){
            Check(reaction::ledger.AwaitingDraw(key,50,localGeneration,owner.symbol,tick,false),
                  "a late signed selection still has a receipt-based draw window");
            const auto fact=gunshot_observer_tests::Evaluate(2,render,owner.symbol,owner.symbol);
            reaction::ledger.Draw(key,50,localGeneration,owner.symbol,{render,tick,0,gunshot_draw::Writer::Native,fact});
        }
        reaction::ledger.Present(key.scope,tick,[&](const reaction::Row& row){
            if(row.key!=key)return row.playback;
            if(row.draw.contribution.frame==render)contribution=row.draw.contribution.tick;
            play=reaction::PresentLayer(row,game.entity,tick,8.f,game,[]{return true;},
                []{return reaction::ControlRead{reaction::Control::Free};},
                [&]{return reaction::ledger.CanStart(key,owner.symbol,localGeneration);},[&]{return tick;});
            return play;
        });
        game.phase=game.startPhase;
    }
    Check(game.starts==1&&play.state==reaction::Presentation::Witness&&play.firstFrame&&contribution==received+16&&
        game.startPhase>=owner.firstPhase+(forward?.36f:.008f)/game.Seconds(game.entity,owner.symbol),
        "the matched direction starts once at the elapsed owner phase and evaluates on the host");
    std::cout<<"guest stagger fixture "<<(forward?"forward":"right")<<" debitToReceiptMs="<<received-settled
             <<" receiptToContributingDrawMs="<<contribution-received<<" starts="<<game.starts<<" phase="<<game.startPhase<<'\n';
    infected_archetype::registry.Begin(epoch);
}
inline void Run(){
    for(bool host:{false,true}){NpcSelector(host);Wall(host);}
    auto spray=tests_r262_enemy_wound_surface::Spray();spray.material=0;spray.effectClass=spray.noMesh=0;
    spray.group=blood::Sid("dcl-gore-drip-spawner");
    Check(blood::Valid(spray),"the observed native blood parent can travel without a material query");
    tests_r262_enemy_wound_surface::Codec(spray);
    Check(!blood::Known(blood::Kind::Spray,blood::Sid("gore-cap-entry-wound")),"stock injury owns its attached wound cap");
    namespace observer=gunshot_observer_tests;
    const auto saved=player_draw::NR_StockProgramEnd;
    const auto caller=player_draw::NR_ProgramCaller.exchange(reinterpret_cast<Id>(&observer::NR_TestEndReturn));
    player_draw::NR_StockProgramEnd=&observer::End;
    Stagger(false);Stagger(true);
    player_draw::NR_StockProgramEnd=saved;player_draw::NR_ProgramCaller=caller;
    std::puts("PASS r303 NPC firearm selectors, both stationary material routes and signed guest stagger delivery");
}
}
