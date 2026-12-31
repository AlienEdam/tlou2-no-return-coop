#pragma once
#include "revive.hpp"

namespace r261_revive_tests {
namespace a=standalone::coop_revive_play::performers;
namespace t=standalone::revive_tracks;
namespace rv=standalone::coop_revive;
using r255_revive_animation_tests::Need;

struct Screen {
    unsigned patient{};
    a::Show show{};
    r258_revive_tests::AuthoredOutput output{};
    std::array<a::PatientRise,2> rise{};
    rv::Id firstRequest{},lastRequest{},uprightAt{},releaseAt{};
    unsigned requests{},readbacks{};
    bool heldFinalFrame{};

    void Frame(const rv::View& view,rv::Id now){
        const auto actors=r255_revive_animation_tests::Bodies();
        for(unsigned i=0;i<2;++i){
            rise[i].Tick(view,i,actors[i],now,[&](bool request){
                Need(i==patient,"the helper's own posture cannot be commanded by patient recovery");
                Need((i?view.remoteRescuedEpisode:view.localRescuedEpisode)==rise[i].episode,
                     "no native posture read or request before the matching health acknowledgement");
                if(firstRequest&&now-firstRequest>=1100){if(!uprightAt){uprightAt=now;++readbacks;}return true;}
                if(request){
                    Need(!lastRequest||now-lastRequest>=150,"a pending native posture is not restarted each service frame");
                    if(!firstRequest)firstRequest=now;
                    lastRequest=now;++requests;
                }
                return false;
            });
        }
        const auto exits=output.confirmed;
        show.Tick(view,actors,now,output,rise[show.pair.patient].Rising(now)); // As PoseFrame does.
        if(show.exiting&&now>=show.end){
            const auto pose=show.authored->AtTime({t::Clips,t::StageRoles},5.f,float(now-show.exitBegan)*.001f);
            heldFinalFrame|=pose.phase[0]==1.f&&pose.phase[1]==1.f;
        }
        if(output.confirmed!=exits)releaseAt=now;
    }
};

inline void SignedRescue(bool hostPatient){
    nr_enemy::Signer key(encounter_join::Digest{});
    const auto sign=[&](auto bytes){return key.Mac(bytes);};
    r249_revive_transport_tests::Pair pair(sign);pair.Ready();
    auto& patient=hostPatient?pair.host:pair.guest;
    auto& helper=hostPatient?pair.guest:pair.host;
    Screen owner{},observer{};observer.patient=1;
    const auto step=[&](bool deliver){
        pair.at+=25;
        for(auto* player:{&patient,&helper}){
            const auto now=player->Time(pair.at);
            auto room=player->room;room.link.at=now;
            player->channel.Set(room,now,player->physical);
            player->channel.Tick(now,player->metres,player->held,t::Facing(.5f,1.f,0.f,false));
        }
        pair.Transfer(helper,patient,true);
        pair.Transfer(patient,helper,deliver);
        owner.Frame(patient.See(pair.at),patient.Time(pair.at));
        observer.Frame(helper.See(pair.at),helper.Time(pair.at));
    };
    pair.Knock(patient);
    for(int i=0;i<12;++i)step(true);
    const auto oldDown=patient.last;
    rv::Packet stale{};
    Need(rv::Decode(oldDown,stale)&&stale.phase==rv::Phase::Down,"retained an actual down heartbeat for the reorder case");
    helper.held=true;
    for(int i=0;i<260&&!patient.See(pair.at).restorePending;++i)step(true);
    const auto pending=patient.See(pair.at);
    Need(pending.restorePending&&owner.output.starts&&observer.output.starts&&!owner.requests&&!observer.requests,
         "the whole accepted hold and pending health write keep both native patients down");
    Need(patient.channel.ApplyRestore(patient.Time(pair.at),pending.localEpisode,pending.binding,[]{return true;}),
         "the owning seat confirmed its real rescue episode");
    helper.held=false;
    for(int i=0;i<4;++i)step(false);
    Need(owner.requests==1&&!observer.requests,"the observer waits for its own signed Standing packet");
    for(int i=0;i<24&&!observer.firstRequest;++i)step(true);
    Need(observer.firstRequest&&observer.show.exiting,"the reordered down will arrive during the observer's actual exit");
    Need(pair.Read(helper,oldDown)&&!helper.See(pair.at).remoteDown&&helper.See(pair.at).remoteRescuedEpisode==pending.localEpisode,
         "the transport consumes an old signed down heartbeat without replacing the confirmed patient");
    for(int i=0;i<80;++i)step(true);
    for(const auto* screen:{&owner,&observer}){
        Need(screen->firstRequest&&screen->output.finishes==1&&screen->heldFinalFrame&&screen->readbacks==1&&
             screen->releaseAt==screen->uprightAt&&screen->releaseAt-screen->firstRequest==1100&&
             screen->output.confirmed==1&&screen->show.mode==a::Mode::Off,
             "the shorter patient finish holds upright until native stance is ready on both screens");
    }
}

inline void Guardrails(bool remote){
    using namespace r255_revive_animation_tests;
    const auto actors=Bodies();
    auto patient=actors[remote?1:0];
    auto v=Held(remote);
    a::PatientRise rise;
    unsigned commands{};
    const auto tick=[&](rv::Id now,bool ready=false){
        rise.Tick(v,remote?1u:0u,patient,now,[&](bool request){if(!ready&&request)++commands;return ready;});
    };
    const auto restore=[&]{Finished(v,remote);};
    restore();tick(100);
    Need(!commands&&!rise.until,"attaching to the record of an old rescue does not stand a healthy player");
    v=Held(remote);tick(110);v.beingHelped=v.helping=false;v.progressMs=rv::HoldMs;tick(130);
    Need(!commands&&!rise.until,"the clock, cancellation and release alone cannot stand the patient");
    restore();(remote?v.remoteRescuedEpisode:v.localRescuedEpisode)=11;tick(140);
    Need(!commands&&!rise.until,"a different rescue occurrence cannot start the rise");
    restore();tick(150);tick(151,true);tick(300);tick(901);
    Need(commands==1&&!rise.until,"observed upright ends all requests even if the player later goes prone deliberately");
    v=Held(remote);tick(910);restore();tick(950);
    Need(commands==1&&!rise.until,"a duplicate occurrence cannot take control a second time");
    a::PatientRise upright;
    v=Held(remote);
    unsigned probes{};
    const auto alreadyUp=[&](bool){++probes;return true;};
    upright.Tick(v,remote?1u:0u,patient,950,alreadyUp);restore();
    upright.Tick(v,remote?1u:0u,patient,975,alreadyUp);
    upright.Tick(v,remote?1u:0u,patient,976,alreadyUp);
    Need(probes==(remote?1u:2u)&&upright.confirmed&&!upright.Rising(976),"an already upright patient frees the finish on the first readback");
    upright.Tick(v,remote?1u:0u,patient,1700,alreadyUp);
    Need(!upright.until,"an already upright patient is released once it stayed up");
    v=Held(remote);(remote?v.remoteEpisode:v.localEpisode)=13;tick(1000);
    restore();(remote?v.remoteRescuedEpisode:v.localRescuedEpisode)=13;tick(1100);
    Need(commands==2&&rise.until,"a genuine second down and rescue starts its own transition");
    tick(2400);
    Need(commands==2&&!rise.until,"an unreadable native stance cannot hold the finish or controls indefinitely");
    for(unsigned mismatch=0;mismatch<3;++mismatch){
        rise={};v=Held(remote);tick(3000);restore();
        if(mismatch==0)++patient.generation;
        if(mismatch==1)++v.binding;
        if(mismatch==2)v.terminal=true;
        tick(3100);
        Need(commands==2&&!rise.until,"terminal, registry replacement and new body generations retire the previous patient");
    }
    rise={};v=Held(remote);tick(4000);restore();tick(4050);
    Need(commands==3&&rise.until,"first recovery still awaits its native rise");
    v=Held(remote);(remote?v.remoteEpisode:v.localEpisode)=14;tick(4100);
    Need(commands==3&&!rise.until&&!rise.confirmed,"a new injury cancels the in-flight Stand before it can affect the fall");
    v.helping=v.beingHelped=false;tick(4350);
    Need(commands==3,"an interrupted rescue on the second injury stays down");
    restore();(remote?v.remoteRescuedEpisode:v.localRescuedEpisode)=14;tick(4400);
    Need(commands==4&&rise.until,"only the second injury's own confirmation may begin its get-up");
    a::Show moving;r258_revive_tests::AuthoredOutput out;
    v=Held(remote);moving.Tick(v,actors,5000,out);restore();moving.Tick(v,actors,10000,out,true);
    out.moving=true;moving.Tick(v,actors,10050,out,true);
    Need(moving.mode==a::Mode::Off&&out.confirmed==1,"intentional movement can leave the authored finish while native recovery continues");
}

inline void NativeDecision(bool remote){
    using namespace r255_revive_animation_tests;
    const auto actors=Bodies();
    const auto i=remote?1u:0u;
    const auto body=actors[i];
    auto view=Held(remote);
    a::PatientRise rise;
    std::optional<int> posture;
    unsigned commands{},reads{},dispatches{},failures=2;
    float x=10.f;
    bool movingInput{};
    const auto tick=[&](rv::Id ms){
        rise.Tick(view,i,body,ms,[&](bool request){
            ++reads;
            return rise.stance.Advance(posture,1,2,request,x,4.f,[&]{return !remote&&movingInput;},[&]{
                ++dispatches;
                if(failures){--failures;return false;}
                ++commands;return true;
            })!=a::RiseResult::Waiting;
        });
    };
    tick(100);Finished(view,remote);
    for(rv::Id ms=125;ms<=1500;ms+=25)tick(ms);
    Need(commands==1&&dispatches==3&&reads>10&&!rise.until,
         "unreadable posture retries two failed native dispatches, delivers one blind Stand and observes a bounded readback");
    rise={};view=Held(remote);tick(2000);posture=1;Finished(view,remote);tick(2050);
    posture=0;tick(2300);tick(2800);
    Need(commands==1&&!rise.until,"an initially upright patient receives no command even after deliberately going prone");
    rise={};view=Held(remote);tick(3000);posture.reset();Finished(view,remote);tick(3050);
    posture=0;tick(3200);
    Need(commands==3&&rise.until,"after a single blind attempt only a readable low stance can authorize another request");
    if(remote)x+=.35f;else movingInput=true;
    tick(3350);
    posture.reset();tick(3600);tick(4100);
    Need(commands==3&&!rise.until,"the owner's movement input and observer's patient displacement each end retries before another stance override");
    // r826 play: revived but flat on the ground, with a movement key held.
    rise={};view=Held(remote);commands=0;movingInput=false;tick(20000);posture=2;Finished(view,remote);tick(20050);
    movingInput=true;
    for(rv::Id ms=20075;ms<=25000;ms+=25)tick(ms);
    Need(remote?!rise.until:(rise.until&&commands>25),"a key held while flat does not end the stand requests");
    Need(!rise.Rising(25000),"the authored finish does not wait for a stuck patient");
    if(!remote){
        for(rv::Id ms=25025;ms<=31000;ms+=25)tick(ms);
        Need(!rise.until&&commands<70,"stand requests for a stuck patient are bounded");
        rise={};view=Held(remote);tick(40000);posture=2;Finished(view,remote);tick(40050);tick(43000);
        x+=.35f;tick(43200);Need(rise.until!=0,"crawling is not getting up");
        for(rv::Id ms=43225;ms<=51000;ms+=25){x+=.02f;tick(ms);}
        Need(!rise.until,"requests while crawling are bounded");
        // r842 play: a key held, up for a moment, back on the ground, then crawling.
        rise={};view=Held(remote);tick(70000);posture=2;commands=0;Finished(view,remote);movingInput=true;tick(70050);
        for(rv::Id ms=70075;ms<=71500;ms+=25){
            posture=(ms>=70250&&ms<70350)||(ms>=70575&&ms<70675)?1:2;x+=.02f;tick(ms);
        }
        Need(rise.until!=0&&commands>=6,"a player who fell back is still asked to stand");
        posture=1;for(rv::Id ms=71525;ms<=72100;ms+=25)tick(ms);
        Need(rise.until!=0,"up has to last");
        const auto asked=commands;for(rv::Id ms=72125;ms<=72300;ms+=25)tick(ms);
        Need(!rise.until&&commands==asked,"standing for a while ends the requests");
        posture=2;for(rv::Id ms=72325;ms<=74000;ms+=25)tick(ms);
        Need(commands==asked,"going prone on purpose later is left alone");
        movingInput=false;
        // r827 review: the revived player helps the partner from the ground two seconds later.
        rise={};view=Held(remote);tick(60000);posture=2;Finished(view,remote);tick(60050);tick(62000);
        Need(rise.until!=0,"still asked to stand before helping");
        const auto before=commands;view.helping=true;
        for(rv::Id ms=62025;ms<=64000;ms+=25)tick(ms);
        view.helping=false;for(rv::Id ms=64025;ms<=66000;ms+=25)tick(ms);
        Need(commands==before&&!rise.until,"helping the partner ends the requests for good");
        rise={};view=Held(remote);tick(50000);posture=2;Finished(view,remote);tick(50050);tick(53000);
        posture=1;tick(53025);tick(53750);Need(!rise.until,"standing ends the requests");
    }
}

inline void Run(){
    for(bool hostPatient:{false,true})SignedRescue(hostPatient);
    for(bool remote:{false,true}){Guardrails(remote);NativeDecision(remote);}
    std::cout<<"PASS r261 confirmed revive raises the patient under the authored finish on both seats\n";
    std::cout<<"PASS r843 a revived player who drops back to the ground is asked to stand again\n";
    std::cout<<"PASS r261 revive handoff rejects stale, cancelled and replaced patients\n";
}
}
