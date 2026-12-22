// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cmath>
#include <chrono>
#include "../src/third_party/twelve_weeks_anim/anim.hpp"
#include "../src/third_party/twelve_weeks_anim/anim-internal.hpp"
#include "tw_root_commit.hpp"
#include "tw_player_locator.hpp"
#include "../src/encounter_departure.hpp"
#include "../src/partner_motion_guard.hpp"
#include "../src/player_dodge_native.hpp"
#include "../src/partner_leg_solver.hpp"

namespace movement_warning_tests {
namespace warn=standalone::motion_warning;
namespace tr=standalone::partner_input;
namespace gate=standalone::post_anim_velocity;
namespace live=standalone::partner_collision::native;
namespace mem=native_join::native;
inline void Check(bool condition,const char* reason){if(!condition)throw std::runtime_error(reason);}
inline void SignedOrigin(const standalone::motion_guard::Binding& lease,uintptr_t actor){
    namespace guard=standalone::motion_guard;
    namespace pd=standalone::player_dodge;
    // Play 2, episode 223. Shield gives the last SET and three rig positions.
    // Traversal gives the requested Y only. Use rig X/Z to model a local ground step.
    constexpr guard::Pose old{11.48388958f,2.11084890f,-247.38044739f,1,0,0,0,1};
    constexpr guard::Pose live[]{
        {14.96999359f,2.28675914f,-251.14799500f,1,0,0,0,1},
        {14.97737980f,2.28663397f,-251.15699768f,1,0,0,0,1},
        {14.98536682f,2.28656244f,-251.16514587f,1,0,0,0,1}};
    constexpr float height[]{2.2869463f,2.28678918f,2.28664684f};
    const auto place=[&]{guard::Forget();guard::Commit(23,lease.traceId,lease.partner.slot,lease.partner.generation,actor,old);};
    place();
    Check(mem::Write(actor+0x130,live[0]),"paired origin fixture body");
    auto ask=live[0];ask[1]=height[0];
    const auto stale=guard::Evaluate(actor,guard::World,ask,1);
    Check(stale.refused&&stale.have&&stale.hold==old,"missing pre-handover refusal");
    constexpr uint64_t copy=2390881404679526655ull,enemy=6407842113429212412ull,move=10107955968514098383ull;
    pd::Replay r{};r.scope=27;r.move.name=move;r.move.episode=223;r.move.serial=229;
    r.move.hostId=r.move.guestId=enemy;r.move.phase.index=6;
    r.pair.attacker={lease.partner,copy};r.pair.attackerBody=actor;
    r.pair.defender={{31,679112},enemy};r.pair.defenderBody=32;
    pd::StageSample s{};s.rolesVerified=true;s.playing=s.player=s.enemy={77,move,{},696408};
    s.reads={5008278420455340480ull,copy,enemy,{move,copy,enemy,true},{move,copy,enemy,true},
        {7486516506871788302ull,5008278420455340480ull,6407843212940840623ull,true}};
    s.decision={pd::StageBranch::A,"verified pair"};
    const auto unchanged=[&](auto change){
        auto sample=s;change(sample);
        const auto before=guard::epoch.load();
        pd::RetirePairedOrigin(r,sample,before);
        Check(guard::epoch.load()==before,"unproved action retired stream origin");
    };
    unchanged([](auto& x){x.rolesVerified=false;});
    unchanged([](auto& x){x.enemy={};});
    unchanged([](auto& x){++x.enemy.generation;});
    unchanged([](auto& x){++x.enemy.instance;});
    unchanged([](auto& x){x.reads.enemy.valid=false;});
    unchanged([](auto& x){++x.reads.enemy.defender;});
    unchanged([](auto& x){x.reads.local.defender=x.reads.infected;});
    unchanged([](auto& x){x.reads.copy.defender=x.reads.enemy.defender=0;});
    ++r.pair.attacker.handle.generation;unchanged([](auto&){});--r.pair.attacker.handle.generation;
    ++r.pair.attackerBody;unchanged([](auto&){});--r.pair.attackerBody;
    ++r.pair.defender.id;unchanged([](auto&){});--r.pair.defender.id;
    guard::room.Store({15,24});unchanged([](auto&){});guard::room.Store({15,23});
    auto other=lease;++other.traceId;guard::binding.Store(other);unchanged([](auto&){});guard::binding.Store(lease);
    const auto play=[&](pd::StageBranch branch,bool replace){
        pd::Mirror mirror{};pd::Waiting h{};h.move=r.move;h.arrival=r.receivedAt=100;
        h.submitted={s.playing,100};h.submittedAs=pd::StageBranch::B;
        unsigned attempts{};
        const auto result=pd::PlaySignedStage(mirror,h,r,[&](const pd::Action&){
            if(replace)place();
            auto sample=s;sample.decision.branch=branch;return sample;
        },[&](pd::Action){++attempts;return pd::vr::Submission{};},
        []{return 110ull;},[](const auto&){});
        Check(!attempts,"resubmitted paired move");
        return result;
    };
    const auto before=guard::epoch.load();
    Check(play(pd::StageBranch::Wait,false)==pd::Result::Wait&&guard::epoch.load()==before,"pending pair released origin");
    play(pd::StageBranch::A,true);
    Check(guard::epoch.load()==before+1&&guard::Evaluate(actor,guard::World,ask,1).refused,"newer SET retired");
    play(pd::StageBranch::A,false);
    Check(guard::epoch.load()==before+2,"confirmed signed pair retained old origin");
    for(unsigned i=0;i<std::size(live);++i){
        Check(mem::Write(actor+0x130,live[i]),"live paired root");
        ask=live[i];ask[1]=height[i];
        for(auto source:{guard::World,guard::Target,guard::Extraction}){
            Check(!guard::Evaluate(actor,source,ask,1).refused,"stock paired step refused");
            auto jump=ask;jump[0]+=5;
            const auto d=guard::Evaluate(actor,source,jump,1);
            Check(d.refused&&d.have&&d.hold==live[i],"large step bypassed live guard");
            jump[0]=std::numeric_limits<float>::infinity();
            Check(guard::Evaluate(actor,source,jump,1).refused,"invalid paired step accepted");
        }
    }
    place();
    Check(guard::Evaluate(actor,guard::World,ask,1).refused,"next ordinary SET lost protection");
    std::puts("PASS r750 signed pair retires only its prior placement, preserves live guard and later SET");
}
inline void Admission(){
    using Vec=gate::Vector;
    static std::array<mem::Handle,2> seats;
    static std::uintptr_t slots[2][2]{};
    static std::array<unsigned char,0x5100> body[2]{};
    static std::array<unsigned char,0x600> control[2]{};
    static std::array<unsigned char,0xc00> table{};
    const auto oldGame=mem::game;
    mem::game=reinterpret_cast<uintptr_t>(seats.data())-0x41227b0;
    const auto set=[](auto& bytes,size_t at,auto v){std::memcpy(bytes.data()+at,&v,sizeof(v));};
    set(table,0xb30,mem::game+0xda7960);
    for(unsigned i=0;i<2;++i){
        slots[i][1]=reinterpret_cast<uintptr_t>(body[i].data());
        seats[i]={reinterpret_cast<uintptr_t>(slots[i]),i+3,0};
        set(body[i],0,reinterpret_cast<uintptr_t>(table.data()));
        set(body[i],0x94,seats[i].generation);
        set(body[i],0x50c0,reinterpret_cast<uintptr_t>(control[i].data()));
        set(control[i],0,mem::game+live::ControllerTable);
        set(control[i],0xb0,seats[i].slot);set(control[i],0xb8,seats[i].generation);
    }
    const auto c=reinterpret_cast<uintptr_t>(control[1].data());
    struct Lease {mem::Handle local,partner;unsigned ticket;struct Place{unsigned start;}place;};
    struct Session {unsigned ticket;};
    static Lease lease{seats[0],seats[1],15,{1}};
    static Session session{15};
    static unsigned checks{},flip{},assigns{},originals{},copies{};
    static Vec velocity{1,2,3,4};
    gate::ownsPartnerController=[](uintptr_t controller){
        if(++checks==flip){
            ++seats[1].generation;lease.partner=seats[1];
            std::memcpy(body[1].data()+0x94,&seats[1].generation,4);
            std::memcpy(control[1].data()+0xb8,&seats[1].generation,4);
        }
        gate::proof={live::LiveOwner(controller,[](uintptr_t a){
            return live::ActivePartner(a,&lease,&session,[]{return true;},[]{return true;});
        }),17,23};
        return gate::proof.owner.actor!=0;
    };
    gate::assign=[](uintptr_t,const Vec* v){velocity=*v;++assigns;};
    gate::adjust=[](uintptr_t,const Vec* v){velocity=*v;++originals;};
    tr::enabled=true;
    tr::Life id{1,2,3,4,seats[1].slot,seats[1].generation,slots[1][1],c};
    tr::Bind(id);
    const float bad=std::bit_cast<float>(0xffc00000u);
    const Vec invalid{bad,bad,bad,bad},healthy{1,2,3,4};
    const auto oldCapture=tr::capturePackets;
    tr::capturePackets=[](tr::Bytes&,const tr::Sample&){
        Check(assigns&&velocity==Vec{},"history ran before setter");++copies;
    };
    tr::frameNumber=71662;
    gate::Update(c,&invalid,0xa9ab5d);
    Check(assigns==1&&copies==1&&velocity==Vec{},"ordinary identity or deferred copy");
    ++tr::frameNumber;
    gate::Update(c,&invalid,0xba859c);
    Check(assigns==2&&velocity==Vec{}&&!originals,"landing did not preserve stop");
    tr::capturePackets=oldCapture;
    const auto clears=[](){
        unsigned n=0;
        for(auto& slot:tr::history[unsigned(tr::Stage::CollisionStore)].rows)if(slot.row.field==0xde7ab9){
            ++n;std::ostringstream out;tr::JsonRow(out,tr::Stage::CollisionStore,slot.row);
            Check(out.str().find("predicted clear")!=std::string::npos,"clear mislabeled");
        }
        return n;
    };
    Check(!clears(),"ordinary or landing marked a clear");
    gate::Update(c,&healthy,0xde7ab0);
    Check(clears()==1&&velocity==healthy,"healthy jump clear");
    gate::Update(c,&invalid,0xde7ab0);
    Check(clears()==2&&velocity==Vec{},"stopped jump clear");
    const auto before=assigns;
    gate::Update(reinterpret_cast<uintptr_t>(control[0].data()),&invalid);
    ++seats[1].generation;gate::Update(c,&invalid,0xba859c);--seats[1].generation;
    set(control[1],0xb8,98u);gate::Update(c,&invalid);set(control[1],0xb8,seats[1].generation);
    set(control[1],0,uintptr_t{});gate::Update(c,&invalid);set(control[1],0,mem::game+live::ControllerTable);
    const auto admitted=[&]{return live::WarningOwner(c,slots[1][1],seats[1],slots[0][1]);};
    Check(admitted(),"valid warning owner rejected");
    set(body[0],0x50c0,c);gate::Update(c,&invalid);
    Check(!admitted(),"physical alias admitted to warning");
    set(body[0],0x50c0,uintptr_t{});Check(!admitted(),"missing physical controller");
    set(body[0],0x50c0,reinterpret_cast<uintptr_t>(control[0].data()));
    ++session.ticket;gate::Update(c,&invalid);--session.ticket;
    gate::Update(c,&invalid,0xba859c);
    Check(assigns==before+5&&originals==3&&!checks,"invalid displacement depended on ownership or touched physical");
    namespace guard=standalone::motion_guard;
    namespace mj=standalone::motion_journal;
    namespace leg=standalone::leg_solver;
    const auto actor=slots[1][1];
    set(body[1],0x110,guard::Stationary);
    id.generation=seats[1].generation;
    tr::Bind(id);
    const auto placed=std::bit_cast<guard::Pose>(std::array<unsigned,8>{1136959108,1071512314,1129454936,1065353216,0,3212820840,0,1026751388});
    const auto target=std::bit_cast<guard::Pose>(std::array<unsigned,8>{1136971521,1071512314,1129726463,1065336695,0,3212807712,0,3178322630});
    guard::Commit(23,17,seats[1].slot,id.generation,actor,placed);
    set(body[1],0x130,placed);
    const auto oldJournal=mj::journal;
    auto recording=std::make_unique<mj::Journal>();
    mj::journal=recording.get();
    const auto cxt=tr::Actor(actor);
    for(bool tracing:{false,true}){
        tr::enabled=tracing;
        auto valid=placed;valid[0]+=4;
        velocity=healthy;set(control[1],0x5c0,healthy);
        const auto calls=checks;
        for(auto source:{guard::World,guard::Target,guard::Extraction})
            Check(!guard::Evaluate(actor,source,valid,1).refused&&velocity==healthy,"four metre boundary");
        Check(checks==calls,"healthy movement took ownership path");
        Check(!guard::Evaluate(slots[0][1],guard::World,target,2).refused&&velocity==healthy,"physical actor");
        auto d=guard::Evaluate(actor,guard::Target,target,3);
        Vec retained{};
        Check(d.refused&&d.have&&d.hold==placed&&velocity==Vec{}&&mem::Read(c+0x5c0,retained)&&retained==Vec{},"Shipyard frame 16022");
        auto nan=placed;nan[2]=bad;
        Check(guard::Evaluate(actor,guard::World,nan,4).refused,"nonfinite setter");
        Check(guard::Evaluate(actor,guard::World,target,4).refused,"finite setter");
        valid[0]+=100;
        guard::Commit(23,17,seats[1].slot,id.generation,actor,valid);
        Check(!guard::Evaluate(actor,guard::World,valid,5).refused,"network teleport");
        guard::Commit(23,17,seats[1].slot,id.generation,actor,placed);
    }
    const auto oldNormal=leg::normal;
    // The stock check reads a second operand in RDX; the trace must forward it unchanged.
    static const float* seenFirst{};
    static const void* seenSecond{};
    leg::normal=[](const float* q,const void* second){seenFirst=q;seenSecond=second;return std::isfinite(q[0]);};
    {
        mj::JobScope job(cxt,16);
        leg::active={cxt,32,2};
        float data[12]{1,0,0,0,1,1,1,1,0,0,0,1};
        const float tolerance[4]{0.001f,0.001f,0.001f,0.001f};
        Check(leg::Checked(data,data,32,tolerance)&&seenSecond==tolerance,"good leg forwards stock second operand");
        data[0]=bad;seenSecond=nullptr;
        Check(!leg::Checked(data,data,40,tolerance)&&seenSecond==tolerance,"bad leg forwards stock second operand");
        leg::active={};
        // Enter the linked assembly stub and C++ bridge with distinct arguments.
        for(const auto* q:{data+4,data}){
            seenFirst=nullptr;seenSecond=nullptr;
            Check(leg::NrAnkleOperands(q,tolerance)==(q==data+4)&&seenFirst==q&&seenSecond==tolerance,
                  "ankle stub preserves both stock operands and result");
        }
        std::puts("PASS r578 ankle stub and bridge forward both arguments and true and false results");
    }
    leg::normal=oldNormal;
    for(unsigned i=0;i<1100;++i)mj::Event(cxt,mj::Operand).Send();
    const auto& foot=recording->banks[mj::Foot];const auto& pos=recording->banks[mj::Position];
    Check(pos.trigger&&foot.trigger&&pos.trigger<foot.trigger&&!pos.remaining&&!foot.remaining,"dedicated invalid windows");
    const auto& ankle=foot.rows[(foot.cursor-mj::Tail-1)%mj::Capacity];
    Check(ankle.order==foot.trigger&&ankle.kind==mj::Ankle&&ankle.job&&ankle.detail==1,"pre-assert ankle operands");
    Check(recording->banks[mj::Stops].cursor==3,"trace-off changed refusal traces");
    auto next=cxt;
    for(unsigned n=0;n<100;++n){
        ++next.life.actor;
        mj::Event(next,mj::JobIn).Send();
        for(unsigned i=0;i<200;++i)mj::Event(next,mj::Operand).Send();
    }
    const auto& recent=recording->banks[mj::RecentMove];
    Check(recent.trigger&&recent.rows[(recent.cursor-17)%mj::Capacity].actor==next.life.actor&&
          recent.trigger>recording->banks[mj::Relocation].trigger,"final move lost after early relocations");
    ++next.epoch;++next.life.generation;
    mj::Event(next,mj::Write,99,5).Send(mj::Position);
    const auto early=pos.trigger;
    mj::Event(cxt,mj::JobOut).Send();
    mj::Event(next,mj::JobIn).Send();
    Check(early&&pos.trigger==early&&pos.remaining==mj::Tail-1&&!foot.trigger,"setter before next life job");
    mj::journal=oldJournal;
    const auto previousOwner=gate::ownsPartnerController;
    gate::ownsPartnerController=[](uintptr_t controller){return guard::Owns(controller,[]{return true;});};
    guard::room.Store({15,23});
    guard::Binding pair{seats[0],seats[1],15,17,2,{9,10,1}};
    auto invalidPose=placed;invalidPose[0]=std::numeric_limits<float>::infinity();
    auto moved=placed;moved[0]+=100;
    for(unsigned run:{1u,0u,2u}){
        pair.place.start=run;
        ++pair.traceId;guard::binding.Store(pair);guard::Forget();
        set(body[1],0x130,moved);
        Check(!guard::Evaluate(actor,guard::World,moved,1).refused,"valid travel");
        for(auto source:{guard::World,guard::Target,guard::Extraction}){
            auto invalidRequest=invalidPose;
            for(float value:{bad,invalidPose[0],-invalidPose[0]}){
                invalidRequest[0]=value;
                const auto d=guard::Evaluate(actor,source,invalidRequest,1);
                Check(d.refused&&d.have&&d.hold==moved,"paired nonfinite motion passed");
            }
        }
        guard::room.Store({16,23});
        Check(guard::Evaluate(actor,guard::World,invalidPose,1).refused,"wrong ticket bypassed refusal");
        guard::room.Store({});
        Check(guard::Evaluate(actor,guard::World,invalidPose,1).refused,"unpaired bypassed refusal");
        guard::room.Store({15,23});
        Check(!guard::Owns(c,[]{return false;}),"disabled actor permission");
        set(body[0],0x50c0,c);
        const auto sharedCount=assigns;
        set(control[1],0x5c0,healthy);
        Vec sharedDelta{};
        Check(guard::Evaluate(actor,guard::World,invalidPose,1).refused&&assigns==sharedCount&&
              mem::Read(c+0x5c0,sharedDelta)&&sharedDelta==healthy,"shared physical controller changed");
        set(body[0],0x50c0,reinterpret_cast<uintptr_t>(control[0].data()));
    }
    const auto savedLocal=seats[0];
    const auto savedBody=slots[0][1];
    const auto beforeMissing=assigns;
    const auto beforeOriginals=originals;
    const auto beforeUnproven=gate::unproven.load();
    const auto beforeStops=gate::stopped.load();
    const auto callerStops=[](){return gate::For(0xa9ab5d).stops.load()+gate::For(0xba859c).stops.load();};
    const auto beforeCaller=callerStops();
    const auto finite=[](const Vec& v){for(float f:v)if(!std::isfinite(f))return false;return true;};
    seats[0]={};
    Check(gate::Reject(c,&invalid,0xa9ab5d)&&guard::Evaluate(actor,guard::World,invalidPose,1).refused&&
          assigns==beforeMissing,"missing physical seat cannot authorize a controller write");
    velocity=healthy;gate::Update(c,&invalid,0xa9ab5d);
    Check(originals==beforeOriginals&&assigns==beforeMissing&&finite(velocity),"missing seat let a bad adjustment through");
    for(bool traced:{false,true}){
        tr::enabled=traced;velocity=healthy;gate::Update(c,&invalid,0xba859c);
        Check(originals==beforeOriginals&&assigns==beforeMissing&&finite(velocity),"missing seat bad adjustment with tracing toggled");
    }
    tr::enabled=true;
    gate::Update(c,&healthy,0xa9ab5d);
    Check(originals==beforeOriginals+1&&velocity==healthy,"missing seat blocked healthy input");
    seats[0]=savedLocal;slots[0][1]=slots[1][1];
    Check(gate::Reject(c,&invalid,0xa9ab5d)&&assigns==beforeMissing,"relocated physical seat cannot authorize reset");
    velocity=healthy;gate::Update(c,&invalid,0xa9ab5d);
    Check(originals==beforeOriginals+1&&assigns==beforeMissing&&finite(velocity),"relocated seat let a bad adjustment through");
    Check(gate::unproven.load()==beforeUnproven+6&&gate::stopped.load()==beforeStops&&
          callerStops()==beforeCaller&&assigns==beforeMissing,"unproven seat counters");
    std::ostringstream status;
    gate::StopStatus(status);
    Check(status.str()==",\"postAnimInvalidDeltaStops\":"+std::to_string(beforeStops)+
          ",\"postAnimInvalidDeltaUnprovenSeat\":"+std::to_string(beforeUnproven+6),"serialized seat counters");
    slots[0][1]=savedBody;
    // Leave the old local body readable and still naming its original controller.
    unsigned reads{};
    const auto localControl=reinterpret_cast<uintptr_t>(control[0].data());
    const auto replaceSeat=[&](unsigned index){
        if(++reads==2)seats[0]=seats[1];
        return mem::Seat(index);
    };
    Check(gate::RejectWithSeat(localControl,&invalid,0xa9ab5d,replaceSeat)&&reads==2&&
          gate::unproven.load()==beforeUnproven+7&&gate::stopped.load()==beforeStops&&
          callerStops()==beforeCaller&&assigns==beforeMissing&&originals==beforeOriginals+1,
          "replacement granted a stale exemption or reset");
    seats[0]=savedLocal;
    std::puts("PASS r594 seat replacement refuses stale exemption and preserves exact serialized reset counts");
    std::puts("PASS r594 failed and relocated physical seat stop a bad adjustment without a secondary write");
    namespace pv=standalone::partner_velocity;
    using standalone::PartnerAction;
    for(unsigned run:{0u,1u}){
        native_join::Control sender,receiver;
        join_flow::Bytes32 key{};key[0]=43;sender.Start(key,false);receiver.Start(key,true);
        native_join::Presence peer{};
        peer.scene=run?native_join::Scene::Encounter:native_join::Scene::Hub;
        peer.place={9,10,run};peer.look=2;peer.bodyReady=true;peer.body.v=guard::Origin;
        pair.place.start=run;
        const auto receive=[&](unsigned now){
            native_join::ControlMessage msg{};
            Check(receiver.Receive(sender.Encode(native_join::ControlKind::State,peer),now,msg)&&
                  receiver.Peer().bodyReady&&native_join::SamePlace(peer.scene,peer.place,receiver.Peer().scene,receiver.Peer().place),
                  "paired control update");
        };
        receive(100);
        for(unsigned now:{1100u,1101u,1102u}){
            if(now==1102)receive(now);
            const auto present=standalone::PresentationFresh(receiver.SeenAt(),now);
            const auto action=standalone::PlanPartner(true,receiver.Fresh(now),true,false,false,present,true);
            const bool held=now==1101;
            Check(action==(held?PartnerAction::Hold:PartnerAction::Present)&&mem::Player(1)==actor,"paired hold sequence");
            guard::binding.Store({});guard::Forget();tr::Bind({});
            if(!held){++pair.traceId;guard::binding.Store(pair);tr::Bind(id);}
            Check(guard::Evaluate(actor,guard::World,placed,1).refused==!held,"finite distance gate during hold");
            for(auto source:{guard::World,guard::Target,guard::Extraction}){
                auto request=moved;request[0]=bad;
                const auto d=guard::Evaluate(actor,source,request,1);
                Check(d.refused&&d.have&&d.hold==moved&&guard::Same(d),"gap NaN reached writer");
                Check(!guard::Evaluate(slots[0][1],source,request,1).refused,"physical pose changed");
                if(source!=guard::World){
                    request[0]=200000.f;
                    const auto reset=guard::Evaluate(actor,source,request,1,&invalidPose);
                    Check(reset.refused&&reset.hold==guard::Origin,"infinite local masked by finite distance");
                }
            }
            velocity=healthy;gate::Update(c,&invalid);
            Check(velocity==Vec{},"gap displacement reached stock");
            Vec probe=invalid,physical=invalid;
            pv::GuardInput(actor,pv::game+pv::ProbeVelocityReturn,probe.data(),nullptr);
            pv::GuardInput(slots[0][1],pv::game+pv::ProbeVelocityReturn,physical.data(),nullptr);
            Check(!probe[0]&&!probe[1]&&!probe[2]&&!std::memcmp(&physical,&invalid,sizeof(Vec)),"gap probe velocity");
        }
    }
    const auto savedSeat=seats[1];seats[1]={};guard::binding.Store({});guard::room.Store({});
    Check(guard::Evaluate(actor,guard::World,invalidPose,1).refused&&
          !guard::Evaluate(actor,guard::World,placed,1).refused,"missing seat or disconnected");
    set(body[1],0x50c0,uintptr_t{});
    Check(guard::Evaluate(actor,guard::World,invalidPose,1).refused,"missing controller");
    set(body[1],0x50c0,c);seats[1]=savedSeat;guard::binding.Store(pair);guard::room.Store({15,23});
    for(uintptr_t parent:{uintptr_t{},uintptr_t{42}}){
        set(body[1],0x108,parent);set(body[1],0x130,invalidPose);
        for(float x:{200000.f,-invalidPose[0]}){
            auto request=placed;request[0]=x;
            set(control[1],0x5c0,invalid);velocity=invalid;
            const auto d=guard::Evaluate(actor,guard::Target,request,1,&invalidPose);
            Vec retained{};
            Check(d.refused&&!d.have&&d.hold==guard::Origin&&velocity==Vec{}&&
                  mem::Read(c+0x5c0,retained)&&retained==Vec{},"infinite reset without anchor");
        }
        set(body[1],0x130,placed);
        Check(!guard::Evaluate(actor,guard::Target,placed,1,&placed).refused,"next valid target");
    }
    set(body[1],0x108,uintptr_t{});
    SignedOrigin(pair,actor);
    const auto place=[&]{guard::Commit(23,pair.traceId,seats[1].slot,id.generation,actor,placed);};
    place();set(body[1],0x108,uintptr_t{42});
    Check(!guard::Evaluate(actor,guard::World,invalidPose,1).have,"parented world reused stale hold");
    set(body[1],0x108,uintptr_t{});set(body[1],0x130,moved);
    Check(!guard::Evaluate(actor,guard::World,moved,1).refused,"invalid parented write kept stale origin");
    place();set(body[1],0x108,uintptr_t{42});
    Check(!guard::Evaluate(actor,guard::World,moved,1).refused,"parent moved with body");
    set(body[1],0x108,uintptr_t{});set(body[1],0x130,moved);
    Check(!guard::Evaluate(actor,guard::World,moved,1).refused,"old parent resurrected");
    {
        namespace loc=tw_player_locator_tests;
        auto calls=loc::mock;calls.onIssue=guard::Forget;
        loc::Trace state{};state.actor=actor;state.expected.v=guard::Origin;
        loc::trace=&state;
        guard::Commit(23,pair.traceId,seats[1].slot,id.generation,actor,guard::Origin);
        auto step=guard::Origin;step[0]=3;
        Check(!guard::Evaluate(actor,guard::World,step,1).refused,"first legal step");
        set(body[1],0x130,step);step[0]=6;
        bool issued=false;unsigned age=49;
        const auto current=[] {return true;};
        Check(!loc::detail::ApplyTo(actor,state.expected,calls,current,[&]{return (age+=1)<=50;},&issued)&&
              !issued&&state.step==2&&guard::Evaluate(actor,guard::World,step,1).refused,"expired placement lost origin");
        state.step=0;
        Check(loc::detail::ApplyTo(actor,state.expected,calls,current,current,&issued)&&issued&&state.step==4,"placement not issued");
        loc::trace=nullptr;
        set(body[1],0x130,moved);
        Check(!guard::Evaluate(actor,guard::World,moved,1).refused,"issued placement retained old origin");
        const auto priorWho=pv::who.Load();
        const auto priorSource=pv::latestSource.Load();
        const pv::Identity sample{1,2,3,4,seats[1].slot,seats[1].generation,actor};
        pv::who.Store(sample);pv::latestSource.Store({sample,1,2,3,4});
        ++pv::who.stamp;++pv::latestSource.stamp;
        Check(!pv::who.Load().body&&!pv::latestSource.Load().id.body,"busy velocity snapshot");
        ++pv::who.stamp;++pv::latestSource.stamp;
        Check(pv::who.Load()==sample&&pv::latestSource.Load().packet==3,"velocity snapshot recovery");
        pv::who.Store(priorWho);pv::latestSource.Store(priorSource);
    }
    place();guard::Forget();
    Check(!guard::Evaluate(actor,guard::World,moved,1).refused,"paired placement handback");
    place();
    auto relocated=body[1];
    const auto other=reinterpret_cast<uintptr_t>(relocated.data());
    slots[1][1]=other;
    Check(!guard::Evaluate(other,guard::World,moved,1).refused,"relocated body held old origin");
    slots[1][1]=actor;
    Check(!guard::Evaluate(actor,guard::World,moved,1).refused,"reused address resurrected anchor");
    guard::binding.Store({});guard::room.Store({});guard::Forget();
    gate::ownsPartnerController=previousOwner;
    set(body[1],0x130,placed);
    std::cout<<"PASS r575 finite unanchored reset, paired hideout, ownership fast path, placement handback and final moves\n";
    std::puts("PASS r575 paired 1000 to 1001 ms hold and recovery, non-local refusal, expired placement and busy velocity snapshots");
    flip=checks+2;
    velocity=healthy;
    Check(!guard::Evaluate(actor,guard::World,target,6).refused&&velocity==healthy,"late generation change");
    tr::Bind({});mem::game=oldGame;
    std::cout<<"PASS r575 partner-only finite boundary, Shipyard target, NaN setter, reset, teleport and frozen ankle window\n";
    std::cout<<"PASS r540 persistent controller, live seats, generation switch, deferred history and single predicted jump clear\n";
}
inline void WireSamples(){
    using namespace warn;
    const auto previous=tr::animationPacket;
    tr::Bind({2,3,4,5,6,7,8,9});
    const auto sample=[](unsigned seq,bool admit=true){
        ++tr::frameNumber;
        tr::animationPacket=tr::Actor(8);tr::animationPacket.seq=seq;
        Begin(admit?tr::KeyFor(tr::animationPacket):Key{},2,6,100);
    };
    const auto receive=[](const auto& words){
        std::uint8_t payload[512]{};
        animcodec::BitW bits(payload,sizeof(payload));
        bits.put(0,1);bits.put(std::size(words),16);
        for(auto word:words)bits.put(word,32);
        Check(bits.ok,"wire fixture overflow");
        NetSetRemoteAnimCmds(1,payload,static_cast<std::uint16_t>(bits.pos),50,5,60);
    };
    const auto json=[](){
        std::ostringstream out;Encode(out,current,"final");
        const auto data=out.str();
        for(const char* name:{"weight","Weight","prior","previousPhase","clipStatus","sampleMs","playClock","\"store\""})
            Check(data.find(name)==std::string::npos,"inferred animation output");
        return data;
    };
    // A default pose replaces the face. The wire still contained that command.
    unsigned replaced[]{0x20003,2,0x60007,7,31,1,0,0x41200000,0x2000b,0,0x20004,0};
    for(unsigned phase=10;phase<=12;++phase){
        sample(phase);replaced[7]=std::bit_cast<unsigned>(float(phase));receive(replaced);
        const auto& list=current.lists[0];
        Check(current.listCount==1&&list.sequence==phase&&list.count==1&&list.clips[0].id==0x10000001full&&
              list.clips[0].phaseBits==replaced[7]&&list.clips[0].offset==2,"received phase changed");
        Check(json().find("\"id\":4294967327")!=std::string::npos,"raw id lost");
    }
    const unsigned overlay[]{0x20003,2,0x60007,7,21,0,0,0x3f000001,0x60007,7,42,0,1,0x3f800000,
                             0x60008,0,1,0,1,0x3f800000,0x20004,0};
    sample(13);receive(overlay);
    Check(current.lists[0].count==2&&current.lists[0].clips[0].phaseBits==0x3f000001&&
          current.lists[0].clips[1].id==42&&json().find("\"clipCount\":2")!=std::string::npos,"overlay operands");
    sample(14,false);receive(overlay);
    sample(15); // A local restore-only draw has no new packet.
    Check(json().find("\"receivedCommands\":null")!=std::string::npos&&
          json().find("\"previous\":null")!=std::string::npos,"reused refused or unobserved values");
    const unsigned empty[]{0x20003,1,0x2000d,0,0x20004,0};
    receive(empty);Check(json().find("\"clips\":[]")!=std::string::npos,"observed empty list");
    ++tr::animationPacket.seq;receive(overlay);++tr::animationPacket.seq;receive(overlay);
    Check(current.listCount==2&&current.lists[1].sequence==16&&(current.flags&Clipped),"packet bound");
    Check(Age(105,100)==5&&Age(99,100)==UINT64_MAX&&Age(100,0)==UINT64_MAX,"unknown packet age");
    tr::animationPacket=previous;tr::Bind({});Begin({},0,0,0);
    std::cout<<"PASS r540 exact received IDs and phase bits, no reconstructed clips or refused replay history\n";
}
inline void WarningWake(const std::filesystem::path& dir){
    tr::enabled=true;tr::prefix=dir/"wake";
    static std::binary_semaphore published{0};
    static std::atomic<bool> once{};
    static tr::Id start{};
    static unsigned seen{};
    static bool ordered{};
    start=tr::completed.load();once=false;seen=0;ordered=true;
    tr::Writer writer([]{
        if(once.exchange(true))return;
        // Two independent ready slots in the same scan distinguish per-job
        // flushes from the old single check at the beginning of a wake.
        for(unsigned n=0;n<2;++n){
            tr::Sample hit{};hit.epoch=91;hit.order=92+n;hit.bad=7;
            tr::Save({},tr::Stage::MotionInput,hit,true,93+n,n);
        }
        published.release();
    },[](tr::Id order,unsigned flushed){
        ordered=ordered&&order==92+seen&&flushed==seen+1&&tr::completed.load()==start+seen;
        ++seen;
    });
    Check(bool(writer.spool),"warning wake writer");
    warn::wake.release();
    Check(published.try_acquire_for(std::chrono::seconds(5)),"warning wake missed");
    tr::Writer::Drain();
    Check(ordered&&seen==2&&writer.spool->journalFlushes==2&&std::filesystem::exists(dir/"wake.92.json")&&
          std::filesystem::exists(dir/"wake.93.json"),"flush did not precede each completion");
    std::cout<<"PASS r540 two ready incidents each flush their journal before completion on one warning wake\n";
}
extern "C" {
    void NrVelocityReset(gate::Controller);
    void NrVelocityAdjust(gate::Controller,const gate::Vector*);
    void NrVelocitySet(gate::Controller,const gate::Vector*);
    void NrVelocitySelected(float,gate::Controller,gate::Controller);
    extern void* NrVelocityTargets[7];
}
inline void Operations(){
    using namespace warn;
    static std::array<unsigned char,0x600> body{};
    const auto c=reinterpret_cast<uintptr_t>(body.data());
    const auto old0=NrVelocityTargets[0],old1=NrVelocityTargets[1],old2=NrVelocityTargets[2];
    const auto reset=+[](uintptr_t address){std::memset(reinterpret_cast<void*>(address+0x5a0),0,sizeof(Vec));};
    NrVelocityTargets[0]=reinterpret_cast<void*>(reset);
    gate::ownsPartnerController=[](uintptr_t){return true;};
    gate::assign=NrVelocitySet;
    gate::Stock set=[](uintptr_t address,const Vec* v){std::memcpy(reinterpret_cast<void*>(address+0x5a0),v,sizeof(Vec));};
    gate::Stock adjust=[](uintptr_t address,const Vec* v){
        NrVelocitySelected(.016f,0,0);
        std::memcpy(reinterpret_cast<void*>(address+0x5a0),v,sizeof(Vec));
        if((*v)[0]==13)++tr::frameNumber;
    };
    NrVelocityTargets[1]=reinterpret_cast<void*>(set);NrVelocityTargets[2]=reinterpret_cast<void*>(adjust);
    tr::Bind({1,2,3,4,5,6,7,c});
    const Vec healthy{3,2,1,0},bad{NAN,0,0,0},plain{8,0,0,0},late{13,0,0,0};
    for(bool stopFirst:{true,false}){
        ++tr::frameNumber;
        const auto key=tr::KeyFor(tr::Controller(c));Begin(key,1,5,7);
        NrVelocityAdjust(c,stopFirst?&bad:&healthy);
        NrVelocityAdjust(c,stopFirst?&healthy:&bad);
        NrVelocitySet(c,&plain);
        const auto& ops=current.operations;
        const auto& ok=ops[stopFirst];const auto& stop=ops[!stopFirst];
        Check(current.operationCount==3&&current.conversions==2&&ok.method==2&&ok.physics==.016f&&
              (ok.present&Physics)&&ok.delta==healthy&&ok.velocityOut==healthy&&stop.method==1&&
              (stop.flags&Stopped)&&!(stop.present&Physics)&&std::isnan(stop.delta[0])&&stop.velocityOut==Vec{}&&
              (ops[2].flags&IndependentSet)&&ops[2].velocityIn==ops[1].velocityOut&&ops[2].velocityOut==plain&&
              !(ops[2].present&(Physics|Conversion)),"mixed velocity operations");
        std::ostringstream json;Encode(json,current,"final");
        Check(json.str().find("\"operations\":[{")!=std::string::npos&&
              json.str().find("\"method\":2")!=std::string::npos,"lost operation in warning");
        NrVelocityAdjust(c,&late);Check(current.operationCount==3,"late velocity crossed tick");
        auto next=key;++next.frame;Begin(next,1,5,8);
        Edit(key,[](Frame&){Check(false,"late job accepted");});
        const auto first=StartJob(current,{next,.01f}),second=StartJob(current,{next,.02f});
        Check((current.present&JobClock)&&current.animationSeconds==.01f,"clock from later job");
        Desired(current,{},Pose{2},second);Step(current,Pose{.1f},first);
        Check(!(current.present&Target)&&(current.present&Result)&&(current.flags&ExtraJob),"cross-job target");
        Operation op{};op.method=1;op.flags=Stopped;op.caller=0xba859c;Commit(current,op);
        for(int i=0;i<4;++i)Commit(current,Operation{});
        Check(current.operationCount==4&&(current.operations[0].flags&Landing)&&(current.flags&Overflow),"operation cap");
    }
    ++tr::frameNumber;Begin(tr::KeyFor(tr::Controller(c)),1,5,9);
    NrVelocityAdjust(c,&healthy);NrVelocityReset(c);NrVelocitySet(c,&plain);
    const auto& rows=current.operations;
    Check(current.operationCount==3&&current.conversions==1&&rows[0].method==2&&rows[1].method==0&&
          rows[1].flags==ControllerReset&&rows[1].present==(VelocityIn|VelocityOut)&&rows[1].velocityIn==healthy&&
          rows[1].velocityOut==Vec{}&&rows[2].method==1&&rows[2].velocityIn==Vec{}&&rows[2].velocityOut==plain,
          "conversion reset setter ordering");
    std::ostringstream out;Encode(out,current,"final");
    const auto data=out.str();const auto at=data.find("\"method\":0");
    Check(at!=std::string::npos&&data.find("\"physics\":null",at)<data.find('}',at),"reset interval invented");
    NrVelocityTargets[0]=old0;NrVelocityTargets[1]=old1;NrVelocityTargets[2]=old2;tr::Bind({});
    std::cout<<"PASS r540 conversion reset setter order, independent reset velocities and unknown interval\n";
    std::cout<<"PASS r540 independent conversion and setter rows, both stop orders, job identity and late return\n";
}
inline void CacheOutcomes(){
    using namespace warn;
    namespace rc=standalone::tw_player_root_commit;
    tw_root_commit_tests::Fixture f;
    const auto actor=tw_root_commit_tests::Address(f.actor);
    tr::Bind({1,2,3,4,f.seats[1].slot,f.generation,actor,91});
    const auto start=[&]{
        ++tr::frameNumber;Begin(tr::KeyFor(tr::Actor(actor)),1,f.seats[1].slot,8);
    };
    const native_join::Body want{{2,3,4,1,0,0,0,1}},other{{7,8,9,1,0,0,0,1}};
    Check(f.Authorize(want),"cache test frame");
    start();FinishPlacement(current,"held");
    Check((current.flags&PlacementRefused)&&!current.cacheOutcome,"placement counted as cache block");
    start();f.Commit();Check(current.cacheOutcome==CacheSame,"same cache pose");
    start();f.held=true;f.Commit();f.held=false;
    Check(current.cacheOutcome==CacheRejected,"rejected cache");
    start();AcquireSRWLockExclusive(&rc::admissionLock);f.Commit();ReleaseSRWLockExclusive(&rc::admissionLock);
    Check(current.cacheOutcome==CacheBusy,"busy cache");
    start();f.Compete(other);f.Commit();Check(current.cacheOutcome==CacheCorrected,"corrected cache");
    start();++rc::networkSetDepth;f.Commit();--rc::networkSetDepth;
    Check(current.cacheOutcome==CacheOwn,"own cache");
    start();f.handleSlot[1]=0;f.Commit();
    Check(current.cacheOutcome==CacheBlocked&&!(current.flags&PlacementRefused),"cache counted as placement");
    tr::Bind({});
    std::cout<<"PASS r540 separate placement, blocked, busy, rejected, unchanged, corrected and own cache outcomes\n";
}
inline void Run(){
    using namespace warn;
    const auto dir=std::filesystem::temp_directory_path()/("movement-warning-"+std::to_string(GetCurrentProcessId()));
    std::filesystem::create_directories(dir);
    WarningWake(dir);WireSamples();tr::prefix=dir/"partner";
    {
        // The aggregate runner may already have exercised the launch cap.
        tr::recordRequests=0;
        for(auto& cell:tr::histories)cell.store({});
        tr::Writer writer;
        Check(bool(writer.spool),"motion writer unavailable");
        Admission();
        Key k{100,4,61,71,0};
        const unsigned clip[]{0x60007,7,21,0,0,0x3f000000};
        const auto row=[&](float x,bool pair=false,Id jumps=0){
            ++k.frame;Begin(k,19,31,k.frame*16);
            WireList packet{k.frame,7,1,10};packet.Append(clip,2);ReceivedList(k,packet);
            Edit(k,[&](Frame& r){
                warn::Network(r,k.frame/2,r.tick-5,jumps,false,pair,false,r.tick);
                Pose target{float(k.frame),0,0,1};const auto job=StartJob(r);Desired(r,{},target,job);
                Step(r,Pose{x,0,0,1},job);
            });
        };
        constexpr unsigned iterations=20000;
        const auto start=std::chrono::steady_clock::now();
        for(unsigned i=0;i<iterations;++i)row(.05f);
        const auto us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
        Check(!reserved&&current.listCount==1&&current.lists[0].sequence==k.frame&&current.ageMs==5&&
              current.previous[0]==float(k.frame-1),"ordinary trace or previous target");
        std::cout<<"r540 warning fixture us/update "<<us/iterations<<" over "<<iterations<<" updates\n";
        {Lock lock;Edit(k,[](Frame&){});}
        const auto beforeDrop=dropped.load();
        const auto triggerStart=std::chrono::steady_clock::now();
        row(4,true,1);
        const auto triggerUs=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-triggerStart).count();
        std::cout<<"r540 warning prefix us "<<triggerUs<<" frame bytes "<<sizeof(Frame)<<" reserved bytes "<<sizeof(windows)+sizeof(history)<<'\n';
        Check(beforeDrop&&windows[0].prefix[128].drops==beforeDrop&&!windows[0].tail,"immediate warning lost drop count");
        Check(reserved==1&&windows[0].count==129&&(current.flags&Teleport)&&
            (current.flags&PairChange)&&(current.flags&Repeated),"spawn prefix and markers");
        row(.14f,false,1);row(-.16f,false,1);row(.19f,false,1);row(-.21f,false,1);
        Check(reserved==2&&current.reversals==3&&current.reason==Reversing,"sustained reversal after teleport");
        for(unsigned i=0;i<35;++i)row(.01f,false,1);
        Check(windows[1].tail==33&&windows[1].completion[32].key.frame==iterations+37,"tail length");
        row(INFINITY);Check(reserved==2&&(current.reason&Invalid),"life cap");
        ++k.life;row(.18f);row(-.19f);row(.21f);++k.actor;row(-.22f);
        Check((current.flags&Relocated)&&!current.reversals&&used==128,"relocation continuity");
        k.frame+=2;row(.25f);Check((current.flags&Gap)&&!current.reversals,"gap");
        row(NAN);Check(reserved==3&&current.reason==Invalid,"first nonfinite");
        auto foreign=k;++foreign.actor;Edit(foreign,[](auto&){throw std::runtime_error("wrong actor");});
        const auto lost=dropped.load();
        {Lock lock;Edit(k,[](auto&){throw std::runtime_error("waited");});}
        Check(dropped==lost+1,"busy publication not counted");
        ++k.life;row(.75f);Check(!current.reason,"inclusive threshold");
        row(.18f);row(-.19f);++k.life;row(.20f);
        Check(!current.reversals&&(current.flags&Load)&&!(current.present&Previous),"new life inherited comparison");
        row(.05f,false,7);++k.life;row(.18f,false,7);
        Check((current.flags&Load)&&!(current.flags&Teleport),"old teleport on load");
        row(-.19f,false,7);Check(current.reversals==1,"first new-life comparison");
        row(.2f,false,8);Check((current.flags&Teleport)&&!current.reversals,"fresh teleport");
        ++k.life;row(.05f,false,8);
        const auto beforeExtra=reserved.load();
        const auto extra=StartJob(current);Step(current,Pose{1.f},extra);
        Check(reserved==beforeExtra+1&&(current.flags&ExtraStepTrigger)&&current.reason==Large&&
              !current.reversals&&current.result[0]==.05f&&current.target[0]==float(k.frame),"second extraction warning");
        std::puts("PASS r549 immediate drops, teleport baseline and independent extra job threshold");
        for(unsigned i=0;i<8;++i){++k.life;row(.76f);}
        Check(reserved==8,"launch limit");
        Finish(true);Operations();CacheOutcomes();
    }
    Check(!errors&&windows[0].sent==34&&windows[1].sent==34,"writer did not drain");
    std::cout<<"warningDirectory "<<dir.string()<<'\n';
    std::cout<<"PASS r540 early motion, 128 before and 32 after, replay, pairing, relocation, gaps, caps and nonblocking drops\n";
}
}
