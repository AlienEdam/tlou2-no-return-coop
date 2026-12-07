#pragma once
#include "stalker_branches.hpp"
#include "../src/infected_position_recovery.hpp"

namespace r245_tests {
namespace roots=standalone::enemy_roots;
namespace recovery=standalone::infected_recovery;
namespace vr=standalone::victim_roots;
using Id=std::uint64_t;
inline roots::Pose Position(std::istream& in){
    roots::Pose p{{0,0,0,1},{0,0,0,1}};
    in>>p.position[0]>>p.position[1]>>p.position[2];
    Check(bool(in),"measured stalker position");return p;
}
inline void Draw(std::istream& in,float& peak){
    unsigned dt{};in>>dt;
    auto shown=Position(in);const auto landed=Position(in),firstHost=Position(in),host=Position(in);
    Check(roots::Distance(shown,landed)>5&&roots::Distance(firstHost,host)<.03f,"a visible local jump with a continuous host");
    roots::OrdinaryDisplay display;
    unsigned frame=1;
    while(roots::Distance(shown,host)>.01f&&frame<65){
        const auto next=display.Place(shown,host,frame,1000+frame*dt,false);
        const auto duplicate=display.Place(next,host,frame,1000+frame*dt,false);
        const auto movement=roots::Distance(next,shown);
        Check(roots::Distance(duplicate,next)<.001f&&movement<=.651f,"one correction budget across callbacks for the same rendered frame");
        peak=(std::max)(peak,movement);shown=next;++frame;
    }
    Check(roots::Distance(shown,host)<.01f&&frame*dt<900,"both measured paths converge on the actual host location");
    Check(roots::Distance(display.Place(shown,landed,frame,2000,true),landed)<.001f,"verified real host relocation is immediate");
}
inline void Repair(std::istream& in){
    bool leased{};in>>leased;auto local=Position(in);const auto host=Position(in);
    nr_enemy::Link link{81,82,1,1,1000,true,false,true};
    nr_enemy::Binding binding{3,4,5,6,7,91,92,4};
    nr_enemy::View v{};v.key={1,1,1,standalone::stalker_swings::Spawner,binding.id,0};v.peerId=44;
    recovery::BindingHistory history{};
    for(unsigned frame=1;frame<65;++frame){
        const Id now=link.at=1000+16*frame;
        history.Observe(v,binding,link,5,frame,now,leased);
        nr_enemy::Sample s{};s.sequence=frame;s.spawner=v.key.spawner;s.look=binding.look;
        s.hostBoot=81;s.joinBoot=82;s.run=s.encounter=1;s.received=now;s.capturedUs=16000*frame;s.poseReady=true;
        std::copy_n(host.position.begin(),3,s.pose.position.begin());
        const auto before=local;
        const auto r=recovery::Check(history,{s,now,now},link,v.key,[&](auto& p){p=local;return recovery::Action::Chase;},
            [&](const auto& x){return x.sequence==frame;},[&](auto dest,auto& observed){local=observed=dest;return true;},[&]{return now;});
        Check(r.decision==recovery::Decision::Recovered&&roots::Distance(local,before)<=.651f,"verified script writer steps toward the host");
        if(!history.closing)break;
    }
    Check(roots::Distance(local,host)<.01f,"script repair also finishes below its two metre entry threshold");
}
inline void Swing(std::istream& in){
    Id episode{},host{},guest{},root{},strike{},tell{},combo{};
    std::uint16_t occurrence{};in>>episode>>host>>guest>>occurrence>>root>>strike>>tell>>combo;
    stalker_swing_tests::Observer o{host,guest,root,occurrence};
    o.host.now+=2000;o.guest.now+=2000;
    stalker_branch_tests::Advertise(o.host,o.guest,true);stalker_branch_tests::Advertise(o.guest,o.host,true);
    Check(o.guest.wire.TracksStalkerBranches(o.guest.scope),"peer negotiated native stalker branches");
    o.Phase(strike,true);o.local.generation=17;o.mirror.action=o.local;
    const auto m=o.Measure(tell);
    vr::WaitingStalkerPhase pending{};
    pending.Received(o.host.scope,o.actors,m,1000,1000,o.mirror);
    Check(!pending.Due(o.host.scope,1000,o.mirror)&&pending.Due(o.host.scope,1016,o.mirror),
          "retry the unsubmitted stage on the next script tick before the next wire refresh");
    auto expired=pending;
    Check(!expired.Due(o.host.scope,1501,o.mirror),"expired receipts cannot start a late stage");
    vr::HostStalkerPredecessor gate{o.host.scope,m.episode,1000,o.actors,o.local,root,1};
    auto other=o.actors;++other.defender.id;
    Check(gate.OwnsTell(o.host.scope,o.actors,tell,o.local,1703)&&!gate.OwnsTell(o.host.scope,other,tell,o.local,1703),
          "only the victim's signed stalker and predecessor own this native branch");
    auto reused=o.local;++reused.generation;
    Check(!gate.OwnsTell(o.host.scope,o.actors,tell,reused,1703)&&!gate.OwnsTell(o.host.scope,o.actors,tell,o.local,3001),
          "a reused or expired native allocation cannot suppress a selection");
    if(!combo){
        o.local={};Check(o.Apply(m),"the recorded upward tell can start from idle");
        auto end=m;end.ended=true;++end.serial;
        pending.Received(o.host.scope,o.actors,end,1020,1020,o.mirror);
        Check(!pending.Due(o.host.scope,1036,o.mirror),"owner END clears a pending presentation");
        o.mirror.Apply(o.host.scope,end,o.actors,[]{return vr::Submission{};},[&]{return std::optional{o.local};},
                       [](vr::Action){return vr::EndResult::Ended;});
        Check(o.mirror.closed&&o.mirror.stage==2&&!o.Apply(m),"an interrupted owner tell never starts a second swing");return;
    }
    unsigned ownerDt{},arrivalDt{},oldDt{};in>>ownerDt>>arrivalDt>>oldDt;
    Check(episode==63&&ownerDt==arrivalDt&&oldDt==16&&ownerDt==922,"owner, arrival and old playback intervals");
    auto replacement=o.local;++replacement.instance;++replacement.generation;
    o.local=replacement;
    Check(!o.Apply(m)&&o.mirror.action!=replacement,"old strict-allocation check misses the first receipt");
    Check(!o.mirror.ObserveStalkerPhase(o.host.scope,other,m,replacement,true)&&
          !o.mirror.ObserveStalkerPhase(o.host.scope,o.actors,m,replacement,false)&&o.mirror.action!=replacement,
          "both roles and the signed pair are required to follow a replaced allocation");
    o.mirror.ObserveStalkerPhase(o.host.scope,o.actors,m,replacement,true);
    const auto tellAt=o.host.now;
    Check(o.Apply(m)&&!o.Apply(m),"native continuation starts on the first matching receipt and refreshes do not restart it");
    o.host.now+=arrivalDt-1;o.guest.now+=ownerDt-1;
    const auto hit=o.Measure(combo);
    auto native=o.local;++native.instance;++native.lineage.step;native.name=combo;native.generation=21;
    auto foreign=native;++foreign.lineage.context;
    Check(!o.mirror.ObserveStalkerPhase(o.host.scope,o.actors,hit,foreign,true)&&
          o.mirror.ObserveStalkerPhase(o.host.scope,o.actors,hit,native,true)&&
          !o.mirror.ObserveStalkerPhase(o.host.scope,o.actors,hit,native,true)&&o.host.now-tellAt==ownerDt,
          "adopt the matching native strike once, on its own signed tick and sequence");
}
inline void Run(){
    wchar_t path[MAX_PATH]{};
    if(!GetEnvironmentVariableW(L"NR_R245_STALKER",path,MAX_PATH))return;
    std::ifstream in{std::filesystem::path(path)};char kind{};unsigned draws{},repairs{},swings{};float peak{};
    while(in>>kind){
        if(kind=='D'){Draw(in,peak);++draws;}
        else if(kind=='R'){Repair(in);++repairs;}
        else{Check(kind=='S',"known stalker fixture row");Swing(in);++swings;}
    }
    Check(in.eof()&&draws==2&&repairs==10&&swings==2,"full r243 capture replayed");
    std::cout<<"r245 largest replayed draw step in metres "<<peak<<"\n";
    std::puts("PASS r245 bounded stalker rig and script corrections, signed follow-up timing and interrupted tell");
}
}
