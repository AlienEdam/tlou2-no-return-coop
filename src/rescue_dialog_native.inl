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
    speech::DrainFailed();
    const auto scope=enemies::scopeVersion.load();
    static std::array<DialogHistory,2> histories{};
    struct Pending {
        speech::Direct line{};
        speech::Key key{};
        Grab grab{};
        Cast cast{};
        RetryWindow window{};
        void End(Id at,const char* reason){
            if(!key.stage)return;
            key.request=line.watch;
            speech::DecisionGuard guard(key,true);
            if(guard.held)speech::Emit(key,"rescue wait ended",{{"pendingMs",at-window.since},{"tries",window.tries}},reason);
            *this={};
        }
    };
    static Pending pending[2];
    struct Track {
        Grab grab{};speech::Victim player{};Cast bound{};HostHold stamp{};
        unsigned logged{};bool closed{};Id loop{},missing{};
        void Fail(speech::Key key,const char* why){
            if(!key.stage||logged&(1u<<key.stage))return;
            logged|=1u<<key.stage;speech::Skip(key,why);
        }
    };
    static Track tracks[2];
    for(bool seat:{false,true})histories[seat].Finish(seat,now);
    const auto link=enemies::CurrentLink();
    speech::quiet.ObserveConnection(scope,link.connected,now);
    // Sample the route even on repeated frames and during rescue silence.
    if(held||native_join::practiceProfile||!speech::ready||!speech::enabled||
       !scope||scope!=runtimeScope||!link.Fresh(now)||!r97_melee::SameRoute(link,scope,now)||
       !r97_melee::playerDodges.SupportsSpeech(scope)){
        for(auto& p:pending)p.End(now,"route ended");
        helpRoute.Fail(GetTickCount64());
        return;
    }
    static Id serviced{},room{};
    const auto frame=ordinary_transition::Frame();
    const bool repeated=frame&&frame==serviced&&room==scope;
    serviced=frame;room=scope;
    const auto copy=offered.load();
    const bool generic=r97_melee::playerDodges.SupportsHostRescue(scope);
    const bool exact=r97_melee::playerDodges.SupportsExactSpeech(scope);
    for(bool physical:{true,false}){
        const bool seat=physical==link.host;
        auto& history=histories[seat];
        const bool fromLive=live.grab&&live.localVictim==physical&&live.grab.victimHost==seat;
        const bool fromOffer=!physical&&copy&&copy->scope==scope&&copy->grab.victimHost==seat;
        const bool replica=exact&&!physical;
        auto& track=tracks[seat];
        const auto offer=replica?channel.Latest(scope,0):Message{};
        const HostHold heard=offer.hostHold?offer.hostHold->hold:HostHold{};
        const bool currentOffer=replica&&CurrentOffer(offer,track.grab,heard,GetTickCount64());
        const Cast* cast=fromLive?&live.cast:fromOffer?&copy->cast:nullptr;
        // A replacement offer can arrive before its matching signed stage.
        // Wait without speaking or retiring the old clock until they agree.
        if(replica&&!seat&&!fromLive&&track.player==speech::VictimOf(link,seat)&&
           DialogHistory::SameGuest(track.grab,offer.id.grab)&&track.grab!=offer.id.grab&&
           !offer.withdrawn&&CurrentOffer(offer,offer.id.grab,heard,GetTickCount64()))continue;
        const bool witnessed=physical&&frame&&lifetime.witnessFrame==frame&&lifetime.grab&&
            lifetime.grab.victimHost==seat&&(!exact||(track.player==speech::VictimOf(link,seat)&&
            (seat?track.grab.token:track.loop)==lifetime.grab.token));
        if(!cast||!cast->Bound(physical)){
            if(!currentOffer&&!witnessed&&!(replica&&DialogHistory::SameGuest(track.grab,offer.id.grab)))
                helpRoute.Fail(seat,GetTickCount64());
            cast=nullptr;
        }
        const bool partnerReady=cast&&animation::OwnedEncounterPartner(mem::Seat(1),mem::Player(1),link.run);
        if(cast&&!partnerReady)helpRoute.Fail(GetTickCount64());
        auto& p=pending[seat];
        const auto player=speech::VictimOf(link,seat);
        const auto g=fromLive?live.grab:fromOffer?copy->grab:
            replica&&offer.id.grab.victimHost==seat?offer.id.grab:Grab{};
        const HostHold stamp=fromOffer&&copy->hostHold?*copy->hostHold:HostHold{};
        const Id episode=fromLive?live.episode:stamp.episode;
        auto& watch=speech::quiet.watch[seat];
        if(!exact&&watch.room)watch.Follow(0,Grab{});
        const Id loop=fromLive&&!seat&&cast?(physical?lifetime.grab.token:live.guestWitness?episode:0):0;
        if(exact&&g&&(!replica||cast||CurrentOffer(offer,g,heard,now))&&(track.player!=player||track.grab!=g||watch.room!=scope)){
            if(watch.room==scope&&track.player==player&&cast&&track.bound.actor==cast->actor&&
               DialogHistory::Rebuilt(track.grab,g,track.loop,loop)){
                track.grab=g;
                if(p.key.stage&&p.cast==*cast){p.grab=g;p.key.grab=g.token;}
            }else{
                if(track.grab&&track.player==player&&track.grab!=g&&!track.closed){
                    speech::quiet.Stop(seat,physical&&history.lastVisible?history.lastVisible:track.missing?track.missing:now);
                    if(history.lastVisible)speech::recentLines.seat[seat].retiredThrough=speech::playerLines.seat[seat].retiredThrough=history.lastVisible;
                }
                if(track.grab!=g){history.Finish(seat,now,"new hold");history={};}
                track={g,player};
            }
            watch.Follow(scope,g);
        }
        if(exact&&loop&&!track.loop)track.loop=loop;
        if(exact&&physical&&cast)track.bound=*cast;
        const bool gap=replica&&!cast&&currentOffer&&!offer.withdrawn;
        bool busyCheck{};
        const bool standing=!exact||(!g&&!p.key.stage&&(!track.grab||track.closed||track.player!=player))||coop_revive::channel.StandingForRescue(&busyCheck);
        if(!standing&&!busyCheck&&coop_revive::channel.CanStartRescueLine(!physical))track.closed=true;
        if(p.key.stage&&((!gap&&(!partnerReady||*cast!=p.cast||episode!=p.key.episode))||p.key.scope!=scope||p.key.host!=link.host||
           p.key.hostBoot!=link.hostBoot||p.key.guestBoot!=link.joinBoot||p.key.run!=link.run||
           p.key.encounter!=link.encounter||!exact||g!=p.grab||
           !speech::quiet.Allowed(seat,now)||track.closed))p.End(now,"route, cast, quiet or down");
        if(repeated)continue;
        if(history.victim&&history.victim!=player)history.Finish(seat,now,"room or player changed");
        const bool absent=!cast&&history.victim!=player&&!(replica&&g);
        if(absent&&!exact)continue;
        const auto stopped=speech::quiet.rescue[seat].exchange(0);
        const bool rescue=stopped&&(!exact||stopped==watch.ticket);
        if(absent)continue;
        const auto visible=[&](Id at,const Message& latest)->const char*{
            if(!cast)return "missing bound cast";
            if(!partnerReady||!cast->Bound(physical))return "partner or cast changed";
            if(!replica)return VisibleStruggle(cast,physical,generic)==StruggleState::Visible?nullptr:"physical struggle lost";
            Id action{};std::uintptr_t component{};
            if(latest.withdrawn||!CurrentOffer(latest,g,stamp,at))return "signed offer ended or stale";
            if(link.host&&(!fromLive||!live.guestWitness||!SignedGuestHold(live,latest,at,action)||action!=episode))
                return "signed guest stage changed";
            if(track.bound.body[1]&&(track.bound.actor!=cast->actor||track.stamp!=HostHold{episode,stamp.generation}))
                return "copy life or episode changed";
            if(!track.bound.body[1]){track.bound=*cast;track.stamp={episode,stamp.generation};}
            if(!rendered_native::QueryVisibility(cast->body[1],component).visible)return "hidden or unreadable speaker";
            return nullptr;
        };
        const auto failure=replica?visible(GetTickCount64(),offer):nullptr;
        auto state=replica?(failure?StruggleState::Unknown:StruggleState::Visible):VisibleStruggle(cast,physical,generic);
        if(!exact&&witnessed&&state==StruggleState::Outside)state=StruggleState::Unknown;
        if(exact&&track.grab&&track.player==player&&!track.closed){
            if(replica){
                if(!failure||(currentOffer&&!offer.withdrawn))track.missing=0;
                else if(!track.missing)track.missing=now;
            }else{
                const bool freed=!seat&&heldObserver.freed&&heldObserver.scope==scope&&
                    (heldObserver.grab==track.grab||heldObserver.alternate==track.grab)&&
                    (!heldObserver.loop||heldObserver.loop==track.loop);
                bool outside{};
                if(state==StruggleState::Outside&&!witnessed){
                    const auto bound=track.bound.Resolved();
                    if(bound.Bound(true)){
                        const auto enemy=pd::StageController(bound.actor[2],bound.body[2]);
                        if(enemy&&!enemy->instance)outside=true;
                        else if(enemy&&enemy->name&&enemy->generation)RescueVariant(*enemy,generic,&outside);
                    }
                }
                state=DialogHistory::Physical(state,witnessed,outside,freed);
                if(state==StruggleState::Outside){track.closed=true;speech::quiet.Stop(seat,now);}
            }
        }
        float clock=-1.f;
        if(state==StruggleState::Visible||(replica&&history.victim))script_clock::native.Read(vm,clock);
        auto& lines=speech::recentLines.seat[seat];
        speech::Key k{link.hostBoot,link.joinBoot,scope,link.run,link.encounter,g.token};
        k.host=link.host;k.victimHost=seat;k.episode=episode;
        k.stage=history.victim==player?history.Current(clock):1;
        if(!k.stage)k.stage=p.key.stage?p.key.stage:(std::min)(4u,history.used+1);
        if(exact&&g&&(p.key.stage||history.used<k.stage)){
            const char* reason=failure?failure:track.closed?"hold ended or down":!standing?"standing check busy":
                !speech::quiet.Allowed(seat,now)?"quiet":state!=StruggleState::Visible?"struggle unavailable":
                !partnerReady?"partner unavailable":clock<0?"clock unavailable":nullptr;
            if(reason)track.Fail(k,reason);
        }
        if(p.key.stage){
            using speech::Verdict;
            const auto verdict=p.line.watch?speech::EffortVerdict(p.line,scope,now):Verdict::Waiting;
            if(auto reason=history.EndWait(verdict,now,p.window.since+3999,clock,gap?StruggleState::Visible:state,rescue||track.closed))p.End(now,reason);
            else if(verdict==Verdict::Retry||verdict==Verdict::Refused){
                track.Fail(p.key,"stock refused");p.line.watch=0;p.window.Refused(now);
                if(p.window.tries>=16)p.End(now,"try limit");
            }
        }
        if(history.victim==player&&history.lastVisible&&state==StruggleState::Outside){
            history.Finish(seat,now,rescue?"rescue":"struggle ended");
            lines.retiredThrough=speech::playerLines.seat[seat].retiredThrough=history.lastVisible;
        }
        if(!history.Observe(player,state,clock))continue;
        history.lastVisible=now;
        if(!cast||!speech::quiet.Allowed(seat,now))continue;
        if(exact){
            if(!standing||track.closed||!partnerReady||clock<0)continue;
            if(!p.key.stage){
                if(history.began<0)history.began=clock;
                // Quiet can span a whole stage. Resume in the original order.
                k.stage=(std::min)(history.Current(clock),history.used+1);
                if(!k.stage||k.stage<=history.used)continue;
                // A missed reply cannot use up a stage before its first submission.
                if(replica&&!Confirmed(offer,now,0)){track.Fail(k,"waiting for current hold");continue;}
                if((k.stage==2||k.stage==4)&&!helpRoute.Ready(seat,now)){track.Fail(k,"help route quiet");continue;}
                history.used=k.stage;history.deadline=0;history.grab=g.token;
                speech::Direct d{cast->body[1],cast->Gens()[1],0,cast->body[0]};
                d.seed=voice_rows::EnemySeed(k.run,k.encounter,g.target.spawner,g.target.occurrence,seat);
                if(!speech::SelectDirect(d,k))continue;
                p={d,k,g,*cast,{now}};
            }
            if(p.line.watch||!p.window.Ready(now)||history.Current(clock)<p.key.stage)continue;
            const auto at=GetTickCount64();
            const auto last=replica?channel.Latest(scope,0):offer;
            if(replica&&!Confirmed(last,at,p.window.next)){track.Fail(p.key,"waiting for current hold");continue;}
            if(const auto reason=visible(at,last)){track.Fail(p.key,reason);p.End(at,reason);continue;}
            if((replica&&ResolveCast(vm,link,g.target,false)!=*cast)||!r97_melee::SameRoute(link,scope,at)||
               !r97_melee::playerDodges.SupportsExactSpeech(scope)||p.window.Expired(at)){
                track.Fail(p.key,"hold or route changed");p.End(at,"hold or route changed");continue;
            }
            auto refusal=[](const speech::Key& key,bool& busy)->const char*{
                if(key.host!=key.victimHost){
                    const auto& wait=pending[key.victimHost];
                    const auto latest=channel.Latest(key.scope,0);const auto tick=GetTickCount64();
                    if(!Confirmed(latest,tick,wait.window.next)||!CurrentOffer(latest,wait.grab,tracks[key.victimHost].stamp,tick))return "route changed before request";
                }
                return enemies::scopeVersion.load()==key.scope&&coop_revive::channel.StandingForRescue(&busy)?nullptr:"route changed before request";
            };
            if(speech::SubmitDirect(p.line,p.key,physical,refusal))++p.window.tries;
            else if(p.line.defer){p.line.watch=0;track.Fail(p.key,p.line.defer);}
            else p.End(at,"submission stopped");
            continue;
        }
        const auto stage=history.Due(clock,now,helpRoute.Ready(seat,now));
        if(stage)history.grab=g.token;
        if(!stage||!partnerReady||!coop_revive::channel.CanStartRescueLine(physical))continue;
        if(!cast->Bound(physical)){helpRoute.Fail(seat,GetTickCount64());continue;}
        k.stage=stage;
        if(!history.Consume(stage))continue;
        const speech::Submission submission{k,history.Arguments(stage,cast->actor[1].id)};
        {
            speech::DecisionGuard guard(k);
            if(!guard.held)continue;
            if(speech::context.scope!=scope){speech::Emit(k,"silent rescue",{},"scope changed");helpRoute.Fail(GetTickCount64());return;}
            history.lastVisible=GetTickCount64();
            if(!lines.Note(submission.args[1],submission.args[0],history.lastVisible,true)){
                speech::Emit(k,"co-op dialogue",{{"speaker",submission.args[1]}},"recent rescue line");continue;
            }
        }
        // A stop can arrive during binding or the trace check.
        if(scope!=enemies::scopeVersion.load()){speech::Skip(k,"scope changed");helpRoute.Fail(GetTickCount64());return;}
        if(!speech::quiet.Allowed(seat,GetTickCount64())||
           !coop_revive::channel.CanStartRescueLine(physical)){speech::Skip(k,"quiet or down");continue;}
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
