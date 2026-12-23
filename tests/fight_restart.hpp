#pragma once
#include "fight_draw.hpp"
#include "../src/melee_script.hpp"

namespace shared_melee_tests::fight_draw {
namespace en=standalone::enemies;
namespace query=standalone::melee_query;
enum class Reading { Both, EnemyMissing, EnemyIdle, PlayerMissing, PlayerIdle };

// Feed the two independent script readings into the same publication and
// END paths as a player-first hit. Both bodies are in-memory fixtures.
struct Restart : Scene {
    std::array<native::Handle,2> seats{player.handle,{}};
    const std::uintptr_t savedGame=native::game;
    const U savedScope=en::scopeVersion;
    const bool allowed=shared.actorAllowed,active=en::worldActive;
    const nr_enemy::Link previous=en::channel.Raw();
    nr_enemy::Link link{};
    ml::ActorPair actors{};
    ml::Published sent{};
    Restart(){
        static U trial{};
        now=GetTickCount64()+(++trial)*1000; // expire the previous trial's outgoing messages
        native::game=reinterpret_cast<std::uintptr_t>(seats.data())-0x41227b0;
        shared.actorAllowed=en::worldActive=true;en::scopeVersion=map.scope;
        link={room.hostBoot,room.guestBoot,room.run,room.encounter,now,true,false,true};
        en::channel.Reset();en::channel.LinkState(link);
        nr_enemy::Packet offer{nr_enemy::Kind::Offer,true,room.hostBoot,room.guestBoot,1,room.run,room.encounter};
        offer.capabilities=nr_enemy::CapAuthority;
        Check(en::channel.Receive(offer,now),"guest has a current host offer");
        actors={gc::Identify(player.Address()),gc::Identify(map.actor),player.Address(),map.actor,row};
        Check(actors.Live(0)&&!ml::PairedAction(phase.name)&&!standalone::hits::OpeningMove(phase.name),
              "this hit requires a second script reading");
    }
    ~Restart(){
        ml::End(sent,map.scope,now);
        en::channel.Reset();en::channel.LinkState(previous);
        en::scopeVersion=savedScope;en::worldActive=active;shared.actorAllowed=allowed;native::game=savedGame;
    }
    void VisualPoll(Reading input){
        const query::Reading hit{phase.name,phase.playerId,map.id,true},idle{0,0,0,true};
        const auto own=input==Reading::PlayerMissing?query::Reading{}:input==Reading::PlayerIdle?idle:hit;
        const auto npc=input==Reading::EnemyMissing?query::Reading{}:input==Reading::EnemyIdle?idle:hit;
        if(own.valid){
            auto move=ml::ActionOf(row,link,own.move,false,false);
            move.witnessedPair=own.move&&ml::Participants(npc,own.move,actors.player.id,actors.enemy.id);
            if(move.witnessedPair)ml::Publish(sent,move,actors,0,link,map.scope,now);
            else ml::End(sent,map.scope,now);
        }
        ml::VisualPhase current{};
        const bool live=ml::visual.Read(false,map.scope,now,current);
        Check(live==bool(sent.move.episode)&&(!live||current==sent.actors),"publication and visual window agree");
        if(input==Reading::Both)Check(live,"matching readings publish a visual episode");
        if(input!=Reading::Both&&input!=Reading::PlayerMissing)Check(!live,"the visual episode ended");
    }
};

inline void Restarts(){
    unsigned restarts{},controls{};
    for(U step:{8,10,12,14,15,16,17,18,20,24,28,32}){
        const auto stride=((28+step-1)/step)*step;
        for(auto input:{Reading::EnemyMissing,Reading::EnemyIdle,Reading::PlayerMissing,Reading::Both})
        for(bool redraw:{false,true}){
            auto scene=std::make_unique<Restart>();auto& f=*scene;
            const auto start=f.now,last=2*stride-step;
            f.frame=29396-last/step;
            U episode{};
            for(U t=0;t<4*stride;t+=step){
                f.Grant(true);
                if(t%stride==0)f.VisualPoll(t==2*stride?input:Reading::Both);
                if(!t)episode=f.sent.move.episode;
                const bool closes=input==Reading::EnemyMissing||input==Reading::EnemyIdle;
                const U expected=!closes||t<2*stride?episode:t<3*stride?0:episode+2;
                Check(f.sent.move.episode==expected&&f.action.seat.claim.number==3,
                      "one physical number through a visual END and republication");
                f.Select(root::Directing);
                if(t<=last)f.Draw(first);
                if(t>=last&&(!redraw||t<=3*stride))
                    Check(f.s.timed.handback.drawFrame==29396&&f.s.timed.handback.drawUs==(start+last)*1000,
                          "a missed query cannot erase or refresh the last visible draw");
                if(redraw&&t>=3*stride)f.Draw(later);
                f.Tick(step);
            }
            f.VisualPoll(Reading::PlayerIdle);f.Release(redraw?later:first);
            if(!redraw&&(input==Reading::EnemyMissing||input==Reading::EnemyIdle))++restarts;
            else ++controls;
        }
        // A real release and re-entry can occur while the visual poll still
        // describes the previous hit, even with identical actors and move.
        auto scene=std::make_unique<Restart>();auto& f=*scene;
        f.Grant(true);f.VisualPoll(Reading::Both);f.Select(root::Directing);f.Draw(first);
        const auto episode=f.sent.move.episode;
        f.Tick(step);f.Grant(true,true);f.VisualPoll(Reading::Both);f.Select(root::Directing);
        Check(f.sent.move.episode==episode&&f.action.seat.claim.number==4&&!f.s.timed.handback.drawFrame,
              "the new approved action supersedes a matching visual episode");
        f.Tick(step);f.VisualPoll(Reading::PlayerIdle);f.Release(goal);++controls;
    }
    Check(restarts==24&&controls==84,"all review frame intervals and controls");
    std::puts("PASS r796 B4 24 visual restarts and 84 controls across 12 frame intervals");
}

inline void MissedReadings(){
    unsigned trials{};
    for(auto input:{Reading::EnemyMissing,Reading::EnemyIdle,Reading::PlayerMissing,Reading::PlayerIdle})
    for(unsigned miss=0;miss<8;++miss){
        auto scene=std::make_unique<Restart>();auto& f=*scene;
        const auto start=f.now;
        // Move the missed poll through every active frame, including the
        // first observation and the final sample immediately before release.
        for(unsigned i=0;i<8;++i){
            f.Grant(true);f.VisualPoll(i==miss?input:Reading::Both);f.Select(root::Directing);
            if(!i)f.Draw(first);
            Check(f.s.timed.handback.drawFrame==29393&&f.s.timed.handback.drawUs==start*1000,
                  "the original pose and time survive a missing player or enemy reading");
            f.Tick();
        }
        f.VisualPoll(Reading::PlayerIdle);f.Release(first);++trials;
    }
    for(unsigned miss=0;miss<8;++miss){
        auto scene=std::make_unique<Restart>();auto& f=*scene;
        f.Grant(true);f.VisualPoll(Reading::Both);f.Select(root::Directing);f.Draw(first);
        for(unsigned i=0;i<8;++i){
            f.Tick();
            if(i==miss){
                f.action.Sample({},f.now);
                const dir::Table live{f.action.seat,{}};
                dir::channel.Commit(f.map.scope,live,live,0,0,0,f.action.actors);
            }else f.Grant(true);
            f.VisualPoll(i==miss?Reading::EnemyMissing:Reading::Both);
            f.Select(root::Directing);
            Check(f.action.seat.claim.number==3&&f.s.timed.handback.drawFrame==29393,
                  "one incomplete physical sample is not a witnessed exit");
        }
        f.Tick();f.VisualPoll(Reading::PlayerIdle);f.Release(first);
    }
    for(U age:{150,151}){
        auto scene=std::make_unique<Restart>();auto& f=*scene;
        const U start=f.now;
        U episode{};
        for(unsigned i=0;i<=12;++i){
            f.Grant(true);
            if(i%2==0)f.VisualPoll(i%4==0?Reading::Both:Reading::EnemyMissing);
            if(!i)episode=f.sent.move.episode;
            f.Select(root::Directing);
            if(i==3)f.Draw(first);
            if(i<12)f.Tick(14);
        }
        Check(f.sent.move.episode==episode+6&&f.s.timed.handback.drawUs==(start+42)*1000,
              "three restarts leave the time of the single visible pose intact");
        f.Tick(start+42+age-f.now);f.VisualPoll(Reading::PlayerIdle);f.Release(age==150?first:goal);
    }
    Check(trials==32,"one missing query at each frame");
    std::puts("PASS r796 B4 32 single misses, 8 simultaneous gaps, three restarts per action and 150/151 ms expiry");
}

inline void PendingAction(){
    for(bool attached:{false,true})for(unsigned grant:{0u,1u,2u,3u,4u})for(bool redraw:{false,true}){
        auto scene=std::make_unique<Restart>();auto& f=*scene;
        for(unsigned i=0;i<4;++i){
            f.Grant(i>=grant);
            if(i==1)f.VisualPoll(Reading::Both);
            if(i==2)f.VisualPoll(Reading::EnemyMissing);
            if(i==3)f.VisualPoll(Reading::Both);
            if(i>=grant)f.Select(root::Directing);
            else if(i==1||i==3)f.Select(root::VisualOwner);
            else{
                Check(!root::Observed(f.s.body,f.map,f.now,nullptr),"the proposal cannot grant movement");
                const auto action=attached?f.action.actors.enemyAction:f.action.actors.playerAction;
                const auto owner=attached?O::Attached:O::Signed;
                const auto generation=static_cast<std::uint32_t>(action.generation);
                const auto src=attached?
                    root::ControllerSource(f.s.body,f.map,f.now,nullptr,
                        en::SharedAction{true,f.phase.name,51,generation,action.instance}):
                    root::ControllerSource(f.s.body,f.map,f.now,root::ParticipantOwner,
                        standalone::enemy_motion::RootAction{standalone::enemy_motion::RootAuthority::Participant,
                                                            f.phase.name,52,generation,action.instance});
                Check(src.fight.claim==3&&!root::Select(f.s,f.frame,owner,false,f.now*1000,f.now*1000,false,src).Ready(),
                      "a verified native owner identifies the local action during the visual gap");
            }
            if(!i)f.Draw(first);
            Check(f.s.timed.handback.drawFrame==29393,"one action across native, visual and approved owners");
            if(i==3&&redraw)f.Draw(later);
            f.Tick(32);
        }
        f.VisualPoll(Reading::PlayerIdle);f.Release(redraw?later:first);
    }
    for(unsigned change=0;change<4;++change){
        auto scene=std::make_unique<Scene>();auto& f=*scene;
        f.Grant(false);f.Poll(Visual);f.Select(root::VisualOwner);f.Draw(first);
        auto a=f.action.actors.enemyAction;
        f.Tick();f.Poll(Visual,false);
        if(change==0)++a.instance;
        if(change==1)++a.generation;
        if(change==2)f.Tick(dir::Lease);
        if(change==3)dir::channel.Commit(f.map.scope,{},{},0);
        const auto src=root::ControllerSource(f.s.body,f.map,f.now,nullptr,
            en::SharedAction{true,f.phase.name,51,static_cast<std::uint32_t>(a.generation),a.instance});
        Check(!src.fight.claim,"an unrelated or expired native controller has no claim");
        root::Select(f.s,f.frame,O::Attached,false,f.now*1000,f.now*1000,false,src);
        Check(!f.s.timed.handback.drawFrame,"an unrelated controller starts without the old pose");
    }
    for(bool physical:{false,true}){
        auto scene=std::make_unique<Restart>();auto& f=*scene;
        if(physical)f.Grant(false);
        f.VisualPoll(Reading::Both);f.Select(root::VisualOwner);f.Draw(first);
        f.Tick(32);f.VisualPoll(Reading::EnemyMissing);
        f.Tick(32);f.phase.name=nr_runner::Sid("fist-light-attack-left-1-hit-inf");
        f.VisualPoll(Reading::Both);f.Select(root::VisualOwner);
        Check(bool(f.s.timed.handback.drawFrame)==physical,
              "a new visual episode needs the same physical action to inherit a pose");
        f.Tick();f.VisualPoll(Reading::PlayerIdle);f.Release(physical?first:goal);
    }
    std::puts("PASS r796 B4 20 approval orders and draw outcomes, four controller refusals and visual-only separation");
}
}
