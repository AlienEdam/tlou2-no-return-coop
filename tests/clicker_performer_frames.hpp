#pragma once
#include "player_layer.hpp"
#include "contextual_dodge_motion.hpp"

namespace r239_tests {
using namespace standalone;
using namespace bystander;
using clicker_pose::Role;
constexpr Id shove=12193618163607143349ull,knife=14140677971889023829ull;

// Exercise the production ClipInfo lookup using independently populated native layout.
struct LocalClip {
    std::array<uint8_t,0x40> animation{},info{};
    uintptr_t Address()const{return reinterpret_cast<uintptr_t>(animation.data());}
    void Bind(uint16_t count){
        const auto pointer=reinterpret_cast<uintptr_t>(info.data());
        std::memcpy(animation.data()+0x38,&pointer,sizeof(pointer));
        std::memcpy(info.data()+0x22,&count,sizeof(count));
    }
};

inline clicker_pose::Demand ReceiveRole(bool host,Role role,float phase){
    auto f=r232_tests::Example();
    const bool grabbed=role==Role::GrabbedPlayer;
    f.move.action=grabbed?401:602;
    f.sequence=f.move.stage=grabbed?450:680;
    f.move.ticket.playerWire=70;
    f.move.victim=grabbed?0:1;
    f.move.clips=grabbed?std::array<Id,2>{shove,693949208467659740ull}:
                         std::array<Id,2>{knife,15237286554238442876ull};
    if(!grabbed)f.grabbedPlayer.reset();
    f.playerLayer={phase,grabbed?1.8f:2.6f};
    Channel owner(host),observer(host);
    owner.Publish(8,100,f,true);
    bool accepted=false;
    owner.SendFrames(r232_tests::Link(host),8,101,r232_tests::Sign,[&](Bytes bytes){
        accepted=observer.Receive(bytes,r232_tests::Link(!host),8,102,r232_tests::Verify,true,true,true);
    },true,true,true);
    auto record=observer.Pop(8);
    Check(accepted&&record&&record->frame.playerLayer.phase==phase,"receiver keeps the signed actor clock");
    const auto& received=record->frame;
    return {role,received.move.clips[0],0,received.playerLayer.phase,received.playerLayer.seconds,8,
            received.move.action,received.move.stage,true};
}

struct Moment { Role role;float normalized;uint16_t frames;float nativeFrame; };
inline void Replay(bool host,const Moment& moment){
    const auto demand=ReceiveRole(host,moment.role,moment.normalized);
    LocalClip clip;clip.Bind(moment.frames);
    const auto asset=clip.Address();
    constexpr uint32_t rig=27;
    const auto resolve=[&](uint32_t skeleton,Id name){return skeleton==rig&&name==demand.clip?
        clicker_pose::ResolvedClip{asset,PerformerFrameCount(asset)}:clicker_pose::ResolvedClip{};};
    std::array<uint32_t,10> emitted{};
    bool missing=false;
    const auto draw=clicker_pose::DrawRole(demand,rig,resolve,[&](const auto& d){return clicker_pose::SameStage(d,demand);},
        [&](const auto& words,clicker_pose::ClipFrame frame){
            Check(frame.count==moment.frames&&std::abs(frame.index-moment.nativeFrame)<.0001f,"the reported sample matches the renderer input");
            emitted=words;return uintptr_t{1};},missing);
    Check(draw&&!missing&&std::abs(std::bit_cast<float>(emitted[7])-moment.nativeFrame)<.0001f,
          "the native OP_CLIP field contains its fractional local frame, including the authored endpoint");
    // Feed the full-list reader the known native input independently of RoleProgram.
    emitted[7]=std::bit_cast<uint32_t>(moment.nativeFrame);
    PoseEffectWeights weights;weights.ClipAt(2,demand.clip,false,false);
    TrackedAnim tracks[kMaxTrackedAnims]{};
    Check(weights.Collect(emitted.data(),8,0,tracks)==1&&tracks[0].anim==asset,"native program resolves to the physical performer's local clip");
    clicker_pose::ClipFrame matched{};
    const auto accepts=[&]{return clicker_pose::Contributes(demand,std::span<const TrackedAnim>{tracks,1},PerformerFrameCount,&matched);};
    Check(accepts()&&matched.index==moment.nativeFrame&&matched.count==moment.frames,"an on-time contributing full program can draw");
    if(moment.normalized>=.25f){
        tracks[0].phase=moment.normalized;
        Check(!accepts(),"the r237 stub still on the opening frame is rejected at contact or recovery");
    }
    tracks[0].phase=static_cast<float>(moment.frames);
    Check(!accepts(),"one past the last native frame cannot authorize a pose");
    tracks[0].phase=std::numeric_limits<float>::quiet_NaN();
    Check(!accepts(),"a nonfinite native sample cannot authorize a pose");
    tracks[0].phase=moment.nativeFrame;tracks[0].blend=0.f;
    Check(!accepts(),"an unused track cannot authorize a pose");
    tracks[0].blend=1.f;++tracks[0].sid;
    Check(!accepts(),"a different track cannot authorize a pose");
    --tracks[0].sid;
    for(const uint16_t invalid:{uint16_t{0},uint16_t{1}}){
        clip.Bind(invalid);
        Check(!accepts(),"a missing or one-frame clip cannot define a clock for a measured performance");
        missing=false;
        Check(!clicker_pose::DrawRole(demand,rig,resolve,[](const auto&){return true;},
            [](const auto&,auto){return uintptr_t{99};},missing)&&missing,"invalid metadata does not publish a single-frame override");
    }
}
inline clicker_pose::Demand sharedDemand{};
inline bool SharedDemand(std::uintptr_t body,Id,clicker_pose::Demand& out){
    if(!contextual_dodge_motion_tests::Fixture::active||body!=contextual_dodge_motion_tests::Fixture::active->actor)return false;
    out=sharedDemand;return true;
}
inline void SharedStandingGrabs(){
    namespace motion=contextual_dodge_motion_tests;
    namespace players=standalone::r97_players;
    namespace melee=standalone::r97_melee;
    motion::Fixture fixture;
    const auto previous=players::performerDemand.exchange(&SharedDemand);
    const auto stock=players::grabSharedStock.load(),replay=players::grabSharedReplay.load();
    const auto custom=players::performerRoleDrawn[0].load(),gaps=players::grabSharedNativeOnGap.load();
    const std::array<Id,3> names{melee::StandingFrontEntry,melee::StandingStruggle,melee::EllieStandingEscape};
    const std::array<Id,3> clips{17990699814180765312ULL,17464107025737942935ULL,12193618163607143349ULL};
    for(unsigned i=0;i<names.size();++i){
        const auto move=names[i];
        // All three P2 grabs used these player-role clips in the same order.
        sharedDemand={Role::GrabbedPlayer,clips[i],0,.5f,2.f,8,1,i+1,true,
                      clicker_pose::SharedStandingLayer(move,move,0,3,.5f)};
        Check(sharedDemand.sharedStandingLayer,"local layer for this exact player role was evaluated");
        fixture.SetAction(move,motion::rootLineage);
        fixture.Rows(true);fixture.DrawGraph(true);
        fixture.Rows(false);fixture.DrawGraph(true);
        auto prior=sharedDemand;prior.sharedStandingLayer=false;
        Check(!clicker_pose::SameStage(prior,sharedDemand),"acquiring the native layer cancels an in-flight synthetic draw");
        Check(!clicker_pose::SharedStandingLayer(move,move,1,3,.5f)&&
              !clicker_pose::SharedStandingLayer(move,move,0,2,.5f)&&
              !clicker_pose::SharedStandingLayer(move,move,0,3,-1.f)&&
              !clicker_pose::SharedStandingLayer(move,move,0,3,1.f)&&
              !clicker_pose::SharedStandingLayer(move,names[(i+1)%names.size()],0,3,.5f),
              "attacker, released role, missing evaluation and another move cannot claim the shared player layer");
    }
    Check(!clicker_pose::SharedStandingLayer(melee::AbbyStandingEscape,melee::AbbyStandingEscape,0,3,.5f)&&
          players::grabSharedStock==stock+3&&players::grabSharedReplay==replay+3&&players::grabSharedNativeOnGap==gaps+3&&
          players::performerRoleDrawn[0]==custom,"all three stages drew native through a packet gap in the ordinary dispatcher");
    players::performerDemand.store(previous);
    std::cout<<"PASS r239 same-session clicker and two runner grabs share the player animation dispatcher through entry struggle and escape\n";
}
inline void Run(){
    Check(PerformerFrameCount(0)==0,"absent player animation has no frame metadata");
    // The two shove phases were measured in r237. The clip lengths and the knife
    // phases below are controlled cases. The expected indices are supplied independently.
    constexpr Moment cases[]={{Role::GrabbedPlayer,0.f,121,0.f},{Role::GrabbedPlayer,.180694759f,121,21.683371f},
        {Role::GrabbedPlayer,.470494062f,121,56.459287f},{Role::GrabbedPlayer,.198241398f,91,17.841726f},
        {Role::GrabbedPlayer,.5f,121,60.f},{Role::Finisher,.25f,75,18.5f},
        {Role::Finisher,.75f,75,55.5f},{Role::Finisher,.75f,241,180.f},{Role::Finisher,1.f,241,240.f}};
    for(bool host:{false,true})for(const auto& moment:cases)Replay(host,moment);
    SharedStandingGrabs();
    std::cout<<"PASS r239 clicker shove and knife use resolved clip frames for full and single-track playback on both observers\n";
}
}
