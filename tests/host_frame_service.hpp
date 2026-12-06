#pragma once
namespace r193_tests {
namespace m=standalone::r97_melee;
namespace pd=standalone::player_dodge;
namespace hf=standalone::host_frame;

inline void Queue(){
    using namespace dodge_input_tests;
    Fixture f;NativeLease lease(f,true);
    auto host=lease.link,guest=host;host.host=true;guest.host=false;
    const Id scope=f.scope,base=host.at;
    Id now=base,wire{};
    m::Messages tx(m::Stream::PlayerDodges),rx(m::Stream::PlayerDodges);
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto tag){const auto mac=sign(bytes);return std::equal(tag.begin(),tag.end(),mac.begin(),mac.end());};
    const auto toOwner=[&](auto bytes){return tx.Receive(bytes,guest,scope,now,verify);};
    const auto toHost=[&](auto bytes){return rx.Receive(bytes,host,scope,now,verify);};
    tx.Send<m::PlayerCatalogue::IncludeInfectedLead>(guest,scope,now,sign,toHost,true);
    rx.Send<m::PlayerCatalogue::IncludeInfectedLead>(host,scope,now,sign,toOwner,true);
    m::Move stage{};
    stage.spawner=901;stage.hostId=902;stage.guestId=903;stage.name=710;
    stage.witnessedPair=true;stage.performers=m::NativePair{{710,40,31,1},{711,41,32,0}};
    const auto send=[&](Id senderAge=0){
        host.at=guest.at=now;
        const auto ep=tx.Publish(scope,now-senderAge,stage,&wire);
        Check(ep!=0,"owner published the signed sample");
        stage.episode=ep;
        tx.Send(guest,scope,now,sign,toHost);
        rx.Send(host,scope,now,sign,toOwner);
    };
    send();const auto opening=wire;
    for(unsigned i=1;i<=26;++i){
        stage.phase={710,710,i};now=base+i;send();
    }
    const auto newest=wire;
    stage.phase={710,710,27};stage.name=812;stage.performers->player.move=812;
    now=base+100;send(40);const auto transition=wire;
    const auto load=rx.IncomingLoad(scope);
    Check(load.depth==3&&load.peakIncoming==3&&load.oldest==base,"opening, compacted run and new edge retain separate entries");
    m::Move out{};Id at{};m::StageOrder first{};
    Check(rx.Take(scope,now,out,&at,&first)&&out.serial==opening&&at==base,"opening owns its original window");
    pd::Replay replay{host,scope,out};pd::Mirror mirror{};
    pd::ReceivedStage received{};pd::Waiting entry{};
    Check(pd::PrepareSignedStage(mirror,entry,replay,received),"opening order admitted");
    Check(rx.Take(scope,now,out,&at,&first)&&out.serial==newest&&first.phase.index==1&&out.phase.index==26&&at==base+1,
          "one newest hold sample retains the first receipt and phase");
    replay.move=out;
    entry={};entry.first=first;
    Check(pd::PrepareSignedStage(mirror,entry,replay,received),"all authenticated compacted predecessors are contiguous");
    Check(rx.Take(scope,base+600,out,&at,&first)&&out.serial==transition&&at==base+100&&!first.serial,
          "a distinct transition is still serviceable 500 ms after its own receipt");
    replay.move=out;
    entry={};
    Check(pd::PrepareSignedStage(mirror,entry,replay,received),"successor uses the newest compacted wire phase");
    Check(rx.wireAccepted==28&&tx.wireAcknowledged==28,"all compacted wires were acknowledged");
    stage.phase={710,812,28};now=base+700;send();
    Check(!rx.Take(scope,base+1201,out),"unserviced host stage expires at 501 ms");
    const auto stall=rx.IncomingLoad(scope);
    Check(!stall.depth&&stall.expiries==1&&stall.maxExpiredAge==501&&!rx.IncomingLoad(scope).expiries,
          "a drained queue retains pre-script expiry pressure for exactly one frame observation");
}

inline void FinisherReceipt(){
    namespace order=standalone::infected_finisher_order;
    m::Move stage{};stage.name=m::BackHeadStabFinisher;stage.episode=stage.serial=1;
    stage.spawner=200;stage.hostId=201;stage.guestId=202;stage.witnessedPair=true;
    stage.performers=m::NativePair{{stage.name,61,17,0},{stage.name,62,19,1}};
    nr_enemy::View row{};row.key={1,2,3,stage.spawner,stage.hostId,0};
    row.peerId=stage.guestId;row.paired=row.alive=row.peerKilled=true;
    const standalone::guest_combat::Actor actor{{0x1000,8},stage.hostId};
    order::Order fromWire,fromWait;
    fromWire.Receive(5,1000,stage,row,true,actor);
    stage.phase={stage.name,stage.name,1};++stage.serial;
    fromWait.Receive(5,1010,stage,row,true,actor);
    auto latest=stage;m::StageOrder first{};
    for(unsigned i=2;i<=7;++i){
        auto next=latest;++next.serial;next.phase.index=i;
        Check(m::MergeSamples(latest,first,1010,next,{},1010+i),"finisher continuations share the same signed order");
    }
    fromWire.Receive(5,1010,latest,row,true,actor,first);
    fromWait.Receive(5,1130,latest,row,true,actor,first);
    Check(fromWire.AllowsFinal(5,1140,latest,row,true,actor)&&fromWait.AllowsFinal(5,1140,latest,row,true,actor)&&
        !fromWait.AllowsFinal(5,1140,stage,row,true,actor),"both entry paths reserve the exact newest finisher wire");
    Check(fromWait.Holds(5,1759,row.key,row.peerId,actor)&&!fromWait.Holds(5,1760,row.key,row.peerId,actor),
          "a coalesced finisher retains its first reservation deadline");
    fromWire.Decided(5,1141,latest,false);
    auto newer=latest;++newer.serial;++newer.phase.index;
    fromWire.Receive(5,1142,newer,row,true,actor,first);
    Check(!fromWire.AllowsFinal(5,1143,newer,row,true,actor),"new samples cannot reopen a declined reservation");
}

inline void Boundaries(){
    m::Move a{};a.spawner=12;a.hostId=13;a.guestId=14;a.name=21;a.episode=3;a.serial=30;
    a.witnessedPair=true;a.phase={20,21,8};a.performers=m::NativePair{{21,41,51,1},{22,42,52,0}};
    auto next=a;++next.serial;++next.phase.index;
    const auto separate=[&](auto change){auto other=next;change(other);return !m::RedundantSample(a,other);};
    Check(m::RedundantSample(a,next)&&separate([](auto& x){++x.performers->player.generation;})&&
        separate([](auto& x){++x.performers->infected.generation;})&&separate([](auto& x){++x.performers->infected.move;})&&
        separate([](auto& x){++x.performers->player.clip;})&&separate([](auto& x){std::swap(x.performers->player.role,x.performers->infected.role);})&&
        separate([](auto& x){++x.episode;})&&separate([](auto& x){++x.guestId;})&&separate([](auto& x){++x.hostId;})&&
        separate([](auto& x){++x.phase.index;})&&separate([](auto& x){++x.phase.previous;})&&
        separate([](auto& x){++x.phase.root;})&&separate([](auto& x){x.ended=true;})&&separate([](auto& x){x.performers.reset();}),
        "only the same signed pair, generations and contiguous stage order can fold");
    pd::Waiting wait{a,100};
    Check(!pd::MergeWaiting(wait,next,{},601),"a later sample cannot renew a spent window");
    wait.submitted.returned.instance=77;
    Check(!pd::MergeWaiting(wait,next,{},200),"an outstanding allocation keeps its own readback");
    wait.submitted={};
    Check(pd::MergeWaiting(wait,next,{},200)&&wait.arrival==100&&wait.move.serial==31&&wait.first.serial==30,
        "samples arriving while script waits use the same compact rule");
    pd::Mirror play{5,3};play.last=a;play.confirmedPairSerial=a.serial;
    pd::Action player{71,21,{},81},enemy{72,22,{},82};play.accepted=player;play.confirmedPairEnemy=enemy;
    pd::Replay r{};r.link.host=true;r.scope=5;r.move=next;
    Check(pd::SameConfirmedAllocation(play,r,player,enemy),"both live observer generations match the last confirmed pair");
    auto recycled=enemy;++recycled.generation;
    Check(!pd::SameConfirmedAllocation(play,r,player,recycled),"a recycled local allocation is a distinct stage");
    ++r.move.performers->infected.generation;
    Check(!pd::SameConfirmedAllocation(play,r,player,enemy),"a new owner generation cannot borrow local playback");
    r.move=next;r.pair.defenderBody=1;
    Check(!pd::SameConfirmedAllocation(play,r,player,enemy),"a changed local body cannot borrow local playback");
    r.pair=play.pair;pd::Waiting h{next,100};unsigned reads{},starts{};
    const auto result=pd::PlaySignedStage(play,h,r,[&](const pd::Action&){
        ++reads;pd::StageSample sample{};sample.confirmedContinuation=true;sample.playing=sample.player=player;
        sample.enemy=enemy;sample.decision={pd::StageBranch::A,"confirmed pair"};return sample;
    },[&](pd::Action){++starts;return standalone::victim_roots::Submission{};},[]{return m::Id(160);},[](const auto&){});
    Check(result==pd::Result::AlreadyPlaying&&reads==1&&!starts&&play.last.serial==next.serial,
        "a verified running pair advances the cursor with one sample and zero native submissions");
}

inline void Frames(){
    hf::Journal journal;hf::Time now=100;
    const auto clock=[&]{return now;};
    hf::Active a{};a.row.frame=1;a.row.scope=1;
    auto busy=journal.Begin(a,clock);
    a.Switch(hf::Part::Queue,110);a.Switch(hf::Part::Reach,130);a.Switch(hf::Part::Queue,140);
    now=150;journal.Status(true,clock);now=160;journal.Finish(a,busy,clock);
    auto row=journal.Snapshot().rows[0];
    Check(row.service==60&&row.interval==60&&row.workerOverlap==10&&row.costs[unsigned(hf::Part::Reach)]==10&&
        row.costs[unsigned(hf::Part::Queue)]==40,"exclusive nested costs exclude concurrent worker serialization");
    a={};a.row.frame=2;a.row.scope=1;a.row.queueDepth=4;a.row.oldestAge=440;
    now=170;journal.Status(false,clock);now=640;busy=journal.Begin(a,clock);
    now=670;journal.Finish(a,busy,clock);
    row=journal.Snapshot().rows[0];
    Check(row.frame==2&&row.interval==510&&row.service==30&&row.workerOverlap==10&&row.oldestAge==440,
        "worker overlap across two frames and the preceding script gap survive");
    journal.Pause();now+=10000;
    for(unsigned i=1;i<=40;++i){
        a={};a.row.scope=2;a.row.frame=2+i;busy=journal.Begin(a,clock);now+=i;journal.Finish(a,busy,clock);
    }
    const auto worst=journal.Snapshot();
    Check(worst.frames==42&&worst.count==32&&worst.rows[0].interval==510&&worst.rows[1].interval==60&&
        worst.rows[2].interval==40&&worst.rows[31].interval==11,"32 worst intervals stay ordered across a pause");
}
inline void Run(){
    Queue();Boundaries();FinisherReceipt();Frames();
    std::puts("PASS r193 host frame costs and bound signed queue continuations");
}
}
