#pragma once
#include "src/r17_contact_geometry.hpp"
#include "src/r18_stock_feedback.hpp"
#include "src/r18_stock_audio.hpp"
#include "src/r97_melee.hpp"

namespace r17_geometry_fixture {
namespace c=standalone::r17_contact;
using c::Id;
struct Joints {
    Id source{901},victim{44};
    c::Vec left{-.15f,1.f,.32f},right{.04f,1.1f,.46f};
    unsigned leftReads{},rightReads{},rightWrists{},pelves{},necks{};
    bool missingRightProp{},missingTorso{};
    bool Read(Id who,Id name,c::Vec& out){
        if(who==victim&&name==nr_runner::Sid("pelvis")){++pelves;out={0,.75f,1.1f};return !missingTorso;}
        if(who==victim&&name==nr_runner::Sid("neck")){++necks;out={0,1.55f,1.1f};return !missingTorso;}
        if(who!=source)return false;
        if(name==c::HandProps[0]||name==c::Wrists[0]){++leftReads;out=left;return true;}
        if(name==c::HandProps[1]||name==c::Wrists[1]){
            ++rightReads;if(name==c::Wrists[1])++rightWrists;
            out=right;return name!=c::HandProps[1]||!missingRightProp;
        }
        return false;
    }
    bool Frame(nr_runner::Frame& frame,Id move,Id impact){
        frame={};frame.target={0,0,1.1f};
        return c::ReadJoints(frame,source,victim,move,impact,[&](Id who,Id joint,c::Vec& out){return Read(who,joint,out);});
    }
};
}
static void R17ContactGeometryUnits(){
    namespace c=standalone::r17_contact;
    using r17_geometry_fixture::Joints;
    constexpr auto punch=nr_runner::Sid("fist-light-attack-1"),knife=nr_runner::Sid("switchblade-light-attack-1");
    constexpr c::Key key{1,2,44,803,3,4,5,6,1};auto recycled=key;++recycled.generation;
    Joints joints;nr_runner::Frame frame{};
    joints.missingRightProp=true;
    Check(joints.Frame(frame,knife,0)&&!frame.have[0]&&frame.have[1]&&!joints.leftReads&&joints.rightWrists==1,
        "an unsynced switchblade with no named impact samples only the right prop or wrist");
    joints={};Check(joints.Frame(frame,knife,c::Wrists[0])&&frame.have[0]&&!frame.have[1]&&!joints.rightReads,
        "a named impact wrist takes precedence over the switchblade default");
    joints={};joints.left={40,30,10};
    Check(joints.Frame(frame,punch,0)&&!frame.have[0]&&frame.have[1]&&joints.pelves==1&&joints.necks==1,
        "ordinary fists sample both sides and discard a hand outside the player skeleton");
    joints.missingTorso=true;Check(!joints.Frame(frame,punch,0),"a missing target torso cannot certify a hand path");
    joints={};Check(!joints.Frame(frame,nr_runner::Sid("fist-grab-back-head-knee-kill-sync"),0)&&!joints.pelves&&!joints.leftReads,
        "paired finisher poses cannot become ordinary twelve-point contact requests");

    nr_runner::Stroke stroke;stroke.Begin(punch,joints.source,3,1000);
    Check(joints.Frame(frame,punch,c::HandProps[1])&&!stroke.Observe(key,1035,frame),"an opening needs two real joint samples");
    joints.right.z=.96f;
    Check(joints.Frame(frame,punch,c::HandProps[1])&&stroke.Observe(key,1095,frame),"the measured fist sweeps into the runner chest");
    stroke.touchAt=1095;
    Check(!c::MeasuredOpening(stroke,key,key,0,1095)&&!c::MeasuredOpening(stroke,key,recycled,1096,1096),
        "a hand crossing cannot authorize an unobserved or recycled LOS target");
    Check(c::MeasuredOpening(stroke,key,key,1140,1140),"a later answer from the same stock collision ray can complete the hit");
    Check(!c::MeasuredOpening(stroke,key,key,1095,1246)&&!c::MeasuredOpening(stroke,key,key,950,1140),
        "a cached hand crossing and an expired opening offer each expire independently");
    nr_runner::ContactClaims claims;unsigned sends{};
    const auto send=[&](){++sends;return true;};
    Check(claims.Assist(key,joints.source,3,1000,1140,send)&&claims.Native(key,joints.source,3,1150,send)&&sends==1,
        "measured contact followed by the real callback has one owner");
    claims.NewSwing(joints.source,3,1600);
    Check(claims.Native(key,joints.source,3,1650,send)&&!claims.Assist(key,joints.source,3,1600,1700,send)&&sends==2,
        "a new punch still lands when the stock callback wins the race");
    joints.right.z=1.48f;
    Check(joints.Frame(frame,punch,c::HandProps[1])&&!stroke.Observe(recycled,1140,frame)&&!stroke.touchAt,
        "a replacement skeleton drops the old sweep and starts with a new sample");

    namespace stock=standalone::r18_stock_feedback;
    using Decision=stock::Decision;
    stock::Queue pending;
    Check(!pending.Post(key,key.id,3,12,2000)&&!pending.Post(key,901,0,12,2000)&&!pending.Post(key,901,3,0,2000)&&
          pending.Post(key,901,3,12,2000)&&!pending.Post(key,901,3,12,2001),
          "an unnamed measured stock debit requires the original two actors, source generation and a unique serial");
    const auto poll=[&](c::Id now,bool same,bool paired,bool reacting,Decision expected){
        const auto h=pending.Next(now);
        const auto decision=stock::Classify(h,now,same,paired,reacting);
        return bool(h.key)&&decision==expected&&pending.Observe(h,now,decision)==(expected==Decision::Ready);
    };
    Check(poll(2000,true,false,false,Decision::Wait)&&!pending.Next(2010).key&&
          poll(2120,true,false,false,Decision::Wait)&&poll(2220,true,false,false,Decision::Ready)&&
          !pending.Has()&&!pending.Next(2244).key&&!pending.Post(key,901,3,12,2245),
          "a surviving ordinary unnamed hit supplies exactly one reaction after a continuously observed settle interval");
    constexpr c::Id haymaker=nr_runner::Sid("fist-right-haymaker-kill-sync"),stomp=nr_runner::Sid("fist-inf-right-hammer-fist-stomp-sync");
    static_assert(haymaker==0x99d38b85ddd14d84ULL&&stomp==0x84d44b34b17c778cULL);
    for(const auto move:{haymaker,stomp}){
        const auto id=move==haymaker?13u:14u;
        const auto clock=move==haymaker?2300u:2500u;
        Check(pending.Post(key,901,3,id,clock)&&poll(clock,true,false,false,Decision::Wait)&&
              poll(clock+40,true,standalone::r97_melee::PairedAction(move),false,Decision::Protected)&&!pending.Has(),
              "a paired move first named after the stock debit protects the actual haymaker and follow-up stomp");
    }
    Check(pending.Post(key,901,3,15,2700)&&poll(2700,true,false,false,Decision::Wait)&&
          poll(2750,true,false,true,Decision::AlreadyReacting)&&!pending.Has(),
          "an actual ordinary victim reaction satisfies feedback without interrupting the stock move");
    Check(pending.Post(key,901,3,16,2900)&&poll(2900,true,false,false,Decision::Wait)&&
          poll(2960,false,false,false,Decision::Lost),
          "a missing seat, dead victim, changed world or source generation cannot receive a stale flinch");
    Check(pending.Post(key,901,3,17,3100)&&poll(3100,true,false,false,Decision::Wait)&&
          poll(3320,true,false,false,Decision::Lost)&&pending.Post(key,901,3,18,3400)&&
          poll(3400+stock::LifeMs+1,true,false,false,Decision::Lost),
          "a process-lock stall cannot skip an unobserved paired window or revive an expired debit");
    Check(pending.Post(key,901,3,19,4000)&&pending.Post(key,901,3,20,4010)&&pending.posted==9&&
          pending.ready==1&&pending.protectedHits==2&&pending.alreadyReacting==1&&pending.lost==3,
          "separately measured strikes on the same victim retain separate ownership and accounting");
    pending.Clear();Check(!pending.Has()&&!pending.Next(4035).key,"activity exit drops unresolved stock feedback");
    namespace audio=standalone::r18_stock_audio;
    using Match=audio::Match;
    Check(audio::MatchCue(19,0,4000,3950)==Match::Nearby&&audio::MatchCue(19,0,4000,4095)==Match::Nearby&&
          audio::MatchCue(19,0,4000,4240)==Match::None&&audio::MatchCue(19,19,4000,4240)==Match::BoundFlinch&&
          audio::MatchCue(19,20,4000,4095)==Match::None&&audio::MatchCue(0,19,4000,4095)==Match::None,
          "only a real cue generated for this exact flinch extends the ordinary target-bound contact interval");
    Check(audio::Await(19,4000,4240)&&!audio::Await(0,4000,4240)&&!audio::Await(19,4000,4600)&&
          audio::MatchCue(19,19,4000,4000+audio::FlinchMs+1)==Match::None&&audio::MatchCue(19,19,4000,3990)==Match::None,
          "unspecified material waits briefly for an actual stock cue and never adopts a previous or expired sound");
}
