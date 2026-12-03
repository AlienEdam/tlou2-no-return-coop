#pragma once
#include "src/r97_melee.hpp"
#include "src/r24_enemy_leaf_data.hpp"
#include "src/enemies.hpp"
#include "method6/src/online-multiplayer/world-sync/native-enemy-candidate-v15/sync_moves.hpp"
#include "method6/src/online-multiplayer/world-sync/native-enemy-candidate-v15/grab_moves.hpp"

inline void R17MeleeUnits(){
    namespace m=standalone::r97_melee;
    namespace e=standalone::enemies;
    using Id=std::uint64_t;
    constexpr Id runner=0x04f459fc096eeddbULL,parry=0x07276a2f7cb56f69ULL;
    constexpr Id finisher=0x5d06745c0010aaa6ULL;
    m::Move move{};move.spawner=49;move.ordinal=1;move.hostId=567;move.guestId=891;move.name=finisher;
    Check(m::Authorized(false,move)&&m::Authorized(true,move)&&m::ReceiverSeat(move)==1,
        "each source player's own attack plays on the peer avatar");
    auto npc=move;npc.npcAttacks=true;npc.partnerTarget=true;npc.name=runner;
    Check(m::Authorized(true,npc)&&!m::Authorized(false,npc)&&m::ReceiverSeat(npc)==0,
        "an infected attacking P2 on P1 targets the actual local P2 on the guest");
    npc.partnerTarget=false;
    Check(m::ReceiverSeat(npc)==1&&!m::SameAction(npc,move),"an infected targeting P1 stays distinct from a player attack");
    auto wrong=move;wrong.partnerTarget=true;
    Check(!m::Authorized(true,wrong)&&!m::Authorized(false,wrong),"a player attack cannot switch its own physical seat");
    unsigned stockCalls{};
    const auto stock=[&]{++stockCalls;return true;};
    const auto playerStreams=[&](Id name){
        return m::PairedAction(name)&&m::PlaybackFor(true,false,false)==m::Playback::GuestPlayer&&
            m::PlaybackFor(false,false,false)==m::Playback::HostPlayer&&
            m::InvokeStockIfOwned(m::PlaybackFor(true,false,false),true,0x20000,0x30000,0x10000,0x20000,stock)==m::StartResult::Unavailable&&
            m::InvokeStockIfOwned(m::PlaybackFor(false,false,false),true,0x20000,0x30000,0x10000,0x20000,stock)==m::StartResult::Unavailable;
    };
    for(Id name:nr_enemy::interaction::frames::SyncMoves)Check(playerStreams(name),"each registered r97 paired player move stays with its owner in both directions");
    for(Id name:nr_enemy::interaction::GrabMoves)Check(playerStreams(name),"registered grab stages are presentation-only when initiated by a player");
    for(Id name:nr_enemy::interaction::GrabSuccesses)Check(playerStreams(name),"registered grab successes are presentation-only when initiated by a player");
    Check(playerStreams(0x99d38b85ddd14d84ULL)&&playerStreams(0x84d44b34b17c778cULL)&&playerStreams(finisher)&&!stockCalls,
        "the captured haymaker, hammer-fist stomp and knee never start a native on a synthetic partner");
    Check(!m::PairedAction(nr_runner::Sid("fist-light-attack-1-far"))&&m::NpcStage(runner)&&!m::NpcStage(finisher)&&
        m::CanEnter(true,runner,0,false,false,true)&&!m::CanEnter(true,runner,0,false,false,false)&&
        !m::CanEnter(true,runner,0,true,false,true)&&!m::CanEnter(true,finisher,0,false,false,true)&&
        !m::CanEnter(true,runner,runner,false,false,true),"a controlled NPC can enter only a genuine stock stage on a free local defender");
    Check(!m::CanEnter(false,parry,runner,false,false,true)&&!m::CanEnter(false,finisher,0,false,false,true),
        "an attacking player never borrows a native NPC start, including counters and unoccupied targets");
    const auto incomingNpc=m::PlaybackFor(false,true,true);
    Check(m::PlaybackFor(true,true,true)==m::Playback::Invalid&&m::PlaybackFor(false,true,false)==m::Playback::HostNpc&&
        m::InvokeStockIfOwned(incomingNpc,true,0x20000,0x10000,0x10000,0x20000,stock)==m::StartResult::Unavailable&&
        m::InvokeStockIfOwned(incomingNpc,true,0x30000,0x20000,0x10000,0x20000,stock)==m::StartResult::Unavailable&&
        m::InvokeStockIfOwned(incomingNpc,true,0x30000,0x10000,0x10000,0,stock)==m::StartResult::Unavailable&&
        m::InvokeStockIfOwned(incomingNpc,false,0x30000,0x10000,0x10000,0x20000,stock)==m::StartResult::Unavailable&&!stockCalls&&
        m::InvokeStockIfOwned(incomingNpc,true,0x30000,0x10000,0x10000,0x20000,stock)==m::StartResult::Submitted&&stockCalls==1,
        "only the verified host NPC attacking the physical local P2 can reach the final stock call");
    Check(m::NpcInReach(runner,{0,0,0},{2.5f,1.8f,0})&&!m::NpcInReach(runner,{0,0,0},{2.6f,0,0})&&
        m::NpcInReach(0x0677e62a24430d69ULL,{0,0,0},{3.9f,0,0})&&!m::NpcInReach(runner,{0,0,0},{1,2,0}),
        "stock melee checks the correct guest body, including long-reach moves and vertical separation");

    nr_enemy::Link host{77,88,12,1,2000,true,true,true};auto guest=host;guest.host=false;
    encounter_join::Digest secret{};secret[1]=93;nr_enemy::Signer auth(secret);
    const auto sign=[&](auto b){return auth.Mac(b);};
    const auto verify=[&](auto b,auto mac){const auto expected=sign(b);return std::equal(expected.begin(),expected.end(),mac.begin(),mac.end());};
    std::vector<std::uint8_t> packet;
    auto tx=[&](auto bytes){packet.assign(bytes.begin(),bytes.end());return true;};
    // These two six-move groups and two struggle entries were the runner's actual choices in r24.
    // Exercise the signed host-to-guest path for each choice with the guest's local defender.
    const auto deliverRunnerStage=[&](Id name){
        m::Messages source,destination;
        auto stage=npc;stage.name=name;stage.partnerTarget=true;
        stage.episode=source.Publish(4,2000,stage);
        source.Send(host,4,2000,sign,tx);
        m::Move received{};
        Check(stage.episode&&destination.Receive(packet,guest,8,2005,verify)&&destination.Take(8,2005,received)&&
              m::SameSignedMove(stage,received)&&m::NpcStage(received.name)&&m::ReceiverSeat(received)==0&&
              m::PlaybackFor(false,received.npcAttacks,received.partnerTarget)==m::Playback::LocalDefender&&
              m::CanEnter(true,name,0,false,false,true)&&m::NpcInReach(name,{0,0,0},{1.96f,0,0})&&
              !m::NpcInReach(name,{0,0,0},{12.f,0,0}),
              "a recorded Gas Station runner stage reaches the physical P2 with its stock reach constraints");
    };
    unsigned tellGroups{};
    for(const auto& group:standalone::r24_enemy_leaf_data::Authored){
        if(group.key!=0x2a9f27f4a100f192ULL&&group.key!=0x744196131dabec8fULL)continue;
        ++tellGroups;
        for(const auto name:group.leaves)deliverRunnerStage(name);
    }
    Check(tellGroups==2,"both recorded idle and moving runner tell groups are covered");
    for(const auto name:{0x2c2148bb41be6b7eULL,0xc9d58241e8868cbfULL})deliverRunnerStage(name);

    m::Messages sender,receiver;
    const auto episode=sender.Publish(3,2000,move);move.episode=episode;
    Check(episode&&sender.Publish(3,2020,move)==episode,"unacknowledged heartbeats coalesce for the same guest action");
    sender.Send(guest,3,2080,sign,tx);receiver.Receive(packet,host,7,2090,verify);
    m::Move got{};Id when{};
    Check(receiver.Take(7,2090,got,&when)&&got.episode==episode&&got.serial==episode&&got.name==finisher&&when==2010,
        "the first signed finisher retains its guest episode and source age on the host");
    receiver.Send(host,7,2090,sign,tx);sender.Receive(packet,guest,3,2090,verify);
    Check(sender.Publish(3,2100,move)==episode,"a new observed heartbeat extends precisely the same episode");
    sender.Send(guest,3,2100,sign,tx);receiver.Receive(packet,host,7,2110,verify);
    Check(receiver.Take(7,2110,got)&&got.episode==episode&&got.serial>episode&&!got.ended,"a heartbeat is distinct from a second strike");
    receiver.Send(host,7,2110,sign,tx);sender.Receive(packet,guest,3,2110,verify);
    move.ended=true;sender.Publish(3,2112,move);sender.Send(guest,3,2112,sign,tx);receiver.Receive(packet,host,7,2112,verify);
    Check(receiver.Take(7,2112,got)&&got.episode==episode&&got.ended,"a fresh signed end revokes only the named pair");
    m::Messages forged,newReceiver;forged.Publish(3,2113,npc);forged.Send(guest,3,2113,sign,tx);newReceiver.Receive(packet,host,7,2113,verify);
    Check(!newReceiver.Take(7,2113,got),"a correctly signed guest still cannot originate an infected attack");

    m::Messages witnessedSender,witnessedReceiver;
    auto witnessed=move;witnessed.ended=false;witnessed.episode=0;witnessed.name=0x153;witnessed.witnessedPair=true;
    Check(!m::PairedAction(witnessed.name)&&witnessedSender.Publish(3,2114,witnessed),"an unlisted move witnessed on both real participants can be signed");
    witnessedSender.Send(guest,3,2114,sign,tx);witnessedReceiver.Receive(packet,host,7,2114,verify);
    Check(witnessedReceiver.Take(7,2114,got)&&got.witnessedPair&&m::PlaybackFor(true,got.npcAttacks,got.partnerTarget)==m::Playback::GuestPlayer,
        "witnessed guest pairs can authorize visual playback only");
    {
        m::Messages fromGuest,onHost; m::Move update{};
        auto owner=guest,other=host;
        owner.at=other.at=3000;
        auto action=witnessed;action.name=0xC8A90AA45C0DFCFCULL;action.hostId=58866;
        action.episode=fromGuest.Publish(3,3000,action);
        fromGuest.Send(owner,3,3000,sign,tx);
        const auto originalStart=packet;
        onHost.Receive(packet,other,7,3000,verify);
        m::Move first{};
        Check(onHost.Take(7,3000,first)&&first.episode==action.episode,"Jackson guest melee starts once");
        onHost.Send(other,7,3000,sign,tx);
        const auto delayedAck=packet;
        m::PhaseWindow window;
        const m::VisualPhase phase{7,first.episode,first.name,first.spawner,first.hostId,first.guestId,123,0x11100,0x22200,7,4,first.ordinal,true};
        Check(window.Observe(phase,3000),"host acquired the two Jackson participants");
        Id lastSerial=first.serial;
        for(Id tick=3100;tick<=3400;tick+=100){
            owner.at=other.at=tick;
            onHost.Receive(originalStart,other,7,tick,verify);
            Check(!onHost.Take(7,tick,update),"a duplicate datagram is never a fresh source observation");
            Check(fromGuest.Publish(3,tick,action)==first.episode,"ongoing guest melee retains its original episode");
            fromGuest.Send(owner,3,tick,sign,tx);onHost.Receive(packet,other,7,tick,verify);
            Check(onHost.Take(7,tick,update,&when)&&m::SameSignedMove(first,update)&&update.serial>lastSerial&&when==tick&&
                  window.Observe(phase,when),"fresh guest melee reaches the host while all return receipts are withheld");
            lastSerial=update.serial;
        }
        m::VisualPhase visible{};
        Check(window.Read(true,7,3401,visible)&&visible==phase,"a lost receipt does not release the victim during a continuing move");
        fromGuest.Receive(delayedAck,owner,3,3401,verify);
        auto end=action;end.ended=true;
        Check(fromGuest.Publish(3,3402,end)==first.episode&&!fromGuest.Publish(3,3403,action),
              "an ended move rejects a late continuation");
        fromGuest.Send(owner,3,3403,sign,tx);onHost.Receive(packet,other,7,3403,verify);
        Check(onHost.Take(7,3403,update)&&update.ended&&m::SameSignedMove(first,update)&&update.serial>lastSerial,
              "the host receives the signed end despite the stale acknowledgement");
        window.End(7,update.episode);
        Check(!window.Observe(phase,3404),"completed melee cannot be reopened by delayed playback");
    }
    {
        m::Messages fromHost,onGuest; m::Move update{};
        auto a=npc;auto b=npc;b.hostId++;b.guestId++;b.ordinal++;
        auto owner=host,other=guest;owner.at=other.at=4100;
        a.episode=fromHost.Publish(4,4100,a);fromHost.Send(owner,4,4100,sign,tx);
        onGuest.Receive(packet,other,8,4100,verify);Check(onGuest.Take(8,4100,update),"first NPC stage reached its guest");
        b.episode=fromHost.Publish(4,4110,b);
        Check(fromHost.Publish(4,4200,a)==a.episode,"a fresh NPC continuation keeps its original participants");
        fromHost.Send(owner,4,4200,sign,tx);onGuest.Receive(packet,other,8,4200,verify);
        Check(onGuest.Take(8,4200,update)&&update.episode==b.episode,"another enemy's stage retains its delivery order");
        onGuest.Send(other,8,4201,sign,tx);fromHost.Receive(packet,owner,4,4201,verify);
        fromHost.Send(owner,4,4202,sign,tx);onGuest.Receive(packet,other,8,4202,verify);
        Check(onGuest.Take(8,4202,update)&&update.episode==a.episode&&update.serial>b.episode,
              "replacing an unacknowledged stage does not erase an interleaved enemy action");
    }
    auto changed=got;changed.ended=true;changed.serial++;
    Check(m::SameSignedMove(got,changed),"heartbeats and end records have the same signed participant identity");
    changed.alignment++;Check(!m::SameSignedMove(got,changed),"a changed pose alignment cannot modify an admitted episode");
    changed=got;changed.hostId++;Check(!m::SameSignedMove(got,changed),"a changed host victim cannot inherit the episode");
    changed=got;changed.witnessedPair=false;Check(!m::SameSignedMove(got,changed),"the origin of participant evidence is fixed for the episode");
    changed=got;changed.npcAttacks=true;
    Check(!m::Authorized(true,changed)&&!m::Authorized(false,changed),"a player witness cannot be promoted to an NPC simulation grant");

    m::Messages timedSender,timedReceiver;
    auto timedMove=move;timedMove.ended=false;timedMove.episode=0;
    const auto timedEpisode=timedSender.Publish(3,2201,timedMove);
    auto timedHost=host,timedGuest=guest;timedHost.at=2202;timedGuest.at=2201;
    packet.clear();timedSender.Send(timedGuest,3,2200,sign,tx);
    Check(timedEpisode&&!packet.empty()&&timedReceiver.Receive(packet,timedHost,7,2202,verify)&&
          timedReceiver.Take(7,2201,got,&when)&&got.episode==timedEpisode&&when==2202,
          "signed moves cross opposite thread polls without expiry or unsigned age underflow");
    m::PhaseWindow interleaved;
    const m::VisualPhase live{7,timedEpisode,finisher,49,567,891,123,0x11100,0x22200,7,4,1,true};
    m::VisualPhase viewed{};
    Check(interleaved.Observe(live,1000)&&interleaved.Read(true,7,1001,viewed)&&interleaved.Observe(live,1030)&&
          interleaved.Read(true,7,1029,viewed)&&viewed==live&&interleaved.Read(true,7,1031,viewed)&&
          !interleaved.Read(true,7,1380,viewed),
          "the same move survives a newer script heartbeat during the worker pass and expires at its real deadline");

    m::PhaseWindow phases;
    m::VisualPhase phase{7,episode,finisher,49,567,891,123,0x11100,0x22200,7,4,1,true},out{};
    phases.Observe(phase,2000);
    Check(phases.MayOwn(phase.enemyActor)&&!phases.MayOwn(phase.playerActor)&&phases.Read(true,7,2349,out)&&out==phase&&!phases.Read(false,7,2001,out)&&!phases.Read(true,8,2001,out)&&
        !phases.Read(true,7,2350,out),"guest victim playback is bounded by signed room, side and fresh actor observation");
    phases.Observe(phase,2360);Check(!phases.MayOwn(phase.enemyActor)&&!phases.Read(true,7,2361,out),"a late heartbeat cannot revive a timed-out owner");
    ++phase.episode;phases.Observe(phase,2370);auto recycled=phase;++recycled.enemyGeneration;
    phases.Observe(recycled,2380);
    Check(!phases.Read(true,7,2381,out),"a replacement actor cannot inherit the preceding finisher");
    ++phase.episode;phases.Observe(phase,2390);phases.End(7,phase.episode-1);
    Check(phases.Read(true,7,2391,out),"an older action ending cannot stop the current pair");
    phases.End(7,phase.episode);phases.Observe(phase,2400);
    Check(!phases.Read(true,7,2401,out),"a duplicate observation cannot revive a completed episode");
    ++phase.episode;phases.Observe(phase,2500);phases.Observe(phase,2850);
    Check(!phases.Read(true,7,2851,out),"an expired same-episode heartbeat is refused even when no draw checked the timeout");
    ++phase.episode;phases.Observe(phase,2860);
    Check(phases.Read(true,7,2861,out)&&out==phase,"the following authenticated episode still acquires both owners");

    struct DamageScript {
        e::PlayerHealthChange measured;
        Id source{501},scratch{};int hp{40},debit{7},dealt{},queries{};bool live{true},recycle{};
        bool Faulted()const{return false;}
        Id Call(const encounter_start_pin::Target& pin,Id count,const Id* args){
            if(pin.rva==e::ep::PlayerHealthEntry.rva){scratch=0;++queries;return hp;}
            if(pin.rva==e::ep::ObjectLocator.rva){
                Check(count==1&&args&&*args==source,"damage resolves the identified local infected");
                scratch=0x120000;if(recycle)live=false;return scratch;
            }
            Check(pin.rva==e::ep::TakeDamageEntry.rva&&count==2&&args&&args[0]==scratch&&scratch&&args[1]==7,
                  "no native call may overwrite the script locator between lookup and hurt");
            ++dealt;hp-=debit;scratch=0;return 0;
        }
        bool Run(){
            return e::ConfirmPlayerDamage(*this,source,[&]{return live;},[&](Id frame){e::DamagePlayerFrom(*this,frame,7);},&measured);
        }
    } hit,blocked,stale;
    Check(hit.Run()&&hit.hp==33&&hit.dealt==1&&hit.queries==2&&hit.measured.before==40&&hit.measured.after==33,"a host hit has a real health delta on P2");
    blocked.debit=0;
    Check(!blocked.Run()&&blocked.hp==40&&blocked.dealt==1&&blocked.measured.after==-1,"a dodged or invulnerable player cannot be counted as damaged");
    stale.recycle=true;
    Check(!stale.Run()&&!stale.dealt,"a rebound attacker or target after locator lookup cannot hurt the replacement");
}
