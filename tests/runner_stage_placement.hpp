#pragma once
#include "../src/swing_origin.hpp"
#include "stalker_chest.hpp"

namespace runner_stage_tests {
namespace melee=standalone::r97_melee;
namespace vr=standalone::victim_roots;
namespace by=standalone::bystander;
using vr::Id;

inline void SwingTransport(bool ownerHost,bool modern){
    using namespace runner_strike_frame_tests;
    nr_enemy::Link owner{11,22,3,4,1000,true,ownerHost,true},observer=owner;
    observer.host=!ownerHost;
    constexpr Id scope=311,now=1000;
    melee::Messages tx(true),rx(true);
    nr_enemy::Signer signer{ej::Digest{}};
    auto sign=[&](by::Bytes bytes){return signer.Mac(bytes);};
    auto verify=[&](by::Bytes bytes,by::Bytes tag){
        const auto mac=sign(bytes);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());
    };
    const auto toOwner=[&](by::Bytes bytes){return tx.Receive(bytes,owner,scope,now,verify);};
    const auto toObserver=[&](by::Bytes bytes){return rx.Receive(bytes,observer,scope,now,verify);};
    tx.Send(owner,scope,now,sign,toObserver,true,true,true,true,true,true,true,true,true,true,true,true);
    rx.Send(observer,scope,now,sign,toOwner,true,true,true,true,true,true,true,true,true,true,true,modern);
    Check(tx.SupportsRunnerStagePlacement(scope)==modern&&rx.SupportsRunnerStagePlacement(scope)==modern&&
          !tx.SupportsRunnerStagePlacement(scope+1),"runner origins require bilateral negotiation in the current encounter");
    nr_enemy::View view{};view.key={3,4,1,standalone::runner_swing::Spawner,7001,0};view.peerId=7002;
    const melee::SwingOrigin origin{{{-73.3488f,.16099f,147.55362f},{0,.5f,0,.8660254f}},101,202};
    auto move=melee::ActionOf(view,owner,windup,true,false);
    vr::SwingOriginTrack track{};vr::Pair pair{};pair.enemy=view.key;pair.peer=view.peerId;
    const auto stage=[&](Id tick){
        move.swingOrigin=origin;
        Check(tx.Publish(scope,tick,move)!=0,"the signed runner stage enters reliable delivery");
        std::vector<std::uint8_t> packet;
        auto save=[&](by::Bytes bytes){packet.assign(bytes.begin(),bytes.end());return true;};
        tx.Send(owner,scope,tick,sign,save);
        Check(packet.size()>40&&packet[4]==(modern?6:4),"mixed peers keep the negotiated runner format");
        auto corrupt=packet;corrupt.back()^=1;rx.Receive(corrupt,observer,scope,tick,verify);
        melee::Move got{},dup{};
        Check(!rx.Take(scope,tick,dup),"unauthenticated origin refused");
        rx.Receive(packet,observer,scope,tick,verify);rx.Receive(packet,observer,scope,tick,verify);
        Check(rx.Take(scope,tick,got)&&!rx.Take(scope,tick,dup)&&got.name==move.name&&got.phase==move.phase&&
              got.ended==move.ended&&got.runnerReaction==move.runnerReaction&&got.contactFrames==move.contactFrames&&
              got.swingOrigin==(modern?std::optional{origin}:std::nullopt),"opening, strike, reaction and end preserve their payload");
        if(modern){
            auto altered=got;
            if(got.serial>1){
                ++altered.swingOrigin->infectedGeneration;
                Check(!track.Accept(scope,altered,pair),"a recycled source generation cannot receive the next stage");
                auto changed=pair;++changed.defender.handle.generation;
                Check(!track.Accept(scope,got,changed),"a recycled observer generation cannot inherit the swing");
            }
            Check(track.Accept(scope,got,pair)&&!track.Accept(scope,got,pair),"only a new signed edge is eligible");
        }
        auto ack=[&](by::Bytes bytes){return tx.Receive(bytes,owner,scope,tick,verify);};
        rx.Send(observer,scope,tick,sign,ack);move.episode=got.episode;
    };
    move.contactFrames=Frames{runner,player};stage(now);
    move.phase={windup,windup,1};move.name=strike;stage(now+1);
    move.name=follow;move.phase={windup,strike,2};move.runnerReaction=reaction;
    move.contactFrames.reset();stage(now+2);
    move.ended=true;move.playedMs=180;stage(now+3);
    const nr_enemy::Pose local{{-71.98645f,.04038f,147.5082f},{0,0,0,1}};
    Check(vr::SwingPlacement(local,origin).has_value()&&!vr::SwingPlacement(origin.world,origin),
          "a separate world origin corrects the recorded swing gap and leaves an aligned root alone");
    auto distant=origin;distant.world.position[0]+=32.f;
    Check(!vr::SwingPlacement(local,distant),"out-of-range placement is refused");
}
inline void KnifeTransport(bool host,bool modern){
    const Id scope=380u+2u*static_cast<unsigned>(host)+static_cast<unsigned>(modern),now=1000;
    nr_enemy::Link owner{11,22,3,4,now,true,host,true},observer=owner;observer.host=!host;
    nr_enemy::Signer signer{ej::Digest{}};
    auto sign=[&](by::Bytes bytes){return signer.Mac(bytes);};
    auto verify=[&](by::Bytes bytes,by::Bytes tag){const auto m=sign(bytes);return std::equal(m.begin(),m.end(),tag.begin(),tag.end());};
    melee::Messages peer(true),tx(melee::Stream::PlayerDodges),rx(melee::Stream::PlayerDodges);
    auto offer=[&](by::Bytes bytes){return peer.Receive(bytes,observer,scope,now,verify);};
    auto peerOffer=[&](by::Bytes bytes){return melee::victimRoots.Receive(bytes,owner,scope,now,verify);};
    melee::victimRoots.Send(owner,scope,now,sign,offer,true,true,true,true,true,true,true,true,true,true,true,true);
    peer.Send(observer,scope,now,sign,peerOffer,true,true,true,true,true,true,true,true,true,true,true,modern);
    Check(melee::NegotiatedRunnerStage(scope)==modern,"the companion player channel observes this pair's scoped offer");
    auto ack=[&](by::Bytes bytes){return tx.Receive(bytes,owner,scope,now,verify);};
    auto capabilities=[&](by::Bytes bytes){return rx.Receive(bytes,observer,scope,now,verify);};
    tx.Send<melee::PlayerCatalogue::IncludeBodyPlacement>(owner,scope,now,sign,capabilities,true);
    rx.Send<melee::PlayerCatalogue::IncludeBodyPlacement>(observer,scope,now,sign,ack,true);
    melee::Move m{};m.hostId=61;m.guestId=62;m.witnessedPair=true;m.spawner=standalone::runner_swing::Spawner;
    m.name=nr_runner::Sid("fist-light-attack-left-1");
    if(!host)m.performers=melee::NativePair{{m.name,93,24,0},{m.name,97,25,1}};
    const melee::KnifeEdge edge{stalker_motion_chain_tests::Pose(4),stalker_motion_chain_tests::Pose(1),{15,27}};
    standalone::player_dodge::KnifeEdgeReceipt proof{};vr::Pair p{};p.peer=62;
    for(unsigned i=0;i<2;++i){
        m.ended=i!=0;m.playedMs=i?310:0;m.knifeEdge=edge;
        Check(tx.Publish(scope,now+i,m)!=0,"a bound physical strike edge enters the signed player stream");
        auto transmit=[&](by::Bytes bytes){return rx.Receive(bytes,observer,scope,now+i,verify);};
        tx.Send(owner,scope,now+i,sign,transmit);
        melee::Move got{};
        Check(rx.Take(scope,now+i,got)&&got.ended==m.ended&&got.knifeEdge==(modern?std::optional{edge}:std::nullopt),
              "both seat directions preserve the negotiated ordered roots at opening and END");
        if(modern){
            if(i){auto recycled=got;++recycled.knifeEdge->generations[1];Check(!proof.Admit(scope,recycled,p),"ignore recycled infected at release");}
            Check(proof.Admit(scope,got,p)&&!proof.Admit(scope,got,p),"a signed contact edge is placed at most once");
        }
        auto receipt=[&](by::Bytes bytes){return tx.Receive(bytes,owner,scope,now+i,verify);};
        rx.Send(observer,scope,now+i,sign,receipt);m.episode=got.episode;
    }
}
inline void Rebinding(){
    r244_tests::Recording r{};
    r.run=1;r.encounter=1;r.spawner=8410816843716098218ULL;r.host=r.guest=8419393087952807791ULL;
    r.root=8252344058067961991ULL;r.intro=r.finish=12635526609475279923ULL;
    r.playerClip=16426112201514256972ULL;r.enemyClip=13692394651236972289ULL;r.episode=3;r.wire=5;r.phase=2;
    r.playerActionGeneration=r.enemyActionGeneration=32172;r.arrival=378351906;r.decisionTick=378351921;
    r.partner={2390881404679526655ULL,18053,624103455872ULL,624103454080ULL};r.infected={r.host,27901,624105793920ULL,624105793920ULL};
    r.physical={5008278420455340480ULL,14406,624100862720ULL,624100862720ULL};
    const auto replay=[&](auto alter,bool expected){
        r244_tests::Case f(r);alter(f);const auto clock=f.pending.arrival;
        Check(f.Prepare()==expected&&f.pending.arrival==clock&&f.play.lastSignedPlayback==4,
              "runner receipt verifies the same allocation and retains the original deadline and predecessor");
    };
    replay([](auto&){},true);
    replay([](auto& f){++f.request.pair.attacker.handle.generation;},false);
    replay([](auto& f){f.time=f.pending.arrival+501;},false);
    replay([](auto& f){f.pending.nativeStartIssued=true;},false);
}
inline by::Pose ReadPose(std::istream& in){
    by::Pose p{};p.position[3]=1.f;
    for(unsigned i=0;i<3;++i)in>>p.position[i];
    for(auto& q:p.rotation)in>>q;
    return p;
}
// Input contains independent source locators and the observer's starting pose.
// The scored owner rig stays outside this program and is joined by the caller.
inline void RebindArchive(const char* input,const char* output){
    std::ifstream in(input);std::ofstream out(output);
    Check(in&&out,"open signed predecessor replays");
    r244_tests::Recording r{};
    while(in>>r.run>>r.encounter>>r.spawner>>r.occurrence>>r.host>>r.guest>>r.root>>r.intro>>r.finish
          >>r.playerClip>>r.enemyClip>>r.playerActionGeneration>>r.enemyActionGeneration>>r.arrival>>r.decisionTick>>r.episode>>r.wire>>r.phase){
        for(auto* b:{&r.partner,&r.infected,&r.physical})in>>b->id>>b->generation>>b->before>>b->after;
        Check(in.good(),"complete ordered body receipt");
        r244_tests::Case f(r);
        const bool admitted=f.Prepare();
        out<<r.episode<<' '<<r.wire<<' '<<admitted<<' '<<f.lookups<<' '<<f.play.lastSignedPlayback<<' '<<f.pending.arrival<<std::endl;
    }
    Check(in.eof()&&out.good(),"replayed original signed predecessor receipts");
}
inline void Order(const char* input,const char* output){
    std::ifstream in(input);std::ofstream out(output);
    Check(in&&out,"open runner stage order replay");
    unsigned row{},ended{};melee::Move prior{},next{};
    while(in>>row>>next.spawner>>next.ordinal>>next.hostId>>next.guestId>>next.episode>>next.serial
          >>next.name>>next.phase.root>>next.phase.previous>>next.phase.index>>ended){
        next.witnessedPair=true;next.ended=ended!=0;
        const bool same=prior.episode==next.episode&&prior.hostId==next.hostId&&prior.guestId==next.guestId&&
                        prior.spawner==next.spawner&&prior.ordinal==next.ordinal&&prior.serial<next.serial;
        const bool ordered=same&&(next.ended?
              prior.name==next.name&&prior.phase==next.phase&&melee::SameVictimEpisode(prior,next):
              standalone::player_dodge::SignedSuccessor(prior,next));
        out<<row<<' '<<next.serial<<' '<<ordered<<std::endl;
        prior=next;
    }
    Check(in.eof()&&out.good(),"complete signed successor and END replay");
}
inline void Gates(const char* input,const char* output){
    std::ifstream in(input);std::ofstream out(output);
    Check(in&&out,"open archived signed stage decisions");
    unsigned row{},issuer{},channel{},ended{},index{},role{};
    Id recipe{},wire{},episode{},name{},root{},previous{},playerClip{},enemyClip{},enemyMove{};
    std::uint64_t generations{},reaction{};
    while(in>>row>>issuer>>channel>>recipe>>wire>>episode>>index>>ended>>name>>root>>previous
          >>playerClip>>enemyClip>>enemyMove>>generations>>role>>reaction){
        melee::Move m{};m.serial=wire;m.episode=episode;m.spawner=recipe;m.hostId=1;m.guestId=2;
        m.ended=ended!=0;m.name=name;m.phase={index?root:0,previous,index};
        m.npcAttacks=!channel;m.witnessedPair=channel!=0;m.runnerReaction=reaction;
        if(playerClip&&enemyClip&&channel){
            const auto first=static_cast<std::uint32_t>(generations),second=static_cast<std::uint32_t>(generations>>32);
            m.performers=melee::NativePair{{name,playerClip,first,static_cast<std::uint8_t>(role)},
                {enemyMove,enemyClip,second,static_cast<std::uint8_t>(1-role)}};
        }
        const bool terminal=standalone::terminal_tracks::Matches({playerClip,enemyClip});
        const bool knife=channel&&standalone::player_dodge::RunnerKnifeStage(m);
        const bool ordered=knife&&!m.ended&&m.performers&&by::ChainRoles(m,*m.performers);
        out<<row<<' '<<bool(!channel&&melee::TimedRunnerSwing(m))<<' '<<bool(channel&&standalone::player_dodge::RunnerKnifeEdge(m))
           <<' '<<ordered<<' '<<terminal<<std::endl;
    }
    Check(in.eof()&&out.good(),"complete signed stage classifications");
}
inline void Replay(const char* input,const char* output){
    std::ifstream in(input);std::ofstream out(output);
    Check(in&&out,"open runner archive replay input and output");
    out.precision(9);
    unsigned id{},role{};char mode{};float phase{},local{},seconds{};
    while(in>>id>>mode>>role>>phase>>local>>seconds){
        const auto measured=ReadPose(in),shown=ReadPose(in);
        Check(in.good()&&role<2&&(mode=='S'||mode=='I'||mode=='K'||mode=='T'),"valid runner landmark");
        std::optional<by::Pose> predicted;
        if(mode=='S'||mode=='K'){
            unsigned mask{};
            if(mode=='K'){
                mask=vr::KnifeComponents(measured,ReadPose(in),role);
                Check(mask==static_cast<unsigned>(phase),"archived role component qualification matches the native decision");
            }
            const auto target=mode=='K'?vr::KnifeTarget(measured,shown,role,mask):measured;
            nr_enemy::Pose a{},b{};
            for(unsigned i=0;i<3;++i){a.position[i]=shown.position[i];b.position[i]=target.position[i];}
            a.rotation=shown.rotation;b.rotation=target.rotation;
            predicted=vr::SwingPlacement(a,{b,1,1});
        }else if(mode=='T'){
            // At equal owner and observer layer phases the two authored model transforms
            // are identical. The production terminal calculation cancels this common pose.
            const auto common=ReadPose(in);by::Pose target{};
            Check(by::RoleCalibration{measured,common,1}.At(common,target),"signed terminal calibration at a common phase");
            predicted=target;
        }else{
            by::MeasuredTerminal sample{};sample.world[role]=measured;sample.phase[role]=phase;sample.wire=sample.render=1;
            predicted=by::ImpactRoleTarget(sample,role,local,seconds,[](float,by::Pose&){return false;});
            standalone::r97_roots::Pose offset{};
            if(predicted&&(!standalone::pair_alignment::Relative(shown,*predicted,offset)||!standalone::pair_alignment::Valid(offset)||
               standalone::pair_alignment::SamePlayerPose(shown,*predicted,.0144f,.99862953f)))predicted.reset();
        }
        out<<id<<' '<<bool(predicted);
        const auto& p=predicted?*predicted:shown;
        for(unsigned i=0;i<3;++i)out<<' '<<p.position[i];
        for(float q:p.rotation)out<<' '<<q;
        out<<'\n';
    }
    Check(in.eof()&&out.good(),"complete runner archive replay");
}
inline void Run(){
    ArchivedArchetypes();
    for(bool host:{false,true})for(bool modern:{false,true})SwingTransport(host,modern);
    for(bool host:{false,true})for(bool modern:{false,true})KnifeTransport(host,modern);
    Rebinding();
    melee::Move dodge{};dodge.spawner=standalone::runner_swing::Spawner;dodge.witnessedPair=true;
    dodge.hostId=3;dodge.guestId=4;dodge.name=nr_runner::Sid("player-contextual-dodge-back-downward-left-d");
    dodge.knifeEdge=melee::KnifeEdge{stalker_motion_chain_tests::Pose(),stalker_motion_chain_tests::Pose(1),{31,41},12};
    Check(standalone::player_dodge::RunnerKnifeEdge(dodge)&&melee::ValidKnifePayload(dodge),
          "a single-role dodge may carry only the selected live runner's geometry");
    dodge.knifeEdge->components=15;
    Check(!melee::ValidKnifePayload(dodge),"a dodge cannot carry a remote player correction");
    dodge.ended=true;Check(!standalone::player_dodge::RunnerKnifeEdge(dodge),"a completed contextual dodge cannot move the infected");
    melee::Move enemyLed{};enemyLed.spawner=standalone::runner_swing::Spawner;enemyLed.hostId=61;enemyLed.guestId=62;
    enemyLed.name=nr_runner::Sid("fist-light-attack-left-1");enemyLed.witnessedPair=true;
    enemyLed.performers=melee::NativePair{{enemyLed.name,93,24,1},{enemyLed.name,97,25,0}};
    Check(!standalone::player_dodge::RunnerKnifeStage(enemyLed),"the infected-led player stream cannot move a runner grab");
    enemyLed.performers->player.role=0;enemyLed.performers->infected.role=1;
    const auto clips=standalone::terminal_tracks::pairs[0];
    enemyLed.performers->player.clip=clips[0];enemyLed.performers->infected.clip=clips[1];
    Check(!standalone::player_dodge::RunnerKnifeStage(enemyLed),"terminal role clips keep the finisher presenter");
    auto pose=[](float x){return by::Pose{{x,0,0,1},{0,0,0,1}};};
    const by::MeasuredTerminal owner{{pose(4),pose(7)},{.2f,.7f},71,83};
    const auto curve=[&](float phase,by::Pose& p){p=pose(2.f*phase);return true;};
    const auto mask=vr::KnifeComponents(pose(4),pose(3.37f),0)|vr::KnifeComponents(pose(7),pose(7),1);
    Check(mask==14&&vr::KnifeTarget(pose(4),pose(3.37f),0,mask).position==pose(3.37f).position,
          "a body which leads the rig by 63 cm can supply only its matching facing");
    const auto target=by::ImpactRoleTarget(owner,1,.75f,1.f,curve);
    Check(target&&std::abs(target->position[0]-7.1f)<.0001f&&
          by::ImpactRoleTarget(owner,0,.2f,1.f,curve)->position[0]==4.f&&
          !by::ImpactRoleTarget(owner,0,.7f,1.f,curve)&&
          !by::ImpactRoleTarget(owner,0,-1.f,1.f,curve),"distinct measured roles use their own native layer and bounded authored motion");
    std::puts("PASS r311 bilateral signed runner swing origins, ordered knife rebind and phase-correct measured impact roles");
}
}
