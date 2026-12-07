#pragma once
#include "../src/swing_contact_binding.hpp"
#include "../src/swing_search.hpp"

namespace swing_playback_tests {
namespace vr=standalone::victim_roots;
namespace melee=standalone::r97_melee;
using vr::Id;

// The opening, sibling names, wires and generation are from r280 episode 186.
// Only the positive controls supply a current native strike on the moved actor.
struct ContactCase {
    static constexpr Id scope=10,now=1000;
    vr::Pair original{},moved{};
    vr::HostRoot mirror{};
    vr::GuestEnemyChain chain{};
    vr::ContactPlayback work{};
    vr::Move opening{},strike{},contact{};
    vr::Action windup{0x1000,0x0677e62a24430d69ULL,{35,0,0},101};
    vr::Action playing{0x2000,0x48ebb3dfdceac2d1ULL,{35,1,0},102};
    bool host{};

    explicit ContactCase(bool hostObserver):host(hostObserver){
        opening.spawner=standalone::runner_swing::Spawner;opening.ordinal=10;
        opening.hostId=70;opening.guestId=80;opening.npcAttacks=true;
        opening.name=windup.name;opening.episode=opening.serial=186;
        strike=opening;strike.name=playing.name;strike.serial=199;strike.phase={windup.name,windup.name,1};
        contact=strike;contact.name=0x2efe097dad457406ULL;contact.runnerReaction=0x592208b2b6e612ceULL;
        contact.phase={windup.name,playing.name,2};contact.serial=203;
        original.enemy={1,1,1,opening.spawner,host?opening.hostId:opening.guestId,10};
        original.peer=host?opening.guestId:opening.hostId;
        original.attacker={{0x4100,57972},original.enemy.id};original.defender={{0x4200,52},90};
        original.attackerBody=0x10000;original.defenderBody=0x20000;
        moved=original;moved.attackerBody-=1792;
        mirror.scope=scope;mirror.episode=opening.episode;mirror.requestedName=windup.name;
        mirror.pair=original;mirror.signedStage=opening;mirror.action=windup;
        if(!host)chain.Open(scope,original,opening,windup);
    }
    bool Refresh(const vr::Action& live,const vr::Move* witnessed=nullptr,Id tick=now){
        return vr::RefreshSwingContact(mirror,host?nullptr:&chain,scope,moved,contact,host,
                                       work,mirror.action,live,witnessed,tick);
    }
    void AcceptedStrike(){
        mirror.stage=1;mirror.action=playing;mirror.signedStage=strike;
    }
};

inline void Run(){
    ArchivedArchetypes();
    for(bool host:{false,true}){
        for(unsigned changes:{1u,2u,3u}){
            ContactCase f(host);f.AcceptedStrike();
            f.moved=f.original;
            if(changes&1)f.moved.attackerBody-=1792;
            if(changes&2)f.moved.defenderBody+=768;
            Check(!vr::SameContactParent(f.mirror,f.scope,f.moved,f.contact)&&f.Refresh(f.playing)&&
                  vr::SameContactParent(f.mirror,f.scope,f.moved,f.contact),"only addresses change for the verified signed strike");
            unsigned starts{};
            const auto start=[&](Id name,const vr::Action&,const vr::Action&){
                ++starts;return vr::ContactStart{{0x8000+starts,name,{35,2,0},110+starts},true};
            };
            Check(!f.work.Step(f.scope,f.moved,f.contact,f.mirror,{},f.now,start)&&starts==1&&
                  f.work.Step(f.scope,f.moved,f.contact,f.mirror,{},f.now+1,start)&&starts==2&&
                  !f.work.Step(f.scope,f.moved,f.contact,f.mirror,{},f.now+2,start)&&starts==2,
                  "one reaction and one follow-through across a repeated contact");
        }
        const auto reject=[&](auto change){
            ContactCase f(host);f.AcceptedStrike();change(f);
            const auto before=f.mirror.pair;
            Check(!f.Refresh(f.playing)&&f.mirror.pair==before,"unsafe relocation leaves the accepted binding intact");
        };
        reject([](auto& f){++f.moved.attacker.handle.generation;});
        reject([](auto& f){++f.moved.defender.handle.slot;});
        reject([](auto& f){++f.moved.enemy.occurrence;});
        reject([](auto& f){++f.contact.guestId;});
        reject([](auto& f){f.mirror.pendingEnd=f.strike;});
        reject([](auto& f){f.mirror.closed=true;});
        reject([](auto& f){f.work.scope=f.scope;f.work.move=f.contact;f.work.reactionAttempted=true;});
        reject([](auto& f){++f.playing.generation;});
        ContactCase missing(host);
        Check(missing.Refresh(missing.windup)&&!vr::SameContactParent(missing.mirror,missing.scope,missing.moved,missing.contact),
              "a relocated opening supplies no missing strike or hit");
    }
    ContactCase prior(false);prior.AcceptedStrike();
    vr::RunnerContact witnessed{};witnessed.scope=prior.scope;witnessed.pair=prior.original;
    witnessed.parent=prior.playing;witnessed.reaction={900,prior.contact.runnerReaction,{35,2,0},103};
    vr::CopiedContact copied{prior.scope,prior.original,prior.playing,{},witnessed.reaction};
    Check(vr::PriorSwingSibling(prior.scope,prior.moved,prior.playing,witnessed,{})&&
          vr::PriorSwingSibling(prior.scope,prior.moved,prior.playing,{},copied)&&
          !vr::PriorSwingSibling(prior.scope,prior.moved,prior.windup,witnessed,copied)&&
          !vr::PriorSwingSibling(prior.scope,prior.original,prior.playing,witnessed,copied),
          "native or previously copied siblings on an older binding cannot start twice");
    ContactCase g(false);
    Check(g.chain.TrackHostPhase(g.scope,g.original,g.strike,g.mirror,g.now),"first strike has its own signed receipt");
    auto foreign=g.playing;++foreign.lineage.context;
    Check(!g.Refresh(foreign,&g.strike)&&!g.Refresh(g.playing,&g.strike,g.now+501)&&g.chain.pair==g.original&&
          g.Refresh(g.playing,&g.strike,g.now+500)&&g.chain.pair==g.moved&&g.mirror.action==g.playing&&
          vr::SameContactParent(g.mirror,g.scope,g.moved,g.contact),"only the fresh signed strike with the live native lineage can be adopted");
    vr::ContactQueue queue;queue.Select(g.scope);
    queue.Receive(4,g.contact,g.now,[](const vr::Move&,Id){});
    Check(!queue.Current(4,g.scope,g.contact,g.now-1)&&queue.Current(4,g.scope,g.contact,g.now+800)&&
          !queue.Current(4,g.scope,g.contact,g.now+801)&&!queue.Current(3,g.scope,g.contact,g.now),
          "relocation uses the original queued receipt and deadline");
    auto other=g.opening;other.episode=other.serial=g.contact.serial+1;
    queue.Receive(4,other,g.now+100,[](const vr::Move&,Id){});
    Check(!queue.Current(4,g.scope,g.contact,g.now+101),"supersession retires an outstanding relocation");

    namespace rs=standalone::rendered_stage;
    for(bool owner:{true,false}){
        auto journal=std::make_unique<rs::Journal>();
        rs::Stage stage{10,88,88,g.windup.name,g.opening.spawner,70,80,0,5,false,owner,false,false,true};
        const auto sample=[&](rs::Pass pass,Id now,Id frame){
            journal->Observe(10,now,pass,[](const auto&){return true;},[&](const auto&,rs::Sample& out){
                out.infected.id=80;out.infected.binding={40,50,60};
                out.swingDraw.render=frame;out.swingDraw.actor=80;out.swingDraw.generation=60;
                out.swingDraw.controllerKnown=true;out.swingDraw.move=g.windup.name;
                out.swingDraw.rig.rotation[3]=1;
                return true;
            });
        };
        journal->Watch(stage,100);
        sample(rs::Pass::Physical,101,500);
        Check(journal->WholeJson().find("\"firstInfectedSwingDraw\":null")!=std::string::npos,
              "an attachment pass cannot establish the infected post-pose draw");
        sample(rs::Pass::Infected,102,501);
        sample(rs::Pass::Infected,170,502);
        stage.wire=92;stage.ended=true;journal->Watch(stage,175);
        sample(rs::Pass::Infected,176,503);
        const auto json=journal->WholeJson();
        Check(json.find("\"firstInfectedSwingDraw\":{\"render\":501")!=std::string::npos&&
              json.find("\"firstInfectedSwingDraw\":{\"render\":503")!=std::string::npos&&
              json.find("\"render\":502")==std::string::npos&&json.find("\"definitionRoleClip\":null")!=std::string::npos,
              "entry and release retain their own first NPC job, separately from earlier signed samples");
    }
    std::puts("PASS r288 signed infected post-pose entry and release on both seats, first eligible draw retained");
    namespace search=standalone::swing_search;
    auto move=g.opening;
    Check(search::Tracked(move),"runner opening");
    move.spawner=standalone::stalker_swings::Spawner;move.name=standalone::stalker_swings::LeftAcross.idle;
    Check(search::Tracked(move),"stalker swing");
    move.spawner=standalone::infected_navigation::ClickerSpawner;move.name=melee::FrenzyPhantom;
    Check(search::Tracked(move),"clicker frenzy");
    move.name=melee::StandingFrontEntry;
    Check(!search::Tracked(move),"grab stays outside swing diagnostics");
    search::History history;search::Sample sample{};
    sample.gate="selection declined";sample.selected=false;
    for(Id wire=1;wire<=129;++wire){sample.wire=wire;history.Add(sample);}
    const auto json=history.Json();
    Check(json.find("\"dropped\":1")!=std::string::npos&&json.find("\"wire\":1,")==std::string::npos&&
          json.find("\"wire\":129,")!=std::string::npos&&json.find("\"stockSelected\":false")!=std::string::npos&&
          json.find("\"scriptLocator\":null")!=std::string::npos,"bounded swing history retains explicit unavailable fields");
    std::puts("PASS r288 signed swing contact relocation, native predecessor, original deadlines and single sibling starts");
}
}
