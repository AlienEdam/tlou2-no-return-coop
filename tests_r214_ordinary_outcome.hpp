#pragma once
#include "tests_r213_player_reads.hpp"
#include "src/encounter_outcome.hpp"
#include "src/ordinary_locator.hpp"

namespace r214_tests {
inline constexpr char RigMarker[]="PASS r214 one ordinary locator, buffered entrance, local hand-back and evaluated rig writer";
inline constexpr char OutcomeMarker[]="PASS r214 credited and failed encounter histories retain score, partner and return banner";
inline void Run(){
    namespace en=standalone::enemies;
    namespace ot=standalone::ordinary_transition;
    namespace loc=standalone::ordinary_locator;
    namespace ob=standalone::ordinary_binding;
    namespace eo=standalone::encounter_outcome;
    using Pose=loc::Pose;
    const auto pose=[](float x,float y,float z){return Pose{{x,y,z,1},{0,0,0,1}};};
    const auto dist=[](const Pose& a,const Pose& b){return ot::Distance(ot::Position(a.position),ot::Position(b.position));};

    // r213 #6453 frames 25077/25078: same native body and command, no new wire on the second frame.
    const auto chosen=pose(-388.377228f,19.7018452f,-167.702988f);
    const auto badRig=pose(-386.339569f,19.7018509f,-160.927002f);
    Check(dist(chosen,badRig)>7.07f,"recorded divergence after body placement");
    ob::Gate gate;gate.Open(23);en::RootHistory history;
    history.actor={0x1000,14514635994184636453ULL,22,88,7,102033,0,14,0x1230};
    history.admission={&gate,23};history.Committed({chosen.position,chosen.rotation},349932270,history.admission.Read());
    const auto admission=history.admission.Read();
    float navigationResidual{};
    for(unsigned pass=0;pass<2;++pass){
        en::RootPose nav{{-385.486847f,19.7018509f,-159.589554f,1},{0,0,0,1}},second{};
        alignas(16) static std::array<char,0x1bb0> actor{};
        Check(history.PresentationFor(history.actor,history.admission,admission),"same authenticated presentation per frame");
        en::CommitNavigation(&nav,&second,reinterpret_cast<std::uintptr_t>(actor.data()),history.lastCommitted);
        navigationResidual=(std::max)(navigationResidual,dist({nav.position,nav.rotation},chosen));
        Check(nav.position==chosen.position&&second.position==chosen.position,"both native navigation outputs use the frame locator");
    }
    auto recycled=history.actor;++recycled.generation;
    Check(!history.PresentationFor(recycled,history.admission,admission),"generation fence");
    gate.Publish(true);gate.Publish(false);const auto waiting=history.admission.Read();
    Check(!history.PresentationFor(history.actor,history.admission,admission)&&gate.Fresh(waiting,13692)&&
        !history.PresentationFor(history.actor,history.admission,history.admission.Read()),"fresh packet cannot reuse prior commitment");
    // #0250 remained host ordinary. The wire did not move. When the buffer first takes over,
    // the stock output on 18898 was already at the previous chosen body.
    const auto stock=pose(-397.779083f,14.9516945f,-159.578873f),wire=pose(-401.854187f,14.9515152f,-160.993546f);
    loc::Entrance entrance;entrance.Stock(91653953);
    auto shown=entrance.Draw(stock,wire,91653968);
    Check(dist(shown,stock)<.001f&&dist(wire,stock)>4.f,"ordinary buffer entrance has zero initial weight");
    const auto preceding=pose(-397.425293f,14.9516945f,-159.451248f);
    const float entranceStep=dist(preceding,shown);float largestEntrance=entranceStep;
    for(unsigned i=1;i<=9;++i){
        const auto next=entrance.Draw(stock,wire,91653968+15*i);
        largestEntrance=(std::max)(largestEntrance,dist(shown,next));
        Check(dist(shown,next)<1.f,"continuous buffered return");shown=next;
    }
    Check(dist(shown,wire)<.001f,"buffer arrives at wire");
    // #4947 was locally owned on both rows. Feed the first evaluated release and
    // the first stock result at the new native body to the actual hand-back.
    const auto outgoing=pose(-407.86731f,14.7018843f,-160.921143f);
    const auto local=pose(-410.697662f,14.7018871f,-160.605164f);
    Check(loc::SameDestination(local,pose(-410.696228f,14.701972f,-160.604431f)),"actual native output reaches preceding body on frame 17237");
    loc::Return returnToAI;returnToAI.Arm(outgoing);
    Check(returnToAI.Draw(local,91631843,shown)&&dist(shown,outgoing)<.001f,"local writer starts at outgoing rig");
    const float firstLocal=dist(shown,outgoing);float largestLocal=firstLocal;
    for(unsigned t=15;t<=900;t+=15){
        Pose next{};returnToAI.Draw(local,static_cast<double>(91631843+t),next);
        largestLocal=(std::max)(largestLocal,dist(shown,next));
        Check(dist(shown,next)<.1f,"smoothstep through local transfer");shown=next;
    }
    Check(dist(shown,local)<.001f&&!returnToAI.armed,"local AI reaches destination");
    loc::Return teleport;teleport.Arm(stock);
    Check(!teleport.Draw(wire,10,shown)&&!teleport.armed,"Twelve Weeks genuine transfer over four metres remains a teleport");

    struct Pair {std::uint64_t id,spawner;std::uint16_t ordinal;unsigned generation,first;ot::XYZ from,to;float metres;};
    const Pair pairs[]{
        {14514635994184636453ULL,5454861603677196160ULL,0,102033,25077,
         {-388.228424f,19.7018509f,-167.422821f},{-386.339569f,19.7018509f,-160.927002f},6.76486778f},
        {14514634894673008242ULL,5454861603677196160ULL,1,102057,23420,
         {-415.293671f,18.8692875f,-158.275742f},{-415.272095f,17.904974f,-156.504547f},2.01680326f},
        {8419393087952807791ULL,8410816843716098218ULL,0,25498,10994,
         {-416.098602f,19.7052765f,-160.836014f},{-416.204254f,19.7052765f,-160.223343f},0.621713698f},
        {8419391988441179580ULL,8410816843716098218ULL,1,25510,11330,
         {-387.533875f,17.7385731f,-150.867645f},{-390.217804f,17.7658138f,-150.867493f},2.68406773f},
        {8419395286976064213ULL,8410816843716098218ULL,2,25525,9950,
         {-422.675385f,19.7021465f,-170.977539f},{-422.654663f,19.7021027f,-172.435242f},1.45784998f},
        {8419394187464436002ULL,8410816843716098218ULL,3,70159,16922,
         {-414.999054f,14.7019691f,-159.309113f},{-412.780182f,14.7019691f,-159.932816f},2.30486417f},
        {8419388689906294947ULL,8410816843716098218ULL,4,70172,17236,
         {-407.86731f,14.7018843f,-160.921143f},{-410.697632f,14.702239f,-160.605148f},2.8479073f},
        {8419387590394666736ULL,8410816843716098218ULL,5,102017,21539,
         {-416.273407f,19.7052765f,-161.872101f},{-416.293182f,19.7052765f,-160.162552f},1.70966327f},
        {17821508523882670250ULL,8646814886783720135ULL,0,70188,18897,
         {-397.425293f,14.9516945f,-159.451248f},{-401.854187f,14.9516697f,-160.993546f},4.68975306f},
    };
    auto journal=std::make_unique<ot::Journal>();
    for(const auto& pair:pairs){
        standalone::r97_commands::Actor observer{};observer.key={7,pair.spawner,pair.ordinal};
        observer.actor=400+pair.first;observer.id=observer.peerId=pair.id;observer.generation=pair.generation;
        observer.look=77;observer.nativeHandle=800+pair.first;observer.ordinaryTwin=true;observer.room={1,2,3,4,5};
        journal->Publish(std::span(&observer,1),7,{},nullptr);
        Check(std::abs(ot::Distance(pair.from,pair.to)-pair.metres)<.002f,"archived evaluated rig displacement");
        journal->Post(7,observer.actor,pair.id,pair.generation,pair.first,pair.from,pair.from);
        // r213 saved only the final points. Place the change at a chosen boundary
        // to test attribution independently of the original game's unknown writer.
        const unsigned changed=1u+pair.ordinal%3u;
        for(unsigned stage=0;stage<4;++stage)
            journal->PosePass(7,observer.actor,pair.id,pair.generation,pair.first+1,stage,stage<changed?pair.from:pair.to);
        journal->Post(7,observer.actor,pair.id,pair.generation,pair.first+1,pair.from,pair.to);
    }
    const auto rows=journal->Json();
    for(const auto& pair:pairs){
        const auto actor=rows.find("\"actorId\":"+std::to_string(pair.id));
        Check(actor!=std::string::npos,"per-occurrence actor identity");
        const auto end=rows.find("\"largestRigStep\"",actor);
        const auto entry=rows.substr(actor,end==std::string::npos?end:end-actor);
        const char* writers[]{"retail animation job 0x10","ordinary body placement","evaluated core replay"};
        Check(entry.find("\"frame\":"+std::to_string(pair.first)+",")!=std::string::npos&&
              entry.find("\"frame\":"+std::to_string(pair.first+1)+",")!=std::string::npos&&
              entry.find(std::string("\"lastRigWriter\":\"")+writers[pair.ordinal%3]+'\"')!=std::string::npos,
              "nine archived consecutive pairs retain their observed writer");
    }
    std::cout<<"r214 fixture metres "<<navigationResidual<<' '<<entranceStep<<' '<<largestEntrance<<' '<<firstLocal<<' '<<largestLocal<<'\n';
    std::cout<<RigMarker<<'\n';

    eo::Journal outcomes;eo::Sample s{};s.tick=1;s.liveSequence=19;s.partner={20,30,40,2,0,90.f};
    outcomes.Begin(10,19,100,s);auto token=outcomes.Active();
    for(auto kind:{eo::Event::DirectorSuccess,eo::Event::CompleteBanner,eo::Event::Complete,eo::Event::Credited,
                  eo::Event::Score,eo::Event::Statistics,eo::Event::Retirement,eo::Event::PostFlow}){
        ++s.tick;s.argument=kind==eo::Event::Score?379:0;outcomes.Note(token,kind,s);
    }
    s.liveSequence=0;s.partner={21,31,40,3,0,100.f};++s.tick;outcomes.Note(token,eo::Event::Hideout,s);
    ++s.tick;outcomes.Note(token,eo::Event::Returned,s);
    const auto success=outcomes.Json();
    Check(success.find("credited encounter")!=std::string::npos&&success.find("\"argument\":379")!=std::string::npos&&
          success.find("returned partner")!=std::string::npos&&success.find("failed banner")==std::string::npos,"three-wave win trace survives teardown");
    s.symbol=eo::Sid("ENCOUNTER_MISSION_FAILED");
    s.liveSequence=20; // retail can advance its live counter during the return before a new attempt opens.
    outcomes.Note(token,eo::Banner(s.symbol),s);
    Check(outcomes.Json().find("first return banner")!=std::string::npos,"contradictory banner is visible without erasing credit");
    s.liveSequence=20;outcomes.Begin(10,20,101,s);
    outcomes.Note(token,eo::Event::Credited,s);outcomes.Note(outcomes.Active(),eo::Message(eo::Sid("rogue-run-failed")),s);
    outcomes.Note(outcomes.Active(),eo::Banner(s.symbol),s);outcomes.Suspend();
    const auto failed=outcomes.Json().substr(outcomes.Json().find("\"sequence\":20"));
    Check(failed.find("run failed")!=std::string::npos&&failed.find("failed banner")!=std::string::npos&&
          failed.find("credited encounter")==std::string::npos,"genuine next failure stays separate");
    std::cout<<OutcomeMarker<<'\n';
}
}
