#pragma once
#include "grapple_rescue_input.hpp"
#include "rescue_successors_native.hpp"
#include "bystander_performers.hpp"
#include "tw_player_dodge_root.hpp"

namespace standalone::grapple_rescue {
using Action=victim_roots::Action;
inline Id runtimeScope{};

inline bool GrabRoles(const Cast& cast,const Action& action){
    std::array<mem::Handle,4> h{};
    return action.instance&&mem::Read(action.instance+0x1108,h)&&SameActor(h[0],cast.actor[2].handle)&&
        SameActor(h[1],cast.actor[1].handle)&&victim_roots::NoActor(h[2])&&victim_roots::NoActor(h[3]);
}
inline bool RoleAction(const Cast& c,unsigned i,const Action& a,const Move& m,Id& clip){
    const unsigned slot=i==2?1:0;
    if(!a.instance||!(i==0?(a.name==m.sync||a.name==m.entry):i==1?a.name==m.victim:a.name==m.sync))return false;
    const auto def=tw_player_dodge_root::CurrentDefinition(a);std::array<mem::Handle,4> handles{};
    const auto expected=i==0&&a.name==m.entry?m.intro:m.clips[i];
    return mem::Read(a.instance+0x1108,handles)&&SameActor(handles[slot],c.actor[i].handle)&&
        (i!=1||(SameActor(handles[1],c.actor[2].handle)&&!handles[2].slot&&!handles[2].generation&&!handles[3].slot&&!handles[3].generation))&&
        (a.name!=m.sync||(SameActor(handles[0],c.actor[0].handle)&&SameActor(handles[1],c.actor[2].handle)))&&
        bystander::DefinitionTrack(def,slot,clip)==bystander::TrackState::Authored&&clip==expected;
}
template<class Controller,class Launch>
inline void RetryVictimSolo(Id now,Controller controller,Launch launch){
    const auto retry=successors::victimRetry.exchange({});
    if(!retry)return;
    const auto& reservation=retry->owner;
    if(victimSync.load()!=reservation||!reservation||now<retry->requested||now-retry->requested>150){
        successors::records.VictimPresentation(retry->event.serial,"rejected selection no longer current",retry->source.move);return;
    }
    auto move=reservation->id.grab.Stock(reservation->family);
    move.entry=reservation->Entry();move.victim=retry->source.move;move.clips[1]=retry->victimClip;
    const auto& cast=reservation->cast;
    const auto current=controller(cast);
    Id clip{};
    if(!retry->CurrentSource()||!current||
       (current->instance&&!RoleAction(cast,1,*current,move,clip)&&
        (!reservation->struggle.Matches(*current)||!GrabRoles(cast,*current)))){
        successors::records.VictimPresentation(retry->event.serial,"intro or saved-player struggle changed",move.victim);return;
    }
    launch(*retry,move,retry->event.serial,retry->requested+150);
}

struct Presentation {
    Attempt id{};Cast cast{};std::array<Id,3> clips{},ours{};
    Id seen{},lastPacket{};std::array<Id,3> adjusted{};unsigned previousMask{},marks{};
    RescueDraws lastDraw{};unsigned lastMeasured{};
    bool lease{},began{};Family family{Family::Knife};
};
inline Presentation showing;
inline Id retiredPresentation{};
inline Attempt handedBack{};
inline void RecordHandback(const Presentation& p){
    // An allocated presentation can still be waiting for its first layer.
    // Only an observed start followed by this handback is an end receipt.
    if(p.began){
        handedBack=p.id;
        retiredPresentation=(std::max)(retiredPresentation,p.id.press);
    }
}
struct HelperPlayback {Cast cast{};Message reply{};bool play{},ended{};Id now{};};
template<class Clock,class Different>
inline HelperPlayback ReadHelperReply(Channel& wire,bool localDecision,const Message& offer,const Message& entry,Id tick,Clock readClock,Different differentStruggle){
    static Attempt seenEntry{};
    HelperPlayback out{};auto& [cast,reply,play,ended,now]=out;
    {std::lock_guard lock(inputLock);
     if(localDecision){
         const auto phase=wire.Published(runtimeScope,3);
         if(entry.id==choice.current)reply=entry;
         if(phase.id==choice.current&&phase.sequence>reply.sequence)reply=phase;
     }else reply=wire.Reply(runtimeScope,choice.current);
     // Network receipt can be newer than the VM tick that entered HelperFrame.
     // Use this same post-read clock for admission, drawing and timeouts.
     now=(std::max)(tick,readClock());
     if(!localDecision&&choice.state==Step::Started&&handedBack==choice.current&&
        showing.id!=choice.current&&reply.step!=Step::Released){
         const auto prior=choice.current;
         const bool different=differentStruggle(prior);
         const bool authority=(offer.id.grab==prior.grab&&offer.Fresh(now,OfferLife))||
             (reply.id==prior&&(reply.step==Step::Started||reply.step==Step::Phase)&&reply.Fresh(now,350));
         if(choice.Retire(handedBack==prior,authority,different)){
             rescueEdge.reset();edgeOffer.reset();saved={};reservedCast={};reservedWithReadiness=false;
             wire.Clear(runtimeScope,1);
             journal.Note("retired rescue input",runtimeScope,prior,0,{}, {},nullptr,
                 different?"helper in another verified struggle":"presentation ended and authority lost");
         }
     }
     if(entry.step==Step::Started&&entry.placement&&entry.id==choice.current&&entry.id!=seenEntry){
         seenEntry=entry.id;journal.Note("signed start placement",runtimeScope,entry.id,0,{}, {},&entry.draws);
     }
     if(reply.sequence&&reply.id==choice.current){
         if(choice.Reply(reply.id,reply.step)){
             if(reply.step==Step::Released&&reply.placement)
                 journal.Note("signed final placement",runtimeScope,reply.id,reply.RoleMask(),{}, {},&reply.draws);
             if(reply.step==Step::Ordinary)NoteRefusal(runtimeScope,reply);
             else journal.Note(reply.step==Step::Released?"signed release":"rescue authorized",runtimeScope,reply.id);
             wire.Clear(runtimeScope,1);
         }
         play=choice.state==Step::Started&&reply.step==Step::Phase&&reply.id.press>retiredPresentation;
         ended=choice.state==Step::Released;cast=reservedCast;
     }
     if(choice.state==Step::Request){
         if(!choice.rescueOnly&&choice.Message(now)==Step::Cancel){
             std::optional<ClipDecision> decision;
             if(reservedWithReadiness)decision=ClipDecision{0,Refusal::Expired};
             wire.Publish(runtimeScope,now,choice.current,Step::Cancel,{},false,Family::Knife,decision,{},{},choice.rescueOnly);
         }
     }else if(!choice.deferred&&!choice.down&&choice.state!=Step::Started&&now>traceUntil)watching=false;
    }
    return out;
}
}
