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
    if(!cast||cast->body[1]!=body||cast->actor[1]!=actor||!GrabRoles(*cast,*victim))
        return StruggleState::Unknown;
    const auto enemy=pd::StageController(cast->actor[2],cast->body[2]);
    return enemy&&enemy->name==victim->name&&GrabRoles(*cast,*enemy)?StruggleState::Visible:StruggleState::Unknown;
}
inline void VoiceFrame(void* vm,Id now,bool held){
    if(started.grab&&lastPhase)ChangeRescue(lastPhase,{started.grab},[]{});
    if(!vm||!r15_context::OwnsIdleFrame())return;
    speech::DecisionGuard::Retry();
    const auto scope=enemies::scopeVersion.load();
    static std::array<DialogHistory,2> histories{};
    for(auto& h:histories)h.ExpireOffer(now);
    const auto link=enemies::CurrentLink();
    speech::quiet.ObserveConnection(scope,link.connected,now);
    // Sample even on repeated frames and during rescue silence. The second
    // link read can expire while the first still reports a connected peer.
    if(held||native_join::practiceProfile||!speech::ready||!speech::enabled||
       !scope||scope!=runtimeScope||!link.Fresh(now)||!r97_melee::SameRoute(link,scope,now)||
       !r97_melee::playerDodges.SupportsSpeech(scope)){
        helpRoute.Fail(GetTickCount64());
        return;
    }
    static Id serviced{},room{};
    const auto frame=ordinary_transition::Frame();
    const bool repeated=frame&&frame==serviced&&room==scope;
    serviced=frame;room=scope;
    const auto copy=offered.load();
    const bool generic=r97_melee::playerDodges.SupportsHostRescue(scope);
    for(bool physical:{true,false}){
        const bool seat=physical==link.host;
        auto& history=histories[seat];
        const bool fromLive=live.grab&&live.localVictim==physical&&live.grab.victimHost==seat;
        const bool fromOffer=!physical&&copy&&copy->scope==scope&&copy->grab.victimHost==seat;
        const Cast* cast=fromLive?&live.cast:fromOffer?&copy->cast:nullptr;
        if(!cast||!cast->Bound(physical)){
            helpRoute.Fail(seat,GetTickCount64());
            cast=nullptr;
        }
        const bool partnerReady=cast&&animation::OwnedEncounterPartner(mem::Seat(1),mem::Player(1),link.run);
        if(cast&&!partnerReady)helpRoute.Fail(GetTickCount64());
        if(repeated)continue;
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
        const bool exact=r97_melee::playerDodges.SupportsExactSpeech(scope);
        const bool waitForHost=exact&&generic&&!link.host&&physical;
        const auto stage=history.Due(clock,now,helpRoute.Ready(seat,now),waitForHost);
        if(!stage||!partnerReady||!coop_revive::channel.CanStartRescueLine(physical))continue;
        if(!cast->Bound(physical)){helpRoute.Fail(seat,GetTickCount64());continue;}
        const auto& g=fromLive?live.grab:copy->grab;
        speech::Key k{link.hostBoot,link.joinBoot,scope,link.run,link.encounter,g.token};
        k.host=link.host;k.victimHost=seat;k.stage=stage;
        k.episode=fromLive?live.episode:copy->hostHold?copy->hostHold->episode:0;
        // In host-decided play the guest's local witness carries controller
        // generations. Only the host offer carries the shared grab token.
        if(waitForHost){
            const auto offer=channel.Latest(scope,0);
            const auto& signedGrab=offer.id.grab;
            if(offer.step!=Step::Offer||!offer.hostHold||!offer.Fresh(now,OfferLife)||!signedGrab||signedGrab.victimHost||
               signedGrab.target!=g.target||signedGrab.variant!=g.variant){
                if(stage==1)history.waiting=k;
                continue;
            }
            k.grab=signedGrab.token;
        }
        if(!history.Consume(stage))continue;
        history.waiting={};
        if(exact){
            speech::Direct d{cast->body[1],cast->Gens()[1],0,cast->body[0]};
            if(!speech::SelectDirect(d,k))continue;
            if(scope!=enemies::scopeVersion.load()||!cast->Bound(physical)||
               !speech::quiet.Allowed(seat,GetTickCount64())||
               !coop_revive::channel.CanStartRescueLine(physical)){
                speech::DecisionGuard guard(k);
                if(guard.held)speech::Emit(k,"silent rescue",{{"eventId",d.line.event}},"route changed");
                continue;
            }
            history.lastVisible=GetTickCount64();
            speech::SubmitDirect(d,k,physical);
            continue;
        }
        const speech::Submission submission{k,history.Arguments(stage,cast->actor[1].id)};
        {
            speech::DecisionGuard guard(k);
            if(!guard.held)continue;
            if(speech::context.scope!=scope){helpRoute.Fail(GetTickCount64());return;}
            history.lastVisible=GetTickCount64();
            if(!lines.Note(submission.args[1],submission.args[0],history.lastVisible,true)){
                speech::Emit(k,"co-op dialogue",{{"speaker",submission.args[1]}},"recent rescue line");continue;
            }
        }
        // A stop can arrive during binding or the trace check.
        if(scope!=enemies::scopeVersion.load()){helpRoute.Fail(GetTickCount64());return;}
        if(!speech::quiet.Allowed(seat,GetTickCount64())||
           !coop_revive::channel.CanStartRescueLine(physical))continue;
        const auto prior=std::exchange(speech::submitted,&submission);
        alignas(16) Id out[2]{};
        const auto entry=mem::game+retail::speech::Pins[retail::speech::Script].rva;
        const bool returned=nr_enemy::GuardedNative(reinterpret_cast<bystander::clips::Native>(entry),out,
            submission.args.size(),submission.args.data(),vm);
        speech::submitted=prior;
        speech::DecisionGuard guard(k,true);
        if(guard.held)speech::Emit(k,"co-op dialogue",{{"speaker",submission.args[1]},{"listener",0},
            {"physical",physical},{"generation",cast->Gens()[1]}},returned?"request returned":"request fault");
    }
}
}
