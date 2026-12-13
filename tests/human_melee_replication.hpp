#pragma once
#include "generic_stage_inputs.hpp"
#include <fstream>

namespace human_melee_replication_tests {
using namespace contact_frame_tests;

inline void NegotiateHumanPair(Id scope,Id now){
    auto host=r42_root_tests::Link(true,now),guest=r42_root_tests::Link(false,now);
    melee::Messages peer(true);
    auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    auto verify=[&](auto bytes,auto tag){const auto h=sign(bytes);return std::equal(tag.begin(),tag.end(),h.begin(),h.end());};
    auto toGuest=[&](auto bytes){return peer.Receive(bytes,guest,scope,now,verify);};
    auto toHost=[&](auto bytes){return melee::victimRoots.Receive(bytes,host,scope,now,verify);};
    melee::victimRoots.Send(host,scope,now,sign,toGuest,true,true,true,true,false,true,true,true,true,true);
    peer.Send(guest,scope,now,sign,toHost,true,true,true,true,false,true,true,true,true,true);
}

inline void DebitFinishers(){
    Fixture f;
    NativeLease lease(f,true);
    const auto body=Address(f.enemy);
    using standalone::enemy_animation::game;
    Put(body,game+0x2b9c020);
    constexpr Id scope=430, now=1000;
    NegotiateHumanPair(scope,now);
    vr::OpeningAction descriptor{};
    descriptor.definition=Address(f.definition);
    descriptor.actors[0]=f.replica.handle;
    descriptor.actors[1]=f.enemyHandle;
    const Id move=6488330324074730224ULL;
    f.definition[0]=move;
    Require(!standalone::r20_off_guard::Infected(body)&&!vr::ReadDescriptor(&descriptor,true).a,
        "old target and descriptor checks refused the recorded human finisher");
    struct Row { Id wire,episode,target;bool ended; };
    // Six class refusals in the archived host journal. Two are ENDs.
    for(const Row row : std::array<Row,6>{{
        {1,1,4597218835118132888ULL,false},{2,1,4597218835118132888ULL,true},
        {3,3,7818795254180099464ULL,false},{4,3,7818795254180099464ULL,true},
        {5,5,4597219934629761099ULL,false},{7,7,6756684057875337227ULL,false}}}){
        melee::Move m{};m.name=move;m.spawner=1;m.episode=row.episode;m.serial=row.wire;
        m.hostId=m.guestId=row.target;m.witnessedPair=true;m.ended=row.ended;
        Require(melee::ValidPlayerMelee(m)&&melee::DebitFinisher(m)&&pd::DebitFinisherTarget(body,true,scope),
            "signed human finisher reaches normal stage or END processing");
        if(!m.ended){
            const auto selected=vr::ReadDescriptor(&descriptor,true,m.name);
            Require(selected.name==m.name&&selected.a==f.actor&&selected.b==body,
                "stock selection names the signed move, attacker and human victim");
        }
    }
    Require(!pd::DebitFinisherTarget(body,false,scope)&&!pd::DebitFinisherTarget(body,true,scope+1)&&
        !pd::DebitFinisherTarget(0,true,scope)&&!vr::ReadDescriptor(&descriptor,true,move+1).a,
        "wrong seat, scope, missing body or different move refused");
    Put(body,std::uintptr_t{1});
    Require(!pd::DebitFinisherTarget(body,true,scope),"unclassified target refused");
    std::cout<<"PASS r430 human debit finisher replay: four openings and two ends pass the target check\n";
}

// Read signed role words, controller occupancy, owner agreement and the two body
// positions from the offline reader. Count admission separately from native starts.
inline void PairFrameArchive(const char* path){
    std::ifstream input(path);Require(input.good(),"human pair replay file");
    Fixture f;NativeLease lease(f,true);
    const auto enemy=Address(f.enemy),partner=f.actor,physical=Address(f.physical.object);
    constexpr Id scope=432,now=1000;
    NegotiateHumanPair(scope,now);
    unsigned call{},rows{},frames{},reachable{},before{};
    Id move{},playerClip{},enemyClip{},enemyMove{},generations{},playerAction{},enemyAction{},physicalAction{};
    float ownerMetres{},ownerDegrees{},relativeMetres{},relativeDegrees{};
    while(input>>call>>move>>playerClip>>enemyClip>>enemyMove>>generations>>playerAction>>enemyAction>>physicalAction
               >>ownerMetres>>ownerDegrees>>relativeMetres>>relativeDegrees){
        Frames bodies{};bodies.primary.rotation[3]=bodies.secondary.rotation[3]=1;
        for(auto* pose:{&bodies.primary,&bodies.secondary})for(auto& xyz:pose->position)input>>xyz;
        Require(bool(input),"complete archived body positions");
        melee::Move m{};m.name=move;m.witnessedPair=true;
        m.performers=melee::NativePair{{move,playerClip,static_cast<std::uint32_t>(generations),0},
            {enemyMove,enemyClip,static_cast<std::uint32_t>(generations>>32),1}};
        pd::StageSample s{};s.rolesVerified=true;s.decision.branch=pd::StageBranch::C;
        s.reads.copy={playerAction,0,0,true};s.reads.enemy={enemyAction,0,0,true};s.reads.local={physicalAction,0,0,true};
        standalone::paired_body::Correction c{};c.outcome="infected-side mismatch";c.ownerSourceUs=1;c.comparisonTickMs=1;
        c.ownerMetres=ownerMetres;c.ownerDegrees=ownerDegrees;
        const bool admitted=pd::HumanVictimFrame(m,s,c);
        SetPose(partner+0x100,bodies.primary);SetPose(enemy+0x100,bodies.secondary);
        std::optional<Frames> prepared;
        const bool inReach=frame::PrepareContactReach(partner,enemy,physical,nullptr,prepared);
        namespace body=standalone::paired_body;
        pd::Replay request{lease.link,scope,m};
        request.unified=request.opensPlacement=true;request.receivedAt=now;
        request.move.partnerRelative=body::Anchor{};
        request.move.serial=request.move.episode=1;
        request.pair.attackerBody=partner;request.pair.defenderBody=enemy;
        request.placement=&c;
        // Reconstruct the two measured error magnitudes. The old archive already
        // records that ContactMatches failed. No native selector is simulated.
        const auto preview=[&]{
            body::Plan plan{};plan.kind=body::Placement::InPlace;
            plan.before={ {bodies.primary.position[0],bodies.primary.position[1],bodies.primary.position[2],1},{0,0,0,1} };
            plan.infected={ {bodies.secondary.position[0],bodies.secondary.position[1],bodies.secondary.position[2],1},{0,0,0,1} };
            plan.target=plan.before;plan.target.position[0]+=relativeMetres;
            const float half=relativeDegrees*.00872664626f;
            plan.target.rotation={0,std::sin(half),0,std::cos(half)};
            c.outcome="infected-side mismatch";
            return plan;
        };
        const auto check=[&]{
            return pd::PreviewStage(request,{},s,now,preview,pd::StageReach).decision.branch==pd::StageBranch::C;
        };
        // Disable the negotiated route for the before decision, on the same fixture.
        Put(enemy,std::uintptr_t{1});before+=check();
        Put(enemy,standalone::enemy_animation::game+0x2b9c020);
        const bool ready=check();
        Require(ready==(admitted&&inReach),"archive reaches ordinary stock start only on eligible live pairs");
        if(ready&&!reachable){
            for(bool bothBound:{false,true}){
                pd::Mirror mirror{};pd::Waiting pending{};
                pending.arrival=now;pending.move=request.move;pending.link=request.link;
                pd::Action returned{701,move,{},7};
                unsigned submissions{},placements{};
                const auto inspect=[&](const pd::Action& active){
                    if(!active.instance)return pd::PreviewStage(request,mirror,s,now,preview,pd::StageReach);
                    // Stock can shift either root on start. Even a new placement proposal
                    // at readback must not reseat an attacker admitted in its owner's frame.
                    request.placementPlan.kind=body::Placement::Proposed;
                    request.placementPlan.ownerFrame=false;
                    auto post=s;
                    if(bothBound){post.decision.branch=pd::StageBranch::A;post.playing=post.player=post.enemy=active;}
                    return post;
                };
                const auto result=pd::PlaySignedStage(mirror,pending,request,inspect,
                    [&](const pd::Action&){++submissions;return pd::vr::Submission{returned,false};},
                    [&]{return now;},[](const auto&){},[&](auto&,const auto&){++placements;});
                Require(submissions==1&&!placements&&
                    (bothBound?mirror.lastSignedPlayback==request.move.serial:result==pd::Result::Wait),
                    "one signed stock submission, exact readback required, no later placement");
            }
        }
        std::cout<<"call "<<call<<" frame "<<admitted<<" receiptReach "<<inReach<<" ready "<<ready<<"\n";
        ++rows;frames+=admitted;reachable+=admitted&&inReach;
        if(admitted){
            auto busy=s;busy.physical.instance=1;
            Require(!pd::HumanVictimFrame(m,busy,c),"local action protected");
            busy=s;busy.enemy.instance=1;
            Require(!pd::HumanVictimFrame(m,busy,c),"victim controller protected");
            busy=s;busy.rolesVerified=false;
            Require(!pd::HumanVictimFrame(m,busy,c),"unverified bindings protected");
            auto reversed=m;reversed.performers->player.role=1;reversed.performers->infected.role=0;
            Require(!pd::HumanVictimFrame(reversed,s,c),"reversed roles protected");
            c.ownerSourceUs=0;Require(!pd::HumanVictimFrame(m,s,c),"missing owner sample protected");
        }
    }
    Require(rows&&input.eof()&&!before,"archived alignment failures reproduced with earlier rule");
    std::cout<<"PASS human victim frame replay: "<<frames<<"/"<<rows<<" pass frame gate, "<<reachable
             <<" also in reach at receipt\n";
}

inline void PlacementArchive(const char* path){
    namespace body=standalone::paired_body;
    std::ifstream input(path);
    Require(input.good(),"open human placement archive");
    Fixture f;NativeLease lease(f,true);
    constexpr Id scope=445;
    NegotiateHumanPair(scope,1000);
    const auto enemy=Address(f.enemy),partner=f.actor;
    Put(enemy,standalone::enemy_animation::game+0x2b9c020);
    Id move{},wire{},episode{},root{},previous{},playerClip{},humanClip{};
    unsigned phase{},playerGeneration{},humanGeneration{};
    unsigned rows{};
    while(input>>wire>>episode>>phase>>root>>previous>>move>>playerClip>>humanClip>>playerGeneration>>humanGeneration){
        std::array<nr_enemy::Pose,5> poses{};
        for(auto& p:poses){
            for(auto& x:p.position)input>>x;
            for(auto& x:p.rotation)input>>x;
            Require(input.good()&&nr_enemy::Valid(p),"five archive poses");
        }
        const auto bodyPose=[](const nr_enemy::Pose& p)->body::Pose{
            return {{p.position[0],p.position[1],p.position[2],1},p.rotation};
        };
        const Frames frames{poses[0],poses[1]};
        SetPose(partner+0x100,poses[3]);SetPose(enemy+0x100,poses[4]);
        auto view=r42_root_tests::View(true);
        pd::Replay r{};r.scope=scope;r.link=lease.link;r.link.host=true;r.unified=true;
        r.pair={view.key,view.peerId,f.proof.player,{f.enemyHandle,view.key.id},partner,enemy};
        auto& m=r.move;
        m=melee::ActionOf(view,r.link,move,false,false);m.witnessedPair=true;m.serial=wire;
        m.episode=episode;m.phase={root,previous,phase};
        m.performers=melee::NativePair{{move,playerClip,playerGeneration,0},{move,humanClip,humanGeneration,1}};
        m.partnerRelative=body::Anchor{};m.inputBasis=bodyPose(poses[2]);m.contactFrames=frames;
        Require(pd::SharedOwnerContact(r),"eligible human input frame");
        pd::StageSample sample{};
        const bool reachable=pd::MeasureStageReach(r,sample,nullptr);
        Require(m.contactFrames==frames&&!r.rebasedInputs,"original world inputs survive reach measurement");
        vr::OpeningAction selected{};selected.definition=Address(f.definition);f.definition[0]=move;
        selected.actors[0]=f.replica.handle;selected.actors[1]=f.enemyHandle;SetFrames(selected,{poses[3],poses[4]});
        r.selectedOpening=&selected;
        bool called=false;
        if(reachable){
            pd::StartContact(r,&selected,[]{return true;},[&](void* ptr){
                Require(ptr!=&selected&&frame::ReadContactInputs(reinterpret_cast<Id>(ptr))==frames,"both signed world frames reach the constructor");
                called=true;return Id{1};
            });
            Require(called&&r.usedContactFrames,"single verified constructor");
        }
        std::cout<<"wire "<<wire<<" forwarded "<<int(called)<<"\n";
        const auto leader=bodyPose(poses[3]),human=bodyPose(poses[2]),local=bodyPose(poses[4]);
        Require(!body::FollowerTarget(human,human,leader,leader,human,human),"aligned follower stays in place");
        auto stale=leader;stale.position[0]+=1;
        Require(!body::FollowerTarget(human,human,leader,stale,human,local),"a different leader cannot place a follower");
        auto displaced=human;displaced.position[0]+=.5f;
        auto drawnLeader=leader;drawnLeader.position[0]+=.05f;
        auto expected=human;expected.position[0]+=.05f;
        const auto target=body::FollowerTarget(human,human,leader,drawnLeader,human,displaced);
        Require(target&&standalone::pair_alignment::SamePlayerPose(*target,expected),"follower uses the measured leader and authored relation");
        Require(!body::FollowerTarget(human,displaced,leader,leader,human,displaced),"wrong owner alignment cannot place the follower");
        m.performers->player.role=1;
        Require(!pd::SharedOwnerContact(r),"other role order keeps its receiver");
        ++rows;
    }
    Require(rows&&input.eof(),"read every recorded human pair");
    std::cout<<"PASS signed human world frames and follower placement guards\n";
}
inline void Wire(){
    DebitFinishers();
    auto guest=r42_root_tests::Link(false,1000),host=r42_root_tests::Link(true,1000);
    constexpr Id scope=17;
    melee::Messages tx(true),rx(true);
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto tag){const auto h=sign(bytes);return std::equal(tag.begin(),tag.end(),h.begin(),h.end());};
    const auto toGuest=[&](auto bytes){return tx.Receive(bytes,guest,scope,1000,verify);};
    const auto toHost=[&](auto bytes){return rx.Receive(bytes,host,scope,1000,verify);};
    auto m=r42_root_tests::Move(false,0xde64531c4f1833fcULL);
    m.humanAttackerClip=12056387275357892621ULL;m.contactFrames=samples[0].frames;
    Require(!tx.Publish(scope,1000,m),"legacy peer cannot receive a human victim stage");
    rx.Send(host,scope,1000,sign,toGuest,true,true,true,true,false,true,true,true,true,true);
    tx.Send(guest,scope,1000,sign,toHost,true,true,true,true,false,true,true,true,true,true);
    Require(tx.SupportsHumanMelee(scope)&&rx.SupportsHumanMelee(scope),"both parties negotiated human melee");
    melee::Messages oldPeer(true);
    auto discard=[](auto){return true;};
    oldPeer.Send(guest,scope,1000,sign,discard,true,true,true,true,false,true,true,true,true,true);
    melee::Messages announcer(true);
    auto withoutPairCapability=[&](auto bytes){
        return bytes[6]==15||oldPeer.Receive(bytes,guest,scope,1000,verify);
    };
    announcer.Send(host,scope,1000,sign,withoutPairCapability,true,true,true,true,false,true,true,true,true,true);
    Require(oldPeer.SupportsHumanMelee(scope)&&!oldPeer.SupportsHumanPairs(scope),"old humans-only peer keeps the existing wire format");
    Require(tx.SupportsHumanPairs(scope)&&rx.SupportsHumanPairs(scope)&&!rx.SupportsHumanPairs(scope+1),
        "human two-performer playback requires negotiated capability in this encounter");
    auto opening=m;opening.contactFrames.reset();
    const vr::Action committed{27,m.name,{},6};
    Require(!vr::HumanOpeningFromContinuation(opening,committed,0,m.contactFrames)&&
            !vr::HumanOpeningFromContinuation(opening,committed,m.humanAttackerClip,{}),
        "victim-only or missing-input continuation cannot open an attack");
    Require(vr::HumanOpeningFromContinuation(opening,committed,m.humanAttackerClip,m.contactFrames)&&
            opening==m,"an independently verified continuation keeps both frames as a new opening");
    opening.episode=1;
    Require(!vr::HumanOpeningFromContinuation(opening,committed,m.humanAttackerClip,m.contactFrames),
        "an existing signed stage cannot be relabelled an opening");
    auto bad=m;bad.partnerTarget=true;Require(!tx.Publish(scope,1001,bad),"no remote physical target");
    bad=m;bad.contactFrames.reset();Require(!tx.Publish(scope,1001,bad),"no unsigned opening geometry");
    const auto transfer=[&](Id when){
        Require(tx.Publish(scope,when,m,&m.serial)!=0,"queue witnessed human stage");
        std::vector<std::uint8_t> packet;
        const auto save=[&](auto bytes){packet.assign(bytes.begin(),bytes.end());return true;};
        tx.Send(guest,scope,when,sign,save);
        Require(packet.size()>124&&packet[4]==7,"extended victim-root packet");
        auto broken=packet;broken.back()^=1;
        melee::Move got{},extra{};
        rx.Receive(broken,host,scope,when,verify);
        Require(!rx.Take(scope,when,got),"modified human stage rejected");
        rx.Receive(packet,host,scope,when,verify);rx.Receive(packet,host,scope,when,verify);
        Require(rx.Take(scope,when,got)&&!rx.Take(scope,when,extra),"human stage delivered once");
        if(!m.episode)m.episode=got.episode;
        Require(got==m,"phase, clip, life and both inputs round trip");
        rx.Send(host,scope,when,sign,toGuest);
    };
    transfer(1002);
    m.phase={m.name,m.name,1};++m.name;++m.humanAttackerClip;transfer(1003);
    m.ended=true;m.contactFrames.reset();transfer(1004);
    Fixture f;NativeLease lease(f,true);
    const auto enemy=Address(f.enemy),partner=f.actor;
    const auto view=r42_root_tests::View(true);
    const vr::Pair pair{view.key,view.peerId,{f.enemyHandle,view.key.id},f.proof.player,enemy,partner};
    vr::OpeningAction selected{};selected.definition=Address(f.definition);f.definition[0]=m.name;
    selected.actors[0]=f.enemyHandle;selected.actors[1]=f.replica.handle;
    auto local=samples[0].frames;local.primary.position[0]+=.2f;
    SetFrames(selected,local);SetPose(enemy+0x100,local.primary);SetPose(partner+0x100,local.secondary);
    m.ended=false;m.contactFrames=samples[0].frames;
    bool used=false;unsigned calls=0;
    Require(vr::StartWithRunnerFrames(m,pair,&selected,used,[&](void* arg){
        ++calls;Require(arg!=&selected&&frame::ReadContactInputs(reinterpret_cast<Id>(arg))==m.contactFrames,
            "signed human NPC receives the two original stock inputs");return Id{1};
    })&&used&&calls==1,"exactly one native constructor");
    selected.actors[1]=f.physical.handle;used=false;
    Require(!vr::StartWithRunnerFrames(m,pair,&selected,used,[&](void*){++calls;return Id{1};})&&calls==1&&!used,
        "human stage cannot use or fall back to the physical player");
    auto partnerPose=local.primary,humanPose=partnerPose;humanPose.position[0]+=4.f;
    SetPose(partner+0x100,partnerPose);SetPose(enemy+0x100,humanPose);
    SetFrames(selected,{humanPose,humanPose});const auto at=reinterpret_cast<Id>(&selected);
    Require(!frame::ReadContactFrames(at,partner,enemy)&&frame::ReadHumanContactFrames(at,partner,enemy),
            "a human parry can take both verified frame origins from its victim");
    SetFrames(selected,{partnerPose,humanPose});
    Require(!frame::ReadHumanContactFrames(at,partner,enemy),"a separated pair cannot supply mixed origins");
    humanPose.position[0]+=2.f;SetPose(enemy+0x100,humanPose);SetFrames(selected,{humanPose,humanPose});
    Require(!frame::ReadHumanContactFrames(at,partner,enemy),"distant selection cannot expand the placement bound");
    std::cout<<"PASS human victim-owned opening, phase and end use authenticated ordered clips and frames\n";
}

// Exercise the production constructor-input checks with closed-run poses.
// Each row supplies both owner descriptors, both host descriptors and both seats' role roots.
inline void Replay(const char* path,bool nativePairs=false,bool hostContact=false){
    std::ifstream file(path);Require(file.good(),"recorded input file available");
    Fixture f;NativeLease lease(f,true);
    const auto physical=Address(f.physical.object),enemy=Address(f.enemy),partner=f.actor;
    Id move{};unsigned phase{},rows{},applied{};
    while(file>>move>>phase){
        melee::NativePair pair{};
        if(nativePairs){
            pair.player.move=pair.infected.move=move;pair.infected.role=1;
            file>>pair.player.clip>>pair.player.generation>>pair.infected.clip>>pair.infected.generation;
            Require(melee::ValidPerformers(pair,move)&&!melee::PlayerMeleeName(move),"archived pair outside named contact catalogue");
        }
        std::array<nr_enemy::Pose,8> poses{};
        for(auto& p:poses){
            for(unsigned i=0;i<3;++i)file>>p.position[i];
            for(auto& q:p.rotation)file>>q;
            Require(file.good()&&nr_enemy::Valid(p),"complete valid recorded pose");
        }
        if(hostContact){
            constexpr Id scope=472;
            Put(enemy,standalone::enemy_animation::game+0x2b9c020);
            NegotiateHumanPair(scope,1000);
            Require(pd::HumanPlayerContact(enemy,scope,move,false),"catalogued host contact on a negotiated human");
            Require(!pd::HumanPlayerContact(enemy,scope+1,move,false),"wrong room cannot apply human contact");
            Require(!pd::HumanPlayerContact(enemy,scope,0,false),"unknown host move remains local");
        }
        Frames owner{poses[0],poses[1]},local{poses[2],poses[3]};
        vr::OpeningAction desc{};SetFrames(desc,local);
        SetPose(partner+0x100,poses[4]);SetPose(enemy+0x100,poses[5]);
        vr::OpeningAction original{};SetFrames(original,owner);
        const auto captured=frame::ReadHumanContactFrames(reinterpret_cast<Id>(&original),partner,enemy);
        const auto windup=frame::KnifeWindup(move)?frame::ReadWindup(reinterpret_cast<Id>(&original),partner,enemy):std::nullopt;
        SetPose(partner+0x100,poses[6]);SetPose(enemy+0x100,poses[7]);
        desc.definition=Address(f.definition);f.definition[0]=move;
        desc.actors[0]=f.replica.handle;desc.actors[1]=f.enemyHandle;
        const auto view=r42_root_tests::View(true);
        pd::Replay replay{};replay.move=melee::ActionOf(view,lease.link,move,false,false);
        replay.move.phase.index=phase;replay.move.witnessedPair=move!=melee::PlayerDodgeRoot;
        replay.move.contactFrames=captured;
        if(nativePairs){
            Require(captured.has_value()&&!melee::ValidContactFrames(replay.move),"both original frames require a performer witness");
            replay.move.performers=pair;
            Require(melee::ValidContactFrames(replay.move),"signed native pair admits both original frames");
            if(!phase){
                constexpr Id room=465,now=1000;
                auto host=r42_root_tests::Link(true,now),guest=r42_root_tests::Link(false,now);
                auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
                auto verify=[&](auto bytes,auto tag){const auto h=sign(bytes);return std::equal(tag.begin(),tag.end(),h.begin(),h.end());};
                for(bool modern:{false,true}){
                    melee::Messages sender(melee::Stream::PlayerDodges),receiver(melee::Stream::PlayerDodges);
                    auto toGuest=[&](auto bytes){return sender.Receive(bytes,guest,room,now,verify);};
                    auto toHost=[&](auto bytes){return receiver.Receive(bytes,host,room,now,verify);};
                    if(modern)receiver.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(host,room,now,sign,toGuest,true);
                    else receiver.Send<melee::PlayerCatalogue::IncludeNativePairs>(host,room,now,sign,toGuest,true);
                    sender.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(guest,room,now,sign,toHost,true);
                    Require(sender.SupportsPairedContact(room)==modern&&!sender.SupportsPairedContact(room+1),"signed extension is peer and room specific");
                    const auto sent=sender.Publish(room,now,replay.move);
                    Require(bool(sent)==modern,"unlisted world inputs require the negotiated peer");
                    if(modern){
                        sender.Send(guest,room,now+1,sign,toHost);
                        melee::Move got{};
                        Require(receiver.Take(room,now+1,got)&&got.name==move&&got.performers==replay.move.performers&&
                            got.contactFrames==captured,"both archived native tracks and world frames survive the authenticated wire");
                    }
                }
            }
            SetInfected(f);
            auto infectedReplay=replay;
            infectedReplay.pair={view.key,view.peerId,f.proof.player,{f.enemyHandle,view.key.id},partner,enemy};
            infectedReplay.link=lease.link;infectedReplay.link.host=true;
            infectedReplay.move.partnerRelative.emplace();
            infectedReplay.move.inputBasis=standalone::paired_body::Pose{{poses[5].position[0],poses[5].position[1],poses[5].position[2],1},poses[5].rotation};
            Require(pd::SharedOwnerContact(infectedReplay),"both verified infected tracks preserve owner-world inputs");
            pd::StageSample sample{};
            pd::MeasureStageReach(infectedReplay,sample,nullptr);
            Require(!infectedReplay.rebasedInputs&&infectedReplay.move.contactFrames==captured,"receiver retains both signed contact frames for infected");
            infectedReplay.move.performers->player.role=1;
            Require(!pd::SharedOwnerContact(infectedReplay),"enemy-led pair retains its own receiver");
            auto wrong=replay.move;wrong.performers->infected.clip=0;
            Require(!melee::ValidContactFrames(wrong),"missing target clip cannot authorize the new route");
        }
        replay.pair={view.key,view.peerId,f.proof.player,{f.enemyHandle,view.key.id},partner,enemy};
        replay.selectedOpening=&desc;
        const auto before=desc;
        bool placed=false;
        if(windup){
            replay.move.contactFrames.reset();replay.move.windupFrames=windup;
            vr::OpeningAction copy{};
            placed=pd::CopyWindupDescriptor(&desc,&desc,replay.move,replay.pair,physical,copy);
            if(placed){
                auto expected=desc;
                Require(frame::SetWindupOnCopy(reinterpret_cast<Id>(&expected),*windup,partner,enemy,physical)&&
                    !std::memcmp(&copy,&expected,sizeof(copy)),"windup uses the owner's two upright frames");
            }
        }else if(captured&&melee::ValidContactFrames(replay.move)){
            pd::StartContact(replay,&desc,[]{return true;},[&](void* actual){
                placed=actual!=&desc;
                if(placed)Require(frame::ReadContactInputs(reinterpret_cast<Id>(actual))==owner,"exact owner position and quaternion on both constructor inputs");
                return Id{1};
            });
            Require(replay.usedContactFrames==placed,"placement recorded for the accepted stock call");
        }
        auto bytes=std::as_writable_bytes(std::span{&desc,1});
        Require(!frame::PlaceContactFrames(bytes,owner,physical,enemy,physical),"physical player protected");
        Require(!std::memcmp(&before,&desc,sizeof(desc)),"the real observer selection is unchanged");
        ++rows;applied+=placed;
        std::cout<<"recorded "<<move<<" phase="<<phase<<" ownerReach="<<captured.has_value()<<" windup="<<windup.has_value()<<" placed="<<placed<<"\n";
    }
    Require(rows&&file.eof()&&(!(nativePairs||hostContact)||applied==rows),"read and place every supplied native pair");
    std::cout<<"PASS recorded player constructor inputs "<<applied<<"/"<<rows<<"\n";
}
}
