#pragma once
#include "tests_physical_infected_melee.hpp"

// PC1's outgoing world locator and LAN's rendered position for the same signed
// movement sequence during the Shipyard low-cover attack. Units are metres.
namespace cover_partner_motion_tests {
using namespace contextual_dodge_motion_tests;
namespace draw=standalone::infected_melee_draw;
namespace pd=standalone::player_dodge;
using Scene=physical_infected_melee_tests::Scene;
struct Sample {
    unsigned sequence;
    std::array<float,3> owner,observer;
    std::array<float,4> rotation{0.f,.972084105f,0.f,.234632581f};
    unsigned sourceTick{};
    bool measured{true};
};
#include "tests_shipyard_knife_positions.inl"
constexpr Sample shipyard[]{
    {5417,{400.029480f,1.91092598f,240.631149f},{399.986816f,1.91092598f,240.569077f}},
    {5421,{400.049652f,1.91092598f,240.652084f},{400.039917f,1.91092598f,240.638580f}},
    {5442,{399.979218f,1.74098015f,240.868347f},{400.032288f,1.91092598f,240.716629f}},
    {5445,{400.008331f,1.74089837f,240.836258f},{399.988373f,1.91092598f,240.768524f}},
    {5447,{400.024048f,1.74089921f,240.821686f},{399.959778f,1.91092598f,240.814346f}},
    {5450,{400.052551f,1.74089992f,240.791641f},{399.938751f,1.86380756f,240.853119f}},
    {5453,{400.024017f,1.74087775f,240.734879f},{399.905060f,1.79314828f,240.921280f}},
    {5473,{400.082031f,1.74101615f,240.236740f},{399.706665f,1.74308634f,241.288559f}},
    {5477,{400.072113f,1.74102008f,240.227966f},{399.675262f,1.74410069f,241.313309f}},
    {5480,{400.062378f,1.74102283f,240.221741f},{399.639465f,1.74222171f,241.334137f}},
    {5484,{400.041260f,1.74102104f,240.221954f},{399.594818f,1.74172664f,241.357986f}},
    {5506,{400.025574f,1.74106300f,240.141174f},{400.040619f,1.74105442f,240.159332f}}
};
inline Body Pose(const std::array<float,3>& v,const std::array<float,4>& q){
    return {{v[0],v[1],v[2],1.f,q[0],q[1],q[2],q[3]}};
}
inline float Gap(const Body& a,const Body& b){
    return std::hypot(a.v[0]-b.v[0],a.v[1]-b.v[1],a.v[2]-b.v[2]);
}
inline void Replay(bool host,bool knife=false){
    Scene s;
    auto& f=s.f;
    s.Performer(1);
    auto& link=s.session.link;
    link.host=host;link.run=s.track.key.run;link.encounter=s.track.key.encounter;
    const auto vt=f.image.base+standalone::r20_off_guard::InfectedTable;
    const auto predicate=vt+standalone::r20_off_guard::OffGuardSlot;
    Require(VirtualAlloc(reinterpret_cast<void*>(predicate&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,
            "infected identity page for the Shipyard pair");
    Put(predicate,f.image.base+standalone::r20_off_guard::OffGuardRva);
    const auto samples=knife?std::span<const Sample>(shipyardKnife):std::span<const Sample>(shipyard);
    const Id name=knife?nr_runner::Sid("switchblade-light-attack-1-hit-inf"):nr_runner::Sid("switchblade-low-cover-attack-1-hit");
    const auto expected=knife?owner::RootMode::KnifeImpact:owner::RootMode::CoverImpact;
    const auto correctType=knife?nr_runner::Sid("melee-player-synced-hit"):draw::ContextualImpactKind;
    f.SetAction(name,rootLineage);
    const auto action=f.proof.action;
    f.definition[0x10/8]=correctType;
    f.definition[0x68/8]=117;f.definition[0x70/8]=119;
    Put(action.instance+0x80,s.PlayerAction().slot);
    Put(action.instance+0x1108,f.replica.handle);Put(action.instance+0x1118,f.enemyHandle);
    s.NpcAction(s.PlayerAction());
    const pd::Pair pair{s.track.key,s.map.peerId,standalone::guest_combat::Identify(f.actor),
                        {f.enemyHandle,s.map.id},f.actor,s.body};
    const auto contact=knife?nr_enemy::Pose{{399.438202f,1.745915f,242.228073f},{0.f,.058644f,0.f,.998279f}}:
                             nr_enemy::Pose{{400.375153f,1.910926f,240.005157f},{0.f,-.234634f,0.f,.972084f}};
    pd::Move m{};
    m.witnessedPair=true;m.episode=knife?33:27;m.serial=knife?35:32;m.name=name;m.spawner=pair.enemy.spawner;m.ordinal=pair.enemy.occurrence;
    m.hostId=host?s.map.id:pair.peer;m.guestId=host?pair.peer:s.map.id;
    m.phase={0x6eb9b07ec002c33bULL,0x7b298fe79dfa07caULL,4};
    if(knife)m.phase={0x4ba5d76b82936261ULL,0x65e6dd6bc76ccaf4ULL,2};
    m.contactFrames=standalone::infected_melee_frame::ContactFrames{contact,contact};
    pd::Mirror copy{};
    copy.scope=s.scope;copy.episode=m.episode;copy.pair=pair;copy.last=m;copy.root=copy.accepted=copy.endRoot=action;
    const auto refresh=[&]{s.session.Start(copy,action,GetTickCount64());};
    const auto access=[&]{return owner::Access(f.actor,GetTickCount64());};
    const auto blocked=[&]{return access().mode==owner::RootMode::Blocked;};
    const auto old=owner::readPartnerImpact.exchange(nullptr);
    refresh();
    Require(blocked(),"r144 root path leaves the observer in native contact throughout the hold");
    owner::readPartnerImpact.store(pd::PartnerImpactRoot);
    Require(access().mode==expected,"matching partner impact admits its remote world locator");
    const auto original=access();
    refresh();
    Require(access()==original,"refresh retains the same contact epoch");
    const auto& first=samples.front();
    f.DrawSigned(host,1,Pose(first.owner,first.rotation),GetTickCount64());
    unsigned held{},ordinary{};
    float baselineMax{},copyToBufferedMax{},ownerMax{};
    const auto defenderBefore=s.npc.Position();
    const auto knifeBefore=owner::knifeImpactPlacements.load();
    const auto coverBefore=owner::coverImpactPlacements.load();
    for(const auto& sample:samples){
        const bool released=sample.sequence==5506;
        if(released){s.session.End();f.Rows(false);s.NpcAction({});}
        else refresh();
        const auto now=GetTickCount64();
        const auto sent=Pose(sample.owner,sample.rotation);
        const auto elapsed=knife?std::optional<Id>{32+sample.sourceTick-first.sourceTick}:std::nullopt;
        const auto out=f.DrawSigned(host,sample.sequence,sent,now,elapsed);
        if(!sample.measured)continue;
        const auto mode=access();
        Require(out.locatorValid&&mode.mode==(released?owner::RootMode::Ordinary:expected),
                "each displayed sample follows its exact signed contact or normal release");
        const auto native=Pose(sample.observer,sample.rotation);
        f.NativeWrite(native);
        const auto applied=f.Place(out.locator,mode,now);
        const auto visible=f.Read(f.image.base+commit::Cache+sizeof(commit::Frame));
        copyToBufferedMax=std::max(copyToBufferedMax,Gap(applied,visible));
        ownerMax=std::max(ownerMax,Gap(sent,visible));
        if(released)++ordinary;
        else {++held;baselineMax=std::max(baselineMax,Gap(sent,native));}
    }
    Require(held==(knife?8u:11u)&&ordinary==(knife?0u:1u)&&copyToBufferedMax<.001f&&
            baselineMax>(knife?.81f:1.2f)&&ownerMax<.25f&&f.poseCalls==ordinary&&s.npc.Position().position==defenderBefore.position&&
            owner::knifeImpactPlacements.load()-knifeBefore==(knife?held:0)&&owner::coverImpactPlacements.load()-coverBefore==(knife?0:held),
            "both authored tracks keep stock poses while the observer follows the signed locator, then hands back");
    f.Rows(true);s.NpcAction(s.PlayerAction());refresh();
    Require(access().mode==expected,"second confirmed local contact");
    const auto active=access();
    s.NpcAction({});Require(blocked()&&!f.Selected(),"defender's release immediately revokes the held placement");
    s.NpcAction(s.PlayerAction());
    Put(action.instance+0x1118,f.physical.handle);Require(blocked(),"same action with another defender");
    Put(action.instance+0x1118,f.enemyHandle);
    Put(f.actor+0x108,Id{91});Require(blocked(),"parented participant keeps native position");
    Put(f.actor+0x108,Id{});
    auto& version=standalone::enemies::scopeVersion;
    const auto validScope=version.load();
    ++version;Require(blocked(),"old encounter cannot move the partner");version=validScope;
    copy.terminal=m;copy.terminal.ended=true;refresh();Require(blocked(),"signed end retires the claim on the same native action");
    copy.terminal={};refresh();Require(access().mode==expected&&access()!=active,"fresh epoch after handback");
    copy.last.contactFrames.reset();refresh();Require(blocked(),"a peer without the signed cover inputs keeps native placement");
    copy.last=m;f.definition[0x10/8]=knife?draw::ContextualImpactKind:nr_runner::Sid("melee-player-synced-hit");
    refresh();Require(blocked(),"action type must match its original definition");
    f.definition[0x10/8]=correctType;refresh();
    Require(!pd::PartnerImpactRoot(s.physical,GetTickCount64(),f.session).epoch&&
            !pd::PartnerImpactRoot(f.actor,GetTickCount64()+1000,f.session).epoch&&
            !pd::PartnerImpactRoot(f.actor,GetTickCount64(),f.session+1).epoch,"physical seat, expired lease and different session");
    if(knife){
        const auto def=reinterpret_cast<std::uintptr_t>(f.definition.data());
        for(const auto label:{"switchblade-light-attack-2-hit-inf","switchblade-light-attack-3-hit-inf","switchblade-light-attack-4-hit-inf"}){
            f.definition[0]=nr_runner::Sid(label);
            Require(pd::PartnerImpactMode(def,f.definition[0])==expected&&blocked(),"each sibling requires its own authenticated action");
        }
        f.definition[0]=nr_runner::Sid("ellie-2h-blunt-sprinting-attack-hit-1-inf");
        Require(pd::PartnerImpactMode(def,f.definition[0])==owner::RootMode::Blocked,"another two-track weapon keeps native placement");
        f.definition[0]=name;f.definition[0x78/8]=55;
        Require(blocked(),"an additional performer revokes an existing claim");
        f.definition[0x78/8]=0;
        s.session.End();f.Rows(false);s.NpcAction({});
        Require(access().mode==owner::RootMode::Ordinary,"normal movement resumes after the native pair releases");
    }
    owner::readPartnerImpact=old;
    std::printf("Shipyard %s %s observer: held %u/%u, ordinary %u/%u, prior max %.4f m, buffered output error %.4f m, same-sequence error %.4f m\n",
                knife?"knife":"cover",host?"host":"guest",held,knife?8u:11u,ordinary,knife?0u:1u,baselineMax,copyToBufferedMax,ownerMax);
}
inline void Run(){
    Replay(false);Replay(true);
    std::puts("PASS r145 Shipyard cover partner world positions during the native infected hit and release, both observers");
    Replay(false,true);Replay(true,true);
    std::puts("PASS r153 running Shipyard knife impact, signed attacker travel and native release on both observers");
}
}

