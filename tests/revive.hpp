#pragma once
#include "revive_animation.hpp"
#include "revive_transport.hpp"
#include "../src/coop_revive_track_data.hpp"

namespace r258_revive_tests {
namespace t=standalone::revive_tracks;
namespace a=standalone::coop_revive_play::performers;
namespace rv=standalone::coop_revive;
using r255_revive_animation_tests::Need;
inline bool Near(float a,float b){return std::abs(a-b)<.0001f;}
struct AuthoredOutput : r255_revive_animation_tests::Output {
    bool BeginPair(a::Show& show,unsigned progress){
        show.authored=t::Prepare({t::Clips,t::StageRoles});show.exitLength=1000;
        return r255_revive_animation_tests::Output::BeginPair(show,progress);
    }
};
inline void DelayedStanding(bool hostPatient,bool complete){
    namespace channel=r249_revive_transport_tests;
    nr_enemy::Signer key(encounter_join::Digest{});const auto sign=[&](auto bytes){return key.Mac(bytes);};
    channel::Pair pair(sign);pair.Ready();
    auto& patient=hostPatient?pair.host:pair.guest;auto& helper=hostPatient?pair.guest:pair.host;
    pair.Knock(patient);pair.Run(250);helper.held=true;
    a::Show healthView,helperView;AuthoredOutput patientOutput,helperOutput;
    const auto bodies=r255_revive_animation_tests::Bodies();
    auto tick=[&](bool transmit){
        pair.at+=25;
        for(auto* seat:{&patient,&helper}){
            const auto now=seat->Time(pair.at);auto room=seat->room;room.link.at=now;
            seat->channel.Set(room,now,seat->physical);seat->channel.Tick(now,seat->metres,seat->held,t::Facing(.5f,1.f,0.f,false));
        }
        pair.Transfer(helper,patient,true);
        const auto v=patient.See(pair.at);
        pair.Transfer(patient,helper,transmit&&!v.restorePending);
        healthView.Tick(v,bodies,patient.Time(pair.at),patientOutput);
        helperView.Tick(helper.See(pair.at),bodies,helper.Time(pair.at),helperOutput);
        return v;
    };
    rv::View v;
    for(unsigned i=0;i<250;++i){
        v=tick(true);if(complete?v.restorePending:v.progressMs>=4850)break;
    }
    Need(complete?v.restorePending:v.beingHelped,"patient's own clock reached the requested release point");
    helper.held=false;tick(false);
    Need(!helperOutput.finishes&&!patientOutput.finishes,"physical release cannot authorize either player to stand");
    if(complete)Need(patient.channel.ConfirmRestore(patient.Time(pair.at),v.localEpisode,v.binding),"only owner HP confirmation commits the successful rescue");
    for(unsigned i=0;i<50;++i)v=tick(true);
    const auto peer=helper.See(pair.at);
    if(complete)Need(!v.localDown&&!peer.remoteDown&&helperOutput.finishes==1&&patientOutput.finishes==1,
        "delayed signed Standing without Restoring finishes both physical and observed halves once");
    else Need(v.localDown&&peer.remoteDown&&!helperOutput.finishes&&!patientOutput.finishes&&!helperView.releasedUntil,
        "a cancelled near-complete hold expires without standing either patient or playing a finish");
}
inline void Run(){
    const t::Catalogue assets{t::Clips,t::StageRoles};
    const std::array<std::uint64_t,6> names{0x102a177941288ebaULL,0x6c5d66dbebd3b2b5ULL,
        0x7cc05e5c8cdb7960ULL,0x15e7e208972d015bULL,0xfb786c9cd59f2beaULL,0x2de09ba79eb813ebULL};
    const unsigned frames[]{45,45,73,73,31,26};
    const auto plan=t::Prepare(assets);
    Need(plan&&assets.clips.size()==6,"the complete Six-role cz1117v release is present");
    for(unsigned i=0;i<6;++i){
        const auto& c=t::Clips[i];
        Need(c.sid==names[i]&&c.frames==frames[i]&&c.source==0x2696d0b4&&c.hierarchy==0xb813aaa4&&
             c.rootCount==(i%2?1:c.frames)&&t::Valid(t::At(c,.47f)),"exact actor97 authored bytes and body-relative root samples");
        const auto root=t::At(c,0.f);
        if(i%2)Need(Near(root.x,0)&&Near(root.z,0)&&Near(root.yaw,0),"receiving patient keeps the captured downed origin");
    }
    Need(Near(plan->duration[t::Enter],44.f/30.f)&&Near(plan->duration[t::Loop],72.f/20.f)&&
         Near(plan->duration[t::Finish],1.f),"authored stage lengths come from the packed tracks");
    Need(plan->AtTime(assets,0.f).id[0]==0&&plan->AtTime(assets,0.f).id[1]==1&&
         plan->AtTime(assets,1.50f).id[0]==2&&plan->AtTime(assets,5.f).id[1]==3,"enter and paired loop remain active through patient acknowledgement");
    const auto finish=plan->AtTime(assets,5.f,.85f);
    Need(finish.id[0]==4&&finish.id[1]==5&&Near(finish.phase[0],.85f)&&Near(finish.phase[1],1.f),"patient completes the original shorter finish while the helper finishes rising");
    auto broken=t::StageRoles;broken[2][1]=8;
    Need(!t::Prepare({t::Clips,broken}),"absent half declines the whole pair");
    const auto heading=t::Facing(1,0,0,false);
    Need(t::Standing(heading)&&Near(t::FacingYaw(heading),t::Pi/2)&&Near(t::FacingYaw(t::Facing(.01f,.01f,-.4f,false)),-.4f)&&
         t::Facing(0,0,0,true)==t::ProneHelper&&!t::Facing(4,0,0,false),"physical helper's heading, close overlap, prone stance and distance");
    const auto attempt=rv::MakeAttempt(72,heading);
    Need(rv::AttemptChoice(attempt)==heading&&rv::MakeAttempt(73,heading)!=attempt&&rv::AttemptChoice(8)==0,"the authenticated attempt captures one heading until a genuinely fresh hold");
    const auto helperRoot=t::World({10,20,30,t::Pi/2},t::At(t::Clips[0],0.f));
    Need(Near(helperRoot.x,11.0742029f)&&Near(helperRoot.z,30.1902246f),"the helper is placed on the recorded side facing the physical patient");
    Need(t::LocatorScale(true,{})==1.f&&!t::LocatorScale(false,{})&&
         t::LocatorScale(true,.92f)==.92f&&t::LocatorScale(false,.92f)==.92f,
         "distinct skeleton IDs honor an active ordered row even when their hierarchies are identical");
    for(bool direct:{false,true})for(float invalid:{0.f,-.5f,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()})
        Need(!t::LocatorScale(direct,invalid),"only a finite positive native rig scale may place a participant");
    for(const auto& clip:assets.clips)for(float phase:{0.f,.5f,1.f}){
        const auto p=t::At(clip,phase),joel=t::AtScale(p,1.f),ellie=t::AtScale(p,.92f);
        Need(joel.x==p.x&&joel.y==p.y&&joel.z==p.z&&joel.yaw==p.yaw&&
             Near(ellie.x,.92f*p.x)&&Near(ellie.y,.92f*p.y)&&Near(ellie.z,.92f*p.z)&&ellie.yaw==p.yaw,
             "all six role placements honor native ordered-map scale while preserving the original rotation");
    }
    const auto bodies=r255_revive_animation_tests::Bodies();
    for(bool helper:{false,true}){
        auto v=r255_revive_animation_tests::Held(helper);
        v.rescueAttempt=attempt;rv::Id at=1000;
        a::Show show;r255_revive_animation_tests::Output out;
        a::FallLife falling{at+700,at+2000};
        auto local=v;local.localEpisode=12;local.localDown=true;local.beingHelped=true;
        Need(a::FirstDown(local,0)&&!a::FirstDown(local,12)&&a::AdoptFall(.26f)&&!a::AdoptFall(std::nullopt),
             "first observed down and accepted hold share a frame; an existing resident fall is adopted once");
        Need(falling.Keep(local,12,at)&&!a::PatientStandby(local,a::Mode::Off,false),"first hold frame preserves the established down animation before either role draws");
        out.pairOK=false;show.Tick(v,bodies,at,out);
        Need(show.mode==a::Mode::Reach&&show.pair.attempt==attempt&&show.pair.patient==unsigned(helper),"unavailable first-frame assets preserve patient and scope the helper reach");
        v.helping=v.beingHelped=false;show.Tick(v,bodies,at+150,out);
        local.beingHelped=false;
        Need(show.mode==a::Mode::Off&&!out.confirmed&&falling.Keep(local,12,at+850)&&!a::PatientStandby(local,a::Mode::Off,true),"cancel resumes a still-valid down animation without a fresh prone command");
        v=r255_revive_animation_tests::Held(helper);v.rescueAttempt=rv::MakeAttempt(73,heading);out.pairOK=true;
        show.Tick(v,bodies,at+900,out);
        Need(show.pair.attempt!=attempt&&show.pair.patient==unsigned(helper)&&show.mode==a::Mode::StockPair,"a fresh hold reacquires the correct physical roles");
        v.progressMs=5000;show.Tick(v,bodies,at+5900,out);
        Need(!out.finishes&&!out.confirmed,"full timer alone cannot lift the patient");
        r255_revive_animation_tests::Finished(v,helper);show.Tick(v,bodies,at+5950,out);
        Need(show.exiting&&out.finishes==1,"only the owner's successful recovery begins the lift");
        show.Tick(v,bodies,at+5950+a::ExitMs,out);
        Need(show.mode==a::Mode::Off&&out.confirmed==1,"both observer roles release after the successful finish");
        local.restorePending=true;Need(!a::PatientStandby(local,a::Mode::Off,false),"pending authority cannot start a prone transition");
        local.restorePending=false;local.terminal=true;Need(!falling.Keep(local,12,at+100)&&!a::PatientStandby(local,a::Mode::Off,false),"terminal immediately releases patient presentation");
    }
    t::Lease lease;
    std::array<t::Frame,2> roles{};
    for(unsigned i=0;i<2;++i)roles[i]={bodies[i].object,bodies[i].generation,i,i,attempt,1000,1250,0,.5f,.5f,1.f,1.f};
    lease.Set(roles);
    const auto resolve=[](unsigned id){return std::uintptr_t(0x100000ull+256*id);};
    for(unsigned i=0;i<2;++i){
        const auto f=lease.Get(i,bodies[i].object,bodies[i].generation,1000);
        auto p=t::Overlay(assets,f,1000,3,resolve);
        Need(p.count==6&&!p.extraSlots&&p.words[0]==0x60007&&p.words[1]==0x2696d0b4&&p.words[2]==resolve(i)&&
             p.words[4]==0&&Near(std::bit_cast<float>(p.words[5]),22.f),"full body uses the original frame cursor and mapped donor on both seats");
        auto seam=f;seam.clip=i+2;seam.mix=.3f;seam.weight=.5f;
        p=t::Overlay(assets,seam,1000,3,resolve);
        Need(p.count==24&&p.extraSlots==2&&p.words[4]==3&&p.words[10]==4&&p.words[12]==0x60008&&p.words[18]==0x60008&&p.words[19]==0&&p.words[20]==3,
             "seam blends the authored role pair with the ordinary graph underneath");
        Need(!lease.Get(i,bodies[i].object,bodies[i].generation+1,1001).actor,"a recycled actor cannot draw the preceding attempt");
    }
    lease.Release(1110,true);
    Need(Near(lease.Get(0,bodies[0].object,bodies[0].generation,1260).Weight(1260),.5f),"cancel smoothly returns control to the live underlying downed pose");
    lease.Expire(1410);Need(!lease.active.load(),"cancel handback expires after 300 ms");
    lease.Set(roles);lease.Release(1080,false);Need(!lease.Get(0,bodies[0].object,bodies[0].generation,1081).actor,"terminal and replacement invalidate both roles immediately");
    t::DonorRequest warm;unsigned resets{},wants{},polls{};bool package{},skeleton{};
    const auto poll=[&](rv::Id at,std::uintptr_t reg){warm.Poll(at,reg,9,[&]{++resets;},[&]{++wants;return true;},
        [&]{++polls;return package;},[&]{return skeleton;});};
    poll(1,10);poll(2,10);package=true;poll(202,10);
    Need(wants==1&&resets==1&&polls==2&&!warm.ready,"one cold type-2 package want per registry; a loaded pak still needs the actual source skeleton");
    skeleton=true;poll(402,10);Need(warm.ready&&wants==1,"resident donor does not repeat a successful want");
    poll(403,11);Need(warm.ready&&wants==2&&resets==2,"a new registry reacquires its own retained want");
    for(bool hostPatient:{false,true})for(bool complete:{false,true})DelayedStanding(hostPatient,complete);
    std::cout<<"PASS r258 revive placement applies the performer rig scale in both roles\n";
    std::cout<<"PASS r258 Twelve Weeks authored Joel and receiving patient, cold hold, cancel, retry and confirmed lift on both seats\n";
}
}
