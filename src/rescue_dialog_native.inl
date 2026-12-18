#include "rescue_dialog.hpp"
#include "script_clock.hpp"

namespace standalone::grapple_rescue {
// A cast is required to speak. Once a struggle has been seen, also check
// the victim independently for an exit after the offer or cast disappears.
inline StruggleState VisibleStruggle(const Cast* cast,bool physical,bool generic){
    const auto seat=physical?0u:1u;
    const auto body=mem::Player(seat);
    const auto actor=guest_combat::Identify(body);
    if(!body||!actor.id||!SameActor(mem::Seat(seat),actor.handle))
        return StruggleState::Unknown;
    const auto victim=pd::StageController(actor,body);
    if(!victim)return StruggleState::Unknown;
    if(!victim->instance)return StruggleState::Outside;
    if(!victim->generation||!victim->name)return StruggleState::Unknown;
    bool outside{};
    if(!RescueVariant(*victim,generic,&outside))
        return outside?StruggleState::Outside:StruggleState::Unknown;
    if(!cast||cast->body[1]!=body||cast->actor[1]!=actor||!cast->Bound(physical)||!GrabRoles(*cast,*victim))
        return StruggleState::Unknown;
    const auto enemy=pd::StageController(cast->actor[2],cast->body[2]);
    return enemy&&enemy->name==victim->name&&GrabRoles(*cast,*enemy)?StruggleState::Visible:StruggleState::Unknown;
}
inline void VoiceFrame(void* vm,Id now,bool held){
    if(started.grab&&lastPhase)ChangeRescue(lastPhase,{started.grab},[]{});
    if(held||!vm||!r15_context::OwnsIdleFrame()||native_join::practiceProfile||!speech::ready||!speech::enabled)return;
    const auto scope=enemies::scopeVersion.load();
    if(!scope||scope!=runtimeScope)return;
    const auto link=enemies::CurrentLink();
    speech::quiet.ObserveConnection(scope,link.connected,now);
    if(!r97_melee::SameRoute(link,scope,now))return;
    static std::array<DialogHistory,2> histories{};
    static Id serviced{},room{};
    const auto frame=ordinary_transition::Frame();
    if(frame&&frame==serviced&&room==scope)return;
    serviced=frame;room=scope;
    const auto copy=offered.load();
    if(!r97_melee::playerDodges.SupportsSpeech(scope))return;
    const bool generic=r97_melee::playerDodges.SupportsHostRescue(scope);
    for(bool physical:{true,false}){
        const bool seat=physical==link.host;
        auto& history=histories[seat];
        const bool fromLive=live.grab&&live.localVictim==physical&&live.grab.victimHost==seat;
        const bool fromOffer=!physical&&copy&&copy->scope==scope&&copy->grab.victimHost==seat;
        const Cast* cast=fromLive?&live.cast:fromOffer?&copy->cast:nullptr;
        const auto player=speech::VictimOf(link,seat);
        if(!cast&&history.victim!=player)continue;
        const auto state=VisibleStruggle(cast,physical,generic);
        float clock=-1.f;
        if(state==StruggleState::Visible)script_clock::native.Read(vm,clock);
        const bool rescue=speech::quiet.rescue[seat].exchange(false);
        auto& lines=speech::recentLines.seat[seat];
        if(history.victim==player&&history.lastVisible&&history.Exit(state,rescue))
            lines.retiredThrough=history.lastVisible;
        if(!history.Observe(player,state,clock,rescue))continue;
        history.lastVisible=now;
        if(!cast||!speech::quiet.Allowed(seat,now))continue;
        const auto stage=history.Due(clock,now);
        if(!stage||!animation::OwnedEncounterPartner(mem::Seat(1),mem::Player(1),link.run)||
           !cast->Bound(physical)||!history.Consume(stage))continue;
        const auto& g=fromLive?live.grab:copy->grab;
        speech::Key k{link.hostBoot,link.joinBoot,scope,link.run,link.encounter,g.token};
        k.host=link.host;k.victimHost=seat;k.stage=stage;
        k.episode=fromLive?live.episode:copy->hostHold?copy->hostHold->episode:0;
        const speech::Submission submission{k,history.Arguments(stage,cast->actor[1].id)};
        {
            speech::Guard guard;
            if(!guard.held||speech::context.scope!=scope)continue;
            history.lastVisible=GetTickCount64();
            if(!lines.Note(submission.args[1],submission.args[0],history.lastVisible,true)){
                speech::Emit(k,"co-op dialogue",{{"speaker",submission.args[1]}},"recent rescue line");continue;
            }
        }
        // A stop can arrive during binding or the trace check.
        if(scope!=enemies::scopeVersion.load()||!speech::quiet.Allowed(seat,GetTickCount64()))continue;
        const auto prior=std::exchange(speech::submitted,&submission);
        alignas(16) Id out[2]{};
        const auto entry=mem::game+retail::speech::Pins[retail::speech::Script].rva;
        const bool returned=nr_enemy::GuardedNative(reinterpret_cast<bystander::clips::Native>(entry),out,
            submission.args.size(),submission.args.data(),vm);
        speech::submitted=prior;
        speech::Guard guard;
        if(guard.held)speech::Emit(k,"co-op dialogue",{{"speaker",submission.args[1]},{"listener",0},
            {"physical",physical},{"generation",cast->Gens()[1]}},returned?"request returned":"request fault");
    }
}
}
