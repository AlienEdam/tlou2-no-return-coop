#pragma once
#include "../src/perception_native.hpp"

namespace r17_perception_fixture {
namespace p=standalone::r17_perception;
using p::Id;
struct Game {
    bool failed{},empty{};Id hit{},origin{100},target{200},ticket{41};unsigned kicks{},answers{};
    p::Vec joint{1,2,3};
    bool Faulted()const{return failed;}
    Id Call(const p::Pin& pin,std::size_t count,const Id* args){
        if(pin.rva==p::JointLocator.rva){
            Check(count==2&&(args[0]==origin||args[0]==target)&&args[1]==nr_runner::Sid("neck"),"ray uses actual participant neck locators");
            return args[0]==origin?71:72;
        }
        if(pin.rva==p::LocatorPosition.rva){Check(count==1&&args[0]==71,"joint position uses returned locator");return reinterpret_cast<std::uintptr_t>(&joint);}
        if(pin.rva==p::RayKick.rva){
            Check(count==4&&args[0]==71&&args[1]==72&&args[2]==origin&&args[3]==6919,"retail sight ray ignores its origin and uses r97 world mask");
            ++kicks;return ticket;
        }
        Check(count==1&&args[0]==ticket,"only the submitted collision ticket is read");
        if(pin.rva==p::RayEmpty.rva){++answers;return empty;}
        Check(pin.rva==p::RayObject.rva,"only a nonempty ray queries its actual hit object");
        return hit;
    }
};
struct Actor {Id id{};unsigned generation{};bool operator==(const Actor&)const=default;};
struct PreferenceApi {
    Actor npc{80,9},p1{100,2},p2{200,6};
    std::uintptr_t component{0x60000};Id current{100};unsigned writes{},restores{};bool accept{true},p1Present{true};
    bool Live(Actor a)const{return a==npc||a==p2||(p1Present&&a==p1);}
    bool ReadPreference(Actor a,std::uintptr_t& at,Id& out)const{at=component;out=current;return Live(a)&&a==npc;}
    bool PreferPlayer(Actor a,Actor b,std::uintptr_t at,Id expected){
        if(!Live(a)||a!=npc||!Live(b)||(b!=p1&&b!=p2)||at!=component||expected!=current)return false;
        ++writes;if(accept)current=b.id;return true;
    }
    bool RestorePreference(Actor a,std::uintptr_t at,Id selected,Actor previous){
        if(!Live(a)||a!=npc||at!=component||current!=selected)return false;
        ++restores;current=previous.id;return true;
    }
};
}

static void R17EnemyPerceptionUnits(){
    using namespace r17_perception_fixture;
    p::Key key{7,8,80,90,13,2,3,9,0};
    p::Vec a{0,0,0},b{0,0,4};
    Game game{};
    alignas(8) std::array<unsigned,5> ring{40,60,4,4,0};
    const auto base=reinterpret_cast<std::uintptr_t>(ring.data())-p::RayFirst;
    static_assert(p::RayCount==p::RayFirst+8&&p::RayFrame==p::RayFirst+16);
    p::Vec actual{};Check(p::Joint(game,game.origin,nr_runner::Sid("neck"),actual)&&actual.x==1&&actual.y==2&&actual.z==3,
        "joint position is copied from the registered native result while it is valid");
    p::Ray ray;
    Check(p::KickRay(game,base,ray,key,game.origin,game.target,6,a,b,1000)&&game.kicks==1,"live runner submits one ray from its neck to the guest");
    Check(!p::KickRay(game,base,ray,key,game.origin,game.target,6,a,b,1001),"a pending collision query is owned until it resolves");
    p::PollRay(game,base,ray,1008);
    Check(ray.pending&&!ray.clear&&!game.answers,"a current-frame ray cannot fabricate visibility");
    ring[4]=1;game.hit=300;p::PollRay(game,base,ray,1015);
    Check(!ray.pending&&p::CurrentRay(ray,key,game.target,6,a,b,1015,320,.16f)&&!p::ClearRay(ray,key,game.target,6,a,b,1015,450,1.f),
          "a fresh intervening world object is distinct from an unanswered ray");
    Check(!p::CurrentRay(ray,key,game.target,7,a,b,1015,320,.16f)&&!p::CurrentRay(ray,key,game.target,6,a,{0,0,4.5f},1015,320,.16f),
          "a changed actor or a half-metre step cannot inherit a point-blank cover result");
    ring[4]=0;game.hit=game.target;
    Check(p::KickRay(game,base,ray,key,game.origin,game.target,6,a,b,1050),"second authenticated sight sample");
    ring[4]=1;p::PollRay(game,base,ray,1065);
    Check(p::ClearRay(ray,key,game.target,6,a,b,1065,450,1.f),"a previous-frame ray striking the exact guest is clear");
    auto other=key;other.encounter++;
    Check(!p::ClearRay(ray,other,game.target,6,a,b,1065,450,1.f)&&!p::ClearRay(ray,key,game.target,7,a,b,1065,450,1.f)&&
          !p::ClearRay(ray,key,game.target,6,a,{0,0,6},1065,450,1.f)&&!p::ClearRay(ray,key,game.target,6,a,b,1516,450,1.f),
          "old encounters, reused player IDs, moved endpoints and expired samples cannot alert through cover");
    ring[4]=0;game.empty=true;
    Check(p::KickRay(game,base,ray,key,game.origin,game.target,6,a,b,1600),"empty-space ray submitted");
    ring[4]=1;ring[0]=50;const auto answered=game.answers;p::PollRay(game,base,ray,1610);
    Check(!ray.clear&&!ray.pending&&game.answers==answered,"a reused ray ticket outside the previous frame is never read");
    ring[4]=0;ring[0]=40;
    Check(p::KickRay(game,base,ray,key,game.origin,game.target,6,a,b,1700),"new empty-space ray submitted");
    ring[4]=1;p::PollRay(game,base,ray,1710);
    Check(p::ClearRay(ray,key,game.target,6,a,b,1710,450,1.f)&&nr_runner::ViewCone(a,b,0)&&!nr_runner::ViewCone(a,b,3.14159f),
          "only an unobstructed ray in the viewing cone supplements runner sight");
    p::Noise sound;
    Check(!sound.Sample(200,6,{0,0,0},1000)&&!sound.Sample(200,6,{.10f,0,0},1025)&&sound.Sample(200,6,{.9f,0,0},1200),
          "frequent visible updates still measure running noise across the r97 sample interval");
    Check(!sound.Sample(200,7,{1,0,0},1250)&&!p::Perceived(false,false,false,false,1)&&p::Perceived(false,false,true,false,5)&&
          !p::Perceived(false,false,true,false,7)&&p::Perceived(false,false,false,true,2),
          "stationary hidden players stay hidden, nearby running is audible and generations cannot inherit noise");
    Check(nr_runner::ChooseOpponent(true,p::Perceived(false,true,false,false,4),12,4,false)==2&&
          nr_runner::ChooseOpponent(true,false,12,4,false)==1&&nr_runner::ChooseOpponent(true,true,2,3,false)==1,
          "r97 host selection engages a visible near guest and retains a nearer or solely perceived P1");
    using Close=p::CloseDecision;
    Check(nr_runner::ChooseOpponent(true,true,1.48f,.86f,false)==1&&
          p::CloseTarget(false,true,true,false,false,true,1.48f,.86f)==Close::PreferGuest&&
          p::CloseTarget(false,true,false,true,false,true,2.21f,1.73f)==Close::PreferGuest,
          "the final two r17 distance pairs favor a verified exposed guest in actual fighting reach");
    Check(p::CloseTarget(false,true,true,false,false,true,.86f,1.48f)==Close::Original&&
          p::CloseTarget(false,true,true,false,false,true,1.2f,1.2f)==Close::Original&&
          p::CloseTarget(false,true,true,false,false,true,2.5f,1.9f)==Close::Original,
          "a closer P1, tied players and ordinary distances keep original target selection");
    Check(p::CloseTarget(true,true,true,false,false,true,1.05f,1.15f)==Close::PreferGuest&&
          p::CloseTarget(true,true,true,false,false,true,.85f,1.15f)==Close::Release&&
          p::CloseTarget(false,true,true,false,false,true,1.12f,1.00f)==Close::Original,
          "close target hysteresis tolerates a small crossover and will not reacquire on jitter after release");
    Check(p::IndependentAwareness(3,2)==1&&p::IndependentAwareness(3,1)==2&&
          !p::Perceived(false,false,false,(p::IndependentAwareness(3,2)&2)!=0,.86f)&&
          p::Perceived(false,false,true,false,.86f)&&
          p::CloseTarget(false,true,false,false,false,true,1.48f,.86f)==Close::Original,
          "shared alerts and audible footsteps retain their distinct causes and supply no physical melee sight");
    Check(p::CloseTarget(true,true,true,true,true,true,1.48f,.86f)==Close::Release&&
          p::CloseTarget(true,true,false,false,false,true,1.48f,.86f)==Close::Release&&
          p::CloseTarget(true,false,true,true,false,true,1.48f,.86f)==Close::Release&&
          !nr_runner::FacingReach({0,1.3f,.86f},0)&&!nr_runner::FacingReach({0,0,-.86f},0)&&
          p::CloseTarget(true,true,true,false,false,false,1.48f,.86f)==Close::Release,
          "a fresh occluder, lost sight, a scripted third target, a height barrier or turning away returns control to the game");
    PreferenceApi api;p::Preference<Actor> pref;
    Check(pref.Select(api,api.npc,api.p1,api.p2,2000)==p::PreferenceResult::Acquired&&api.current==200&&pref.prior==api.p1&&pref.until==2800,
          "verified stock preference points the host NPC at the remote player");
    Check(pref.Select(api,api.npc,api.p1,api.p2,2150)==p::PreferenceResult::Renewed&&pref.until==2950&&api.writes==1,
          "continued sight renews the same targeting preference without another game write");
    Check(pref.Release(api)&&!pref.component&&api.current==100&&api.restores==1,"release restores the exact prior target on that NPC generation");
    api.current=300;
    Check(pref.Select(api,api.npc,api.p1,api.p2,2400)==p::PreferenceResult::Stock&&!pref.component&&api.current==300,
          "a scripted third-party target remains owned by the game");
    api.current=100;api.accept=false;
    Check(pref.Select(api,api.npc,api.p1,api.p2,2500)==p::PreferenceResult::Refused&&!pref.component&&api.current==100,
          "a native setter that did not take is not counted as a target change");
    api.accept=true;pref.Select(api,api.npc,api.p1,api.p2,2600);api.current=300;
    Check(pref.Release(api)&&api.current==300&&api.restores==1,"a later stock choice cannot be erased on cleanup");
    api.current=100;pref.Select(api,api.npc,api.p1,api.p2,2750);api.p1Present=false;
    Check(pref.Release(api)&&api.current==0&&api.restores==2,"a missing old player is never restored through a stale handle");
}

static void HumanCloseTargetTests(){
    using namespace r17_perception_fixture;
    const bool human=p::HostApproachEnabled(true,false,2);
    Check(human&&p::HostApproachEnabled(true,true,1)&&!p::HostApproachEnabled(true,false,1)&&
          !p::HostApproachEnabled(false,false,2),"ordinary humans and runners admit the host proximity path");
    using Choice=p::HostApproach;
    Check(p::CloseHostApproach(human,false,2,true,0,.8f,25.f)==Choice::Prefer&&
          p::CloseHostApproach(human,false,2,false,0,.8f,25.f)==Choice::Original&&
          p::CloseHostApproach(human,false,2,true,17,.8f,25.f)==Choice::Original&&
          p::CloseHostApproach(human,false,3,true,0,.8f,25.f)==Choice::Original,
          "a human can switch from Ellie to visible Joel without a hit, preserving unseen, busy and third-party targets");
    Check(p::CloseHostApproach(human,true,1,true,17,.8f,25.f)==Choice::HoldMove&&
          p::CloseHostApproach(human,true,1,false,0,.8f,25.f)==Choice::Release,
          "the host handoff holds an active move and yields when perception ends");
}

static void R94RunnerHostTargetTests(){
    using namespace r17_perception_fixture;
    using Choice=p::HostApproach;
    const auto choose=p::CloseHostApproach;
    const Id swing=nr_runner::Sid("runner-swing");
    Check(choose(true,false,2,true,0,.796f,2.445f)==Choice::Prefer&&
          choose(true,false,2,true,0,2.f,3.25f)==Choice::Prefer&&
          choose(true,false,2,true,0,1.4f,27.f)==Choice::Prefer,
          "an idle runner targeting P2 can prefer a visible nearby P1, including when P2 has left sensing range");
    Check(choose(true,false,2,true,0,2.01f,3.5f)==Choice::Original&&
          choose(true,false,2,true,0,1.f,2.24f)==Choice::Original&&
          choose(true,false,2,true,0,1.7f,.8f)==Choice::Original&&
          choose(true,false,2,false,0,.8f,4.f)==Choice::Original,
          "ties, a closer guest and an unseen or distant host keep the existing choice");
    for(int seat:{-1,0,1,3})
        Check(choose(true,false,seat,true,0,.8f,4.f)==Choice::Original,"acquisition requires a known guest target");
    Check(choose(false,false,2,true,0,.8f,4.f)==Choice::Original&&
          choose(true,false,2,true,swing,.8f,4.f)==Choice::Original&&
          choose(true,true,1,false,swing,3.f,.7f)==Choice::HoldMove,
          "other profiles and enemies use stock targeting, and a live melee move keeps its current victim");
    Check(choose(true,true,1,true,0,2.25f,3.f)==Choice::Prefer&&
          choose(true,true,1,true,0,2.31f,3.f)==Choice::Release&&
          choose(true,true,1,true,0,1.f,1.2f)==Choice::Release&&
          choose(true,true,2,false,0,.8f,4.f)==Choice::Release&&
          choose(true,true,3,true,0,.8f,4.f)==Choice::Release,
          "a held host choice tolerates small changes and releases on lost sight, a competing player or another stock target");
    PreferenceApi api;
    p::Preference<Actor> pref;
    api.current=api.p2.id;
    Check(pref.Select(api,api.npc,api.p2,api.p1,2000)==p::PreferenceResult::Acquired&&
          api.current==api.p1.id&&pref.Tracks(api.p1)&&!pref.Tracks(api.p2)&&pref.prior==api.p2,
          "the verified game preference can move from the guest to the physical host");
    Check(pref.Select(api,api.npc,api.p2,api.p1,2250)==p::PreferenceResult::Renewed&&api.writes==1,
          "holding the nearer host does not repeat the native write");
    Check(pref.Release(api)&&api.current==api.p2.id&&api.restores==1,"release restores the previous guest preference");
    api.current=0;
    Check(pref.Select(api,api.npc,api.p2,api.p1,2500)==p::PreferenceResult::Acquired&&pref.Release(api)&&!api.current,
          "an empty prior preference is restored as empty");
    api.current=300;
    Check(pref.Select(api,api.npc,api.p2,api.p1,2750)==p::PreferenceResult::Stock&&api.current==300,
          "the host handoff preserves a scripted third actor");
    api.current=api.p2.id;api.accept=false;
    Check(pref.Select(api,api.npc,api.p2,api.p1,3000)==p::PreferenceResult::Refused&&!pref.component&&api.current==api.p2.id,
          "failed host preference readback does not take ownership");
    api.accept=true;
    Check(pref.Select(api,api.npc,api.p2,api.p1,3250)==p::PreferenceResult::Acquired,"reacquire once the game accepts");
    api.current=300;
    Check(pref.Release(api)&&api.current==300,"cleanup preserves a subsequent stock choice");
    api.current=0;
    Check(pref.Select(api,api.npc,api.p1,api.p2,3500)==p::PreferenceResult::Acquired&&
          pref.Select(api,api.npc,api.p2,api.p1,3750)==p::PreferenceResult::Acquired&&pref.Tracks(api.p1)&&!pref.prior.id,
          "transferring an owned guest preference preserves the original empty preference");
}
