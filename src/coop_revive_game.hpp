#pragma once
#include "coop_revive_health.hpp"
#include "exit_observations.hpp"
#include "rescue_trace.hpp"
#include "victim_camera.hpp"
#include "coop_revive_outcome_native.hpp"
#include "coop_revive_target.hpp"
#include "coop_revive_play.hpp"
#include "downed_watch.hpp"
#include "posture_trace_native.hpp"
#include "game_input.hpp"
#include "victim_camera_view.hpp"

namespace standalone::coop_revive_game {
inline void ObserveSeats(const coop_revive::View& state,const coop_revive_health::Pair& p){
    if(!rescue_trace::enabled&&!rescue_trace::watchStanding)return;
    for(unsigned i=0;i<2;++i){
        const std::uint64_t episode=i?(state.remoteDown?state.remoteEpisode:0):(state.localDown?state.localEpisode:0);
        const auto& seat=i?p.partner:p.physical;
        rescue_trace::Life life{};
        if(episode&&seat.body&&state.binding==p.binding)
            life={seat.body,seat.actor.handle.slot,seat.actor.id,episode,p.version,seat.actor.handle.generation};
        rescue_trace::watch[i].store(life);
    }
}
inline bool available{};
struct HelperInput {
    std::uint64_t binding{},episode{},attempt{};
    std::string_view source{};
    bool gotPress{},press{},gotHold{},hold{},keyboard{},pad{},held{},latched{},pending{},accepted{},offer{},drawn{};
    int rangeBand{};
    std::string_view unavailable{};
    bool patient{},signedOffer{},verifiedPatient{};
    std::string_view healthRefusal{},patientRefusal{};
    bool operator==(const HelperInput&)const=default;
};
inline interaction_history::History<HelperInput,float> helperInputs,patientOffers;
inline void RecordInput(std::uint64_t now,const coop_revive_play::Seats& s,const coop_revive::View& v,
                        std::uint64_t episode,bool drawn,bool patient=false,const char* healthRefusal=nullptr,const char* patientRefusal=nullptr){
    const int band=!std::isfinite(s.metres)||s.metres<0?-1:s.metres<=coop_revive::StartMetres?0:s.metres<=coop_revive::KeepMetres?1:2;
    auto& history=patient?patientOffers:helperInputs;
    history.Observe(now,{v.binding,episode,v.rescueAttempt,s.inputSource,s.gotPress,s.mappedPress,s.gotHold,
        s.mappedHold,s.keyLatch,s.padLatch,s.interactHeld,v.retryPending,v.awaitingReply,v.helping,v.canOffer,drawn,band,
        v.pairUnavailable?v.pairUnavailable:"",patient,patient?v.patientOffer:v.peerOffer,
        v.verifiedPatientReady,healthRefusal?healthRefusal:"",patientRefusal?patientRefusal:""},s.metres);
}
inline void WriteInputs(std::ostream& out,decltype(helperInputs)& history){
    history.Write(out,[](auto& o,const HelperInput& s,float metres){
        o<<",\"binding\":"<<s.binding<<",\"episode\":"<<s.episode<<",\"acceptedAttempt\":"<<s.attempt
         <<",\"patient\":"<<s.patient<<",\"patientOffer\":"<<s.signedOffer<<",\"pairUnavailable\":\""<<s.unavailable<<"\""
         <<",\"verifiedPatientReady\":"<<s.verifiedPatient<<",\"healthBindingRefusal\":\""<<s.healthRefusal<<'\"'
         <<",\"patientVerificationRefusal\":\""<<s.patientRefusal<<'\"'
         <<",\"source\":\""<<s.source<<"\",\"readPress\":"<<s.gotPress<<",\"press\":"<<s.press
         <<",\"readHold\":"<<s.gotHold<<",\"hold\":"<<s.hold<<",\"keyLatched\":"<<s.keyboard
         <<",\"padLatched\":"<<s.pad<<",\"effectiveHeld\":"<<s.held<<",\"retryPending\":"<<s.latched
         <<",\"pendingHint\":"<<s.pending<<",\"accepted\":"<<s.accepted<<",\"offerHint\":"<<s.offer
         <<",\"widgetSubmitted\":"<<s.drawn<<",\"firstMetres\":";
        if(std::isfinite(metres)&&metres>=0)o<<metres;else o<<"null";
    });
}

// Reads only. The stock command query runs in the same owner context as the
// rescue button sample.
inline void WatchDown(void* vm,const coop_revive_play::Seats& s,const coop_revive::View& v,bool presenting,std::uint64_t now){
    namespace dw=downed_watch;namespace play=coop_revive_play;namespace mem=native_join::native;
    if(!dw::journal.Due(now,v.localDown,v.localEpisode,v.binding))return;
    const auto error=GetLastError();
    dw::Row r{};r.tick=now;r.down=v.localDown;r.helped=v.beingHelped;r.restoring=v.restorePending;
    r.check=v.stockCheck;r.defer=v.deferFall;r.presenting=presenting;
    constexpr std::uint64_t camera=play::Sid("camera"),move=play::Sid("move");
    const auto read=[](std::uintptr_t at,auto& value){return mem::Read(at,value);};
    r.limits=dw::ReadLimits(mem::game,camera,move,read);
    if(s.Current(0)){
        std::copy_n(s.root[0].v.begin(),3,r.body.begin());
        play::OnOwner(s,[&]{
            // Inside the owner context: this callback can belong to the partner.
            if(const auto stance=play::Stance(vm))r.posture=int(*stance);
            std::uint64_t out{};
            if(play::input::Invoke(play::input::Command,vm,&camera,out))r.camera=out!=0;
            if(play::input::Invoke(play::input::Command,vm,&move,out))r.move=out!=0;
            // Why the game would refuse a key press to stand.
            std::uintptr_t controller{};
            if(s.object[0]&&mem::Read(s.object[0]+posture_trace::Controller,controller)){
                r.stance=posture_trace::ReadState(controller,read);
                const auto a=posture_trace::native::Ask(s.object[0],r.stance.prone);
                r.mayStand={a.player,a.room,a.height};
            }
            return true;
        });
        const auto manager=victim_camera::Viewport(s.object[0]).manager;
        coop_death::Shot shot{};
        if(manager&&mem::Read(manager+0x130,shot.camera.position)&&mem::Read(manager+0x140,shot.camera.rotation)&&
           player_math::Unit(shot.camera.rotation)){
            const auto f=player_math::Rotate(shot.camera.rotation,{0,0,1,0});
            std::copy_n(shot.camera.position.begin(),3,r.view.begin());std::copy_n(f.begin(),3,r.forward.begin());r.viewRead=true;
        }
    }
    // Movement keys and the pointer, only while this game is the front window.
    DWORD front{};GetWindowThreadProcessId(GetForegroundWindow(),&front);
    if(r.focused=front==GetCurrentProcessId();r.focused){
        constexpr int keys[]{'W','A','S','D'};
        for(unsigned i=0;i<4;++i)if(GetAsyncKeyState(keys[i])&0x8000)r.keys|=1u<<i;
        POINT p{};if(GetCursorPos(&p)){r.mouseX=p.x;r.mouseY=p.y;}
    }
    const auto moved=game_input::Take(game_input::downed);
    r.gameX=moved.x;r.gameY=moved.y;r.gameMoves=moved.moves;
    r.gameKeys=game_input::held;r.gamePackets=game_input::keyPackets.exchange(0);
    dw::journal.Put(r);
    SetLastError(error);
}
// Invoked on the serialized retail VM frame. Network packets never carry a
// local actor handle, and only this PC can restore or kill its physical player.
inline void Script(void* vm,std::uint64_t now,bool held){
    if(!available||!vm){coop_revive_target::Clear();return;}
    auto prior=coop_revive::channel.Inspect(now);
    if(auto* local=exit_observations::live.load())local->Down(prior.localDown,GetTickCount64());
    const auto stop=[&](grab_replay::End why){if(grab_replay::service)grab_replay::service(vm,why);};
    if((grab_replay::presenting||grab_replay::cleaning)&&!prior.localDown&&!prior.remoteDown)stop(grab_replay::End::Disconnect);
    if(prior.terminal||coop_death::channel.Active()!=coop_death::Mode::Idle){
        ObserveSeats(prior,{});
        coop_revive_target::Clear();
        stop(grab_replay::End::OtherDown);
        if(prior.terminal&&coop_death::channel.Active()==coop_death::Mode::Idle)
            coop_revive_play::Present(vm,{}, {},now);
        if(prior.terminal&&!coop_death::From(prior).Valid())coop_revive_health::ReleaseTerminal(now,vm);
        coop_death_native::Tick(vm,prior,now);
        if(prior.terminal||coop_death::channel.Active()!=coop_death::Mode::Idle)return;
    }
    // The debit/kill hooks catch a lethal hit synchronously. A standing pair
    // only needs its capability refreshed; down, rescue and get-up use each frame.
    static std::uint64_t nextPairSample{},lastActive{};
    const bool busy=prior.localDown||prior.remoteDown||prior.helping||prior.terminal;
    if(busy)lastActive=now;
    if(!busy&&prior.armed&&grab_replay::prime&&!held&&!actors::departing&&enemies::worldActive&&
       grab_replay::StandingShared(enemies::scopeVersion.load())&&!native_join::native::Paused()&&
       native_join::native::CurrentScene()==native_join::Scene::Encounter)grab_replay::prime(vm,now);
    if(!busy&&(!lastActive||now-lastActive>1800)&&!held){
        if(now<nextPairSample)return;
        nextPairSample=now+80;
    }
    const bool current=enemies::worldActive||prior.localDown||prior.terminal;
    const bool paused=current&&!held&&!actors::departing&&native_join::native::Paused();
    const char* unavailable=!current?"world inactive":held?"session held":actors::departing?"departing":
        paused?"pause or pause unreadable":
        native_join::native::CurrentScene()!=native_join::Scene::Encounter?"outside encounter":nullptr;
    auto skipped=[&](const char* reason){
        if(!prior.remoteDown&&!prior.localDown)return;
        coop_revive_play::Seats missing;missing.inputSource=reason;
        RecordInput(now,missing,prior,prior.localDown?prior.localEpisode:prior.remoteEpisode,false,prior.localDown);
    };
    if(unavailable){
        using End=grab_replay::End;
        stop(!current?End::Inactive:held?End::Held:actors::departing?End::Travel:
            paused?End::Paused:End::Scene);
        skipped(unavailable);
        coop_revive::channel.SetCapable(false);
        coop_revive_target::Clear();
        if(!prior.localDown&&!prior.terminal)coop_revive_health::Reset();
        coop_revive_play::Present(vm,{}, {},now);
        return;
    }
    const auto place=actors::CurrentPlace(native_join::Scene::Encounter);
    const auto bindRefusal=coop_revive_health::BindRefusal(now);
    const auto saved=coop_revive_health::Snapshot();
    const bool retained=(prior.localDown||prior.terminal)&&prior.binding&&prior.binding==saved.binding&&
        place.node&&place.node==saved.place.node&&place.sub&&place.sub==saved.place.sub&&
        coop_revive_health::Current(saved,saved.physical,true);
    const auto run=place.start?place.start:retained?saved.place.start:0u;
    if(!place.node||!place.sub||!run){
        stop(grab_replay::End::Scene);
        skipped("encounter identity missing");
        coop_revive_target::Clear();
        coop_revive::channel.SetCapable(false);
        coop_revive_play::Present(vm,{}, {},now);
        return;
    }
    const auto seats=coop_revive_play::Sample(vm,run,now,prior.remoteDown||prior.helping);
    // Starting a new injury needs both health bindings. The current patient
    // owns its existing injury and can independently prove it can restore.
    coop_revive_health::Health hp{};
    const auto verificationRefusal=[&]()->const char*{
        if(!retained)return "original patient binding or location no longer current";
        if(prior.terminal||prior.detached||saved.detached)return "patient terminal or detached";
        if(!coop_revive_health::installed||!coop_revive_health::stockSet)return "owner restore unavailable";
        if(!enemies::CurrentLink().Fresh(now))return "patient link stale";
        if(!seats.Current(0))return "physical performer unavailable";
        if(!seats.Current(1))return "partner performer unavailable";
        if(seats.object[0]!=saved.physical.body||seats.object[0]==seats.object[1])return "patient body differs";
        if(seats.player[0]!=saved.physical.actor)return "patient performer differs";
        return coop_revive_health::LivingPatientRefusal(saved,hp);
    };
    const bool checkingPatient=bindRefusal&&prior.localDown;
    const char* patientRefusal=checkingPatient?verificationRefusal():nullptr;
    coop_revive::channel.SetCapable(!bindRefusal,bindRefusal,checkingPatient&&!patientRefusal?&prior:nullptr);
    const auto facing=seats.interactHeld&&prior.remoteDown&&!prior.helping&&!prior.awaitingReply&&!prior.releaseToRetry?
        coop_revive_play::HelperFacing(vm,seats):std::uint16_t{};
    auto state=coop_revive::channel.Tick(now,seats.metres,seats.interactHeld,facing?facing:revive_tracks::UnknownHelper);
    if(state.restorePending&&coop_revive_health::RestoreOwner(now))state=coop_revive::channel.Inspect(now);
    if(auto* local=exit_observations::live.load())local->Down(state.localDown,GetTickCount64());
    ObserveSeats(state,saved);
    coop_revive_target::Publish(saved,state,now);
    const auto previousGlyphs=coop_revive_interact::glyphFrames.load(std::memory_order_relaxed);
    bool presenting=false;
    if(grab_replay::service&&(state.localDown||state.remoteDown||grab_replay::presenting)){
        const bool ran=coop_revive_play::OnOwner(seats,[&]{
            presenting=grab_replay::service(vm,grab_replay::End::None);
            if(presenting&&state.localDown)
                coop_revive_play::Control(vm,coop_revive_play::retail::Commands,{coop_revive_play::Sid("camera")});
            return true;
        });
        if(!ran)stop(state.checkFall?grab_replay::End::Owner:grab_replay::End::Replaced);
        if(state.checkFall&&!presenting){
            const auto& who=seats.player[0];
            coop_revive::channel.PatientFall(state,now,{who.handle.slot,who.id,who.handle.generation});
        }
    }
    // Draw the same ring and input hint even when playback owns the pose.
    state.bitePose=presenting&&grab_replay::occupied.cue.standing;
    if(presenting&&!state.bitePose){
        coop_revive_ring::Clear(vm);coop_revive_interact::Clear();
    }else coop_revive_play::Present(vm,seats,state,now);
    if((state.localDown||prior.localDown)&&saved.binding==state.binding&&
       saved.physical.body&&saved.physical.body==seats.object[0]&&saved.physical.actor==seats.player[0]){
        const auto& who=saved.physical.actor;
        victim_camera::Patient(now,{who.id,who.handle.slot,who.handle.generation},state.binding,
            state.localDown?state.localEpisode:prior.localEpisode,state.localDown,presenting);
    }
    WatchDown(vm,seats,state,presenting,now);
    if(state.localDown)RecordInput(now,seats,state,state.localEpisode,false,true,bindRefusal,patientRefusal);
    else if(prior.remoteDown||state.remoteDown)
        RecordInput(now,seats,state,state.remoteDown?state.remoteEpisode:prior.remoteEpisode,
                    coop_revive_interact::glyphFrames.load(std::memory_order_relaxed)!=previousGlyphs);
    if(state.terminal){
        coop_revive_play::Present(vm,{}, {},now);
        if(!coop_death::From(state).Valid())coop_revive_health::ReleaseTerminal(now,vm);
        coop_death_native::Tick(vm,state,now);
    }
}

inline std::string Status(std::uint64_t now){
    const auto s=coop_revive::channel.Inspect(now);
    std::ostringstream o;o<<std::boolalpha<<"{\"available\":"<<available<<",\"paired\":"<<s.negotiated
        <<",\"armed\":"<<s.armed<<",\"localDown\":"<<s.localDown<<",\"partnerDown\":"<<s.remoteDown
        <<",\"localEpisode\":"<<s.localEpisode<<",\"partnerEpisode\":"<<s.remoteEpisode
        <<",\"lastLocalRescue\":"<<s.localRescuedEpisode<<",\"lastPartnerRescue\":"<<s.remoteRescuedEpisode
        <<",\"holdMs\":"<<s.progressMs<<",\"bleedRemainingMs\":"<<s.bleedRemainingMs
        <<",\"terminal\":"<<s.terminal<<",\"health\":"<<coop_revive_health::Status()
        <<",\"deathPresentation\":"<<coop_death_native::Status()<<",\"revivePresentation\":"<<coop_revive_play::performers::Status()
        <<",\"reviveAttempts\":"<<coop_revive::channel.AttemptsJson()<<",\"reviveInteract\":"<<coop_revive_interact::Stats()
        <<",\"helperInputs\":";WriteInputs(o,helperInputs);
    if(rescue_trace::enabled)o<<",\"rescueEvidence\":"<<rescue_trace::Status();
    if(grab_replay::enabled||bite_down::enabled){
        o<<",\"finisherPresentation\":"<<grab_replay::Status()<<",\"stockChecks\":";
        grab_replay::stockChecks.Json(o);o<<",\"biteChoices\":";coop_revive::channel.BitesJson(o);
    }
    o<<",\"patientOffers\":";WriteInputs(o,patientOffers);o<<",\"enemyTargeting\":"<<coop_revive_target::Json()<<",\"outcomes\":"<<coop_revive_outcome::Json()<<'}';return o.str();
}
}
