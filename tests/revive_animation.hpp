#pragma once
#include "../src/coop_revive_performers.hpp"
#include <iostream>
#include <stdexcept>
namespace r255_revive_animation_tests {
namespace a=standalone::coop_revive_play::performers;
namespace rv=standalone::coop_revive;
inline void Need(bool yes,const char* message){if(!yes)throw std::runtime_error(message);}
struct Output {
    bool pairOK=true,phaseOK=true,gesture=true,moving{};
    unsigned starts{},fallbacks{},ticks{},finishes{},stops{},confirmed{},releasedPair{},lastPatient=9;
    a::DrawingLease lease;
    bool BeginPair(const a::Show& s,unsigned){++starts;lastPatient=s.pair.patient;return pairOK;}
    bool MaintainPair(const a::Show&,unsigned,rv::Id){return phaseOK;}
    void LeavePair(const a::Show&){++releasedPair;}
    bool Finish(const a::Show&){++finishes;return !moving;}
    bool ExitMovement(const a::Show&)const{return moving;}
    void BeginFallback(a::Show& s,rv::Id,unsigned){++fallbacks;s.mode=gesture?a::Mode::Reach:a::Mode::Stance;}
    void MaintainFallback(const a::Show&,rv::Id){++ticks;}
    void Own(const a::Show& s,rv::Id now){lease.store({s.pair.seats[1].object,s.pair.seats[1].generation,now+250});}
    void Release(const a::Show&,bool success){++stops;if(success)++confirmed;lease.store({});}
};
inline auto Bodies(){return std::array<a::Body,2>{a::Body{100,8,32,4},a::Body{200,16,64,6}};}
inline rv::View Held(bool localHelper){
    rv::View v{};v.binding=42;v.negotiated=true;
    if(localHelper){v.remoteDown=v.helping=true;v.remoteEpisode=12;}
    else {v.localDown=v.beingHelped=true;v.localEpisode=12;}
    return v;
}
inline void Finished(rv::View& v,bool localHelper){
    v.localDown=v.remoteDown=v.beingHelped=v.helping=v.restorePending=v.patientRestoring=false;
    (localHelper?v.remoteRescuedEpisode:v.localRescuedEpisode)=12;
}
inline void Run(){
    const auto bodies=Bodies();const auto& remote=bodies[1];
    for(bool helper:{false,true}){
        auto held=Held(helper);a::Show s;Output out;
        for(unsigned ms:{0u,810u,1250u,4000u,4900u}){
            held.progressMs=ms;s.Tick(held,bodies,1000+ms,out);
            Need(s.mode==a::Mode::StockPair&&!s.exiting&&out.starts==1&&out.finishes==0&&
                 out.lastPatient==unsigned(helper)&&out.lease.For(remote.object,remote.generation,1000+ms),
                 "both bodies retain each role across old entry/loop/pull seams");
        }
        held.patientRestoring=true;
        if(helper)held.helping=false;else held.restorePending=true;
        s.Tick(held,bodies,6000,out);
        Need(s.mode==a::Mode::StockPair&&!s.exiting&&!out.stops&&!out.finishes,"Restoring bridges to owner recovery");
        Finished(held,helper);s.Tick(held,bodies,6090,out);
        Need(s.exiting&&out.finishes==1&&!out.stops,"standing acknowledgement starts exactly one exit");
        s.Tick(held,bodies,6090+a::ExitMs-1,out);
        Need(s.exiting&&out.finishes==1,"exit retains both performers up to its cap");
        s.Tick(held,bodies,6090+a::ExitMs,out);s.Tick(held,bodies,9000,out);
        Need(s.mode==a::Mode::Off&&out.finishes==1&&out.confirmed==1&&!out.lease.Active()&&a::ExitMs<=1300,
             "exit releases both native owners when both are upright");
        auto move=Held(helper);Output moved;a::Show mobile;mobile.Tick(move,bodies,1000,moved);
        Finished(move,helper);mobile.Tick(move,bodies,6000,moved);moved.moving=true;mobile.Tick(move,bodies,6016,moved);
        Need(!moved.lease.Active()&&moved.confirmed==1&&mobile.mode==a::Mode::Off,"movement releases the pair on the next service frame");
        for(bool arm:{false,true}){
            auto v=Held(helper);Output partial;partial.pairOK=false;partial.gesture=arm;a::Show fall;
            for(unsigned ms:{0u,1200u,3000u,4900u}){v.progressMs=ms;fall.Tick(v,bodies,100+ms,partial);}
            Need(partial.fallbacks==1&&partial.ticks==4&&fall.mode==(arm?a::Mode::Reach:a::Mode::Stance)&&
                 partial.lastPatient==unsigned(helper)&&partial.lease.For(remote.object,remote.generation,5000),
                 "observer partial or absent gesture preserves the native base for both roles");
            v.helping=v.beingHelped=false;fall.Tick(v,bodies,5016,partial);
            Need(!partial.lease.Active()&&partial.stops==1&&!partial.confirmed,"a released hold returns both roles next frame");
        }
    }
    auto v=Held(true);a::Show invalid;Output gone;invalid.Tick(v,bodies,100,gone);gone.phaseOK=false;invalid.Tick(v,bodies,300,gone);
    Need(gone.releasedPair==1&&gone.fallbacks==1&&invalid.mode==a::Mode::Reach,"missing current pair phase retires both halves before fallback");
    v.helping=false;v.patientRestoring=true;invalid.Tick(v,bodies,2200,gone);invalid.Tick(v,bodies,3201,gone);
    Need(!gone.lease.Active()&&!gone.confirmed&&invalid.mode==a::Mode::Off,"remote Restoring timeout cannot retain an absent partner");
    invalid.Tick(v,bodies,3400,gone);Need(!gone.lease.Active(),"Restoring cannot start an unobserved rescue");
    v=Held(false);a::Show changed;Output swapped;changed.Tick(v,bodies,20,swapped);
    auto replacement=bodies;++replacement[1].generation;v.beingHelped=false;changed.Tick(v,replacement,42,swapped);
    Need(!swapped.lease.Active()&&!swapped.confirmed&&changed.mode==a::Mode::Off,"recycled same-address body drops original pose");
    v=Held(false);changed.Tick(v,replacement,80,swapped);v.terminal=true;changed.Tick(v,replacement,110,swapped);
    Need(!swapped.lease.Active()&&!swapped.confirmed,"terminal supersedes rescue on both seats");
    v=Held(false);changed.Tick(v,bodies,130,swapped);++v.binding;v.beingHelped=false;changed.Tick(v,bodies,140,swapped);
    Need(!swapped.lease.Active()&&!swapped.confirmed,"binding change cannot revive a stale actor");
    unsigned start{},faded=0;Need(!a::BeginBoth([&](unsigned i){++start;return i==0;},[&](unsigned i){faded|=1u<<i;})
        &&start==2&&faded==1,"failed observer start rolls back the previously started physical half");
    Need(a::Qualified(1,1,11,11,271,30.f)==9.f&&!a::Qualified(1,1,11,22,271,30.f)&&
         !a::Qualified(1,2,11,11,271,30.f)&&!a::Qualified(1,1,11,11,0,30.f),"duration alone cannot admit an incompatible or renamed track");
    Need(a::ExpectedPhase(0)==24.f/270.f&&a::ExpectedPhase(9999)==74.f/270.f,"only pre-get-up stock samples during hold");
    const auto phase=[](float value){return a::ReadPhase(true,std::bit_cast<std::uint32_t>(value));};
    Need(!a::ReadPhase(false,0)&&!a::ReadPhase(true,UINT64_MAX)&&!phase(-1.f)&&!phase(0.f)&&!phase(1.f)&&phase(.3f),
         "empty, missing, and finished gestures have no positive reach");
    Need(a::CheckArm({},-1.f,2)==a::ArmStep::Retry&&a::CheckArm(.3f,-1.f,1)==a::ArmStep::Freeze&&
         a::CheckArm(.31f,.3f,2)==a::ArmStep::Confirm&&a::CheckArm(.52f,.3f,2)==a::ArmStep::Retry,
         "only positively measured held phase counts a sustained arm");
    a::DrawingLease lease;lease.store({remote.object,remote.generation,2000});
    Need(lease.For(remote.object,remote.generation,1800)&&!lease.For(remote.object,7,1800)&&
         !lease.For(101,remote.generation,1800)&&!lease.For(remote.object,remote.generation,2001),"only fresh current proxy uses native commands");
    const auto posture=[](std::optional<bool> prone,std::optional<bool> crouch){
        return a::ReadStance(1,2,3,[&](int k){return k==1?prone:crouch;});
    };
    Need(!posture({},false)&&!posture(false,{})&&posture(true,{})==1&&posture(false,true)==2&&posture(false,false)==3,
         "standing is known only when the native returns both negative posture decisions");
    Need(!a::RemoteDrawable(a::Mode::Stance,false,0,0,100)&&!a::RemoteDrawable(a::Mode::Reach,false,0,100,101)&&
         !a::RemoteDrawable(a::Mode::Reach,false,1,0,100)&&!a::RemoteDrawable(a::Mode::Reach,false,1,100,401)&&
         a::RemoteDrawable(a::Mode::Reach,false,1,100,400)&&a::RemoteDrawable(a::Mode::Stance,true,1,0,500)&&
         a::RemoteDrawable(a::Mode::StockPair,false,1,0,500),"observer requires a proven local body, fresh named helper arm or started stock pair");
    std::cout<<"PASS r255 revive presentation keeps both performer roles through the hold and exits on release or confirmed recovery\n";
}
}
