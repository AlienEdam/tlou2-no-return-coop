#pragma once
namespace r197_tests {
namespace body=standalone::paired_body;
namespace pd=standalone::player_dodge;
namespace melee=standalone::r97_melee;
namespace rule=standalone::signed_stage;
using body::Pose;
using Bytes=std::vector<std::uint8_t>;

inline melee::Move Stage(bool infectedFirst){
    melee::Move m{};
    m.spawner=901;m.hostId=902;m.guestId=903;m.name=710;m.witnessedPair=true;
    m.performers=melee::NativePair{{710,40,31,static_cast<std::uint8_t>(infectedFirst)},
                                  {711,41,32,static_cast<std::uint8_t>(!infectedFirst)}};
    m.partnerRelative=body::Anchor{{{.6f,.17f,.2f,1},{.70710678f,0,0,.70710678f}},0,63,79};
    return m;
}
inline Bytes Wire(bool currentGuest,bool currentHost,bool infectedFirst,bool withInput=false){
    using Catalogue=melee::PlayerCatalogue;
    const std::uint64_t scope=9,now=1000;
    nr_enemy::Link guest{71,73,3,9,now,true,false,true};
    auto host=guest;host.host=true;
    melee::Messages tx(melee::Stream::PlayerDodges),rx(melee::Stream::PlayerDodges);
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto tag){const auto mac=sign(bytes);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
    const auto offer=[&](auto bytes){return tx.Receive(bytes,guest,scope,now,verify);};
    const auto confirm=[&](auto bytes){return rx.Receive(bytes,host,scope,now,verify);};
    if(currentHost)rx.Send<Catalogue::IncludeBodyPlacement>(host,scope,now,sign,offer,true);
    else rx.Send<Catalogue::IncludeInfectedLead>(host,scope,now,sign,offer,true);
    ::Check(!tx.SupportsBodyPlacement(scope),"a one-sided advertisement cannot authorize placement");
    if(currentGuest)tx.Send<Catalogue::IncludeBodyPlacement>(guest,scope,now,sign,confirm,true);
    else tx.Send<Catalogue::IncludeInfectedLead>(guest,scope,now,sign,confirm,true);
    const bool modern=currentGuest&&currentHost;
    ::Check(tx.SupportsBodyPlacement(scope)==modern&&rx.SupportsBodyPlacement(scope)==modern,"capability 14 is bilateral");
    auto stage=Stage(infectedFirst);
    if(withInput){
        stage.startFrame=standalone::infected_melee_frame::Frame{{10.25f,2,-3},.5f};
        stage.inputBasis=Pose{{10,2,-3,1},{0,0,0,1}};
    }
    ::Check(tx.Publish(scope,now,stage)==1,"publish the first signed pair");
    Bytes packet;
    const auto save=[&](auto bytes){packet.assign(bytes.begin(),bytes.end());return true;};
    tx.Send(guest,scope,now,sign,save);
    const auto inputBytes=withInput?(modern?44u:16u):0u;
    ::Check(packet.size()==166+inputBytes+(modern?body::WireBytes:0)&&packet.at(4)==(modern?7:6),"exact signed wire shape");
    melee::Move got{};
    if(modern){
        auto bad=packet;bad.back()^=1;confirm(bad);
        ::Check(!rx.Take(scope,now,got),"unsigned body placement rejected");
        const auto malformed=[&](Bytes bytes){
            bytes.resize(bytes.size()-32);
            const auto mac=sign(std::span<const std::uint8_t>(bytes));
            bytes.insert(bytes.end(),mac.begin(),mac.end());confirm(bytes);
            ::Check(!rx.Take(scope,now,got),"invalid authenticated body placement rejected");
        };
        bad=packet;bad[134]=1;malformed(bad); // An opening cannot claim a future first phase.
        bad=packet;std::fill_n(bad.begin()+138,4,std::uint8_t{});malformed(bad);
        bad=packet;const auto nan=std::numeric_limits<float>::quiet_NaN();
        std::memcpy(bad.data()+146,&nan,sizeof(nan));malformed(bad);
        bad=packet;std::fill_n(bad.begin()+158,16,std::uint8_t{});malformed(bad);
        bad=packet;bad.erase(bad.begin()+146);malformed(bad);
        bad=packet;bad[51]|=2;malformed(bad); // END cannot place a body.
        if(withInput){bad=packet;std::fill_n(bad.begin()+194,16,std::uint8_t{});malformed(bad);}
        ::Check(tx.Receive(packet,guest,scope,now,verify)&&!tx.Take(scope,now,got),"guest cannot consume a placement");
        melee::Messages unnegotiated(melee::Stream::PlayerDodges);
        unnegotiated.Receive(packet,host,scope,now,verify);
        ::Check(!unnegotiated.Take(scope,now,got),"valid placement cannot cross an unnegotiated session");
    }
    confirm(packet);confirm(packet);
    ::Check(rx.Take(scope,now,got)&&got.performers==stage.performers&&
        got.partnerRelative==(modern?stage.partnerRelative:std::nullopt)&&got.startFrame==stage.startFrame&&
        got.inputBasis==(modern?stage.inputBasis:std::nullopt),"signed order, body and optional stock input basis survive receive");
    ::Check(!rx.Take(scope,now,got),"network retries produce one stage");
    if(!modern&&!withInput){
        // HMAC-SHA256 of the r196 NRD1 v6 layout, independently encoded with
        // Python struct.pack and the fixture key for these two role orders.
        constexpr char hex[]="0123456789abcdef";
        std::string tag;
        for(auto it=packet.end()-32;it!=packet.end();++it){
            tag.push_back(hex[*it>>4]);tag.push_back(hex[*it&15]);
        }
        ::Check(tag==(infectedFirst?"ea32535da8dbcd037c7472a4c2eefba537630d51193119ab23e495c0bc26bff7":
                                  "ba320428a53d9fd2b3da4286ba680e2bfd56aaeff9a5013f3632f09d07caf5e1"),"matches independently encoded r196 packet");
    }
    return packet;
}
inline void Placement(bool infectedFirst){
    namespace fixture=contact_frame_tests;
    fixture::Fixture f;fixture::NativeLease lease(f,true);
    const auto ownerEnemy=Pose{{10,2,-3,1},{.5f,.5f,.5f,.5f}};
    const auto ownerPlayer=Pose{{10.2f,2.6f,-2.83f,1},{.70710678f,.70710678f,0,0}};
    auto stage=Stage(infectedFirst);
    const auto ownerRead=[&](std::uintptr_t at,Pose& result){result=at==1?ownerPlayer:ownerEnemy;return at==1||at==2;};
    auto relative=body::Measure(1,2,ownerRead,[]{return true;});
    ::Check(relative&&standalone::pair_alignment::SamePlayerPose(*relative,stage.partnerRelative->relative),"invert the owner's full physical infected transform");
    unsigned proofs{};
    ::Check(!body::Measure(1,2,ownerRead,[&]{return ++proofs==1;}),"lost owner binding during capture");
    unsigned reads{};
    ::Check(!body::Measure(1,2,[&](auto at,Pose& pose){ownerRead(at,pose);if(++reads==3)pose.position[0]+=1;return true;},
        []{return true;}),"moving body cannot mix two physical samples");
    stage.partnerRelative->relative=*relative;stage.serial=stage.episode=4;
    const auto copy=f.actor,infected=fixture::Address(f.enemy),physical=fixture::Address(f.physical.object);
    Pose anchor{{100,17,-77,1},{0,1,0,0}},p1{{96,17,-78,1},{0,0,0,1}};
    const Pose target{{99.4f,17.17f,-77.2f,1},{0,.70710678f,-.70710678f,0}};
    Pose partner{{103.54f,17,-77,1},standalone::player_math::Multiply(target.rotation,{0,.98480775f,0,.17364818f})};
    const auto put=[](std::uintptr_t at,const Pose& pose){
        fixture::SetPose(at+0x100,{{pose.position[0],pose.position[1],pose.position[2]},pose.rotation});
    };
    put(physical,p1);put(infected,anchor);put(copy,partner);
    const auto snapshot=[](auto at){
        std::array<std::byte,0x50> result{};std::memcpy(result.data(),reinterpret_cast<void*>(at+0x100),result.size());return result;
    };
    const auto p1Before=snapshot(physical),enemyBefore=snapshot(infected);
    pd::Replay r{lease.link,9,stage};r.receivedAt=1000;r.unified=true;r.opensPlacement=true;
    r.pair.attackerBody=copy;r.pair.defenderBody=infected;
    rule::Trace trace{};r.placement=&trace.placement;
    const auto read=[&](std::uintptr_t at,Pose& result){
        if(at==copy)result=partner;else if(at==infected)result=anchor;else return false;
        return true;
    };
    unsigned writes{},reachChecks{};
    const auto setCopy=[&](const Pose& desired,const auto& admitted,bool& issued){
        if(!admitted())return false;
        issued=true;++writes;partner=desired;put(copy,partner);return true;
    };
    bool current=true;
    const auto commit=[&]{
        return body::Align(*r.placement,r.move.partnerRelative->relative,physical,copy,infected,read,setCopy,[&]{return current;});
    };
    const auto reach=[&](pd::Replay& request,pd::StageSample& s,const Pose* proposed){
        ++reachChecks;return pd::StageReach(request,s,proposed);
    };
    const auto preview=[&]{
        body::Plan plan;
        if(current&&standalone::pair_alignment::Compose(anchor,r.move.partnerRelative->relative,plan.target)){
            plan.before=partner;plan.infected=anchor;plan.kind=body::Placement::Proposed;
        }
        return plan;
    };
    const auto inspect=[&](const pd::Mirror& previous,pd::StageSample sample,std::uint64_t now){
        return pd::PreviewStage(r,previous,sample,now,preview,reach);
    };
    pd::StageSample sample{};sample.rolesVerified=true;sample.decision={rule::Branch::C,"verified clear pair"};
    pd::StageSample old{};::Check(!pd::StageReach(r,old)&&std::abs(old.reach.horizontal-3.54f)<.001f,"r192-width approach fails the existing reach check");
    pd::Mirror play{};
    auto blocked=sample;blocked.decision={rule::Branch::Preserve,"physical fight"};inspect(play,blocked,1000);
    blocked=sample;blocked.rolesVerified=false;inspect(play,blocked,1000);
    inspect(play,sample,1501);
    current=false;inspect(play,sample,1100);current=true;
    ::Check(!writes&&!reachChecks&&!body::Align(trace.placement,*relative,copy,copy,infected,read,setCopy,[]{return true;})&&
        !body::Align(trace.placement,*relative,physical,infected,infected,read,setCopy,[]{return true;}),"P1, unreadable, expired, rebound and aliased cases cannot place");
    const auto aligned=inspect(play,sample,1500);
    ::Check(!writes&&reachChecks==1&&commit()&&writes==1&&aligned.decision.branch==rule::Branch::C&&aligned.reach.horizontal<.64f&&
        standalone::pair_alignment::SamePlayerPose(partner,target),"reach uses the composed copy on the last admissible tick");
    ::Check(std::abs(trace.placement.metres-std::hypot(4.14f,.17f,.2f))<.001f&&std::abs(trace.placement.degrees-160.f)<.01f,
        "journal measures actual translation and shortest three-dimensional rotation");
    rule::History history;history.Put(r.link,r.move,1000,1500,trace,"started","fixture");
    const auto json=history.Json();
    ::Check(json.find("\"partnerBodyPlacement\":{\"outcome\":\"applied\"")!=json.npos&&json.find("\"correctionDegrees\":")!=json.npos,
        "per-stage correction reaches status");
    inspect(play,sample,1500);
    ::Check(writes==1,"readback and reentrant checks cannot repeat a setter");
    play.scope=r.scope;play.episode=stage.episode;play.pair=r.pair;play.last=stage;play.confirmedPairSerial=stage.serial;
    play.accepted={301,710,{},9};play.confirmedPairEnemy={302,711,{},10};
    ++r.move.serial;r.move.phase={710,710,1};++r.move.performers->player.generation;++r.move.performers->infected.generation;
    r.opensPlacement=false;
    trace={};sample.decision.branch=rule::Branch::A;
    auto noOpening=inspect(pd::Mirror{},sample,1200);
    ::Check(noOpening.decision.branch==rule::Branch::Wait&&writes==1,
        "repeat cannot move or start the copy while its original placement is still pending");
    sample.confirmedContinuation=pd::SameConfirmedAllocation(play,r,play.accepted,play.confirmedPairEnemy);
    auto repeated=inspect(play,sample,1200);
    ::Check(repeated.decision.branch==rule::Branch::A&&writes==1&&std::string_view(trace.placement.outcome)=="retained-native-attachment",
        "verified repeat retains both exact observer allocations after an owner lineage step");
    auto recycled=play.confirmedPairEnemy;++recycled.generation;
    sample.confirmedContinuation=pd::SameConfirmedAllocation(play,r,play.accepted,recycled);
    repeated=inspect(play,sample,1201);
    ::Check(!sample.confirmedContinuation&&repeated.decision.branch==rule::Branch::Wait&&writes==1,"lost native attachment never restarts a repeated root");
    ++r.move.partnerRelative->infectedBodyGeneration;
    pd::Waiting pending{};pd::ReceivedStage received{r.scope,stage,r.pair};
    ::Check(!pd::PrepareSignedStage(play,pending,r,received),"owner generation substitution refused before placement");
    --r.move.partnerRelative->infectedBodyGeneration;r.move.name=r.move.performers->player.move=712;
    r.move.partnerRelative->firstPhase=1;r.move.partnerRelative->relative.position[0]+=.2f;
    ::Check(pd::PrepareSignedStage(play,pending,r,received),"verified transition has a new body sample");
    r.opensPlacement=pending.opensPlacement;
    sample.decision.branch=rule::Branch::B;inspect(play,sample,1202);
    ::Check(writes==1&&commit()&&writes==2&&snapshot(physical)==p1Before&&snapshot(infected)==enemyBefore,
        "new stage aligns only the local partner and leaves both other native body frames byte-identical");
    body::Correction partial{};unsigned issuedCalls{};
    const auto interrupted=[&](const Pose& desired,const auto& admitted,bool& issued){
        if(!admitted())return false;
        ++issuedCalls;issued=true;partner=desired;return false;
    };
    for(unsigned retry=0;retry<2;++retry)
        ::Check(!body::Align(partial,*relative,physical,copy,infected,read,interrupted,[]{return true;}),
            "incomplete native setter cannot claim a confirmed placement");
    ::Check(issuedCalls==1&&partial.metres>.19f,"partial write is measured and never issued twice");
}
inline void LateProof(){
    pd::Replay r{};r.scope=9;r.link.host=r.unified=true;r.move=Stage(false);
    r.move.episode=4;r.move.serial=5;r.move.phase={710,710,1};
    r.move.partnerRelative->firstPhase=1;r.move.partnerRelative->proofOf=4;
    auto prior=r.move;prior.phase={};prior.serial=4;prior.partnerRelative.reset();
    pd::ReceivedStage received{r.scope,prior,r.pair,1000};
    pd::Mirror play{};pd::Waiting pending{};pending.arrival=1499;
    ::Check(pd::PrepareSignedStage(play,pending,r,received)&&pending.opensPlacement&&pending.arrival==1000,
        "late body proof inherits the original signed receipt's 500 ms window");
    r.receivedAt=pending.arrival;r.opensPlacement=pending.opensPlacement;r.placement=&pending.trace.placement;
    pd::StageSample clear{};clear.rolesVerified=true;clear.decision={rule::Branch::C,"verified clear pair"};
    unsigned placements{},reaches{};
    const auto stale=pd::PreviewStage(r,play,clear,1501,[&]{++placements;return body::Plan{};},
        [&](auto&,auto&,const Pose*){++reaches;return true;});
    ::Check(stale.decision.branch==rule::Branch::Preserve&&!placements&&!reaches,"a newly delivered proof cannot refresh a stale stage");
}
inline void StockInputs(){
    namespace inputs=standalone::infected_melee_frame;
    auto m=Stage(false);m.inputBasis=Pose{{10,2,-3,1},{0,0,0,1}};
    const Pose host{{20,7,9,1},{0,1,0,0}};
    m.startFrame=inputs::Frame{{11,2,-3},0};
    m.windupFrames=inputs::WindupFrames{*m.startFrame,{{10,2,-2},.5f}};
    m.contactFrames=inputs::ContactFrames{{{11,2,-3},{0,0,0,1}},{{10,2,-2},{.5f,.5f,.5f,.5f}}};
    pd::RebasePlacementInputs(m,host);
    const std::array<float,3> first{19,7,9},second{20,7,8};
    ::Check(m.startFrame&&m.startFrame->position==first&&std::abs(std::abs(m.startFrame->yaw)-3.141593f)<.0001f&&
        m.windupFrames&&m.windupFrames->first==*m.startFrame&&m.windupFrames->second.position==second&&
        std::abs(m.windupFrames->second.yaw+2.641593f)<.0001f,"start and both windup inputs follow the local infected frame");
    const std::array<float,4> secondRotation{.5f,.5f,-.5f,-.5f};
    ::Check(m.contactFrames&&m.contactFrames->primary.position==first&&m.contactFrames->primary.rotation==host.rotation&&
        m.contactFrames->secondary.position==second&&m.contactFrames->secondary.rotation==secondRotation,
        "both private contact inputs retain distinct positions and full orientations");
    auto opening=Stage(false);opening.serial=opening.episode=2;opening.phase={710,710,1};opening.partnerRelative->firstPhase=1;
    auto repeat=opening;repeat.serial=3;repeat.phase.index=2;
    melee::StageOrder firstStage{};
    ::Check(!melee::MergeSamples(opening,firstStage,1000,repeat,{},1001),"a repeat cannot replace the opening's stock inputs");
}
inline void Run(){
    LateProof();StockInputs();
    for(const bool infectedFirst:{false,true}){
        const auto old=Wire(false,false,infectedFirst);
        ::Check(Wire(false,true,infectedFirst)==old&&Wire(true,false,infectedFirst)==old,"mixed peers send byte-identical r196 packets");
        const auto oldInput=Wire(false,false,infectedFirst,true);
        ::Check(Wire(false,true,infectedFirst,true)==oldInput&&Wire(true,false,infectedFirst,true)==oldInput,
            "mixed peers preserve the stock input and original world-space bytes");
        Wire(true,true,infectedFirst,true);
        Wire(true,true,infectedFirst);Placement(infectedFirst);
    }
    std::puts("PASS r197 negotiated paired body placement before reach and native repeat attachment");
}
}
