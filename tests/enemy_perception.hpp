#pragma once
#include "../src/perception_native.hpp"
#include "../src/runner_approach.hpp"
#include "../src/enemy_shots.hpp"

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
    mutable unsigned reads{};
    unsigned failRead{};bool failCall{},replaceAfter{};
    bool Live(Actor a)const{return a==npc||a==p2||(p1Present&&a==p1);}
    bool ReadPreference(Actor a,std::uintptr_t& at,Id& out)const{
        if(++reads==failRead)return false;
        at=component;out=current;return Live(a)&&a==npc;
    }
    bool PreferPlayer(Actor a,Actor b,std::uintptr_t at,Id expected){
        if(!Live(a)||a!=npc||!Live(b)||(b!=p1&&b!=p2)||at!=component||expected!=current)return false;
        ++writes;if(failCall)return false;
        if(accept)current=b.id;
        if(replaceAfter)++component;
        return true;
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

namespace r17_perception_fixture {
namespace journal=standalone::runner_approach;
namespace shots=standalone::enemy_shots;
using Result=p::PreferenceResult;
constexpr p::HumanChallenge ranged{1,2,0,16.f,8.f};
struct Trial {
    PreferenceApi api;
    p::Preference<Actor> pref;
    p::PreferenceWindow window;
    p::PreferenceAudit audit;
    template<bool Retry=true>
    std::string_view Sample(Id at,p::HumanChallenge challenge=ranged,bool record=true){
        audit={};
        const auto result=pref.Select(api,api.npc,api.p1,api.p2,at,record?&audit:nullptr);
        return p::CheckPreference<Retry>(window,challenge,at,result,pref,api,api.npc,api.p1,api.p2,[]{return true;});
    }
};
inline void RetryTests(){
    for(unsigned gap:{500u,501u}){
        Trial t;
        t.Sample(1000);t.Sample(1000+gap);
        Check(t.Sample(1800)==(gap==500?"verified":"skipped")&&t.api.writes==(gap==500?2u:1u),
            "the longest permitted renewal gap is 500 ms");
        Check(t.Sample(2100)=="skipped"&&t.pref.prior==t.api.p1&&t.pref.Release(t.api)&&
            t.api.current==t.api.p1.id&&t.api.restores==1,"one attempt preserves the conditional P1 restoration");
    }
    Trial edge;
    edge.Sample(1000);edge.Sample(1399);
    Check(edge.Sample(1799)=="skipped"&&edge.api.writes==1,"799 ms is too soon");
    Check(edge.Sample(1999)=="verified"&&edge.api.writes==2,"first eligible later poll");
    Check(edge.pref.Release(edge.api),"release before fresh acquisition");
    edge.Sample(2200);edge.Sample(2600);
    Check(edge.Sample(3000)=="verified"&&edge.api.writes==4,"new acquisition permits one new attempt");
    for(unsigned cadence=180;cadence<=500;++cadence){
        Trial t;
        for(unsigned i=0;i!=20;++i){
            const bool due=i==(800+cadence-1)/cadence;
            Check((t.Sample(1000+i*cadence)=="verified")==due,"exactly one attempt at the first eligible renewal");
        }
        Check(t.api.writes==2,"no repeated refreshes");
    }
    for(unsigned fault=0;fault!=3;++fault){
        Trial t;
        t.Sample(1000);t.Sample(1400);
        t.api.failCall=fault==0;
        if(fault==1)t.api.failRead=t.api.reads+2;
        t.api.replaceAfter=fault==2;
        const auto status=t.Sample(1800);
        Check(status==(fault==0?"refused":fault==1?"readback failed":"replaced")&&t.window.used,
              "the attempt is consumed before requesting or reading back");
        Check(t.Sample(2200)=="skipped"&&t.api.writes==2&&t.pref.Release(t.api)&&t.api.restores==(fault==2?0u:1u),
              "failed requests never repeat or restore a replaced component");
    }
    for(unsigned fault=0;fault!=14;++fault){
        auto bad=ranged;
        switch(fault){
            case 0:bad.target=0;break;case 1:bad.target=2;break;case 2:bad.target=3;break;
            case 3:bad.seen=0;break;case 4:bad.seen=1;break;case 5:bad.seen=3;break;
            case 6:bad.blocked=true;break;case 7:bad.close=true;break;case 8:bad.reach=true;break;
            case 9:bad.move=33;break;case 10:bad.d2=2.1f;break;case 11:bad.d1=9.25f;break;
            case 12:bad.d1=30;bad.d2=24.001f;break;default:bad.d1=INFINITY;
        }
        for(unsigned pos=0;pos<=4;++pos){
            Trial t;
            for(unsigned i=0;i<11;++i)t.Sample(1000+i*200,i==pos?bad:ranged);
            Check(t.api.writes==1,"loss of any evidence cancels until reacquisition");
        }
    }
    for(unsigned loss=0;loss!=8;++loss){
        p::HumanFollowup life;
        Check(life.Begin(true,true,2,7,0,false,false),"ordinary paired host human");
        life.challenge.Advance(1000,Result::Acquired,5,true);
        life.Begin(loss!=0,loss!=1,loss==2?1u:2u,loss==3?0:loss==4?8:7,loss==5?2u:0u,loss==6,loss==7);
        Check(!life.challenge.Advance(1400,Result::Renewed,5,true)&&!life.challenge.Advance(1800,Result::Renewed,5,true),
              "guest, practice, runner, unpair, new peer, down, revive and clock reversal cancel ownership timing");
    }
    for(unsigned loss=0;loss!=7;++loss){
        Trial t;
        t.Sample(1000);t.Sample(1400);
        if(loss==0)t.api.failRead=t.api.reads+1;
        if(loss==1)++t.api.component;
        if(loss==2)t.api.current=300;
        if(loss==3)++t.api.npc.generation;
        if(loss==4)t.api.p1Present=false;
        if(loss==5)t.window.Advance(1300,Result::Renewed,t.api.component,true);
        if(loss==6)t.window={}; // unavailable action, no selection
        Check(t.Sample(1800)=="skipped"&&t.api.writes==1,"stale or interrupted ownership never retries");
        if(loss==2)Check(t.audit.result=="stock"&&t.audit.replaced&&t.api.current==300,"unrelated stock preference wins");
        if(loss==3)Check(t.audit.result=="stock"&&t.api.restores==0,"recycled NPC cannot restore its predecessor");
    }
    Trial failed;
    failed.api.failRead=2;
    failed.Sample(1000);
    Check(failed.pref.component&&!failed.audit.readBack&&failed.audit.result=="readback failed","cleanup tracking is not verification");
    failed.Sample(1400);failed.Sample(1800);
    Check(failed.api.writes==1&&!failed.window.acquired,"renewals cannot manufacture a successful acquisition");
    Trial rejected;
    rejected.api.accept=false;rejected.Sample(1000);
    Check(rejected.audit.result=="preference rejected"&&rejected.audit.readBack&&rejected.audit.after==100&&!rejected.pref.component,
          "a successful call can leave the prior preference in place");
}
inline void HistoryTests(){
    const journal::Subject life{11,22,80,81,2,3,4,5,true,44};
    for(unsigned mode=0;mode!=3;++mode){
        const auto log=std::make_unique<journal::HumanHistory>();
        journal::HumanObservations prior;
        journal::HumanPoll row{life,9,1000};
        if(mode==2){
            for(int i=0;i<384;++i){row.state.target=i%2;row.at++;log->Record(prior,row);}
            prior={};
        }
        Trial t;
        for(unsigned i=0;i<9;++i){
            row.at=2000+i*200;
            const auto result=t.Sample<false>(row.at,ranged,mode!=0);
            Check(result==(i==4?"eligible":"skipped"),"measurement points to the first 800 ms mismatch");
            if(!mode)continue;
            row.state.target=1;row.state.targetId=100;row.state.preference=t.audit;
            row.state.requested=row.state.owner=2;row.mismatchMs=i*200;
            log->Record(prior,row);
        }
        Check(t.api.reads==10&&t.api.writes==1&&t.api.current==200&&t.pref.Release(t.api)&&t.api.restores==1&&
              t.api.reads==12&&t.api.current==100,"recording off, on and full have identical API calls and restoration");
        if(!mode)continue;
        row.at=4000;row.state.target=2;row.state.targetId=200;row.mismatchMs=0;log->Record(prior,row);
        row.at=4200;row.state.target=-1;row.state.targetId=0;log->Record(prior,row);
        row.at=4400;row.state.target=0;log->Record(prior,row);
        std::ostringstream out;log->Write(out);
        const auto json=out.str();
        Check(json.find("\"firstMismatch\":1")!=std::string::npos&&json.find("\"elapsedMs\":400")!=std::string::npos&&
              json.find("\"elapsedMs\":200")!=std::string::npos&&json.find("\"after\":200")!=std::string::npos,
              "record the first mismatch and use the next valid target across a failed read");
        Check(json.find(mode==1?"\"count\":6,":"\"count\":390,")!=std::string::npos&&
              json.find(mode==1?"\"p1\":9,":"\"p1\":201,")!=std::string::npos,"all polls counted, only changes retained");
        if(mode==2)Check(json.find("\"rows\":[{\"order\":7,")!=std::string::npos,"ring retains the newest 384 changes");
    }
}
inline void MeasuredCases(){
    // Recorded target and direct sight are inputs. No readback or uninterrupted
    // ownership was present in these earlier change-only journals.
    constexpr p::HumanChallenge first{1,2,0,7.910f,5.063f},second{1,3,0,7.004f,3.383f};
    Check(first.Eligible()&&!second.Eligible()&&nr_runner::ChooseOpponent(true,true,second.d1,second.d2,false)==2,
          "r666 rows 123-124 already prefer P2 by distance, both players visible at +282");
    Trial t;t.Sample(499988171,first);t.Sample(499988453,second);
    Check(t.api.writes==1&&!t.window.acquired,"a simulated acceptance does not retry on the recorded sight change");
    for(const auto& input:std::array{
        p::HumanChallenge{1,3,0,2.230f,1.622f},p::HumanChallenge{1,3,0,2.258f,1.993f},
        p::HumanChallenge{1,3,0,3.932f,.603f},p::HumanChallenge{1,3,15326489431350086854ULL,4.157f,.426f}})
        Check(!input.Eligible(),"r645 bullet 3 and r467 melee 21 do not justify overriding close combat");
    const std::array<p::HumanChallenge,6> melee{{
        {1,2,16228329223774004045ULL,16.984f,1.280f},{1,2,1325013158538612235ULL,17.459f,.736f},
        {1,2,0,17.740f,.777f},{1,2,9000140246064814974ULL,17.745f,.799f},
        {1,2,0,17.749f,1.322f},{2,2,14107047030501344782ULL,17.464f,1.814f}}};
    for(const auto& input:melee)Check(!input.Eligible(),"r731 episode 194 switches to P2 during close combat without a ranged retry");
    // r766 serial order and aimed-at seats. The fixture supplies synthetic host ticks.
    constexpr unsigned aims[]{1,1,1,0,0,0,0,0,0,0,0,1,0,0,0,0,1,0,1,0,0,1,1,0,1,1,1,0,1,1,1,0,0,1,1,0};
    const auto log=std::make_unique<shots::Journal>();
    const nr_enemy::Link link{11,22,2,3,8000,true,true,true};
    Id serial{};
    for(auto aim:aims){
        ++serial;
        log->HostEmission({link,{44,80,81,5},serial,99,0,static_cast<shots::Player>(aim),"host-emitted",0,true,1},
            8000+serial,4,9);
    }
    log->HostEmission({link,{44,80,81,5},0,99,0,shots::Player::Guest,"host-fired-without-relay",0,true,1},8100,4,9);
    const auto json=log->Json();
    Check(std::count(std::begin(aims),std::end(aims),1u)==16&&serial==36&&json.find("\"order\":37,")!=std::string::npos&&
          json.find("\"shot\":0,\"weapon\":99,\"targetPlayer\":1")!=std::string::npos&&
          json.find("\"emittedAt\":8100,\"book\":4,\"generation\":9")!=std::string::npos,
          "r766 aimed-at seats and independent unrelayed order and time");
}
}
static void HumanPreferenceTests(){
    r17_perception_fixture::RetryTests();
    r17_perception_fixture::HistoryTests();
    r17_perception_fixture::MeasuredCases();
    std::cout<<"PASS r777 human preference readbacks, next targets, guarded retry and shot times\n";
}
