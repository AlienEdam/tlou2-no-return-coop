#pragma once
#include "melee_camera.hpp"
#include "coop_death_scene.hpp"
#include "encounter_outcome.hpp"

namespace failed_encounter_camera_tests {
namespace cam=standalone::r26_melee_camera;
namespace nav=standalone::navigation;
namespace actors=r21_enemy_evaluation_fixture;
namespace death=standalone::coop_death;
namespace board=standalone::failed_board;

enum class Change { None, CloseBoard, Recycle, BecomePhysical };
struct Probe {
    actors::State& bodies;
    Change change{};
    bool skip{};
    unsigned updates{},sets{},resets{};
    int screen{},active{},reset{},result{};
    std::uintptr_t directSelector{};
};
inline Probe* probe{};

inline void* __fastcall StockSelection(void* screen,const char*,unsigned,const char*,
                                      const void* selector,const void*,const void*){
    auto& p=*probe;
    Check(screen==&p.screen&&GetLastError()==163,"stock receives the physical screen and entry error");
    if(selector==&p.active||selector==&p.directSelector){++p.sets;p.screen=53;}
    else{Check(selector==&p.reset,"stock receives the original reset selector");++p.resets;p.screen=27;}
    SetLastError(291);return &p.result;
}
inline void __fastcall StockUpdate(void* controller,std::uintptr_t){
    auto& p=*probe;
    Check(controller==&p&&GetLastError()==79,"the native controller receives its own update");++p.updates;
    if(p.change==Change::CloseBoard)board::lifetime.Finish(board::lifetime.Active());
    if(p.change==Change::Recycle)actors::Store(p.bodies.partner.address+0x94,p.bodies.partner.gen+1);
    if(p.change==Change::BecomePhysical)actors::Store(cam::mem::game+0x41227b0,p.bodies.partner.Seat());
    p.screen=44;SetLastError(163);
    auto* result=cam::Select<false>(&p.screen,"camera",59,"melee",&p.active,nullptr,nullptr);
    Check(result==(p.skip?nullptr:&p.result)&&GetLastError()==(p.skip?163u:291u)&&p.screen==(p.skip?44:53),
          "the active stock screen change belongs to the physical requester");
    SetLastError(163);
    result=cam::Select<true>(&p.screen,"camera",59,"melee",&p.reset,nullptr,nullptr);
    Check(result==(p.skip?nullptr:&p.result)&&GetLastError()==(p.skip?163u:291u)&&p.screen==(p.skip?44:27),
          "the stock reset can change the physical screen only for its owner");
    SetLastError(731);
}

inline void Exercise(actors::State& bodies){
    const auto initialScope=standalone::enemies::scopeVersion.load();
    const auto initialGeneration=bodies.partner.gen;
    Probe p{bodies};probe=&p;
    const auto oldSet=cam::nativeSet;const auto oldUpdate=cam::nativeUpdate;
    const auto current=nav::current,previous=nav::previous,constructing=nav::constructing;
    nav::current={};nav::previous={};nav::constructing={};
    cam::nativeSet=&StockSelection;cam::nativeUpdate=&StockUpdate;
    Check(cam::remoteUpdates.Prepare(),"the camera controller has a fiber-local scope");
    const auto call=[&](auto player,bool skip,bool failed=false,Change change=Change::None){
        const auto generic=cam::partnerCameraRequestsSkipped.load(),premise=cam::failedRunPartnerSetsSkipped.load();
        const auto sets=p.sets,resets=p.resets,updates=p.updates;
        p.change=change;p.skip=skip;SetLastError(79);cam::Update(&p,player);
        Check(GetLastError()==731&&!cam::remoteUpdates.Any()&&p.updates==updates+1&&
              p.sets==sets+!skip&&p.resets==resets+!skip&&
              cam::partnerCameraRequestsSkipped==generic+(skip?2:0)&&cam::failedRunPartnerSetsSkipped==premise+failed,
              "the two screen operations, completed controller and distinct premise counters agree");
    };
    const auto both=[&](bool failed=false){
        call(bodies.partner.address,true,failed);call(bodies.host.address,false);
    };
    p.directSelector=cam::mem::game+cam::MeleeSelector;
    const auto direct=[&](std::uintptr_t player,bool skip){
        std::array<std::uint8_t,0x120> controller{};
        std::memcpy(controller.data()+0x118,&player,sizeof(player));
        for(unsigned site=0;site<cam::directCalls.size();++site){
            const auto source=cam::directCalls[site].rva==0xec8ca9?reinterpret_cast<std::uintptr_t>(controller.data()):player;
            const auto generic=cam::partnerCameraRequestsSkipped.load(),premise=cam::failedRunPartnerSetsSkipped.load();
            const auto sets=p.sets;p.screen=44;SetLastError(163);
            const auto result=cam::SelectDirect(&p.screen,"camera",59,"melee",&p.directSelector,nullptr,nullptr,source,site);
            Check(result==(skip?nullptr:&p.result)&&GetLastError()==(skip?163u:291u)&&p.screen==(skip?44:53)&&
                  p.sets==sets+!skip&&cam::partnerCameraRequestsSkipped==generic+skip&&cam::failedRunPartnerSetsSkipped==premise,
                  "direct melee selections follow the physical screen owner while co-op is revoked or the partner retires");
        }
    };
    auto& world=standalone::enemies::worldActive;auto& allowed=native_join::shared.actorAllowed;
    const auto partnerSeat=cam::mem::game+0x41227c0,physicalSeat=cam::mem::game+0x41227b0;
    for(const bool host:{false,true}){
        standalone::guest_combat::activeHost=host;
        actors::Store(physicalSeat,bodies.host.Seat());actors::Store(partnerSeat,bodies.partner.Seat());
        world=true;allowed=true;both();
        nav::EndConstruction(bodies.partner.address,nav::Self(bodies.partner.address));
        for(const auto cause:{death::Cause::GuestOut,death::Cause::HostOut}){
            const death::Key key{41,82,1,host?2u:1u,{41,82},{3,4},cause};
            death::channel.Begin(key,host,100);
            Check(death::channel.Active()==(key.VictimHost()==host?death::Mode::Owner:death::Mode::Observer),
                  "either player's death opens the physical or observed death camera without a failed board");
            both();death::channel.Retire();
        }
        namespace outcome=standalone::encounter_outcome;
        auto flow=std::make_unique<outcome::Journal>();
        outcome::Sample sample{110,1};
        flow->Begin(1,1,42,sample);
        flow->Note(flow->Active(),outcome::Message(outcome::Sid("encounter-complete")),sample);
        world=false;both();
        flow->Note(flow->Active(),outcome::Message(outcome::Sid("started-animating-post-scores")),sample);
        Check(!board::lifetime.Active(),"success and its results never acquire a failed-run token");both();
        const unsigned token=host?2:1;
        board::lifetime.Fail(token);world=false;
        for(int i=0;i<9;++i)both(true); // Eight completed stock sets and the interrupted ninth in run 2.
        call(bodies.partner.address,true,false,Change::CloseBoard);
        both(); // Post-failure results after the failed-board lease closed.
        world=true;allowed=false;both(); // A disconnect can close the actor gate first.
        Check(!cam::IsRemoteRequester(bodies.partner.address),"a revoked co-op seat cannot own a combat input or HUD");
        direct(bodies.partner.address,true);direct(bodies.host.address,false);
        flow->Begin(2,2,44,{120,2});
        flow->Note(flow->Active(),outcome::Message(outcome::Sid("rogue-run-abandoned")),{130,2});
        flow->Suspend();world=false;both(); // Quit to menu while both seats still resolve.
        actors::Store(partnerSeat,cam::mem::Handle{});both(); // Late hideout worker after seat removal.
        actors::Store(bodies.partner.address+0x0c,std::uint8_t{1});both(); // Retail has marked this body retired.
        direct(bodies.partner.address,true);direct(bodies.host.address,false);
        actors::Store(bodies.partner.address+0x0c,std::uint8_t{});
        actors::Store(physicalSeat,cam::mem::Handle{});call(bodies.partner.address,true); // Menu unloads the physical seat.
        actors::Store(physicalSeat,bodies.host.Seat());actors::Store(partnerSeat,bodies.partner.Seat());
        ++bodies.partner.gen;actors::Store(bodies.partner.address+0x94,bodies.partner.gen);
        actors::Store(partnerSeat,bodies.partner.Seat());
        nav::EndConstruction(bodies.partner.address,nav::Self(bodies.partner.address));
        ++standalone::enemies::scopeVersion;flow->Begin(3,3,45,{140,3});
        world=true;allowed=true;both(); // A new encounter and a new partner generation.
        call(bodies.partner.address,false,false,Change::BecomePhysical);
        actors::Store(physicalSeat,bodies.host.Seat());
        call(bodies.partner.address,false,false,Change::Recycle);
        actors::Store(bodies.partner.address+0x94,bodies.partner.gen);
        call(bodies.other.address,false);call(std::uintptr_t{},false);
        const auto decisions=cam::Stats();
        Check(decisions.find("\"reason\":\"failed run partner active camera\",\"failedEncounter\":"+std::to_string(token))!=std::string::npos&&
              decisions.find("\"reason\":\"displayed partner camera\"")!=std::string::npos,
              "the retained failed and generic decisions identify the screen owner after the next encounter");
    }
    standalone::enemies::scopeVersion=initialScope;
    bodies.partner.gen=initialGeneration;actors::Store(bodies.partner.address+0x94,initialGeneration);
    actors::Store(partnerSeat,bodies.partner.Seat());
    nav::current=current;nav::previous=previous;nav::constructing=constructing;
    cam::remoteUpdates.Close();cam::nativeSet=oldSet;cam::nativeUpdate=oldUpdate;probe=nullptr;
}
inline void Run(){
    actors::NativeBoundary(&Exercise);
    std::puts("PASS r331 displayed partner camera sets and resets preserve the physical screen across both seats and encounter transitions");
}
}
