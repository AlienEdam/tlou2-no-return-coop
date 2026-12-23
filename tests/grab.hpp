#pragma once
#include "../src/grab.hpp"
#include "../src/melee.hpp"
#include "../src/lib/method6/enemy/grab_moves.hpp"
#include "../src/lib/method6/enemy/rescue_pins.hpp"

inline void R28GrabCases(){
    namespace g=standalone::r28_grab;
    namespace m=standalone::r97_melee;
    using Read=standalone::melee_query::Reading;
    using P=g::Phase;using D=g::Decision;
    constexpr g::Id tell=0xc9d58241e8868cbfULL,swing=0x8f5f473974727195ULL,enter=0x9d0b2edb8be2bb43ULL;
    constexpr g::Id hold=0x5338de5a78a316a6ULL,success=0x77d513f986eac2b4ULL,bite=0x0190f8f413d64e89ULL;
    constexpr g::Id dodge=0xd9b2a006e9fe37c0ULL,ordinary=0xdfa2ba6576015fd1ULL;
    const g::Actors pair{101,202,0x20000,0x30000,19,24};
    const Read idle{0,0,0,true},dodging{dodge,pair.player,0,true},winding{tell,pair.enemy,0,true};
    const Read lunging{swing,pair.enemy,0,true},connected{enter,pair.enemy,pair.player,true};
    const Read struggling{hold,pair.enemy,pair.player,true},released{success,pair.enemy,pair.player,true};
    const Read terminal{bite,pair.enemy,pair.player,true};
    for(auto name:nr_enemy::interaction::GrabMoves){
        const auto phase=g::Classify(name);
        const bool contact=nr_enemy::interaction::GrabConnect(name);
        Check((contact?phase==P::Connected:phase==P::Tell||phase==P::Lunge)&&
            m::CanEnter(true,name,0,false,false,true)==!contact,
            "only stock approach phases can start a copy; all eleven stock grab contacts stay with P2");
    }
    for(auto name:nr_enemy::interaction::GrabSuccesses)Check(g::Classify(name)==P::Escape&&!m::CanEnter(true,name,0,false,false,true),
        "P2 owns each stock escape outcome");
    for(auto name:nr_rescue::GrabFinishers)Check(g::Classify(name)==P::Terminal&&!m::CanEnter(true,name,0,false,false,true),
        "a remote report cannot execute a real player");
    Check(g::Classify(ordinary)==P::None&&m::CanEnter(true,ordinary,0,false,false,true)&&g::Classify(0)==P::None,
        "ordinary melee admission stays independent of grab ownership");

    g::Attempt attempt{};
    const auto step=[&](g::Id episode,g::Id name,const Read& player,const Read& npc,bool aimed=true){
        return g::Admit(attempt,pair,episode,name,player,npc,aimed);
    };
    Check(step(10,tell,idle,winding)==D::Continue&&step(11,swing,dodging,winding)==D::Evaded&&
        step(11,swing,dodging,lunging)==D::Evaded&&step(12,enter,dodging,lunging)==D::Evaded&&
        step(12,enter,idle,lunging)==D::Evaded&&step(13,hold,idle,lunging)==D::Evaded,
        "Gas Station guest dodge survives its exit, the delayed enter retry and a later signed standing struggle");
    Check(step(13,hold,idle,struggling)==D::Evaded&&step(12,enter,idle,idle)==D::OwnerRequired,
        "an NPC-only held pose and an older reordered signed episode cannot recapture P2");
    Check(step(14,tell,idle,idle)==D::Continue&&step(15,swing,idle,winding)==D::Continue&&
        step(16,enter,idle,connected)==D::OwnerRequired&&step(16,enter,connected,connected)==D::NativePair&&
        step(17,hold,struggling,struggling)==D::NativePair,
        "a fresh stock lunge can genuinely connect on both native participants and progress into the hold");
    Check(step(17,hold,released,released)==D::Escaped&&step(17,hold,idle,idle)==D::Escaped&&
        step(18,enter,idle,idle)==D::Escaped&&step(19,ordinary,idle,idle)==D::Continue,
        "P2's observed successful escape cannot be reversed by P1's held refresh or descendant enter");
    Check(step(20,swing,dodging,winding,false)==D::Continue&&step(20,swing,dodging,winding)==D::Evaded&&
        step(20,swing,idle,idle)==D::Evaded,"a solo player dodge counts for this lunge only with the actual enemy directed at P2");
    attempt.ended=true;
    Check(step(21,swing,idle,winding)==D::Continue&&step(22,enter,connected,connected)==D::NativePair&&
        step(23,bite,terminal,terminal)==D::NativePair&&step(24,ordinary,terminal,terminal)==D::OwnerRequired,
        "after an ended lunge a new signed attack and a real losing struggle both retain native ownership");
    Check(step(25,swing,dodging,winding)==D::Evaded,"fixture marks the old source");
    auto recycled=pair;++recycled.enemyGeneration;
    Check(g::Admit(attempt,recycled,26,swing,idle,winding,false)==D::Continue&&
        g::Admit(attempt,recycled,27,enter,connected,Read{enter,303,pair.player,true},true)==D::OwnerRequired&&
        g::Admit(attempt,recycled,27,enter,Read{enter,pair.player,pair.enemy,true},connected,true)==D::OwnerRequired,
        "a replaced source or contradictory attacker or defender cannot inherit the previous capture");

    // Take each stage through the production reliable M4 sender/receiver and the
    // same admission/stock-entry boundaries used by the guest script callback.
    m::Messages sender,receiver;
    nr_enemy::Link host{77,88,12,1,3000,true,true,true};auto guest=host;guest.host=false;
    auto sign=[](std::span<const std::uint8_t>){return std::array<std::uint8_t,32>{};};
    auto verify=[](std::span<const std::uint8_t>,std::span<const std::uint8_t>){return true;};
    std::vector<std::uint8_t> packet;
    auto tx=[&](std::span<const std::uint8_t> bytes){packet.assign(bytes.begin(),bytes.end());return true;};
    g::Attempt deliverStage{};unsigned starts{};g::Id clock=3000;
    const auto receive=[&](g::Id name,const Read& player,const Read& npc){
        m::Move move{};move.name=name;move.spawner=37;move.hostId=88;move.guestId=pair.enemy;
        move.npcAttacks=move.partnerTarget=true;move.episode=sender.Publish(33,clock,move);
        sender.Send(host,33,clock,sign,tx);
        m::Move stage{};
        Check(receiver.Receive(packet,guest,45,clock+1,verify)&&receiver.Take(45,clock+1,stage)&&m::SameSignedMove(stage,move),
            "runner stage is authenticated, scoped and delivered on the ordinary reliable transport");
        receiver.Send(guest,45,clock+2,sign,tx);sender.Receive(packet,host,33,clock+3,verify);clock+=10;
        const auto path=m::PlaybackFor(false,stage.npcAttacks,stage.partnerTarget);
        Check(path==m::Playback::LocalDefender,"incoming NPC stage addresses physical P2");
        const auto decision=g::Admit(deliverStage,pair,stage.episode,stage.name,player,npc,true);
        if(decision==D::Continue&&m::CanEnter(true,stage.name,npc.move,false,false,true))
            m::InvokeStockIfOwned(path,m::NpcStage(stage.name),pair.enemyBody,pair.playerBody,
                pair.playerBody,0x71000,[&]{++starts;return true;});
        return decision;
    };
    Check(receive(swing,dodging,winding)==D::Evaded&&receive(enter,idle,lunging)==D::Evaded&&
        receive(hold,idle,struggling)==D::Evaded&&starts==0,"late reliable descendants cannot generate a native capture");
    Check(receive(tell,idle,idle)==D::Continue&&receive(swing,idle,idle)==D::Continue&&starts==2&&
        receive(enter,connected,connected)==D::NativePair&&receive(hold,struggling,struggling)==D::NativePair&&starts==2,
        "a later genuine grab presents exactly its stock attacks; observed local contacts do not restart either actor");

    g::Action action{0x44000,hold};g::Bodies bodies{pair.enemyBody,pair.playerBody};bool bound=true;
    const auto phase=[&]{return g::ResolveNative(pair.enemyBody,pair.playerBody,[&]{return bound;},
        [&]{return action;},[&]{return bodies;});};
    Check(g::Holds(phase()),"a native connected P2 can take actual stock damage");
    action.name=bite;Check(g::Holds(phase()),"a genuinely lost struggle can deal its terminal damage");
    action.name=success;Check(phase()==P::Escape&&!g::Holds(phase()),"a successful local escape cannot authorize stray health ticks");
    for(auto name:{swing,tell,dodge,ordinary}){
        action.name=name;Check(phase()==P::None,"a lunge, dodge, windup or ordinary strike cannot prove a held victim");
    }
    action.name=hold;bodies.attacker=0x50000;Check(phase()==P::None,"another runner's grab cannot authorize this source");
    bodies={pair.playerBody,pair.enemyBody};Check(phase()==P::None,"P2 as attacker cannot prove an enemy bite");
    bodies={pair.enemyBody,pair.playerBody};bound=false;Check(phase()==P::None,"a retired seat or recycled actor cannot authorize a grab");
    unsigned readbacks{};
    Check(g::ResolveNative(pair.enemyBody,pair.playerBody,[]{return true;},
        [&]{return g::Action{0x44000,readbacks++?success:hold};},[&]{return bodies;})==P::None,
        "an escape that wins between native contact reads vetoes a queued debit");
    unsigned generations{};
    Check(g::ResolveNative(pair.enemyBody,pair.playerBody,[&]{return generations++==0;},
        [&]{return action;},[&]{return bodies;})==P::None,
        "the native contact rechecks both live generations after resolving its participants");
    m::Hold(0,0xd822,pair.enemy,1120,pair.enemyBody,pair.enemyGeneration);
    Check(m::OwnsGrabRoot(0xd822,pair.enemy,pair.enemyBody,pair.enemyGeneration,1001)&&
        !m::OwnsGrabRoot(0xd822,pair.enemy,pair.enemyBody,pair.enemyGeneration+1,1001)&&
        !m::OwnsGrabRoot(0xd823,pair.enemy,pair.enemyBody,pair.enemyGeneration,1001)&&
        !m::OwnsGrabRoot(0xd822,pair.enemy,pair.enemyBody,pair.enemyGeneration,1121),
        "a live native catch or escape protects only its real local enemy body and generation from the previous host root");
    std::uint64_t original{},renewed{},next{};
    Check(m::OwnsGrabRoot(0xd822,pair.enemy,pair.enemyBody,pair.enemyGeneration,1001,&original)&&original,
        "confirmed grab has a local claim");
    m::Hold(0,0xd822,pair.enemy,1160,pair.enemyBody,pair.enemyGeneration,1040);
    Check(m::OwnsGrabRoot(0xd822,pair.enemy,pair.enemyBody,pair.enemyGeneration,1040,&renewed)&&renewed==original,
        "renewing the same grab keeps the claim");
    m::Hold(0,0xd822,pair.enemy,1281,pair.enemyBody,pair.enemyGeneration,1161);
    Check(m::OwnsGrabRoot(0xd822,pair.enemy,pair.enemyBody,pair.enemyGeneration,1161,&next)&&next!=original,
        "a new grab after expiry replaces the claim without an ordinary draw");
    m::Hold(0,0xd822,pair.enemy,1120);
    Check(!m::OwnsGrabRoot(0xd822,pair.enemy,pair.enemyBody,pair.enemyGeneration,1001)&&m::Owns(0xd822,pair.enemy,1001),
        "ordinary attack root placement immediately resumes for a newly admitted strike");
    m::Hold(0,0xd822,pair.enemy,0);
}
