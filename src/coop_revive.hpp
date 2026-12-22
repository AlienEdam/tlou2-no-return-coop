#pragma once
#include "combat_observation.hpp"
#include "coop_revive_wire.hpp"
#include "bite_message.hpp"
#include "injury_evidence.hpp"
#include "victim_camera.hpp"
#include "coop_revive_attempt_log.hpp"
#include <mutex>

namespace standalone::coop_revive {
// Episode IDs are opaque to NDR1 peers. Encoding the injury tier in the ID
// lets late observers recover its full display scale from one signed heartbeat.
inline constexpr Id TimedEpisodePrefix=Id{0x255}<<42;
inline constexpr Id LastTimedSequence=((Id{1}<<42)-1)>>2;
inline constexpr Id TimedEpisode(Id sequence,unsigned rescues){
    return TimedEpisodePrefix|(sequence<<2)|std::min(rescues,2u);
}
inline constexpr unsigned EpisodeWindow(Id episode){
    const bool timed=(episode>>42)==(TimedEpisodePrefix>>42)&&(episode&3)<3;
    return BleedWindow(timed?static_cast<unsigned>(episode&3):0);
}
struct View {
    bool armed{},negotiated{},localDown{},remoteDown{},helping{},beingHelped{},restorePending{},terminal{};
    bool canOffer{},releaseToRetry{},awaitingReply{};
    bool detached{},patientRestoring{},retryPending{};
    Id binding{},localEpisode{},remoteEpisode{},localRescuedEpisode{},remoteRescuedEpisode{},firstPatientBinding{};
    std::uint32_t run{},encounter{};
    Id rescueAttempt{};
    bool ProtectsFromHits(Id expectedBinding,bool owner)const{
        return expectedBinding&&binding==expectedBinding&&!terminal&&
            (owner?(localDown&&localEpisode):(remoteDown&&remoteEpisode));
    }
    unsigned progressMs{},bleedRemainingMs{},remoteBleedRemainingMs{},markerRemainingMs{};
    const char* pairUnavailable{};
    bool patientOffer{},peerOffer{},verifiedPatientReady{};
    Room deathRoom{};
    Verdict deathVerdict{};
    Id stockCheck{};
    bool checkFall{},deferFall{},bitePose{};
};
// Process-local physical identity. Never encode these values in a datagram.
struct LocalBody {
    Id entry{},id{};unsigned generation{};
    explicit operator bool()const{return entry&&id&&generation;}
    bool operator==(const LocalBody&)const=default;
};

// Presentation has read-only access to the ordinary rescue binding.
inline bool (*canPresent)(Id binding,Id scope,const LocalBody&,Id now){};
class Channel {
    friend struct CameraReadFixture;
    // Only the owning game changes its health/phase. Both players attest the same
    // episodes before the host commits a stock run failure.
    // A direct native debit can precede the next VM frame by the 80-ms standing
    // scan interval plus a measured 422-ms game hitch. This tolerance applies
    // only after bilateral admission; rescue input has its own continuity limit.
    static constexpr unsigned FrameMs=440,NativeHitFrameMs=600,PeerMs=900,EchoMs=1100,HoldFrameMs=400;
    static constexpr unsigned TerminalRetryMs=3500,RestoreTimeoutMs=1800;
    struct Owner {
        Phase phase{};
        Id episode{},rescued{},bleedEnd{},restoreAt{},outAt{},firstBinding{};
        unsigned revives{};
    };
    struct Stamp {Id serial{},at{};};
    struct RescueClock {
        Id started{},serial{},received{},fullSince{};
        unsigned firstHeld{},lastHeld{},credited{};
    };
    mutable std::mutex mutex_;
    // Advance, room changes and direct stops can all end a presentation.
    // Unlock before the outermost batch makes any decision rows visible.
    struct Decision {
        history_log::Batch publication;
        std::lock_guard<std::mutex> lock;
        explicit Decision(std::mutex& mutex):lock(mutex){}
    };
    grab_replay::Window visual_{};
    bite_down::Clock localClock_{};
    // Keep the issuing allocation separately from fall suppression. Ending
    // presentation (including detach or accepted help) cannot replay a kill.
    grab_replay::Cast injuryCast_{};
    bool LocalMove()const{return bite_down::enabled&&!visual_.cast.struggle&&visual_.Active();}
    grab_replay::Cue declined_{};
    // A recording is independent of the stock window. A pending stock
    // selection or a retry is still a live opportunity on this PC.
    grab_replay::Request prepared_{};
    BiteMessage outgoing_{},incoming_{};
    bool missed_{},finished_{};
    bool WatchingBite(Id now)const{
        return incoming_.cue.episode&&!incoming_.released&&incoming_.binding==peerBinding_&&
            incoming_.cue.episode==peer_.episode&&peer_.phase==Phase::Down&&peer_.reply!=HelpReply::Accepted&&
            owner_.phase==Phase::Standing&&!helpTarget_&&!peer_.visual.Playing()&&!terminal_&&!Committed()&&Live(now)&&
            grab_replay::StandingShared(room_.generation);
    }
    Id struggleHit_{},stockCheck_{};
    bool checkedPose_{};
    deadly_bite::Gate bite_;
    // The wire identifies starts only. Match the partner's signed downs by episode.
    struct BiteRead { Id scope{},binding{},episode{},at{},hit{},last{},first{},stop{},arrival{}; const char* why{""};
        std::array<Id,2> clips{}; bool same{}; unsigned reads{},other{};
        std::array<std::pair<const char*,unsigned>,12> gaps{}; };
    std::array<BiteRead,16> bites_{}; unsigned mine_{},theirs_{8}; grab_replay::Cast original_{};
    void ObserveChoice(Id now,bool selected,const grab_replay::Cast& c,const char* gate){
        auto& b=bites_[mine_]; if(!b.hit||now<b.at||now-b.at>grab_replay::AcquireMs)return;
        b.last=now;++b.reads;
        if(selected&&c.move.Valid()){if(!b.first){b.first=now;b.same=original_.SamePair(c);b.clips=c.move.clips;}}
        else if(!c.struggle){for(auto& [kind,n]:b.gaps)if(!n||std::string_view(kind)==gate){kind=gate;++n;return;}++b.other;}
    }
    injuries::Row CheckSample(Id now)const{
        injuries::Row s{};
        s.at=now;s.scope=room_.generation;s.binding=binding_;s.episode=visual_.episode;
        s.player=body_.id;s.damage.hit=struggleHit_;s.gate="selection unavailable";
        return s;
    }
    void EndVisual(Id now,grab_replay::End why,const char* detail=nullptr,const injuries::Row* sample=nullptr){
        if(!visual_.Active())return;
        bite_.Close(now,detail?detail:grab_replay::Reason(why));
        if(visual_.cast.struggle){
            using End=grab_replay::End;
            checkedPose_=false;
            if(!detail)detail=why==End::Missing?"stock selection deadline":grab_replay::Reason(why);
            auto& b=bites_[mine_];if(b.hit&&b.episode==visual_.episode){b.stop=now;b.why=detail;}
            stockCheck_=grab_replay::RecordCheck({sample?*sample:CheckSample(now),0,
                why==End::Owner?"unavailable":sample?"verified":"no selection",detail});
        }
        const grab_replay::Request ending{visual_.Packet(now),visual_.cast,room_.generation,binding_,now,true};
        if(!visual_.length&&why==grab_replay::End::Failed&&visual_.cast.successor&&
           visual_.cast.move==outgoing_.cue.move)missed_=true;
        visual_.end=why;
        if(visual_.length)dirty_=true; // Only a published start needs a stop.
        grab_replay::Note(now,ending,grab_replay::Event::End,why,visual_.length,0,detail);
    }
    bool PresentationBound(Id now)const{
        return body_&&canPresent&&canPresent(binding_,room_.generation,body_,now);
    }
    bool Watching(Id now)const{
        // A verified, bound signed cue is itself a capability advertisement.
        return grab_replay::enabled&&!terminal_&&!Committed()&&online_&&room_.Ready(now)&&
            capable_&&PeerFresh(now)&&peer_.ready&&owner_.phase==Phase::Standing&&peer_.phase==Phase::Down&&
            peer_.visual.Playing()&&peer_.visual.episode==peer_.episode&&declined_.episode!=peer_.episode;
    }
    bool replaying_{}; // A stock callback may reenter this channel on the same fiber.
    Room room_{};
    LocalBody body_{};
    Owner owner_{};
    Packet peer_{};
    std::array<Stamp,64> sent_{};
    Id nextBinding_{},nextEpisode_{},nextGesture_{},serial_{},binding_{};
    Id peerBinding_{},peerSerial_{},peerAt_{},echoAt_{};
    Id nextSend_{},frameAt_{},lastNearFrame_{},helpTarget_{},gesture_{},helpStart_{};
    Id sentHelpFrame_{},retryAfterSerial_{},verifiedPatientEpisode_{};
    Id patientGesture_{},patientStart_{},patientFrame_{},blockedGesture_{};
    RescueClock rescueClock_{};
    AttemptLog attempts_{};
    Id voteAt_{},receiptSent_{};
    unsigned heldMs_{},progress_{};
    float metres_=-1.f;
    Vote vote_{};
    Verdict verdict_{};
    const char* capabilityRefusal_{"local capability"};
    bool capable_{},online_{},dirty_{},everPaired_{},terminal_{},detached_{};
    std::uint32_t closedRun_{},closedEncounter_{};
    Id closedHostBoot_{},closedGuestBoot_{};

    static unsigned Elapsed(Id now,Id start,unsigned ceiling){
        return static_cast<unsigned>(std::min<Id>(LocalObservationAge(now,start),ceiling));
    }
    bool Near(float limit)const{return std::isfinite(metres_)&&metres_>=0.f&&metres_<=limit;}
    bool VerifiedPatientReady()const{
        return verifiedPatientEpisode_&&verifiedPatientEpisode_==owner_.episode&&owner_.phase==Phase::Down&&
               !terminal_&&!Committed();
    }
    bool LocalReady(Id now,unsigned maxAge=FrameMs)const{
        return (capable_||VerifiedPatientReady())&&binding_&&online_&&room_.Ready(now)&&lastNearFrame_&&
               LocalObservationAge(now,lastNearFrame_)<=maxAge;
    }
    bool PeerFresh(Id now)const{
        return peerAt_&&echoAt_&&peer_.echoBinding==binding_&&
               LocalObservationAge(now,peerAt_)<=PeerMs&&LocalObservationAge(now,echoAt_)<=EchoMs;
    }
    bool Live(Id now)const{return LocalReady(now)&&PeerFresh(now)&&peer_.ready;}
    bool CapableForHit(Id now)const{return LocalReady(now,everPaired_?NativeHitFrameMs:FrameMs);}
    bool HitPair(Id now)const{return everPaired_&&CapableForHit(now)&&PeerFresh(now)&&peer_.ready;}
    bool Bound(Id expected)const{return binding_&&(!expected||binding_==expected);}
    bool Committed()const{return vote_==Vote::Commit||vote_==Vote::Receipt;}
    void StopHelp(const char* reason="binding-change",Id now=0){
        if(helpTarget_){attempts_.Add(room_,false,now?now:frameAt_,helpTarget_,gesture_,heldMs_,reason);dirty_=true;}
        helpTarget_=gesture_=helpStart_=sentHelpFrame_=0;heldMs_=0;
    }
    void StopPatient(bool block,const char* reason="binding-change",Id now=0){
        if(block&&patientGesture_)blockedGesture_=patientGesture_;
        if(patientGesture_){attempts_.Add(room_,true,now?now:frameAt_,owner_.episode,patientGesture_,progress_,reason,now?UnavailableAt(now):nullptr);dirty_=true;}
        patientGesture_=patientStart_=patientFrame_=0;progress_=0;rescueClock_={};
    }
    void ChangeVote(Vote v,Verdict decision,Id now){
        if(vote_==v&&verdict_==decision)return;
        vote_=v;verdict_=decision;voteAt_=now;receiptSent_=0;dirty_=true;
    }
    void DropPeer(){
        declined_={};incoming_={};prepared_={};outgoing_={};missed_=finished_=false;
        peer_={};peerAt_=echoAt_=peerBinding_=peerSerial_=retryAfterSerial_=verifiedPatientEpisode_=0;everPaired_=false;
        StopHelp();StopPatient(false);blockedGesture_=0;
        if(!Committed()){vote_=Vote::None;verdict_={};voteAt_=0;}
    }
    void BindRoom(const Room& next,bool keepOwner,Id now,LocalBody body={}){
        EndVisual(now,grab_replay::End::Disconnect,"room or patient binding changed");visual_={};
        DropPeer();
        room_=next;body_=body;online_=detached_=false;sent_={};
        binding_=next.Ready(next.link.at)&&nextBinding_!=UINT64_MAX?++nextBinding_:0;
        if(!keepOwner){owner_={};injuryCast_={};}
        if(keepOwner&&Committed())terminal_=true;
        else if(!keepOwner)terminal_=false;
        vote_=Vote::None;verdict_={};voteAt_=receiptSent_=0;
        nextSend_=frameAt_=lastNearFrame_=0;metres_=-1.f;retryAfterSerial_=0;dirty_=true;
    }
    void DetachOwner(Id now){
        if(!binding_||(!terminal_&&!Committed()&&owner_.phase==Phase::Standing)){BindRoom({},false,now);return;}
        // Native join flow also clears its signer on an ordinary heartbeat timeout.
        // Relinquish all remote authority. Only the already downed physical owner,
        // or an already committed wipe, remains until the local VM resolves it.
        if(Committed())terminal_=true;
        EndVisual(now,grab_replay::End::Disconnect,"owner detached");
        DropPeer();online_=capable_=false;detached_=true;room_.link.connected=false;
    }
    unsigned Remaining(Id now)const{
        return owner_.bleedEnd>now?static_cast<unsigned>(std::min<Id>(owner_.bleedEnd-now,InitialBleedMs)):0;
    }
    void Exhaust(Id now){
        if(owner_.phase==Phase::Exhausted)return;
        owner_.phase=Phase::Exhausted;owner_.outAt=now;owner_.bleedEnd=now;
        StopPatient(true,"bleed-out",now);StopHelp("bleed-out",now);dirty_=true;
    }
    Verdict CurrentVerdict()const{
        const auto host=room_.link.host;
        const Phase h=host?owner_.phase:peer_.phase,g=host?peer_.phase:owner_.phase;
        Cause c=Cause::None;
        if(h==Phase::Exhausted)c=Cause::HostOut;
        else if(g==Phase::Exhausted)c=Cause::GuestOut;
        else if(h==Phase::Down&&g==Phase::Down)c=Cause::BothDown;
        if(c==Cause::None)return {};
        return {c,host?std::array<Id,2>{owner_.episode,peer_.episode}:std::array<Id,2>{peer_.episode,owner_.episode}};
    }
    void Adjudicate(Id now){
        if(replaying_||terminal_)return;
        if(vote_==Vote::Commit){
            if((peer_.vote==Vote::Receipt&&peer_.verdict==verdict_)||Elapsed(now,voteAt_,TerminalRetryMs)>=TerminalRetryMs)terminal_=true;
            return;
        }
        if(vote_==Vote::Receipt){
            // Give the guest several chances to acknowledge before its native run can exit.
            if((receiptSent_&&Elapsed(now,receiptSent_,320)>=320)||Elapsed(now,voteAt_,TerminalRetryMs)>=TerminalRetryMs)terminal_=true;
            return;
        }
        // Releasing an existing injury or wipe is independent of the current
        // controller, animation bank, and rescue range. A transient decline in
        // gameplay capability during an already authenticated verdict must not
        // leave the other, standing PC in an encounter its partner has lost.
        if(!everPaired_||!online_||!room_.Ready(now)||!PeerFresh(now))return;
        const auto expected=CurrentVerdict();
        if(room_.link.host){
            if(expected.cause==Cause::None){ChangeVote(Vote::None,{},now);return;}
            if(vote_==Vote::Offer&&verdict_==expected&&peer_.vote==Vote::Accept&&peer_.verdict==expected){
                ChangeVote(Vote::Commit,expected,now);return;
            }
            ChangeVote(Vote::Offer,expected,now);
        }else if(vote_==Vote::Accept&&peer_.vote==Vote::Commit&&peer_.verdict==verdict_){
            // A bleed timer can expire between acceptance and the commit. Both refer
            // to the same owners and episodes even when BothDown has become HostOut.
            ChangeVote(Vote::Receipt,verdict_,now);
        }else if(expected.cause!=Cause::None&&peer_.vote==Vote::Offer&&peer_.verdict==expected){
            ChangeVote(Vote::Accept,expected,now);
        }else ChangeVote(Vote::None,{},now);
    }
    const char* PatientStopReason(Id now)const{
        if(!patientGesture_)return "no-gesture";
        if(!Live(now))return "pair-unavailable";
        if(peer_.phase!=Phase::Standing)return "helper-no-longer-standing";
        if(peer_.helpTarget!=owner_.episode||peer_.gesture!=patientGesture_)return "helper-ended-hold";
        if(!Near(KeepMetres))return "patient-out-of-range";
        if(LocalObservationAge(now,patientFrame_)>HoldFrameMs)return "patient-frame-gap";
        if(LocalObservationAge(now,peerAt_)>HoldFrameMs)return "helper-packet-gap";
        return nullptr;
    }
    const char* UnavailableAt(Id now)const{
        if(!capable_&&!VerifiedPatientReady())return capabilityRefusal_;
        if(!binding_)return "local binding";
        if(!online_)return "local link";
        if(!room_.Ready(now))return "room";
        if(!lastNearFrame_||LocalObservationAge(now,lastNearFrame_)>FrameMs)return "local pose frame";
        if(!peerAt_||LocalObservationAge(now,peerAt_)>PeerMs)return "peer packet";
        if(!echoAt_||LocalObservationAge(now,echoAt_)>EchoMs)return "peer echo";
        if(peer_.echoBinding!=binding_)return "peer binding";
        if(!peer_.ready)return "peer capability";
        return nullptr;
    }
    bool HelpContinues(Id now)const{return !PatientStopReason(now);}
    bool PatientOffers(Id now)const{
        return !visual_.Playing()&&owner_.phase==Phase::Down&&!Committed()&&!terminal_&&Live(now)&&
               peer_.phase==Phase::Standing&&Near(StartMetres)&&now<owner_.bleedEnd&&
               frameAt_&&LocalObservationAge(now,frameAt_)<=HoldFrameMs;
    }
    bool ReplyForAttempt(HelpReply reply)const{
        return helpTarget_&&gesture_&&peer_.phase==Phase::Down&&peer_.episode==helpTarget_&&
               peer_.replyGesture==gesture_&&peer_.reply==reply;
    }
    unsigned MarkerRemaining(Id now)const{
        if(owner_.phase!=Phase::Down)return 0;
        // A verified rescue credits time in discrete input samples. Report the window
        // at the last verified sample so the displayed second cannot flicker between them.
        if(patientGesture_&&HelpContinues(now))
            return Remaining(std::max(rescueClock_.started,rescueClock_.received));
        return Remaining(now);
    }
    void AdvanceVisual(Id now){
        using End=grab_replay::End;
        const char* lost=!capable_?capabilityRefusal_:!online_?"local link offline":
            !room_.Ready(now)?"room not ready":!PeerFresh(now)?"peer stale":
            !peer_.ready?"peer not ready":!grab_replay::OwnerSelection(room_.generation)?"presentation not shared":nullptr;
        if(lost)EndVisual(now,End::Disconnect,lost);
        else if(peer_.phase!=Phase::Standing||Committed())EndVisual(now,End::OtherDown);
        else if(peer_.visual.episode==owner_.episode&&peer_.visual.end!=End::None)EndVisual(now,peer_.visual.end);
        else if(LocalMove()){
            const auto age=LocalObservationAge(now,visual_.detected);
            if(!localClock_.deadline&&age>=grab_replay::AcquireMs)EndVisual(now,End::Missing);
            else if(age>=grab_replay::MaxClipMs||(localClock_.deadline&&age>=localClock_.deadline))EndVisual(now,End::Bound);
        }else if(now>=visual_.Limit())EndVisual(now,visual_.length?End::Bound:End::Missing);
    }
    void Advance(Id now){
        if(!binding_||terminal_)return;
        if(visual_.Active())AdvanceVisual(now);
        if(owner_.phase==Phase::Down){
            if(patientGesture_)if(const auto why=PatientStopReason(now))StopPatient(true,why,now);
            // A live reach can bridge the interval until its next owner-input
            // packet. Releasing exposes only the time left by verified help.
            if(now>=owner_.bleedEnd&&!patientGesture_)Exhaust(now);
        }else if(owner_.phase==Phase::Restoring&&Elapsed(now,owner_.restoreAt,RestoreTimeoutMs)>=RestoreTimeoutMs)Exhaust(now);
        Adjudicate(now);
        // A vanished peer or failed native restore must never leave a one-HP body
        // immune forever. The healthy partner isn't failed by a stale down report.
        if(owner_.phase==Phase::Exhausted&&Elapsed(now,owner_.outAt,TerminalRetryMs)>=TerminalRetryMs)terminal_=true;
    }
    void HelperFrame(Id now,bool pressed,bool continuous,std::uint16_t visualChoice){
        if(peer_.phase!=Phase::Down)retryAfterSerial_=0;
        if(!pressed||terminal_||Committed()||!Live(now)||peer_.visual.Playing()||
           owner_.phase!=Phase::Standing||peer_.phase!=Phase::Down){
            if(pressed&&helpTarget_)retryAfterSerial_=peer_.serial;
            StopHelp(!pressed?"released":peer_.phase!=Phase::Down?"patient-left-downed":"helper-unavailable",now);return;
        }
        if(helpTarget_&&(!continuous||!Near(KeepMetres)||helpTarget_!=peer_.episode)){
            StopHelp(!continuous?"helper-frame-gap":!Near(KeepMetres)?"helper-out-of-range":"changed-episode",now);
            retryAfterSerial_=peer_.serial;return;
        }
        if(!helpTarget_){
            if(!Near(StartMetres)||nextGesture_>=MaxAttemptSequence)return;
            // The patient fences the old gesture after an interruption. A current
            // offer and a fresh physical hold can start a new five-second clock.
            if(retryAfterSerial_&&(peer_.serial<=retryAfterSerial_||!peer_.offer||LocalObservationAge(now,peerAt_)>HoldFrameMs))return;
            retryAfterSerial_=0;
            if(incoming_.cue.episode==peer_.episode)incoming_.released=true;
            helpTarget_=peer_.episode;gesture_=MakeAttempt(++nextGesture_,visualChoice);helpStart_=now;dirty_=true;
            attempts_.Add(room_,false,now,helpTarget_,gesture_,0,"hold-started");
        }
        heldMs_=Elapsed(now,helpStart_,HoldMs);
    }
    void StartPauseInterval(Id now){
        rescueClock_={now,peer_.serial,peerAt_,peer_.heldMs==HoldMs?now:0,peer_.heldMs,peer_.heldMs,0};
    }
    void CreditRescueTime(Id now){
        auto& clock=rescueClock_;
        if(peer_.serial==clock.serial)return;
        if(peer_.serial-clock.serial!=1||peer_.heldMs<clock.lastHeld||
           LocalObservationAge(peerAt_,clock.received)>HoldFrameMs){
            // Start a new observation interval. Missing datagrams, a new gesture
            // or an unobserved stretch of gameplay can never add bleed time back.
            StartPauseInterval(now);return;
        }
        if(peer_.heldMs==HoldMs&&!clock.fullSince)clock.fullSince=peerAt_;
        // The wire caps progress at five seconds. At the cap, each new signed
        // help packet still represents a distinct, physically sampled input frame.
        const auto held=peer_.heldMs-clock.firstHeld+(clock.fullSince?Elapsed(peerAt_,clock.fullSince,HoldMs):0u);
        const auto overlap=std::min({Elapsed(now,clock.started,HoldMs),Elapsed(peerAt_,clock.started,HoldMs),held});
        if(overlap>clock.credited){
            owner_.bleedEnd+=overlap-clock.credited;clock.credited=overlap;
        }
        clock.serial=peer_.serial;clock.received=peerAt_;clock.lastHeld=peer_.heldMs;
    }
    void PatientFrame(Id now){
        if(visual_.Playing()||owner_.phase!=Phase::Down||Committed()||terminal_)return;
        if(!Live(now)||peer_.phase!=Phase::Standing||peer_.helpTarget!=owner_.episode||
           !peer_.gesture||peer_.gesture==blockedGesture_||LocalObservationAge(now,peerAt_)>HoldFrameMs){
            StopPatient(true,"helper-request-ended",now);return;
        }
        if(patientGesture_!=peer_.gesture){
            StopPatient(false,"new-gesture",now);
            if(!Near(StartMetres)||now>=owner_.bleedEnd)return;
            // A real rescue wins over an unconfirmed local clip retry.
            EndVisual(now,grab_replay::End::Rescue);
            outgoing_.released=true;
            patientGesture_=peer_.gesture;patientStart_=now;StartPauseInterval(now);dirty_=true;
            attempts_.Add(room_,true,now,owner_.episode,patientGesture_,0,"patient-accepted");
        }else if(!Near(KeepMetres)||LocalObservationAge(now,patientFrame_)>HoldFrameMs){
            StopPatient(true,!Near(KeepMetres)?"patient-out-of-range":"patient-frame-gap",now);return;
        }else CreditRescueTime(now);
        patientFrame_=now;
        progress_=std::min(Elapsed(now,patientStart_,HoldMs),peer_.heldMs);
        if(progress_==HoldMs){
            owner_.phase=Phase::Restoring;owner_.restoreAt=now;
            StopPatient(false,"five-seconds-complete",now);dirty_=true;
        }
    }
    View Snapshot(Id now)const{
        View v;
        v.binding=binding_;v.terminal=terminal_;
        v.detached=detached_;v.run=room_.link.run;v.encounter=room_.link.encounter;
        // Only an agreed terminal vote authorizes an observer to present a different player's death.
        if(Committed()){v.deathRoom=room_;v.deathVerdict=verdict_;}
        const bool hitPair=HitPair(now);
        v.negotiated=!terminal_&&(hitPair||owner_.phase!=Phase::Standing);
        v.armed=hitPair&&owner_.phase==Phase::Standing&&!terminal_&&!Committed();
        v.localEpisode=owner_.episode;v.localRescuedEpisode=owner_.rescued;v.firstPatientBinding=owner_.firstBinding;
        v.remoteEpisode=peer_.episode;v.remoteRescuedEpisode=peer_.rescued;
        v.localDown=!terminal_&&owner_.phase!=Phase::Standing;
        v.checkFall=v.localDown&&((visual_.cast.struggle&&(visual_.Active()||stockCheck_))||LocalMove());
        v.remoteDown=!terminal_&&everPaired_&&PeerFresh(now)&&peer_.phase!=Phase::Standing;
        if(v.localDown||v.remoteDown){
            v.pairUnavailable=UnavailableAt(now);
            v.patientOffer=PatientOffers(now);v.peerOffer=peer_.offer;
            v.verifiedPatientReady=!capable_&&VerifiedPatientReady();
        }
        const bool liveHelper=Live(now)&&!terminal_&&!Committed()&&owner_.phase==Phase::Standing&&peer_.phase==Phase::Down;
        const bool canReach=liveHelper&&Near(StartMetres)&&peer_.offer&&frameAt_&&
                            LocalObservationAge(now,frameAt_)<=HoldFrameMs&&LocalObservationAge(now,peerAt_)<=HoldFrameMs;
        v.helping=liveHelper&&ReplyForAttempt(HelpReply::Accepted)&&Near(KeepMetres)&&
                  LocalObservationAge(now,frameAt_)<=HoldFrameMs&&LocalObservationAge(now,peerAt_)<=HoldFrameMs;
        v.awaitingReply=canReach&&helpTarget_&&!v.helping&&!retryAfterSerial_;
        v.canOffer=canReach&&!helpTarget_&&(!retryAfterSerial_||peer_.serial>retryAfterSerial_);
        v.retryPending=retryAfterSerial_&&peer_.phase==Phase::Down;
        v.beingHelped=patientGesture_&&HelpContinues(now)&&!terminal_;
        v.rescueAttempt=v.beingHelped?patientGesture_:v.helping?gesture_:0;
        v.restorePending=!terminal_&&owner_.phase==Phase::Restoring;
        v.progressMs=v.restorePending?HoldMs:v.helping?std::min(heldMs_,peer_.progressMs):progress_;
        if(v.localDown)v.bleedRemainingMs=Remaining(now);
        if(v.remoteDown)v.remoteBleedRemainingMs=peer_.bleedMs;
        if(!terminal_&&!Committed()){
            v.patientRestoring=v.localDown?v.restorePending:v.remoteDown&&peer_.phase==Phase::Restoring;
            if(v.localDown)v.markerRemainingMs=MarkerRemaining(now);
            else if(v.remoteDown&&peer_.phase==Phase::Down)v.markerRemainingMs=peer_.bleedMs;
        }
        return v;
    }
    bool NewPacket(Id now,Packet& p,BiteMessage& animation){
        Decision guard(mutex_);
        Advance(now);
        const bool due=dirty_||now>=nextSend_;
        if(!online_||!room_.Ready(now)||!binding_||serial_==UINT64_MAX||(!due&&!outgoing_.urgent))return false;
        const bool validHelp=helpTarget_&&Live(now)&&LocalObservationAge(now,frameAt_)<=HoldFrameMs;
        const bool newHelpFrame=validHelp&&frameAt_!=sentHelpFrame_;
        // An independent network worker cannot assert another frame of held
        // Interact while the local VM is stalled. Send release if the lease expires.
        if(validHelp&&!newHelpFrame&&vote_==Vote::None)return false;
        p.host=room_.link.host;p.ready=CapableForHit(now);
        p.hostBoot=room_.link.hostBoot;p.guestBoot=room_.link.joinBoot;p.run=room_.link.run;p.encounter=room_.link.encounter;p.bodies=room_.bodies;
        p.binding=binding_;p.echoBinding=peerBinding_;p.serial=due?++serial_:serial_;p.echoSerial=peerSerial_;
        p.phase=owner_.phase;p.episode=owner_.episode;p.rescued=owner_.rescued;
        if(due&&newHelpFrame){
            p.helpTarget=helpTarget_;p.gesture=gesture_;p.heldMs=heldMs_;sentHelpFrame_=frameAt_;
        }
        p.progressMs=owner_.phase==Phase::Restoring?HoldMs:progress_;
        p.bleedMs=MarkerRemaining(now);p.vote=vote_;p.verdict=verdict_;
        p.offer=PatientOffers(now);
        if(grab_replay::Shared(room_.generation)||(grab_replay::enabled&&peer_.visual.Active())){
            if(owner_.phase==Phase::Down&&visual_.length&&visual_.episode==owner_.episode)p.visual=visual_.Packet(now);
            else if(owner_.phase==Phase::Standing&&peer_.visual.Active()&&declined_.episode==peer_.episode)p.visual=declined_;
        }
        // An urgent release uses the last ordinary serial without changing its schedule.
        if(owner_.phase==Phase::Down&&outgoing_.cue.episode==owner_.episode&&
           grab_replay::StandingShared(room_.generation)&&
           ((!visual_.length&&(missed_||bite_.Refused()))||
            (visual_.length&&peer_.visual.episode==owner_.episode&&peer_.visual.end==grab_replay::End::Failed&&
             visual_.cast.move==outgoing_.cue.move))){
            const auto elapsed=LocalObservationAge(now,outgoing_.plan.at);
            if(elapsed<outgoing_.cue.length){
                animation=outgoing_;animation.cue.elapsed=static_cast<unsigned>(elapsed);
            }
        }
        outgoing_.urgent=false;
        if(!due)return false;
        if(owner_.phase==Phase::Down){
            p.replyGesture=patientGesture_?patientGesture_:blockedGesture_;
            if(p.replyGesture)p.reply=patientGesture_?HelpReply::Accepted:HelpReply::Cancelled;
        }
        sent_[p.serial%sent_.size()]={p.serial,now};
        const bool busy=owner_.phase!=Phase::Standing||peer_.phase!=Phase::Standing||vote_!=Vote::None;
        nextSend_=now+(busy?75:everPaired_?220:450);dirty_=false;return true;
    }
    bool Accept(const Packet& d,Id now){
        Decision guard(mutex_);
        if(!online_||!room_.Ready(now)||!FromPartner(d,room_)||d.binding<peerBinding_)return false;
        if(d.binding==peerBinding_&&d.serial<=peerSerial_)return true;
        if(d.echoBinding&&d.echoBinding!=binding_)return false;
        if(d.binding!=peerBinding_){EndVisual(now,grab_replay::End::Disconnect,"peer binding changed");DropPeer();peerBinding_=d.binding;dirty_=true;}
        if(d.echoBinding){
            const auto& stamp=sent_[d.echoSerial%sent_.size()];
            if(d.echoSerial>serial_)return false;
            // After a partition, both ends may be echoing a serial older than the
            // round-trip window. Echo the new query to reestablish liveness, without
            // using its stale game state or refreshing the death/assistance lease.
            if(stamp.serial!=d.echoSerial||LocalObservationAge(now,stamp.at)>EchoMs){
                peerSerial_=d.serial;dirty_=true;return true;
            }
            if(d.episode<peer_.episode||d.rescued<peer_.rescued||
               (d.episode==peer_.episode&&peer_.phase==Phase::Exhausted&&d.phase!=Phase::Exhausted)||
               (d.episode==peer_.episode&&peer_.phase==Phase::Restoring&&d.phase==Phase::Down))return false;
            if(d.ready&&LocalReady(now))everPaired_=true;
            if(grab_replay::enabled&&d.phase==Phase::Down){const auto& prev=bites_[theirs_];
                if(prev.episode!=d.episode||prev.binding!=d.binding||prev.scope!=room_.generation)bites_[theirs_=8+(theirs_+1)%8]={room_.generation,d.binding,d.episode,now};
                auto& r=bites_[theirs_];if(!r.arrival&&d.visual.Playing()&&d.visual.episode==d.episode)r.arrival=now;
            }
            if(incoming_.cue.episode&&d.episode>=incoming_.cue.episode&&
               (d.episode!=incoming_.cue.episode||d.phase!=Phase::Down||d.reply==HelpReply::Accepted||
                (d.visual.episode&&d.visual.end!=grab_replay::End::Failed)))incoming_.released=true;
            peer_=d;peerAt_=now;echoAt_=stamp.at;
            if(ReplyForAttempt(HelpReply::Cancelled)){StopHelp("patient-cancelled",now);retryAfterSerial_=peer_.serial;}
        }
        peerSerial_=d.serial;
        Advance(now);return true;
    }
public:
    // VM preflight never claims either role. The hit must still match the
    // exact controllers and the current room, binding and physical body.
    void PrepareBite(const grab_replay::Request& plan){
        Decision guard(mutex_);
        const bool current=owner_.phase==Phase::Standing&&binding_==plan.binding&&room_.generation==plan.scope;
        if(plan.cast.struggle||prepared_.cast.struggle)
            grab_replay::ObserveRole(plan,2,"prepare",current,plan.received);
        if(current)prepared_=plan;
    }
    // Preflight can inspect an accepted but unconfirmed stock command
    // before the caller decides whether to cancel it in this VM invocation.
    grab_replay::Request Fallback(Id now,const grab_replay::Request* failed=nullptr){
        Decision guard(mutex_);
        const auto refuse=[&](unsigned check){
            if(failed||(outgoing_.cue.episode&&now>=outgoing_.plan.at&&now-outgoing_.plan.at<=grab_replay::AcquireMs)||
               (incoming_.cue.episode&&now>=incoming_.received&&now-incoming_.received<=grab_replay::AcquireMs))
                obs::Note(obs::Bite,"fallback refused","scope binding episode hit check failedRole now",
                    {room_.generation,binding_,owner_.episode,outgoing_.plan.hit,check,failed!=nullptr,now});
            return grab_replay::Request{};
        };
        if(!outgoing_.cue.episode&&!incoming_.cue.episode)return refuse(1);
        if(!grab_replay::StandingShared(room_.generation))return refuse(2);
        if(!Live(now)||!capable_||terminal_||Committed())return refuse(3);
        if(!failed&&WatchingBite(now)&&PresentationBound(now))
            return {incoming_.cue,{},room_.generation,binding_,incoming_.received,false,peerBinding_,incoming_.plan};
        if(owner_.phase!=Phase::Down||peer_.phase!=Phase::Standing||patientGesture_||finished_||
           !outgoing_.cue.episode||outgoing_.cue.episode!=owner_.episode||outgoing_.released||visual_.length)return refuse(4);
        if(failed){
            if(!failed->local||failed->binding!=binding_||failed->scope!=room_.generation||
               failed->cue.episode!=owner_.episode||!visual_.Active()||!visual_.cast.successor||
               failed->cue.move!=outgoing_.cue.move||visual_.cast.move!=outgoing_.cue.move)return refuse(5);
        }else if(!missed_){
            if(!visual_.Active()||!visual_.cast.struggle||!bite_.Refused())return refuse(6);
            missed_=true;
        }
        auto cue=outgoing_.cue;
        const auto elapsed=LocalObservationAge(now,outgoing_.plan.at);
        if(elapsed>=cue.length||!PresentationBound(now))return refuse(7);
        cue.elapsed=static_cast<unsigned>(elapsed);
        obs::Note(obs::Bite,"fallback ready","scope binding episode hit elapsed failedRole",
            {room_.generation,binding_,owner_.episode,outgoing_.plan.hit,elapsed,failed!=nullptr});
        return {cue,original_,room_.generation,binding_,now,true,0,outgoing_.plan};
    }
    deadly_bite::Gate& Bite(){return bite_;}
    void BitesJson(std::ostream& o)const{
        decltype(bites_) rows;{std::lock_guard guard(mutex_);rows=bites_;}
        o<<'[';const char* sep="";for(const auto& b:rows)if(b.episode){
            o<<sep<<"{\"scope\":"<<b.scope<<",\"binding\":"<<b.binding<<",\"episode\":"<<b.episode<<",\"at\":"<<b.at;sep=",";
            if(!b.hit){o<<",\"startArrived\":"<<b.arrival<<'}';continue;}
            o<<",\"hit\":"<<b.hit<<",\"last\":"<<b.last<<",\"reads\":"<<b.reads<<",\"firstChoice\":"<<b.first<<",\"samePair\":"<<(b.first?(b.same?"true":"false"):"null")
             <<",\"victimClip\":"<<b.clips[0]<<",\"attackerClip\":"<<b.clips[1]<<",\"stop\":"<<b.stop<<",\"reason\":\""<<b.why<<"\",\"misses\":{\"other\":"<<b.other;
            for(auto [kind,n]:b.gaps)if(n)o<<",\""<<kind<<"\":"<<n;
            o<<"}}";}o<<']';}
    std::string AttemptsJson()const{
        AttemptLog copy;
        {std::lock_guard guard(mutex_);copy=attempts_;}
        return copy.Json();
    }
    void SetCapable(bool ready,const char* reason=nullptr,const View* patient=nullptr){
        std::lock_guard guard(mutex_);
        capabilityRefusal_=reason?reason:"local capability";
        const Id verified=patient&&patient->binding==binding_&&patient->localEpisode==owner_.episode&&
                          owner_.phase==Phase::Down?owner_.episode:0;
        if(capable_!=ready||verifiedPatientEpisode_!=verified){
            capable_=ready;verifiedPatientEpisode_=verified;dirty_=true;
        }
    }
    void Clear(Id now=0){
        Decision guard(mutex_);BindRoom({},false,now);
    }
    void Disconnect(Id now){
        Decision guard(mutex_);Advance(now);DetachOwner(now);
    }
    void CloseEncounter(std::uint32_t run,std::uint32_t encounter,Id now=0){
        if(!run||!encounter)return;
        Decision guard(mutex_);
        if(binding_&&(room_.link.run!=run||room_.link.encounter!=encounter))return;
        if(!binding_&&closedRun_)return;
        closedRun_=run;closedEncounter_=encounter;
        closedHostBoot_=room_.link.hostBoot;closedGuestBoot_=room_.link.joinBoot;
        BindRoom({},false,now);
    }
    void Set(const Room& next,Id now,LocalBody body={}){
        Decision guard(mutex_);
        if(detached_&&!next.Ready(now)){Advance(now);return;}
        if(next.Ready(now)){
            if(closedRun_){
                const auto& l=next.link;
                if(l.run==closedRun_&&l.encounter==closedEncounter_&&
                   (!closedHostBoot_||l.hostBoot==closedHostBoot_)&&(!closedGuestBoot_||l.joinBoot==closedGuestBoot_))return;
                closedRun_=closedEncounter_=0;closedHostBoot_=closedGuestBoot_=0;
            }
            if(!binding_||detached_||!room_.Same(next)||(body_&&body&&body_!=body)){
                const unsigned me=next.link.host?0:1;
                const bool sameBoard=next.link.host==room_.link.host&&next.link.run==room_.link.run&&next.link.encounter==room_.link.encounter;
                const bool sameOwner=body_&&body?body_==body:next.link.Same(room_.link)&&next.bodies[me]==room_.bodies[me];
                BindRoom(next,binding_&&sameBoard&&sameOwner,now,body);
            }else{room_=next;if(body)body_=body;}
            online_=true;
        }else{
            // A momentary absence of signed body observations is common during a
            // paired animation. Keep the injured body and its original bleed end.
            const auto& a=room_.link;const auto& b=next.link;
            const bool newRun=(a.run&&b.run&&a.run!=b.run)||(a.encounter&&b.encounter&&a.encounter!=b.encounter);
            const bool newPlayer=(a.hostBoot&&b.hostBoot&&a.hostBoot!=b.hostBoot)||(a.joinBoot&&b.joinBoot&&a.joinBoot!=b.joinBoot);
            if(binding_&&(newRun||newPlayer||(b.connected&&!b.enabled)))DetachOwner(now);
            online_=false;
        }
        Advance(now);
    }
    View Tick(Id now,float partnerMetres,bool interactHeld,std::uint16_t visualChoice=0){
        Decision guard(mutex_);
        const bool continuous=frameAt_&&LocalObservationAge(now,frameAt_)<=HoldFrameMs;
        frameAt_=std::max(frameAt_,now);metres_=partnerMetres;
        if(std::isfinite(metres_)&&metres_>=0.f)lastNearFrame_=frameAt_;
        Advance(now);HelperFrame(now,interactHeld,continuous,visualChoice);PatientFrame(now);Advance(now);
        return Snapshot(now);
    }
    // Down is committed before bite setup. Read only the speaker, without
    // advancing the injury clock or forgetting a down on a stale heartbeat.
    bool CanStartRescueLine(bool physical)const{
        std::unique_lock guard(mutex_,std::try_to_lock);
        return guard&&!terminal_&&!Committed()&&
            (physical?owner_.phase==Phase::Standing:peer_.phase==Phase::Standing);
    }
    const char* StandingRefusal(bool* busy)const{
        std::unique_lock guard(mutex_,std::try_to_lock);
        if(busy)*busy=!guard;
        if(!guard)return "standing read busy";
        if(terminal_)return "revive terminal";
        if(Committed())return "team outcome committed";
        if(owner_.phase!=Phase::Standing)return "local player not standing";
        return peer_.phase==Phase::Standing?nullptr:"partner not standing";
    }
    bool StandingForRescue(bool* busy=nullptr)const{return !StandingRefusal(busy);}
    View Inspect(Id now){
        Decision guard(mutex_);Advance(now);return Snapshot(now);
    }
    bool NeedsPlayerOverlap(Id now)const{
        std::lock_guard guard(mutex_);
        return binding_&&!terminal_&&(owner_.phase!=Phase::Standing||
            (everPaired_&&PeerFresh(now)&&peer_.phase!=Phase::Standing));
    }
private:
    bool CanStartDown(Id now)const{
        return !replaying_&&!terminal_&&!Committed()&&HitPair(now)&&owner_.phase==Phase::Standing&&nextEpisode_<LastTimedSequence;
    }
    void StartDown(Id now){
        StopHelp("helper-downed",now);StopPatient(false);blockedGesture_=0;
        owner_.phase=Phase::Down;owner_.episode=TimedEpisode(++nextEpisode_,owner_.revives);owner_.firstBinding=binding_;
        owner_.bleedEnd=now+BleedWindow(owner_.revives);dirty_=true;
        bite_.Close(now,"new injury");
        if(bite_down::enabled){localClock_={};injuryCast_={};}
        visual_={};outgoing_={};missed_=finished_=false;checkedPose_=false;stockCheck_=struggleHit_=0;
        victim_camera::Injury(now,{body_.id,body_.entry,body_.generation},binding_,owner_.episode);
        // The injury is already committed. The callback only reads the selected
        // move. No stock call or peer reply participates in the health decision.
        injuries::Decision decision(now,room_.generation,binding_,owner_.episode,body_.id,body_.entry,body_.generation);
        using injuries::Check;
        const bool available=Check(grab_replay::OwnerSelection(room_.generation),"presentation not shared")&&Check(grab_replay::capture!=nullptr,"no capture")&&
           Check(bool(body_),"no body")&&Check(peer_.phase==Phase::Standing,"partner not standing")&&
           Check(capable_,"capability")&&Check(canPresent!=nullptr,"no presentation callback");
        const bool ready=available&&Check(Live(now),"pair not live")&&
            Check(canPresent(binding_,room_.generation,body_,now),"physical pair or card unavailable");
        // A protected hit can precede the next VM publication. Keep the exact
        // hold only. Before any answer we need fresh seat and component proof.
        const auto& hit=decision.r.damage;
        if(ready||(available&&deadly_bite::enabled&&HitPair(now)&&hit.hit&&hit.amount>0&&
                   std::string_view(hit.route)=="physical hit")){
            grab_replay::Cast cast{};
            if(grab_replay::capture(room_.generation,room_.link.host,body_.entry,body_.id,body_.generation,cast)&&cast.move.Valid()&&ready){
                if(bite_down::enabled){
                    if(!bite_down::Attributed(cast,hit,room_.link.host)){Adjudicate(now);return;}
                    injuryCast_=cast;struggleHit_=hit.hit;
                }
                visual_={cast,owner_.episode,now};
                grab_replay::Note(now,{visual_.Packet(now),cast,room_.generation,binding_,now,true},grab_replay::Event::Detected);
            }else if(cast.HitByGrabber(decision.r.damage,room_.link.host)){
                original_=cast;auto& record=bites_[mine_=(mine_+1)%8];record={room_.generation,binding_,owner_.episode,now,hit.hit};
                const bool standingAgreed=grab_replay::StandingShared(room_.generation);
                const bool eligible=standingAgreed&&deadly_bite::Standing(cast,hit,room_.link.host);
                if(eligible&&deadly_bite::savedHold.load().Matches(room_.generation,body_.id,cast)){
                    obs::Note(obs::Bite,"already saved","scope binding episode hit",{room_.generation,binding_,owner_.episode,hit.hit});
                    record.stop=now;record.why="standing save already committed";Adjudicate(now);return;
                }
                // Commit under the down lock, before another controller read,
                // physics result or reply. Signing and sending use the network worker.
                const auto& prior=prepared_.cast;
                const unsigned failed=!standingAgreed?1:!eligible?2:prior!=cast?3:prepared_.scope!=room_.generation?4:
                    prepared_.binding!=binding_?5:prepared_.bite.player!=body_.id?6:prepared_.received>now?7:
                    now-prepared_.received>grab_replay::AcquireMs?8:!prepared_.bite.Length()?9:0;
                const bool standing=!failed;
                grab_replay::ObserveGrip("injury grip",cast,room_.generation,binding_,body_.id,now,hit.hit);
                obs::Note(obs::Bite,"standing decision","scope binding episode hit player enemy negotiated eligible firstFailed now preparedAt hold priorHold samePlayerBody sameEnemyBody samePatientAction sameHolderAction sameLineage sameActors",
                    {room_.generation,binding_,owner_.episode,hit.hit,body_.id,cast.move.ownerEnemy,standingAgreed,eligible,failed,
                     now,prepared_.received,cast.move.action,prior.move.action,prior.patientBody==cast.patientBody,
                     prior.holderBody==cast.holderBody,prior.patientAction==cast.patientAction,prior.holderAction==cast.holderAction,
                     prior.lineage==cast.lineage,prior.SamePair(cast)});
                if(standing&&!bite_down::enabled){
                    outgoing_.plan=prepared_.bite;outgoing_.plan.hit=hit.hit;outgoing_.plan.at=now;
                    outgoing_.cue={prepared_.cue.move,owner_.episode,outgoing_.plan.Length(),0,{},true};
                }
                const auto fit=outgoing_.cue.episode?prepared_.localFit:grab_replay::RoleFits{};
                prepared_={};
                const bool opened=bite_.Begin(cast,decision.r,room_.link.host);
                if(!ready&&!opened){record.stop=now;record.why="setup unavailable";Adjudicate(now);return;}
                // A struggle is never a clip choice. Leave the offer and ordinary clock live.
                visual_={cast,owner_.episode,now,0,{},fit};
                struggleHit_=decision.r.damage.hit;
                grab_replay::RecordCheck({decision.r,0,"injury callback","verified struggle"});
                grab_replay::Note(now,{visual_.Packet(now),cast,room_.generation,binding_,now,true},grab_replay::Event::Waiting);
            }
        }
        Adjudicate(now);
    }
public:
    // Reserve the standing decision under the same lock as Down and voting.
    // A dropped room may still owe stock a write on the verified old body.
    template<class Replay> bool ReplayStanding(Id now,Replay replay){
        {
            Decision guard(mutex_);Advance(now);
            if(replaying_||terminal_||Committed()||owner_.phase!=Phase::Standing||
               Snapshot(now).deathVerdict.cause!=Cause::None)return false;
            replaying_=true;
        }
        struct Release {
            Channel& channel;
            ~Release(){std::lock_guard guard(channel.mutex_);channel.replaying_=false;}
        } release{*this};
        replay();
        return true;
    }
    bool Down(Id now,Id binding=0){
        Decision guard(mutex_);Advance(now);
        if(!Bound(binding)||!CanStartDown(now))return false;
        StartDown(now);return true;
    }
    // Verify the original native health write before publishing a new injury.
    // Serialize it with close, rebind, rescue and the agreed stock team death.
    template<class Floor> bool CoverNativeDeath(Id now,Id binding,Floor&& floor){
        Decision guard(mutex_);Advance(now);
        if(!binding||binding!=binding_||terminal_||Committed())return false;
        const bool first=owner_.phase==Phase::Standing;
        if((first&&!CanStartDown(now))||!floor())return false;
        if(first)StartDown(now);
        return true;
    }
    void InterruptHelp(Id now,Id binding=0){
        Decision guard(mutex_);Advance(now);
        if(Bound(binding)&&helpTarget_){StopHelp("helper-damaged",now);retryAfterSerial_=peer_.serial;}
    }
    template<class Restore> bool ApplyRestore(Id now,Id episode,Id binding,Restore&& restore){
        Decision guard(mutex_);Advance(now);
        if(!Bound(binding)||!episode||owner_.episode!=episode||owner_.phase!=Phase::Restoring||terminal_||Committed())return false;
        // The unhooked retail HP write and readback are synchronous and do not
        // dispatch events. Serialize them with a team wipe or stock objective close.
        if(!restore())return false;
        bite_.Close(now,"revived");
        injuryCast_={};
        visual_={};
        owner_.phase=Phase::Standing;owner_.rescued=episode;owner_.bleedEnd=0;owner_.firstBinding=0;
        owner_.revives=std::min(owner_.revives+1,2u);dirty_=true;return true;
    }
    bool ConfirmRestore(Id now,Id episode,Id binding=0){return ApplyRestore(now,episode,binding,[]{return true;});}
    grab_replay::Request Waiting(Id now){
        Decision guard(mutex_);Advance(now);
        if(!visual_.Active()||!visual_.cast.struggle)return {};
        return {visual_.Packet(now),visual_.cast,room_.generation,binding_,now,true};
    }
    grab_replay::Request Visual(Id now,grab_replay::End& reason,grab_replay::End interrupt=grab_replay::End::None,
                                const grab_replay::WaitCheck& proof={}){
        Decision guard(mutex_);Advance(now);
        if(const auto& b=bites_[mine_];b.hit&&b.stop&&now>=b.at&&now-b.at<=grab_replay::AcquireMs&&b.last!=now&&b.binding==binding_&&
           b.scope==room_.generation&&b.episode==owner_.episode&&body_&&interrupt==grab_replay::End::None&&grab_replay::capture){
            auto row=CheckSample(now);grab_replay::TraceSelection trace(row);grab_replay::Cast next{};
            const bool ok=grab_replay::capture(b.scope,room_.link.host,body_.entry,body_.id,body_.generation,next);
            ObserveChoice(now,ok,next,row.gate);
        }
        if(visual_.Active()||Watching(now)){
            const bool waiting=visual_.Active()&&visual_.cast.struggle;
            if(waiting&&interrupt!=grab_replay::End::None){EndVisual(now,interrupt);return {};}
            auto check=CheckSample(now);
            if(waiting){
                const grab_replay::Request current{visual_.Packet(now),visual_.cast,room_.generation,binding_,now,true};
                if(proof.request.received!=now||!current.Same(proof.request)||!visual_.cast.SamePair(proof.request.cast)){
                    EndVisual(now,grab_replay::End::Replaced,"owner check missing or changed");return {};
                }
                if(proof.refusal){
                    EndVisual(now,proof.reason,proof.refusal,&check);return {};
                }
            }
            const bool bound=[&]{
                if(!waiting)return PresentationBound(now);
                grab_replay::TraceSelection trace(check);
                if(!body_)return injuries::Check(false,"physical patient missing");
                if(!canPresent)return injuries::Check(false,"presentation callback missing");
                check.gate="patient binding lost";
                return PresentationBound(now);
            }();
            if(bound){
                if(visual_.Active()&&visual_.cast.struggle){
                    check.gate="capture unavailable";
                    // Only the patient's VM can observe the next stock selection.
                    // AdvanceVisual, rebind and accepted help already retire this window.
                    const auto& prior=visual_.cast;
                    grab_replay::Cast next{};
                    checkedPose_=false;
                    grab_replay::TraceSelection trace(check,bite_.Active()?&prior:nullptr);
                    const bool selected=grab_replay::capture&&
                        grab_replay::capture(room_.generation,room_.link.host,body_.entry,body_.id,body_.generation,next);
                    ObserveChoice(now,selected,next,check.gate);
                    if(bite_.Active()&&!selected&&std::string_view(check.gate)=="missing controller"){
                        checkedPose_=true;
                        stockCheck_=grab_replay::RecordCheck({check,0,"bounded gap",check.gate});
                        return {};
                    }
                    // Preserve only the existing window. A later complete sample must prove every binding.
                    if(next.rosterBusy&&next.playerSlot==prior.playerSlot&&next.playerGeneration==prior.playerGeneration&&
                       next.enemySlot==prior.enemySlot&&next.enemyGeneration==prior.enemyGeneration&&
                       next.move.ownerEnemy==prior.move.ownerEnemy&&
                       ((next.lineage==prior.lineage&&next.move.action==prior.move.action)||
                        victim_roots::Follows(next.lineage,prior.lineage))){
                        stockCheck_=grab_replay::RecordCheck({check,0,"verified","roster busy"});
                        return {};
                    }
                    if(prior.SamePair(next)&&next.struggle&&next.move.action==prior.move.action&&next.lineage==prior.lineage){
                        if(bite_.Active()&&next!=prior){
                            EndVisual(now,grab_replay::End::Replaced,"hold generation or body changed",&check);return {};
                        }
                        checkedPose_=true;
                        stockCheck_=grab_replay::RecordCheck({check,0,"verified","same struggle"});
                        return {};
                    }
                    if(!selected||!next.move.Valid()||!prior.SamePair(next)||!victim_roots::Follows(next.lineage,prior.lineage)){
                        EndVisual(now,grab_replay::End::Replaced,grab_replay::Refusal(prior,next,selected,check.gate),&check);
                        return {};
                    }
                    // A failed prepare or first scan gives this very frame back to ordinary pose.
                    stockCheck_=grab_replay::RecordCheck({check,0,"verified","stock successor"});
                    bites_[mine_].stop=now;bites_[mine_].why="stock successor observed";
                    bite_.Close(now,"stock successor observed");
                    next.successor=true;visual_.cast=next;
                    if(bite_down::enabled){
                        if(!bite_down::Registered(next)){EndVisual(now,grab_replay::End::Replaced);return {};}
                        injuryCast_=next;
                    }
                    grab_replay::Note(now,{visual_.Packet(now),next,room_.generation,binding_,now,true},grab_replay::Event::Detected);
                }
                if(visual_.Active())return {visual_.Packet(now),visual_.cast,room_.generation,binding_,now,true,0,{},visual_.localFit};
                return {peer_.visual,{},room_.generation,binding_,peerAt_,false,peerBinding_};
            }
            reason=grab_replay::End::Disconnect;
            if(visual_.Active())EndVisual(now,reason,waiting?check.gate:nullptr,waiting?&check:nullptr);
            else{declined_={{},peer_.episode,0,0,reason};dirty_=true;}
            return {};
        }
        reason=detached_?grab_replay::End::Disconnect:visual_.end!=grab_replay::End::None?visual_.end:peer_.visual.end;
        return {};
    }
    void LocalBite(const grab_replay::Request& r,Id now,const bite_down::Frame& frame,grab_replay::End interrupt){
        Decision guard(mutex_);Advance(now);
        if(!LocalMove()||!r.local||r.binding!=binding_||r.scope!=room_.generation||
           r.cue.episode!=owner_.episode||r.cue.episode!=visual_.episode||r.cast!=visual_.cast)return;
        checkedPose_=false;
        if(interrupt!=grab_replay::End::None){EndVisual(now,interrupt);return;}
        const bool first=frame.instance&&!localClock_.prior.instance;
        if(owner_.phase!=Phase::Down||patientGesture_||!PresentationBound(now)||
           !localClock_.Continue(frame,LocalObservationAge(now,visual_.detected),grab_replay::AcquireMs,grab_replay::MaxClipMs)){
            EndVisual(now,grab_replay::End::Bound,"local finisher ended or unverified");return;
        }
        checkedPose_=true;
        if(first){
            auto check=CheckSample(now);
            check.victimMove=r.cast.victimAction;check.attackMove=r.cast.move.action;
            check.victimClip=r.cast.move.clips[0];check.enemyClip=r.cast.move.clips[1];
            stockCheck_=grab_replay::RecordCheck({check,0,"verified","local victim layer"});
        }
    }
    bool QuietBite(Id binding,Id episode,LocalBody local,const bite_down::Issuer& issuer)const{
        std::lock_guard guard(mutex_);
        return bite_down::enabled&&binding&&binding==binding_&&episode&&episode==owner_.episode&&
            owner_.phase!=Phase::Standing&&!terminal_&&!Committed()&&local&&local==body_&&issuer.Matches(injuryCast_);
    }
    // The VM consumes one complete observation, never a previous frame's
    // decision. A partial roster read can preserve setup but cannot hold pose.
    void PatientFall(View& view,Id now,LocalBody local){
        std::lock_guard guard(mutex_);
        if(!view.checkFall||!view.localDown||view.binding!=binding_||view.localEpisode!=visual_.episode||body_!=local)return;
        view.stockCheck=stockCheck_;stockCheck_=0;
        view.deferFall=checkedPose_&&visual_.Active()&&(LocalMove()||(visual_.cast.struggle&&now<visual_.Limit()))&&
            owner_.phase==Phase::Down&&!patientGesture_&&!terminal_&&!Committed()&&!detached_;
        checkedPose_=false;
    }
    bool StartVisual(const grab_replay::Request& work,Id now,unsigned length){
        Decision guard(mutex_);Advance(now);
        if(bite_down::enabled||work.cue.standing||!work.local||binding_!=work.binding||room_.generation!=work.scope||!visual_.Active()||
           visual_.cast.struggle||visual_.cast.move!=work.cue.move||
           visual_.episode!=work.cue.episode||visual_.length||length<=200||length>grab_replay::MaxClipMs||
           !PresentationBound(now))return false;
        // Both roles have started. Only this transition can extend the original
        // deadline. The visual may stop early, but never changes it again.
        stockCheck_=0;
        visual_.length=length;
        owner_.bleedEnd+=length;
        dirty_=true;return true;
    }
    grab_replay::End StopVisual(const grab_replay::Request& work,Id now,grab_replay::End why){
        using End=grab_replay::End;
        Decision guard(mutex_);
        if(why==End::None)return why;
        if(binding_!=work.binding||room_.generation!=work.scope)return End::Disconnect;
        if(work.cue.standing){
            if(work.local&&owner_.episode==work.cue.episode){
                finished_=true;
                if(why==End::Kill||why==End::Stun||why==End::Rescue||why==End::Replaced||why==End::Disconnect||
                   why==End::OtherDown||why==End::Travel)outgoing_.released=outgoing_.urgent=true;
            }
            if(!work.local&&peerBinding_==work.senderBinding&&incoming_.cue.episode==work.cue.episode)
                incoming_.released=true;
            return why;
        }
        if(work.local){
            if(visual_.episode!=work.cue.episode)return why;
            Advance(now);
            if(!visual_.Active())return visual_.end;
            if(!PresentationBound(now))why=End::Disconnect;
            EndVisual(now,why);
        }else if(peerBinding_==work.senderBinding&&peer_.visual.Active()&&peer_.episode==work.cue.episode){
            if(!Watching(now)||!PresentationBound(now))why=End::Disconnect;
            declined_={{},peer_.episode,0,0,why};dirty_=true;
        }
        return why;
    }
    template<class Verify> bool Receive(Bytes bytes,Id now,Verify&& verify){
        if(BiteMarker(bytes)){
            if(bytes.size()!=BiteMessage::Size||!verify(bytes.first(bytes.size()-MacSize),bytes.last(MacSize))){
                obs::Note(obs::Bite,"NDB1 envelope refused","size",{bytes.size()});return false;
            }
            Decision guard(mutex_);
            BiteMessage m{};
            const auto result=[&](unsigned check,bool accepted){
                obs::Note(obs::Bite,"NDB1 receive","scope binding episode hit serial released check accepted",
                    {room_.generation,binding_,m.cue.episode,m.plan.hit,m.serial,m.released,check,accepted});
                return accepted;
            };
            if(!online_||!room_.Ready(now)||!grab_replay::StandingShared(room_.generation)||
               !m.Read(bytes,room_,peerBinding_,binding_,now))return result(1,false);
            // A repeat can retire the decision, never rebase its clock. The
            // ordinary down and the first animation may arrive in either order.
            if(m.cue.episode<peer_.episode||m.cue.episode<incoming_.cue.episode)return result(2,true);
            if(m.cue.episode==incoming_.cue.episode){
                if(!incoming_.SameDecision(m))return result(3,false);
                if(m.released)incoming_.released=true;
                return result(4,true);
            }
            if(m.cue.episode==peer_.episode&&(peer_.phase!=Phase::Down||peer_.reply==HelpReply::Accepted||
               (peer_.visual.episode&&peer_.visual.end!=grab_replay::End::Failed)||helpTarget_==peer_.episode))m.released=true;
            incoming_=m;return result(5,true);
        }
        const bool extra=grab_replay::enabled&&bytes.size()==WireSize+grab_replay::Extra;
        if((bytes.size()!=WireSize&&!extra)||!Marker(bytes)||!verify(bytes.first(bytes.size()-MacSize),bytes.last(MacSize)))return false;
        Packet p;if(!Decode(bytes.first(WireSize),p))return false;
        if(extra){
            if(!grab_replay::Read(bytes.subspan(Payload,grab_replay::Extra),p.visual))return false;
            if(p.phase==Phase::Down){
                if(p.visual.episode!=p.episode||(p.visual.Active()&&(p.offer||p.progressMs)))return false;
            }else if(p.phase!=Phase::Standing||p.visual.Active())return false;
        }
        return Accept(p,now);
    }
    template<class Sign,class Transmit> void Send(Id now,Sign&& sign,Transmit&& transmit){
        Packet p;BiteMessage animation;
        const bool due=NewPacket(now,p,animation);
        if(due){
            auto b=Encode(p);
            if(p.visual.episode){
                std::array<std::uint8_t,WireSize+grab_replay::Extra> extended{};
                std::copy_n(b.begin(),Payload,extended.begin());
                grab_replay::Write(std::span(extended).subspan(Payload,grab_replay::Extra),p.visual);
                const auto tag=sign(Bytes(extended).first(Payload+grab_replay::Extra));
                std::copy_n(tag.begin(),MacSize,extended.end()-MacSize);
                transmit(Bytes(extended));
            }else{
                const auto tag=sign(Bytes(b).first(Payload));
                std::copy_n(tag.begin(),MacSize,b.begin()+Payload);
                transmit(Bytes(b));
            }
        }
        if(animation.cue.episode){
            auto bytes=animation.EncodeFor(p);
            const auto tag=sign(Bytes(bytes).first(bytes.size()-MacSize));
            std::copy_n(tag.begin(),MacSize,bytes.end()-MacSize);
            transmit(Bytes(bytes));
            obs::Note(obs::Bite,"NDB1 sent","binding episode hit serial released elapsed",
                {p.binding,animation.cue.episode,animation.plan.hit,p.serial,animation.released,animation.cue.elapsed});
        }
        if(due&&p.vote==Vote::Receipt){
            std::lock_guard guard(mutex_);
            if(binding_==p.binding&&vote_==Vote::Receipt&&!receiptSent_)receiptSent_=now;
        }
    }
};
inline Channel channel;
}
