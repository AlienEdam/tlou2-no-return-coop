#pragma once
#include "../src/bystander_lease.hpp"
#include "../src/finishing_moves.hpp"

namespace finisher_release_tests {
namespace fr=standalone::finisher_release;
namespace by=standalone::bystander;
using fr::Id;
using fr::Pose;
struct Archive {
    Id episode,wire,phase,move;unsigned generation;
    Pose from,target,firstDraw;
    double metres,degrees;
};
// Closed r340 LAN handback records. The final column pair measures the actual first draw.
inline constexpr Archive cases[]{
    {21,26,4,1507107777530066765ULL,22281,
     {{4.88874f,1.72275f,-254.461f,1},{0,.932716f,0,-.360612f}},{{8.39067f,1.98593f,-251.369f,1},{0,-.425072f,0,-.90516f}},
     {{8.39067f,1.98593f,-251.369f,1},{0,-.425072f,0,-.90516f}},4.6790214,171.9651064},
    {82,85,2,4927827671989569198ULL,133874,
     {{12.769f,1.6211f,18.621f,1},{0,.868597f,0,-.495519f}},{{13.1949f,2.40088f,14.8301f,1},{0,.979324f,0,.202298f}},
     {{12.769f,1.6211f,18.621f,1},{0,.868597f,0,-.495519f}},0,0},
    {32,37,4,9628081219707643266ULL,22281,
     {{37.8887f,2.55588f,-263.159f,1},{0,.669875f,0,.742474f}},{{35.7337f,2.55588f,-263.94f,1},{0,.722058f,0,.691833f}},
     {{37.8887f,2.55588f,-263.159f,1},{0,.669875f,0,.742474f}},0,0}
};
inline bool Near(const Pose& a,const Pose& b){return fr::Distance(a,b)<.001f&&fr::Angle(a,b)<.02f;}
enum class Change { None, Generic, Episode, NewWire, Rebind, Generation, SignedGeneration, NoHold, NoAdvance, Gap, RenderGap, Teleport, EarlyTeleport, NewLife, Stale };
struct Fixture {
    fr::Tracker tracker;
    fr::End end;
    fr::Stream stream;
    explicit Fixture(const Archive& a){
        end.scope=8;end.wire=a.wire;end.stage.action=a.episode;end.stage.stage=a.phase;end.stage.move=a.move;
        end.stageArrival=975;
        end.stage.target={11,12,13,1};end.partner={101,{102,a.generation},103};
        stream={201,301,1000,997,5,3,end.partner.body,end.partner.handle,7,19,113,true};
    }
    std::optional<fr::End> Prepare(Change change){
        auto prior=end;--prior.wire;prior.stage.ticket.generation[0]=23;
        if(change==Change::EarlyTeleport)stream.lastTeleport=980;
        tracker.StageSeen(prior,false,standalone::guest_combat::TerminalMove(prior.stage.move));
        tracker.Observe(stream,change!=Change::NoHold);
        if(change==Change::Episode)++end.stage.action;
        if(change==Change::Generic)end.wire=0;
        end.stage.ticket.generation[0]=change==Change::SignedGeneration?24:23;
        tracker.StageSeen(end,true,change!=Change::Generic,change!=Change::Stale);
        auto& t=end.stage.target;
        standalone::finisher_victim::received.store({end.scope,end.stage.action,end.wire+(change==Change::NewWire),
            end.stage.move,t.spawner,t.occurrence,t.host,t.guest,true});
        ++stream.frame;stream.at+=20;stream.received+=20;
        if(change!=Change::NoAdvance)++stream.seq;
        if(change==Change::Gap)++stream.continuity;
        if(change==Change::RenderGap)++stream.renderInterval;
        if(change==Change::Teleport)++stream.teleports;
        if(change==Change::NewLife)++stream.life;
        if(change==Change::Generation){++end.partner.handle.generation;stream.handle=end.partner.handle;}
        if(change==Change::Rebind){++end.partner.body;stream.body=end.partner.body;}
        return fr::ForReturn(tracker,end.scope,end.partner,stream);
    }
};
inline std::array<Pose,5> Draw(const Archive& a,bool enabled,Change change,bool moving=false){
    fr::enabled=enabled;
    Fixture f(a);
    auto proof=f.Prepare(change);
    Check(bool(proof)==(enabled&&change==Change::None),"only continuous matching signed END can identify the native edge");
    auto hands=std::make_unique<by::Handbacks>();
    by::ReturnLocator slot{f.end.scope,~Id{},0,
        f.end.partner.entity,f.end.partner.body,f.end.partner.handle,by::Destination::PlayerStream};
    slot.finisher=proof;slot.glide.from=a.from;
    hands->Arm(slot,1000);
    std::array<Pose,5> out{};
    by::Handback legacy{};legacy.from=a.from;bool legacyArmed=true;
    const int times[]{0,150,450,899,901};
    for(unsigned i=0;i<out.size();++i){
        auto target=a.target;
        if(moving)target.position[0]+=times[i]*.001f;
        Pose shown{};
        const bool used=hands->Draw(slot.destination,slot.body,1000.+times[i],target,shown,&f.stream);
        out[i]=used?shown:target;
        Pose baseline=target;
        if(legacyArmed)legacyArmed=legacy.Draw(target,1000.+times[i],baseline);
        if(!proof||a.episode!=21)
            Check(std::memcmp(&out[i],&baseline,sizeof(Pose))==0,"each byte matches the original generic Draw on fixed and moving targets");
        if(i==0&&proof){
            auto rig=out[i];rig.position[1]+=.125f;
            fr::measurements.Post(f.stream.lease,f.stream.frame,slot.body,slot.handle,rig);
        }
        ++f.stream.frame;++f.stream.seq;
    }
    Check(!hands->Armed(),"fixed or moving target takes ordinary ownership by 901 ms");
    return out;
}
inline void Run(){
    const auto oldScope=by::scopeLive;const auto oldAlive=by::returnBodyAlive;
    const auto oldEnabled=fr::enabled.load();const auto oldWire=standalone::finisher_victim::received.load();
    by::scopeLive=+[](Id){return true;};by::returnBodyAlive=+[](const by::ReturnLocator&){return true;};
    for(const auto& a:cases){
        const auto off=Draw(a,false,Change::None),on=Draw(a,true,Change::None);
        Check(Near(off[0],a.firstDraw)&&std::abs(fr::Distance(a.from,off[0])-a.metres)<.001&&
              std::abs(fr::Angle(a.from,off[0])-a.degrees)<.02,"legacy first draw matches independent archived output");
        Check(Near(on[0],a.from)&&on.back()==a.target&&off.back()==a.target,"release holds first display then reaches the archived target");
        if(a.episode!=21)Check(on==off,"sub-four-metre controls remain bit-identical at every sampled time");
        const auto moving=Draw(a,true,Change::None,true);
        auto final=a.target;final.position[0]+=.901f;
        Check(Near(moving[0],a.from)&&Near(moving.back(),final),"return follows the moving stream");
        std::cout<<"FINISHER_RELEASE_REPLAY "<<a.episode<<" oldStepM="<<fr::Distance(a.from,off[0])
            <<" oldAngleDeg="<<fr::Angle(a.from,off[0])<<" newStepM="<<fr::Distance(a.from,on[0])
            <<" newAngleDeg="<<fr::Angle(a.from,on[0])<<" targetAtMs=901\n";
    }
    const auto legacy=Draw(cases[0],false,Change::None,true);
    for(auto change:{Change::Generic,Change::Episode,Change::NewWire,Change::Rebind,Change::Generation,
                     Change::SignedGeneration,Change::NoHold,Change::NoAdvance,Change::Gap,Change::RenderGap,
                     Change::Teleport,Change::EarlyTeleport,Change::NewLife,Change::Stale})
        Check(Draw(cases[0],true,change,true)==legacy,"unqualified moving return matches legacy in all components");
    for(bool teleport:{false,true}){
        const auto& a=cases[0];Fixture f(a);fr::enabled=true;
        by::ReturnLocator slot{f.end.scope,~Id{},0,f.end.partner.entity,f.end.partner.body,f.end.partner.handle,by::Destination::PlayerStream};
        slot.finisher=f.Prepare(Change::None);slot.glide.from=a.from;
        auto hands=std::make_unique<by::Handbacks>();hands->Arm(slot,1000);Pose shown{};
        Check(hands->Draw(slot.destination,slot.body,1000,a.target,shown,&f.stream)&&
              !hands->HoldsOther(slot.destination,slot.body,~Id{}),"a signed edge keeps the native return arbitration key");
        if(teleport)++f.stream.teleports;
        else{auto next=standalone::finisher_victim::received.load();++next.wire;standalone::finisher_victim::received.store(next);}
        Check(!hands->Draw(slot.destination,slot.body,1017,a.target,shown,&f.stream)&&!hands->Armed(),
              "a new signed stage or owner teleport interrupts an in-progress large correction");
    }
    const auto metrics=fr::measurements.Status();
    Check(metrics.find("\"firstPostPassRigDeltaM\":0.125")!=std::string::npos&&metrics.find("\"convergedMs\":901")!=std::string::npos,
        "same-frame completed rig and measured completion are exported");
    by::scopeLive=oldScope;by::returnBodyAlive=oldAlive;fr::enabled=oldEnabled;standalone::finisher_victim::received.store(oldWire);
    std::cout<<"PASS r348 archived signed finisher returns preserve only the continuous same-life offset\n";
}
}
