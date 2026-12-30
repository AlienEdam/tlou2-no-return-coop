#include "combat_observation.hpp"
#include "pin_match.hpp"
#include "audio_wire.hpp"
#include "spore_cloud.hpp"
#include "retail_pins.hpp"
#include "audio_identity.hpp"
#include "exposure_cue.hpp"
#include "enemy_ping_voice.hpp"
#include "voice_rows_native.hpp"
#include "combat_voice_queue.hpp"
#include "ground_evidence.hpp"
#include "stock_audio.hpp"
#include "melee_audio.hpp"
#include "player_shot_events.hpp"
#include "audio_hideout.hpp"
#include "audio_gait.hpp"
#include "ground_motion.hpp"
#include "player_gait_rest.hpp"
#include "coop_revive_track_render.hpp"
#include "player_shot_muzzle.hpp"
#include "player_shot_sound.hpp"
#include "player_shot_visual.hpp"
#include "player_throw_impact.hpp"
#include "player_fire_twelve_weeks.hpp"
#include "player_fire_flame.hpp"
#include "player_shot_surface.hpp"
#include "lib/method6/enemy/player_feedback_pins.hpp"
#include "lib/method6/enemy/feedback_routes.hpp"
#include "lib/method6/enemy/runner_combat.hpp"
#include "lib/enemy/pose_wire.hpp"
#include <windows.h>
#include "third_party/minhook/include/MinHook.h"
#include <atomic>
#include <cstring>
#include <mutex>
#include <intrin.h>

namespace standalone::r15_audio {
namespace {
using namespace wire;
using Ptr=std::uintptr_t;
using Spawn=void*(__fastcall*)(void*,void*);
using Voice=bool(__fastcall*)(void*,const void*);
using Attached=unsigned(__fastcall*)(Id,void*,Id,unsigned,const void*,void*,Id);
using Getter=void*(__fastcall*)(void*);
Ptr base{};
Spawn spawn{};
Voice voice{};
Attached attached{};
std::atomic<bool> installed{},active{};
thread_local bool replaying{},insideVoice{};
thread_local Ptr contactVictim{};
thread_local Id flinchSerial{};
using identity::Body;
using identity::BodyOf;
using identity::Handle;
using identity::Read;
using identity::Resolve;
using r20_melee_audio::SoundState;
struct SoundToken {
    Ptr entry{};unsigned generation{};
    std::int64_t State()const{
        Ptr process{},back{};unsigned gen{};std::int64_t state{};
        if(!entry||!generation||!Read(entry+8,process)||!Read(process+0x80,back)||back!=entry||
           !Read(process+0x94,gen)||gen!=generation||!Read(process+0x668,state))return -1;
        return state;
    }
};
struct SoundProbe {
    Id cue{};
    SoundToken token{};
    std::int64_t state{-1};
    Body bound{};Id joint{};unsigned nativeSite{};
    bool created{};
    void Observed(Ptr process){
        created=created||process!=0;
        if(!process||!Read(process+0x668,state))return;
        SoundToken candidate{};
        if(Read(process+0x80,candidate.entry)&&Read(process+0x94,candidate.generation)&&candidate.State()>=0)token=candidate;
    }
};
thread_local SoundProbe* probe{};
// The stock attachment can synchronously create several processes. Never
// guess a joint from a cue catalogue or carry it to a different fiber.
struct Attachment {
    Id call{},cue{},joint{},bound{},owner{},packet{},token{};
    unsigned mode{};
};
inline enemy_wound_fiber::Slot<Attachment> attachment;
struct AttachScope {
    Attachment row;
    Attachment* prior{};
    explicit AttachScope(Attachment a):row(a){
        if(row.call)prior=attachment.Set(&row);
    }
    ~AttachScope(){if(row.call)attachment.Set(prior);}
};
struct SpawnEvidence {
    Id call{},cue{},joint{},victim{},generation{},packet{},stockAt{};
    Body bound{},owner{};
    unsigned mode{},known{};
    std::int64_t state{-1};
    bool attempted{},replay{};
};

std::atomic<Id> lastReplayedSound{};
struct Session{
    nr_enemy::Link link{};
    player_shots::HideoutGroundScope hub{};
    Body mine{},peer{};
    std::array<Id,2> gaitBodies{};
    Id version{},boundAt{},bodyAt{};
    bool BodiesReady(Id now)const{return mine&&peer&&mine!=peer&&now>=bodyAt&&now-bodyAt<=500;}
    bool Ready(Id now)const{return !hub.InHub()&&link.Fresh(now)&&BodiesReady(now);}
    bool AudioReady(Id now)const{return hub.InHub()?hub.Ready(now)&&LocalObservationAge(now,bodyAt)<=500&&hub.bodies.local==mine&&hub.bodies.remote==peer:Ready(now);}
};
std::mutex mutex;
Session session{};
using VoiceResult=combat_voice::Result;
combat_voice::History voiceHistory;
thread_local Id submittingVoice{};
bool SubmitCombatVoice(Ptr component,const void* request,Id ticket){
    const auto previous=submittingVoice;
    submittingVoice=ticket;
    __try{return voice(reinterpret_cast<void*>(component),request);}
    __finally{submittingVoice=previous;}
}
bool optionalVoiceOutput{};
int QueueDepth(){
    int depth{};
    return (optionalVoiceOutput||voice_rows::verified.load()==base)&&base&&
        Read(base+ping_voice::MarkQueueCountRva,depth)&&depth>=0&&depth<=96?depth:-1;
}
struct Out {Event e{};Id serial{},born{},last{};unsigned count{};};
enum class Wait { None, Body, Sound, Replay };
struct Incoming {Event e{};Id born{},ready{},version{},last{},token{};SoundToken pending{};unsigned attempts{};Wait wait{};Id signedSerial{},submitted{};bool nativeMatched{};
    Id voiceTicket{};
    combat_voice::Key resolvedVoice{};
    bool voiceStarted{};
    combat_voice::Occurrence VoiceId()const{
        // Local victim playback has its own sender and inbox sequence.
        return signedSerial?combat_voice::Occurrence{session.peer,signedSerial}:
                            combat_voice::Occurrence{session.mine,token};
    }
};
struct Seen {Body body{};Event e{};Id at{};bool remote{},usedForContact{};SoundToken sound{};Id stockSerial{};SoundState state{SoundState::Ready};Id claimedBy{};bool covered{};Id sourceAt{},signedSerial{};};
struct Debit {Body body{};Event hit{},reaction{};Id at{},stockSerial{};bool localPlayback{},checked{},pairedFallbackImpact{};unsigned heardAtCheck{};Id wound{};};
struct Effort {Id move{},began{},lastSent{},pendingCue{},pendingAt{};std::uint8_t mode{};bool sent{},beforeSwing{};};
std::array<Out,128> outgoing{};
std::array<Incoming,128> incoming{};
std::atomic<unsigned> hubIncoming{};
bool peerGroundMaterial{};
Id lastMaterialOffer{};
player_gait::RemoteRest peerGait;
Id gaitSequence{},gaitSentAt{},gaitMovingAt{};bool sentRest{};
std::atomic<Id> ownerRestContacts{},peerRestContacts{};
player_gait::Body GaitBody(Body body){return {Resolve(body),body.entry,body.generation};}
player_gait::OwnerRest::State PhysicalGaitState(Body body,Id now){
    const auto who=GaitBody(body);
    if(!revive_tracks::drawing.AllowsOrdinary(0,who.actor,who.generation,now))return player_gait::OwnerRest::State::Unknown;
    return player_gait::ownerRest.Current(who,now);
}
// Mirror only the slot index of a completed Noted operation. Never consumed
// by matching. A zero call means the original process was not observed.
std::array<Id,128> heardSource{};
std::array<Seen,128> heard{};
std::array<Debit,24> debits{};
Effort effort{};
r20_melee_audio::PairedEffort pairedEffort{};
wire::PainGate painGate{};
Window window{};
Id lastSerial{},incomingToken{};
unsigned heardCursor{};
struct Counts {
    std::atomic<Id> voicesSubmitted{},voicesUncertain{},voicesRejected{};
    std::atomic<Id> spatial{},groundCaptured{},groundPlayed{},lastGround{},lastGroundPlayed{},efforts{},contacts{},received{},spatialHeard{},voicesHeard{},impactsHeard{},duplicates{},
                    refused{},expired{},recovered{},lastSpatial{},lastHeard{},lastDebit{},boundFlinchLayers{},unmatchedStockLayers{};
} counts;
struct Layer {
    std::atomic<Id> queued{},stockCue{},fallbackCue{},lastCue{},received{},local{},covered{},played{},expired{},retired{},missingBody{},soundPending{},refused{};
};
std::array<Layer,3> layers;
Layer* LayerFor(Kind k){
    if(k==Kind::Effort)return &layers[0];
    if(k==Kind::Impact)return &layers[1];
    return k==Kind::EnemyVoice?&layers[2]:nullptr;
}
void Source(Kind kind,Id cue,bool stock){
    if(auto* layer=LayerFor(kind)){
        if(stock)++layer->stockCue;else ++layer->fallbackCue;
        layer->lastCue=cue;
    }
}
bool Recent(Id at,Id now,Id limit){return at&&now>=at&&now-at<=limit;}
namespace groundLog=r15_ground_evidence;
bool Ground(const Event& e){return e.kind==Kind::Spatial&&ground::Cue(e.cue);}
// The packet age and the local receipt tick are in the same millisecond units.
// The estimated origin includes unmeasured in-flight latency. An old delivery
// cannot consume a newly planted foot outside this existing match window.
constexpr Id GroundWindow=165;
Id GroundDistance(Id a,Id b){return a>b?a-b:b-a;}
Id GroundRank(Id tick,Id origin,Id now){
    if(!tick||!origin||tick>now)return UINT64_MAX;
    const Id d=GroundDistance(tick,origin);
    return d<=GroundWindow?d:UINT64_MAX;
}
bool SameLive(const Session& s,Id now){return s.version==session.version&&session.Ready(now);}
bool SameAudio(const Session& s,Id now){return s.version==session.version&&session.AudioReady(now);}
Session Snapshot(){std::lock_guard guard(mutex);return session;}
void ClearBodyEvents(){
    groundLog::journal.Unbind();
    for(const auto& q:incoming)if(q.version)if(auto* layer=LayerFor(q.e.kind))++layer->retired;
    voiceHistory.Clear();
    outgoing={};incoming={};hubIncoming=0;peerGroundMaterial=false;lastMaterialOffer=0;peerGait={};gaitSentAt=gaitMovingAt=0;sentRest=false;heard={};debits={};effort={};pairedEffort={};painGate={};++session.version;
}
void ObserveAudio(const char* stage,const Event& e,Id serial,Id now,Id reason,Body who,Id token,Id extra);
bool Queue(const Event& e,Id when){
    if(!session.AudioReady(when)||lastSerial==UINT64_MAX||
       !(session.hub.InHub()?hideout::Valid(e):wire::Valid({e,session.link,lastSerial+1,0}))){
        ObserveAudio("queue refused",e,0,when,1,{},0,0);return false;
    }
    for(auto& slot:outgoing)if(!slot.serial||!Recent(slot.born,when,wire::Life)){
        slot={e,++lastSerial,when};if(auto* layer=LayerFor(e.kind))++layer->queued;
        if(!Ground(e))history_log::Keep(history_log::Action,"packet out",
            "hostBoot guestBoot run encounter host packet kind cue spawner ordinal",
            {session.link.hostBoot,session.link.joinBoot,session.link.run,session.link.encounter,session.link.host,
             lastSerial,e.kind,e.cue,e.spawner,e.ordinal});
        ObserveAudio("queued",e,lastSerial,when,0,{},0,0);return true;
    }
    ObserveAudio("queue refused",e,0,when,2,{},0,0);
    ++counts.refused;return false;
}
void ObserveAudio(const char* stage,const Event& e,Id serial,Id now,Id reason=0,Body who={},Id token=0,Id extra=0){
    if(!Ground(e))obs::Note(obs::Contact,stage,"packet now kind cue joint mode spawner ordinal reason actor generation slotTag token extra",
        {serial,now,e.kind,e.cue,e.joint,e.mode,e.spawner,e.ordinal,reason,who.id,who.generation,obs::Tag(who.entry),token,extra});
}
void RemoveIncoming(Incoming& q){if(q.version&&session.hub.InHub())--hubIncoming;q={};}
void Expire(Incoming& q,Id now){
    ObserveAudio("expired",q.e,q.signedSerial,now,Id(q.wait),{},q.token,q.attempts);
    if(Ground(q.e))groundLog::journal.Add(groundLog::Route::Expired,session.peer,now,q.e.cue,q.e.joint,q.signedSerial,q.born,0,q.e.mode);
    if(auto* layer=LayerFor(q.e.kind)){
        ++layer->expired;
        if(q.wait==Wait::Body)++layer->missingBody;
        else if(q.wait==Wait::Sound)++layer->soundPending;
        else if(q.wait==Wait::Replay)++layer->refused;
    }
    RemoveIncoming(q);++counts.expired;
}
bool In(const Event& e,Id born,Id ready,Id serial=0){
    for(auto& slot:incoming)if(!slot.version||!Recent(slot.born,ready,wire::Life)){
        if(slot.version)Expire(slot,ready);
        slot={e,born,ready,session.version,0,++incomingToken};slot.signedSerial=serial;
        if(session.hub.InHub())++hubIncoming;return true;
    }
    ++counts.refused;return false;
}
bool Matches(const Seen& seen,const Body& body,const Event& e){
    if(seen.body!=body||seen.e.kind!=e.kind)return false;
    // One actor can put down the same foot twice. Each stock event can cover only one network event.
    if(e.kind==Kind::Spatial)return seen.e.cue==e.cue&&seen.e.mode==e.mode&&seen.e.joint==e.joint;
    return true; // r97 identifies the effort, impact and victim voice layers separately.
}
SoundState Cover(Body body,const Event& e,Id now,bool remote,Id token=0,Id groundOrigin=0,Id* matchedAt=nullptr){
    Seen* best=nullptr;Seen* waiting=nullptr;
    Id bestRank=UINT64_MAX,waitingRank=UINT64_MAX;
    for(auto& h:heard){
        if(!h.at||h.covered||h.remote!=remote||!Matches(h,body,e)||(h.claimedBy&&h.claimedBy!=token))continue;
        const bool claimed=token&&h.claimedBy==token;
        const auto rank=groundOrigin?GroundRank(h.at,groundOrigin,now):h.at;
        if(!claimed&&(groundOrigin?rank==UINT64_MAX:!Recent(h.at,now,e.kind==Kind::Spatial?165:160)))continue;
        if(h.state==SoundState::Pending)h.state=r20_melee_audio::Readiness(h.sound.State(),true);
        if(claimed){
            if(h.state==SoundState::Pending)return SoundState::Pending;
            if(h.state==SoundState::Ready){best=&h;bestRank=0;break;}
            h.claimedBy=0;
        }
        if(h.state==SoundState::Pending&&(!waiting||rank<waitingRank)){waiting=&h;waitingRank=rank;}
        if(h.state==SoundState::Ready&&(!best||rank<bestRank)){best=&h;bestRank=rank;}
    }
    if(groundOrigin&&waiting&&best&&waitingRank<bestRank){waiting->claimedBy=token;return SoundState::Pending;}
    if(best){
        best->covered=true;if(matchedAt)*matchedAt=best->at;++counts.duplicates;
        if(!remote&&!groundOrigin)history_log::Keep(history_log::Action,"native match",
            "token spawn actor generation cue joint mode at result processGeneration",
            {token,heardSource[best-heard.data()],body.id,body.generation,best->e.cue,best->e.joint,best->e.mode,
             best->at,best->state,best->sound.generation});
        return SoundState::Ready;
    }
    if(waiting){waiting->claimedBy=token;return SoundState::Pending;}
    return SoundState::Failed;
}
void Noted(Body body,const Event& e,Id now,bool remote,SoundToken sound={},SoundState state=SoundState::Ready,Id origin=0,Id serial=0,bool covered=false,Id original=0){
    if(body){
        const auto index=heardCursor++%heard.size();
        heard[index]={body,e,now,remote,false,sound,remote?0:flinchSerial,state,0,covered,origin,serial};
        heardSource[index]=original;
    }
}
void NativeEffort(Id cue,std::uint8_t mode,bool accepted,Id now){
    if(pairedEffort.Active(now)){
        if(!pairedEffort.sent&&Queue({Kind::Effort,mode,cue},now)){
            Source(Kind::Effort,cue,true);
            pairedEffort.sent=true;effort.pendingCue=0;effort.beforeSwing=false;++counts.efforts;
            if(!accepted)++counts.recovered;
        }
        return;
    }
    const bool swinging=effort.move&&Recent(effort.began,now,520);
    if((accepted&&!swinging)||(swinging&&!effort.sent)){
        if(Queue({Kind::Effort,mode,cue},now)){
            Source(Kind::Effort,cue,true);
            effort.sent=true;effort.lastSent=now;effort.beforeSwing=accepted&&!swinging;
            effort.pendingCue=0;++counts.efforts;if(!accepted)++counts.recovered;
        }
    }else if(!accepted&&!swinging){effort.pendingCue=cue;effort.mode=mode;effort.pendingAt=now;}
}
bool Unarmed(Id move){
    return nr_runner::FistOpener(move)||move==nr_runner::Sid("fist-dodge-back-attack-1")||move==nr_runner::Sid("fists-stun-combo-1");
}
bool Pin(const nr_r3_pin::Pin& p){
    return ::standalone::pin_match::Matches(base,{p.name,p.rva,p.bytes,p.hash});
}
#include "player_shot_capture.inl"
#include "ground_emitter.inl"
std::atomic<Id> linesSent{},linesPlayed{};
// One place for both wheels: this mod's own and the separate Emote Wheel.
void RelayLine(Body who,const voice_lines::Line& line,Id now){
    history_log::Batch publication;
    std::lock_guard guard(mutex);
    if(who&&session.mine==who&&session.AudioReady(now)&&Queue({Kind::Line,voice_lines::Mode,line.event,line.take},now))++linesSent;
}
bool __fastcall VoiceHook(void* component,const void* request){
    if(replaying||insideVoice||!active.load(std::memory_order_relaxed))return voice(component,request);
    const auto err=GetLastError();
    const auto c=reinterpret_cast<Ptr>(component),r=reinterpret_cast<Ptr>(request);
    Id cue{};std::uint8_t mode{};
    if(!c||!Read(r,cue)||!Read(r+0x55,mode)){SetLastError(err);return voice(component,request);}
    if(Id take{};Read(r+8,take)&&take)if(const auto* line=voice_lines::Spoken(cue,take)){
        const auto who=Handle(c+0x50);
        SetLastError(err);const bool accepted=voice(component,request);const auto after=GetLastError();
        RelayLine(who,*line,GetTickCount64());
        SetLastError(after);return accepted;
    }
    const auto* effortCue=nr_feedback::VoiceCue(cue);
    const bool exertion=effortCue&&!effortCue->pain;
    if(!exertion&&cue!=voice_rows::InfectedReaction&&!nr_feedback::EnemyPainCue(cue)){SetLastError(err);return voice(component,request);}
    const bool pain=effortCue&&effortCue->pain;
    const auto who=Handle(c+0x50);
    const auto s=Snapshot();const auto now=GetTickCount64();
    if(!who||!s.Ready(now)){SetLastError(err);return voice(component,request);}
    const bool mine=who==s.mine,peer=who==s.peer;
    // A player's own hurt voice travels with exertion. Only enemies use EnemyVoice.
    const bool hurt=pain&&(mine||peer);
    Event e{exertion||hurt?Kind::Effort:Kind::EnemyVoice,(std::min)(mode,std::uint8_t{2}),cue};
    const bool observe=(peer&&(exertion||hurt))||(!mine&&!peer&&!exertion);
    Id ticket{};
    if(observe){
        std::lock_guard guard(mutex);
        if(SameLive(s,now)&&voiceHistory.Begin({who,c,cue},now,ticket,{},0,true,hurt?combat_voice::History::HurtWindow:160)==VoiceResult::Covered){
            ++counts.duplicates;SetLastError(err);return false;
        }
    }
    // Never edit an engine request, including the physical player's own voice.
    const int before=ticket?QueueDepth():-1;
    const bool previous=insideVoice;insideVoice=true;
    SetLastError(err);const bool accepted=SubmitCombatVoice(c,request,ticket);const auto after=GetLastError();insideVoice=previous;
    const int depth=ticket?QueueDepth():-1;
    obs::Note(obs::Sound,"voice","actor generation cue mode accepted mine peer",{who.id,who.generation,cue,mode,accepted,mine,peer});
    if(Resolve(who)){
        history_log::Batch publication;
        std::lock_guard guard(mutex);
        if(SameLive(s,now)){
            if(mine&&exertion)NativeEffort(cue,e.mode,accepted,now);
            // Stock's ordinary return is false even when the voice is queued.
            else if(mine&&hurt){if(painGate.Pass(cue,now)&&Queue({Kind::Effort,e.mode,cue},now)){Source(Kind::Effort,cue,true);++counts.efforts;}}
            else if(ticket){
                // Stock normally uses -1. A depth increase may precede its start.
                // An unconfirmed native request can still be covered by a later start.
                voiceHistory.Finish(ticket,accepted?VoiceResult::Accepted:
                    before>=0&&depth>before?VoiceResult::Uncertain:VoiceResult::Rejected);
                if(accepted&&nr_feedback::EnemyPainCue(cue))Noted(who,e,now,false);
            }
        }
    }
    SetLastError(after);return accepted;
}
constexpr unsigned footEffectSpawnReturn=0x1c307b7;
constexpr unsigned groundAttachedSite=static_cast<unsigned>(nr_r3_pin::PlayAttached.rva);
std::atomic<bool> footEffectSpawnVerified{};
std::atomic<bool> additiveRestVerified{};
bool FootJoint(Id joint){
    return ground_mix::Foot(joint);
}
unsigned GroundRelayForNative(const Session& s,const Event& e,Id now,unsigned site=0,bool authoredOnly=false);
// A standing replica can continue to run the stock material gait emitter.
// Only verified owner samples can authorize declining its speculative foot contacts.
bool StationaryGait(Ptr actor,const Event& e,Id now,unsigned site,unsigned& existing){
    if(!actor||e.mode!=3||!FootJoint(e.joint)||!gait_cues::Cue(e.cue))return false;
    Session observed;bool ownerReported=false;
    {
        std::lock_guard guard(mutex);
        if(!session.AudioReady(now)||Resolve(session.peer)!=actor)return false;
        observed=session;ownerReported=peerGait.Current(now);
    }
    if(!ownerReported&&!ground_motion::SustainedStill(actor,now))return false;
    std::lock_guard guard(mutex);
    if(!SameAudio(observed,now)||Resolve(observed.peer)!=actor||(ownerReported&&!peerGait.Current(now))||
       !revive_tracks::drawing.AllowsOrdinary(1,actor,observed.peer.generation,now))return false;
    if(ownerReported)++peerRestContacts;
    if(Recent(lastReplayedSound.load(std::memory_order_relaxed),now,GroundWindow))
        existing=GroundRelayForNative(observed,e,now,site);
    if(!existing)groundLog::journal.Add(groundLog::Route::StationaryGaitSuppressed,observed.peer,now,e.cue,e.joint,0,now,0,e.mode,
                                        observed.peer.id,0,0,0.f,0,-1,observed.version,site);
    return true;
}
exposure_cue::Room SpotAudioRoom(Id now){
    if(!active.load(std::memory_order_acquire))return {};
    const auto s=Snapshot();
    if(!s.Ready(now)||!Resolve(s.mine)||!Resolve(s.peer))return {};
    return {s.link.hostBoot,s.link.joinBoot,s.link.run,s.link.encounter,s.link.host,
        {s.mine.id,s.mine.entry,s.mine.generation},{s.peer.id,s.peer.entry,s.peer.generation}};
}
void* SpawnDecision(void* description,void* error,Ptr caller,SpawnEvidence& record){
    const auto issue=[&]{record.attempted=true;return spawn(description,error);};
    if(caller==exposure_cue::ScriptReturn||caller==exposure_cue::PerceptionReturn){
        const auto saved=GetLastError();const auto at=reinterpret_cast<Ptr>(description);
        // Both pinned callers unconditionally construct the authored one-shot. A resolved
        // bank may store its own resource key in +0x178; the code site owns the request.
        Ptr type{};
        if(Read(at,type)&&type==base+0x2b0c8c8){
            const auto now=GetTickCount64();
            const auto mine=caller==exposure_cue::ScriptReturn?exposure_cue::Invoking():exposure_cue::Ticket{};
            const auto ticket=exposure_cue::tracker.Before(SpotAudioRoom(now),now,mine);
            SetLastError(saved);
            if(!ticket.pass)return nullptr;
            auto* result=issue();const auto after=GetLastError();
            exposure_cue::tracker.After(ticket,GetTickCount64(),result!=nullptr);
            SetLastError(after);return result;
        }
        SetLastError(saved);
    }
    if(caller==0x11a76de){
        auto* result=issue();const auto stockError=GetLastError();
        player_shot_surface::ObserveSound(caller,result);
        SetLastError(stockError);return result;
    }
    if(caller==0x3dff82){
        auto* result=issue();const auto stockError=GetLastError();
        player_throw_impact::ObserveExplosion(description,result,caller,GetTickCount64());
        SetLastError(stockError);return result;
    }
    if(replaying){
        if(!probe)return issue();
        const auto saved=GetLastError();const auto ptr=reinterpret_cast<Ptr>(description);
        Ptr vt{};Id cue{};
        unsigned mode{};Id joint{};
        const bool watched=Read(ptr,vt)&&vt==base+0x2b0c8c8&&Read(ptr+0x178,cue)&&cue==probe->cue&&
            (!probe->nativeSite||(caller==probe->nativeSite&&Handle(ptr+0x2c8)==probe->bound&&Read(ptr+0x2f0,mode)&&mode==3&&
                                  Read(ptr+0x2e8,joint)&&joint==probe->joint));
        SetLastError(saved);auto* result=issue();const auto after=GetLastError();
        if(watched&&result)probe->Observed(reinterpret_cast<Ptr>(result));
        record.cue=cue;record.mode=mode;record.joint=joint;
        if(watched){record.bound=probe->bound;record.generation=probe->token.generation;record.state=probe->state;}
        SetLastError(after);return result;
    }
    if(!insideVoice&&player_shots::channel.Enabled()){
        void* result{};
        if(PlayerSpawn(description,error,caller,result)){record.attempted=true;return result;}
    }
    if(insideVoice||!active.load(std::memory_order_relaxed))return issue();
    const auto err=GetLastError();
    const auto ptr=reinterpret_cast<Ptr>(description);
    Ptr vt{};Id cue{};
    if(!Read(ptr,vt)||vt!=base+0x2b0c8c8||!Read(ptr+0x178,cue)||!cue){SetLastError(err);return issue();}
    record.cue=cue;
    const auto s=Snapshot();const auto now=GetTickCount64();
    if(!s.AudioReady(now)||(s.hub.InHub()&&!ground::Cue(cue))){SetLastError(err);return issue();}
    const auto bound=Handle(ptr+0x2c8),owner=Handle(ptr+0x2d8);
    record.bound=bound;record.owner=owner;record.stockAt=now;
    const bool mine=(bound==s.mine||owner==s.mine),peer=(bound==s.peer||owner==s.peer);
    // An attached ground process belongs to the emitting body. A nearby third
    // actor with a player owner must keep its own footstep on this machine.
    if(bound!=s.mine&&bound!=s.peer){
        if(s.hub.InHub()&&bound){SetLastError(err);return issue();}
        if((mine||peer)&&gait_cues::Cue(cue)){
            // A retired attachment also resolves to an empty Body. Only a truly
            // empty native handle is an owner-only sound.
            Ptr slot{};unsigned generation{};
            if(bound||!Read(ptr+0x2c8,slot)||!Read(ptr+0x2d0,generation)||slot||generation){
                SetLastError(err);return issue();
            }
        }
    }
    const bool impact=nr_contact_audio::Known(cue);
    Body subject{};Event e{};
    if(impact){
        if(contactVictim)subject=BodyOf(contactVictim);
        if(!subject&&bound&&bound!=s.mine&&bound!=s.peer)subject=bound;
        if(!subject&&owner&&owner!=s.mine&&owner!=s.peer)subject=owner;
        e={Kind::Impact,0,cue};
    }else if(mine!=peer&&wire::Generic(cue)){
        subject=mine?s.mine:s.peer;e={Kind::Spatial,2,cue};
        unsigned mode{};Id joint{};
        const bool readMode=Read(ptr+0x2f0,mode);
        if(readMode&&mode==3&&Read(ptr+0x2e8,joint)&&joint){e.mode=3;e.joint=joint;}
        else if(s.hub.InHub()&&(!readMode||mode!=2))subject={};
    }
    // Both stock joint emitters clear their result on a null spawn. Returning a
    // borrowed process here would let the caller retune a genuine separate sound.
    record.mode=e.mode;record.joint=e.joint;record.known=subject?unsigned(e.kind):0;
    const bool surfaceFoot=caller==footEffectSpawnReturn&&footEffectSpawnVerified.load(std::memory_order_relaxed);
    const bool additiveFoot=caller==foot_emitter::additiveReturn&&additiveRestVerified.load(std::memory_order_relaxed);
    if((surfaceFoot||additiveFoot)&&!error&&peer&&bound==s.peer&&e.mode==3){
        Ptr ownerEntry{};unsigned ownerGeneration{},existing{};
        if(Read(ptr+0x2d8,ownerEntry)&&Read(ptr+0x2e0,ownerGeneration)&&!ownerEntry&&!ownerGeneration){
            // Require the original actor, foot joint, cue and controls. Water
            // depth affects this same process; independent splashes and landings
            // are outside the authored walking-gait catalogue.
            const auto mix=additiveFoot?foot_emitter::Capture(caller,ptr,bound,e):ground_mix::Mix{};
            if((surfaceFoot||mix.emitter==ground_mix::Emitter::Additive)&&
               StationaryGait(Resolve(bound),e,now,static_cast<unsigned>(caller),existing)){SetLastError(err);return nullptr;}
        }
    }
    if(subject&&mine&&bound==s.mine&&!owner)e.mix=foot_emitter::Capture(caller,ptr,bound,e);
    const bool quietOwner=subject&&mine&&bound==s.mine&&!owner&&e.mix.emitter!=ground_mix::Emitter::None&&
        PhysicalGaitState(bound,now)==player_gait::OwnerRest::State::Still;
    if(peer&&bound==s.peer&&!owner&&!error&&Recent(lastReplayedSound.load(),now,GroundWindow)&&
       foot_emitter::Capture(caller,ptr,bound,e).emitter!=ground_mix::Emitter::None){
        std::lock_guard guard(mutex);
        if(SameAudio(s,now)&&GroundRelayForNative(s,e,now,static_cast<unsigned>(caller),true)){
            SetLastError(err);return nullptr;
        }
    }
    SetLastError(err);auto* result=issue();const auto after=GetLastError();
    if(!s.hub.InHub()&&!Ground(e))
        obs::Note(obs::Sound,"spawn","now emitter cue bound boundGen owner ownerGen subject subjectGen mine peer kind mode joint processTag success victimTag",
            {now,caller,cue,bound.id,bound.generation,owner.id,owner.generation,subject.id,subject.generation,mine,peer,
             subject?unsigned(e.kind):0,e.mode,e.joint,obs::Tag(reinterpret_cast<Ptr>(result)),result!=nullptr,obs::Tag(contactVictim)});
    if(result&&subject&&Resolve(subject)){
        SoundProbe stock{cue};
        const bool groundCue=Ground(e);
        if(e.kind==Kind::Impact||(groundCue&&peer))stock.Observed(reinterpret_cast<Ptr>(result));
        record.state=stock.state;record.generation=stock.token.generation;
        history_log::Batch publication;
        std::lock_guard guard(mutex);
        if(SameAudio(s,now)){
            // Keep the physical player's stock sound. An idle gait loop on that body is not a remote step.
            if(quietOwner){++ownerRestContacts;}
            else if(e.kind==Kind::Spatial&&mine){if(Queue(e,now)){record.packet=lastSerial;++counts.spatial;counts.lastSpatial=e.cue;if(groundCue){
                ++counts.groundCaptured;counts.lastGround=e.cue;
                if(s.hub.InHub()&&ground_mix::Eligible(e.cue,e.joint,e.mode)){
                    if(e.mix.emitter!=ground_mix::Emitter::None)++foot_emitter::captured;
                    else ++foot_emitter::captureWithoutMix;
                }else if(e.mix.emitter!=ground_mix::Emitter::None)++foot_emitter::encounterCaptured;
                groundLog::journal.Add(groundLog::Route::Capture,subject,now,e.cue,e.joint,lastSerial,now,0,e.mode,bound.id,owner.id,0,0.f,0,-1,0,
                                       caller<=UINT32_MAX?static_cast<unsigned>(caller):0);
            }}}
            else if(e.kind==Kind::Impact)
                Noted(subject,e,now,false,stock.token,r20_melee_audio::Readiness(stock.state,stock.token.entry!=0),0,0,false,record.call);
            else if(groundCue){
                // Actor sounds use the returned process even if no live token is exposed.
                const auto state=stock.token.entry?r20_melee_audio::Readiness(stock.state,true):SoundState::Ready;
                Noted(subject,e,now,false,stock.token,state);
                groundLog::journal.Add(groundLog::Route::ReceiverNative,subject,now,e.cue,e.joint,0,now,0,e.mode,bound.id,owner.id,0,0.f,stock.token.generation,stock.state,0,
                                       caller<=UINT32_MAX?static_cast<unsigned>(caller):0);
            }
            else Noted(subject,e,now,false,{},SoundState::Ready,0,0,false,record.call);
        }
    }
    SetLastError(after);return result;
}
void* SpawnFromCaller(void* description,void* error,Ptr caller){
    SpawnEvidence record{};
    record.call=history_log::Next();record.victim=contactVictim;record.replay=replaying;
    auto* result=SpawnDecision(description,error,caller,record);
    if(record.call){
        const auto saved=GetLastError();
        const auto* a=attachment.Get();
        const bool same=a&&(!record.cue||record.cue==a->cue);
        history_log::Keep(history_log::Sound,"stock spawn",
            "call attachment emitter cue owner ownerGeneration ownerSlotTag bound boundGeneration boundSlotTag victimTag joint mode kind attempted processTag success generation state replay packet token stockAt",
            {record.call,same?a->call:0,caller,record.cue?record.cue:same?a->cue:0,
             record.owner.id,record.owner.generation,obs::Tag(record.owner.entry),record.bound.id,record.bound.generation,
             obs::Tag(record.bound.entry),obs::Tag(record.victim),same?a->joint:record.joint,same?a->mode:record.mode,
             record.known,record.attempted,obs::Tag(reinterpret_cast<Ptr>(result)),bool(result),record.generation,record.state,
             record.replay,same&&a->packet?a->packet:record.packet,same?a->token:0,record.stockAt});
        SetLastError(saved);
    }
    return result;
}
extern "C" void* CloudSpawnEntry(void*,void*);
extern "C" void* __fastcall CloudSpawnDispatch(void* description,void* error,Ptr first,Ptr second){
    const auto caller=reinterpret_cast<Ptr>(_ReturnAddress())-base;
    if((caller==retail::cloudDirectA||caller==retail::cloudDirectB||caller==retail::cloudDirectC)&&spores::allowDirect){
        const auto saved=GetLastError();
        const bool allow=spores::allowDirect(description,caller==retail::cloudDirectA?first:second);
        SetLastError(saved);
        if(!allow)return nullptr;
    }
    return SpawnFromCaller(description,error,caller);
}
unsigned GroundRelayForNative(const Session& s,const Event& e,Id now,unsigned site,bool authoredOnly){
    struct Match {Id rank{UINT64_MAX},origin{},serial{},at{};unsigned generation{};bool* covered{};} best;
    const auto consider=[&](SoundToken sound,Id at,Id origin,Id serial,bool& covered){
        if(covered||!Recent(at,now,GroundWindow))return;
        const auto rank=GroundRank(now,origin,now);
        if(rank>=best.rank||!sound.entry||sound.State()<0)return;
        best={rank,origin,serial,at,sound.generation,&covered};
    };
    for(auto& h:heard)if(h.remote&&(!authoredOnly||h.e.mix.emitter!=ground_mix::Emitter::None)&&Matches(h,s.peer,e))consider(h.sound,h.at,h.sourceAt,h.signedSerial,h.covered);
    for(auto& q:incoming)if(q.version==s.version&&q.pending.entry&&(!authoredOnly||q.e.mix.emitter!=ground_mix::Emitter::None)&&q.e.kind==e.kind&&q.e.cue==e.cue&&q.e.mode==e.mode&&q.e.joint==e.joint)
        consider(q.pending,q.submitted,q.born,q.signedSerial,q.nativeMatched);
    if(!best.covered)return 0;
    *best.covered=true;++counts.duplicates;
    groundLog::journal.Add(groundLog::Route::MatchedRelay,s.peer,now,e.cue,e.joint,best.serial,best.origin,best.at,e.mode,0,0,0,0.f,best.generation,-1,s.version,site);
    return best.generation;
}
unsigned AttachDecision(Id cue,void* bound,Id joint,unsigned mode,const void* world,void* owner,Id extra,bool& issued){
    // This wrapper returns a process generation. A matching, still-live remote process
    // satisfies the stock request without creating a second audible actor/joint cue.
    if(replaying||!active.load(std::memory_order_relaxed)||(!bound&&!owner))
        {issued=true;return attached(cue,bound,joint,mode,world,owner,extra);}
    const auto incomingError=GetLastError();const auto now=GetTickCount64();
    if(!insideVoice&&mode==3&&bound&&(!owner||owner==bound)){
        unsigned existing{};
        if(StationaryGait(reinterpret_cast<Ptr>(bound),{Kind::Spatial,3,cue,joint},now,groundAttachedSite,existing)){
            SetLastError(incomingError);return existing;
        }
    }
    if(Recent(lastReplayedSound.load(std::memory_order_relaxed),now,165)&&mode<=3){
        const auto s=Snapshot();
        const auto peer=s.AudioReady(now)&&(!s.hub.InHub()||ground::Cue(cue))?Resolve(s.peer):0;
        const bool onPartner=peer==reinterpret_cast<Ptr>(bound);
        if(peer&&(onPartner||peer==reinterpret_cast<Ptr>(owner))&&
           (!s.hub.InHub()||((!bound||onPartner)&&(mode==2||(mode==3&&joint))))&&
           (!bound||onPartner||!gait_cues::Cue(cue))){
            const bool jointBound=mode==3&&joint;
            const Event e{Kind::Spatial,static_cast<std::uint8_t>(jointBound?3:2),cue,jointBound?joint:0};
            unsigned existing{};
            {
                std::lock_guard guard(mutex);
                if(SameAudio(s,now)){
                    if(Ground(e)){
                        const auto mine=Resolve(s.mine);
                        if(mine&&mine!=reinterpret_cast<Ptr>(bound)&&mine!=reinterpret_cast<Ptr>(owner))existing=GroundRelayForNative(s,e,now,groundAttachedSite);
                    }else for(auto& h:heard){
                        if(h.remote&&Recent(h.at,now,165)&&Matches(h,s.peer,e)&&h.sound.State()>=0){
                            existing=h.sound.generation;h.at=0;++counts.duplicates;break;
                        }
                    }
                }
            }
            if(existing){SetLastError(incomingError);return existing;}
        }
    }
    SetLastError(incomingError);
    issued=true;
    const auto result=attached(cue,bound,joint,mode,world,owner,extra);
    const auto after=GetLastError();
    if(!ground::Cue(cue))obs::Note(obs::Sound,"attached","now cue boundTag ownerTag joint mode generation victimTag",
        {now,cue,obs::Tag(reinterpret_cast<Ptr>(bound)),obs::Tag(reinterpret_cast<Ptr>(owner)),joint,mode,result,obs::Tag(contactVictim)});
    SetLastError(after);return result;
}
unsigned __fastcall AttachedHook(Id cue,void* bound,Id joint,unsigned mode,const void* world,void* owner,Id extra){
    AttachScope call({history_log::Next(),cue,joint,Ptr(bound),Ptr(owner),0,0,mode});
    bool issued{};
    const auto result=AttachDecision(cue,bound,joint,mode,world,owner,extra,issued);
    const auto caller=Ptr(_ReturnAddress());
    history_log::Keep(history_log::Sound,"stock attachment",
        "call emitter cue boundTag ownerTag victimTag joint mode issued generation replay",
        {call.row.call,caller>=base&&caller-base<UINT32_MAX?caller-base:0,cue,obs::Tag(Ptr(bound)),
         obs::Tag(Ptr(owner)),obs::Tag(contactVictim),joint,mode,issued,result,replaying});
    return result;
}
#include "mark_voice_native.inl"
// A wheel line is one exact clip. The voice component must belong to its character.
// The game leaves Ellie's voice name empty, as it does for her enemy marks.
std::optional<ping_voice::Submission> LineRefusal(const Event& e,Ptr actor,Body who,Ptr component,bool remote){
    using S=ping_voice::Submission;
    const auto* line=voice_lines::Find(e.cue,e.joint);
    if(!line)return S::Take;
    int queued{};
    if(!Read(base+ping_voice::MarkQueueCountRva,queued)||!ping_voice::MarkQueueAvailable(queued))return S::Queue;
    Id type{},speaker{};
    if(!Read(actor+0x48,type)||!type||type==ping_voice::Sid("NetCharacter"))return S::ProcessType;
    if(!Read(component+0x660,speaker))return S::Character;
    if(speaker==voice_lines::Speakers[line->character])return std::nullopt;
    if(speaker||line->character||!mark_speaker::installed.load())return S::Character;
    return mark_speaker::Arm(remote,line->take,who,component,GetTickCount64())?std::nullopt:std::optional(S::AudioOwner);
}
// Reserve before crossing into stock. A busy observer or a lost callback must
// never reopen an entered call. A replaced inbox slot cannot claim a start.
VoiceResult ArmVoice(unsigned slot,Id token,Body who,Ptr component,Id cue,bool room=true,Id* ticket=nullptr){
    std::unique_lock guard(mutex,std::try_to_lock);
    if(!guard||!token||slot>=incoming.size())return VoiceResult::Waiting;
    auto& q=incoming[slot];
    if(q.token!=token||q.version!=session.version||q.voiceTicket||who==session.mine||
       !(q.e.kind==Kind::Line?session.AudioReady(q.last):session.Ready(q.last))|| // Lines are also said in the hideout.
       !Recent(q.born,q.last,wire::Life))return VoiceResult::Waiting;
    if(q.voiceStarted)return VoiceResult::Covered;
    q.resolvedVoice={who,component,cue};
    const auto* line=q.e.kind==Kind::Effort?nr_feedback::VoiceCue(q.e.cue):nullptr;
    const auto result=voiceHistory.Begin(q.resolvedVoice,q.last,q.voiceTicket,q.VoiceId(),q.ready,room,
        line&&line->pain?combat_voice::History::HurtWindow:160);
    if(ticket)*ticket=q.voiceTicket;
    return result;
}
bool InvokeVoice(Body who,const Event& e,Id markTake=0,Id markerLook=0,ping_voice::Submission* check=nullptr,
                 bool physicalEllie=false,bool remote=false,unsigned slot=0,Id token=0,VoiceResult* outcome=nullptr){
    using S=ping_voice::Submission;
    volatile bool submittedMark=false;
    if(check)*check=S::Getter;
    const auto actor=Resolve(who);if(!actor)return false;
    Ptr vt{},getter{},component{},table{},method{};
    if(!Read(actor,vt)||!Read(vt+0x648,getter)||!getter)return false;
    __try{
        if(e.kind==Kind::EnemyVoice){
            if(getter!=base+0x47f330||!Read(actor+0x22b8,component))return false;
        }else component=reinterpret_cast<Ptr>(reinterpret_cast<Getter>(getter)(reinterpret_cast<void*>(actor)));
        if(check)*check=S::Component;
        if(!component||Handle(component+0x50)!=who)return false;
        if(check)*check=S::Method;
        if(!Read(component,table)||!Read(table+0xf8,method)||
           method!=base+nr_feedback::routes::VoiceSubmit.rva||Resolve(who)!=actor)return false;
        if(markTake){
            const auto refusal=ping_voice::ExactStreamRefusal(base,actor,component,markerLook,markTake,e.cue,
                [](Ptr at,auto& value){return Read(at,value);},physicalEllie&&mark_speaker::installed.load());
            if(refusal){if(check)*check=*refusal;return false;}
            if(physicalEllie&&mark_speaker::installed.load()&&!mark_speaker::Arm(remote,markTake,who,component,GetTickCount64())){
                if(check)*check=S::AudioOwner;
                return false;
            }
        }
        if(e.kind==Kind::Line)if(const auto refusal=LineRefusal(e,actor,who,component,remote||token!=0)){if(check)*check=*refusal;return false;}
        Id event=e.cue;
        const bool infected=e.kind==Kind::EnemyVoice&&event==voice_rows::InfectedMelee;
        if(infected||(e.kind==Kind::Effort&&voice_rows::Alternative(event,e.mode)&&voice_rows::verified.load()==base)){
            Id speaker{},current{},consumer{};
            if(check)*check=S::Character;
            if(voice_rows::verified.load()!=base||!Read(component+0x660,speaker)||
               !Read(table+0x188,consumer)||consumer!=base+retail::speech::Pins[retail::speech::Vox].rva)return false;
            if(check)*check=S::Take;
            event=voice_rows::CombatEvent(speaker,event,e.mode,voice_rows::Lookup);
            if(!event||!Read(component+0x660,current)||current!=speaker||
               Handle(component+0x50)!=who||Resolve(who)!=actor)return false;
        }
        const bool line=e.kind==Kind::Line;
        alignas(16) ping_voice::Request request{event,line?e.joint:markTake};
        request.mode=line?std::uint8_t{2}:e.mode;
        if(token){
            if(!outcome)return false;
            if(check)*check=S::QueueUnavailable;
            const auto before=QueueDepth();
            const bool room=(!optionalVoiceOutput&&voice_rows::verified.load()!=base)||ping_voice::MarkQueueAvailable(before);
            if(check&&room)*check=S::AudioOwner;
            Id ticket{};
            *outcome=ArmVoice(slot,token,who,component,event,room,&ticket);
            if(*outcome!=VoiceResult::Entered)return false;
            if(check)*check=S::Queue;
            if(optionalVoiceOutput)request.priority=0;
            const bool returned=SubmitCombatVoice(component,&request,ticket);
            *outcome=combat_voice::Outcome(optionalVoiceOutput,returned,before,QueueDepth());
            return returned;
        }
        if(check&&!markTake&&!line)*check=S::Queue;
        return ping_voice::SubmitRequest(request,submittedMark,[&]{
            return voice(reinterpret_cast<void*>(component),&request);
        });
    }__except(NR_FREEZE_FILTER(151, EXCEPTION_EXECUTE_HANDLER)){
        if(outcome&&*outcome==VoiceResult::Entered)*outcome=VoiceResult::Uncertain;
        if(check)*check=S::Fault;return submittedMark;
    }
}
SoundState InvokeCue(Id cue,void* bound,Id joint,unsigned mode,const void* point,void* owner,bool general,SoundToken& sound,bool shotRequest=false){
    SoundProbe observation{cue};auto* previous=probe;probe=&observation;unsigned handle{};bool interrupted{};
    __try{
        handle=attached(cue,bound,joint,mode,point,owner,0);
    }__except(NR_FREEZE_FILTER(152, EXCEPTION_EXECUTE_HANDLER)){interrupted=true;handle=0;}
    probe=previous;
    if(handle&&observation.token.generation==handle)sound=observation.token;
    if(const auto* a=attachment.Get();a&&a->call)
        history_log::Keep(history_log::Sound,"replay attachment",
            "call packet token cue boundTag ownerTag joint mode handle processSlotTag generation state",
            {a->call,a->packet,a->token,cue,obs::Tag(Ptr(bound)),obs::Tag(Ptr(owner)),joint,mode,handle,
             obs::Tag(observation.token.entry),observation.token.generation,observation.state});
    if(!ground::Cue(cue))obs::Note(obs::Sound,"submission","cue boundTag ownerTag joint mode handle generation state",
        {cue,obs::Tag(reinterpret_cast<Ptr>(bound)),obs::Tag(reinterpret_cast<Ptr>(owner)),joint,mode,handle,observation.token.generation,observation.state});
    // General actor sounds historically accept their returned handle. Contact sounds
    // require the same direct-ready or checked-pending bank proof as the original r97.
    if(general){
        if(!handle)return SoundState::Failed;
        if(!sound.entry)return SoundState::Ready;
    }
    const auto state=r20_melee_audio::Readiness(observation.state,sound.entry!=0);
    if(shotRequest&&state==SoundState::Failed&&(interrupted||handle||observation.created))return SoundState::Pending;
    return state;
}
SoundState InvokeSound(Body who,const Event& e,bool onActor,SoundToken& sound,bool hideout){
    const auto actor=Resolve(who);if(!actor)return SoundState::Failed;
    auto* emitter=reinterpret_cast<void*>(actor);
    if(e.kind==Kind::Spatial&&e.mix.emitter!=ground_mix::Emitter::None&&foot_emitter::ready.load(std::memory_order_acquire))
        return foot_emitter::Invoke(e,emitter,sound,hideout);
    if(e.kind==Kind::Spatial)return InvokeCue(e.cue,emitter,e.joint,e.mode,nullptr,nullptr,true,sound);
    if(onActor)return InvokeCue(e.cue,emitter,0,2,nullptr,emitter,false,sound);
    nr_enemy::pose::NativePose frame{};
    frame.position={e.point[0],e.point[1],e.point[2],1.f};
    return InvokeCue(e.cue,nullptr,0,0,&frame,emitter,false,sound);
}
void Flush(Id now){
    using r18_stock_audio::Match;
    for(auto& d:debits){
        if(!d.at||now<d.at||now-d.at<80)continue;
        const Id lifetime=d.stockSerial?r18_stock_audio::FlinchMs:wire::Life;
        if(now-d.at>lifetime){
            if(d.stockSerial)counts.unmatchedStockLayers.fetch_add((d.hit.spawner?1u:0u)+(d.reaction.spawner?1u:0u),std::memory_order_relaxed);
            d={};++counts.expired;continue;
        }
        const bool waiting=r18_stock_audio::Await(d.stockSerial,d.at,now);
        if(waiting&&d.checked&&d.heardAtCheck==heardCursor)continue;
        d.checked=true;d.heardAtCheck=heardCursor;
        // The native voice and material-specific layer can spawn on either side of the debit.
        for(auto* event:{&d.hit,&d.reaction}){
            if(!event->spawner)continue;
            Seen* nearest=nullptr;Id gap{};auto best=Match::None;
            for(auto& h:heard)if(h.at&&!h.usedForContact&&!h.remote&&h.body==d.body&&h.e.kind==event->kind){
                const auto match=r18_stock_audio::MatchCue(d.stockSerial,h.stockSerial,d.at,h.at);
                if(match==Match::None)continue;
                const auto delta=h.at>d.at?h.at-d.at:d.at-h.at;
                if(match>best||(match==best&&delta<gap)){nearest=&h;gap=delta;best=match;}
            }
            if(nearest){event->cue=nearest->e.cue;event->mode=nearest->e.mode;}
            if(!nearest&&event==&d.hit&&d.pairedFallbackImpact&&now-d.at<r18_stock_audio::OrdinaryMs)continue;
            if(!event->cue&&waiting)continue;
            const bool queued=event->cue&&Queue(*event,now);
            history_log::Keep(history_log::Action,"impact search",
                "wound victim generation at flush kind spawn cue gap queued packet matched",
                {d.wound,d.body.id,d.body.generation,d.at,now,event->kind,nearest?heardSource[nearest-heard.data()]:0,
                 event->cue,gap,queued,queued?lastSerial:0,bool(nearest)});
            obs::Note(obs::Contact,"debit match","wound victim generation kind spawner ordinal debitAt flushAt matched sourceAt gap cue queued packet local",
                {d.wound,d.body.id,d.body.generation,event->kind,event->spawner,event->ordinal,d.at,now,nearest!=nullptr,
                 nearest?nearest->at:0,gap,event->cue,queued,queued?lastSerial:0,d.localPlayback});
            if(queued){
                ++counts.contacts;Source(event->kind,event->cue,nearest!=nullptr);
                if(d.localPlayback&&In(*event,now,now))if(auto* layer=LayerFor(event->kind))++layer->local;
                if(nearest){nearest->usedForContact=true;if(best==Match::BoundFlinch)++counts.boundFlinchLayers;}
            }else if(!event->cue&&d.stockSerial)++counts.unmatchedStockLayers;
            event->spawner=0;
        }
        if(!d.hit.spawner&&!d.reaction.spawner)d={};
    }
}
} // namespace

// The observer may run before the first frame that resolves the replacement.
// Never wait on this worker or retain a component for a later dereference.
void VoiceStarted(Ptr component,Id event,Id now){
    if(!component||!event||!active.load(std::memory_order_relaxed)||
       (event!=voice_rows::InfectedReaction&&!nr_feedback::VoiceCue(event)&&!nr_feedback::EnemyPainCue(event)))return;
    const auto saved=GetLastError();
    {
        std::unique_lock guard(mutex,std::try_to_lock);
        if(guard&&session.Ready(now)&&now>=session.boundAt){
            const auto owner=Handle(component+0x50);
            if(owner&&owner!=session.mine){
                const combat_voice::Key key{owner,component,event};
                voiceHistory.Start(key,now,submittingVoice,[&]()->combat_voice::Occurrence{
                    // A rejected call may be waiting for its next frame. Bind
                    // the start now, before a newer hit reuses an earlier slot.
                    Incoming* first{};
                    for(auto& q:incoming){
                        if(q.version!=session.version||q.voiceTicket||q.voiceStarted||
                           q.resolvedVoice!=key||!Recent(q.born,now,wire::Life))continue;
                        if(!first||q.token<first->token)first=&q;
                    }
                    if(!first)return {};
                    first->voiceStarted=true;
                    return first->VoiceId();
                });
            }
        }
    }
    SetLastError(saved);
}
bool SpotAudioReady(const exposure_cue::Room& room,Id now){
    return exposure_cue::available.load(std::memory_order_acquire)&&room&&room==SpotAudioRoom(now);
}
bool EllieBankReady(){return mark_speaker::Ready();}
ping_voice::Submission MarkVoice(Ptr actor,Id look,Id take,bool remote,bool physicalEllie){
    using S=ping_voice::Submission;
    const auto event=physicalEllie?ping_voice::EventFor(ping_voice::Voices.front(),take):ping_voice::EventFor(look,take);
    if(!event||!installed.load(std::memory_order_acquire)||!active.load(std::memory_order_acquire))return S::Audio;
    const auto sessionNow=Snapshot();
    return ping_voice::SubmitOnBoundSeat(sessionNow,remote,actor,GetTickCount64(),Resolve,[&](Body owner){
        // The trampoline bypasses outgoing audio capture.
        auto check=S::Getter;
        return InvokeVoice(owner,{Kind::Effort,2,event},take,look,&check,physicalEllie,remote)?S::Submitted:check;
    });
}
// The player's own line. It is heard here without a partner, and sent only when it was submitted.
ping_voice::Submission SpeakLine(Ptr actor,const voice_lines::Line& line,Id now){
    using S=ping_voice::Submission;
    Body who{};Ptr slot{};
    if(!installed.load(std::memory_order_acquire))return S::Audio;
    if(!actor||!Read(actor+0x80,slot)||!(who=BodyOf(actor)))return S::AudioOwner;
    auto check=S::Getter;
    if(!InvokeVoice(who,{Kind::Line,voice_lines::Mode,line.event,line.take},0,0,&check))return check;
    RelayLine(who,line,now);
    return S::Submitted;
}

bool Install(Ptr game){
    if(!game)return false;
    if(installed.load())return game==base;
    base=game;
    const auto& v=nr_feedback::routes::VoiceSubmit;
    if(!Pin(nr_r3_pin::SpawnProcess)||!Pin(nr_r3_pin::PlayAttached)||!Pin(v))return false;
    // The same three queue checks used for exact-stream marks. If unavailable,
    // preserve the ordinary request and treat any completed call as terminal.
    optionalVoiceOutput=Pin({0x334cc9,0x2f18f7e4695c7d85ULL,10})&&Pin({0x334d00,0xfc25a0e88e000b95ULL,8})&&
                        Pin({0x334d32,0x014f0602f2608790ULL,29});
    footEffectSpawnVerified=Pin({0x38be79,0xf7443f1054c892aaULL,5})&&Pin({0x38a22b,0x27c1bbc6b000e3deULL,5})&&
                            Pin({0x1c30791,0x138950e96179c03aULL,41})&&Pin({0x1c30803,0xbaaf6a24bb5f5f4cULL,20})&&
                            Pin({0x1c306c1,0x29872aa5a1c346f7ULL,11});
    additiveRestVerified=Pin({0x1c305a9,0x5782d41708f6674fULL,31})&&Pin({0x1c2fdcf,0x6bd1394d84404455ULL,32})&&
                         Pin({0x1c2fec9,0x77e317117e13af28ULL,12})&&Pin({0x1c2fd76,0xab2a9cc34259f137ULL,15});
    if(!Pin(nr_feedback::pins::ShotCueConstructor)||!Pin(nr_feedback::pins::ShotSoundSites)||!Pin(nr_feedback::pins::AlternateSoundSite)||
       !Pin(nr_feedback::pins::LocatorPosition)||!player_shot_muzzle::Verify(game)||!player_fire_twelve_weeks::Verify(game)||
       !player_fire_twelve_weeks::scopes.Prepare())return false;
    if(!player_shot_visual::Install(game)){player_fire_twelve_weeks::scopes.Close();return false;}
    struct Hook {Ptr target;void* replacement;void** original;};
    const std::array registrations{
        Hook{nr_r3_pin::SpawnProcess.rva,reinterpret_cast<void*>(&CloudSpawnEntry),reinterpret_cast<void**>(&spawn)},
        Hook{v.rva,reinterpret_cast<void*>(&VoiceHook),reinterpret_cast<void**>(&voice)},
        Hook{nr_r3_pin::PlayAttached.rva,reinterpret_cast<void*>(&AttachedHook),reinterpret_cast<void**>(&attached)},
        Hook{nr_feedback::pins::ShotCueConstructor.rva,reinterpret_cast<void*>(&GunDescriptor),reinterpret_cast<void**>(&stockGunDescriptor)},
        Hook{player_shot_muzzle::Target,reinterpret_cast<void*>(&player_shot_muzzle::Hook),reinterpret_cast<void**>(&player_shot_muzzle::stock)},
        Hook{retail::human_replication::CopyShot.rva,reinterpret_cast<void*>(&player_fire_twelve_weeks::CopyHook),reinterpret_cast<void**>(&player_fire_twelve_weeks::stockCopy)},
        Hook{retail::human_replication::CommitShot.rva,reinterpret_cast<void*>(&player_fire_twelve_weeks::CommitHook),reinterpret_cast<void**>(&player_fire_twelve_weeks::stockCommit)},
        Hook{player_fire_twelve_weeks::Fire.rva,reinterpret_cast<void*>(&player_fire_twelve_weeks::Hook),reinterpret_cast<void**>(&player_fire_twelve_weeks::stockFire)},
        Hook{player_fire_twelve_weeks::Debit.rva,reinterpret_cast<void*>(&player_fire_twelve_weeks::DebitHook),reinterpret_cast<void**>(&player_fire_twelve_weeks::stockDebit)}};
    std::size_t created{};
    for(const auto& hook:registrations){
        if(MH_CreateHook(reinterpret_cast<void*>(game+hook.target),hook.replacement,hook.original)!=MH_OK){
            *hook.original=nullptr;
            while(created){
                const auto& owned=registrations[--created];
                MH_RemoveHook(reinterpret_cast<void*>(game+owned.target));*owned.original=nullptr;
            }
            MH_RemoveHook(reinterpret_cast<void*>(game+nr_feedback::pins::TracerEnd.rva));
            player_shot_visual::originalEnd=nullptr;player_shot_visual::imageBase=0;
            player_fire_twelve_weeks::scopes.Close();
            return false;
        }
        ++created;
    }
    mark_speaker::Install(game);
    foot_emitter::Install(game);
    exposure_cue::available.store(exposure_cue::submitting.Prepare(),std::memory_order_release);
    installed.store(true,std::memory_order_release);return true;
}
void Link(const nr_enemy::Link& link,Id now){
    const auto hub=player_shots::channel.HideoutGround(now);
    const auto gaitBodies=hub.InHub()?(hub.context.link.host?std::array<Id,2>{hub.incarnation,hub.context.peerIncarnation}:
                                      std::array<Id,2>{hub.context.peerIncarnation,hub.incarnation}):
                                     player_shots::channel.EncounterIncarnations(link,now);
    history_log::Batch publication;
    std::lock_guard guard(mutex);
    const bool same=hub.Same(session.hub)&&(hub.InHub()||(session.link.Same(link)&&session.link.host==link.host));
    const bool on=hub.InHub()?hub.Ready(now):link.Fresh(now);
    if(!same||(!on&&active.load(std::memory_order_relaxed))){
        ++mark_speaker::epoch;
        ClearBodyEvents();session.mine={};session.peer={};session.boundAt=0;session.bodyAt=0;
        if(!same)window={};
    }
    if(session.gaitBodies!=gaitBodies){session.gaitBodies=gaitBodies;peerGait={};sentRest=false;gaitSentAt=gaitMovingAt=0;}
    session.hub=hub;session.link=link;active.store(on&&installed.load(),std::memory_order_release);
}
void Bodies(Ptr mine,Ptr peer,Id now){
    if(!active.load(std::memory_order_acquire))return;
    auto localBody=BodyOf(mine),peerBody=BodyOf(peer);
    if(!localBody||!peerBody||localBody==peerBody){localBody={};peerBody={};}
    history_log::Batch publication;
    std::lock_guard guard(mutex);
    if(session.hub.InHub()){
        if(!session.hub.Ready(now))return;
        if(localBody!=session.hub.bodies.local||peerBody!=session.hub.bodies.remote){localBody={};peerBody={};}
    }else if(!session.link.Fresh(now))return;
    if(session.mine!=localBody||session.peer!=peerBody){
        ++mark_speaker::epoch;
        ClearBodyEvents();session.mine=localBody;session.peer=peerBody;session.boundAt=now;
    }
    session.bodyAt=now;
    const bool hub=session.hub.InHub();
    groundLog::journal.Bind(hub?session.hub.context.link.host:session.link.host,session.version,hub?0:session.link.encounter,session.mine,session.peer,mine,peer,now);
}
Ptr SetContactVictim(Ptr victim){const auto prior=contactVictim;contactVictim=victim;return prior;}
Id SetStockFlinchSerial(Id serial){const auto prior=flinchSerial;flinchSerial=serial;return prior;}
void Swing(Ptr local,Id move,Id now){
    if(!active.load(std::memory_order_acquire))return;
    const auto owner=BodyOf(local);
    history_log::Batch publication;
    std::lock_guard guard(mutex);
    if(!session.Ready(now)||owner!=session.mine)return;
    pairedEffort.Different(move);
    if(!Unarmed(move)&&!nr_runner::BladeOpener(move)){effort.move=0;return;}
    if(effort.move!=move){
        effort.move=move;effort.began=now;effort.sent=effort.beforeSwing&&Recent(effort.lastSent,now,140);effort.beforeSwing=false;
    }
    if(effort.sent||!Recent(effort.began,now,510))return;
    Id cue{};std::uint8_t mode{};
    const bool actual=effort.pendingCue&&Recent(effort.pendingAt,now,140);
    if(actual){cue=effort.pendingCue;mode=effort.mode;}
    else if(now-effort.began>=145)cue=0x98ab893f97c01f0eULL; // r97's retail ordinary-swing effort
    if(cue&&Queue({Kind::Effort,mode,cue},now)){
        Source(Kind::Effort,cue,actual);effort.sent=true;effort.lastSent=now;effort.pendingCue=0;++counts.efforts;++counts.recovered;
    }
}
void PairedSwing(Ptr local,Ptr victim,Id move,Id episode,Id now){
    if(!active.load(std::memory_order_acquire)||!r20_melee_audio::PairedCues(move).effort)return;
    const auto owner=BodyOf(local),other=BodyOf(victim);
    history_log::Batch publication;
    std::lock_guard guard(mutex);
    if(!session.Ready(now)||session.link.host||owner!=session.mine||other==session.peer)return;
    const bool alreadySent=effort.beforeSwing&&Recent(effort.lastSent,now,140);
    if(!pairedEffort.Observe(episode,move,owner,other,now,alreadySent))return;
    effort.beforeSwing=false;
    if(pairedEffort.sent)return;
    const bool actual=effort.pendingCue&&Recent(effort.pendingAt,now,140);
    const Id cue=actual?effort.pendingCue:pairedEffort.Fallback(now);
    const auto mode=actual?effort.mode:std::uint8_t{};
    if(cue&&Queue({Kind::Effort,mode,cue},now)){
        Source(Kind::Effort,cue,actual);pairedEffort.sent=true;effort.pendingCue=0;++counts.efforts;++counts.recovered;
    }
}
void EndPairedSwing(Id episode){
    std::lock_guard guard(mutex);pairedEffort.End(episode);
}
void MeleeDebit(Ptr attacker,Ptr victim,Id spawner,std::uint16_t ordinal,float before,float after,bool blade,Id now,Id move,bool fists,Id stockSerial,Id wound){
    const auto refuse=[&](unsigned why){
        obs::Note(obs::Contact,"debit refused","wound now spawner ordinal victimTag move firstFailed",
            {wound,now,spawner,ordinal,obs::Tag(victim),move,why});
    };
    if(!active.load(std::memory_order_acquire)||!spawner||!wire::Measured(before,after))return refuse(1);
    const auto s=Snapshot();
    const auto owner=BodyOf(attacker),who=BodyOf(victim);
    if(!s.Ready(now)||!s.link.host)return refuse(2);
    if(!owner||!who||who==s.mine||who==s.peer||(owner!=s.mine&&owner!=s.peer))return refuse(3);
    Debit hit{};hit.wound=wound;hit.body=who;hit.at=now;hit.localPlayback=owner==s.peer;
    if(!move&&hit.localPlayback&&after>0)hit.stockSerial=stockSerial;
    hit.hit.kind=Kind::Impact;hit.hit.spawner=spawner;hit.hit.ordinal=ordinal;
    if(!Read(victim+0x130,hit.hit.point)||!wire::Bounded(hit.hit.point))return refuse(4);
    hit.hit.point[1]+=.9f;
    if(!wire::Bounded(hit.hit.point)||Resolve(who)!=victim)return refuse(5);
    Ptr vt{};Read(victim,vt);
    history_log::Batch publication;
    std::lock_guard guard(mutex);
    if(!SameLive(s,now))return refuse(6);
    if(!move&&owner==s.mine&&Recent(effort.began,now,520))move=effort.move;
    if(blade||nr_runner::BladeOpener(move))hit.hit.cue=nr_contact_audio::Blade;
    else if(fists||Unarmed(move)||move==0xd9a4c5b9afc1b420ULL)hit.hit.cue=nr_contact_audio::Fist;
    else if(hit.localPlayback){
        // The guest's verified actor pair and signed hit already produced this host HP debit.
        const auto cue=r20_melee_audio::PairedCues(move);
        hit.hit.cue=vt==base+0x2b9e658?cue.infectedImpact:cue.impact;
        hit.pairedFallbackImpact=hit.hit.cue!=0;
    }
    // A signed melee cause alone does not identify a weapon or contact material.
    // Flush first prefers the actual target-bound native cue for every weapon.
    if(after>0){
        hit.reaction=hit.hit;hit.reaction.kind=Kind::EnemyVoice;hit.reaction.cue=0;
        if(vt==base+0x2b9c020||vt==base+0x2badd30)hit.reaction.cue=nr_contact_audio::Cue("vox-eff-gen-fight-take-med-blnt");
        else if(vt==base+0x2b9e658)hit.reaction.cue=nr_contact_audio::Cue("vox-eff-inf-hit-melee");
    }
    for(auto& d:debits)if(!d.at||!Recent(d.at,now,d.stockSerial?r18_stock_audio::FlinchMs:wire::Life)){
        d=hit;counts.lastDebit=move;
        obs::Note(obs::Contact,"debit saved","wound now owner victim generation move impact pain",
            {wound,now,owner.id,who.id,who.generation,move,hit.hit.cue,hit.reaction.cue});return;
    }
    ++counts.refused;refuse(7);
}
bool Marker(Span packet){return wire::Marker(packet)||wire::MaterialMarker(packet)||hideout::Marker(packet);}
template<class Payload> auto GaitReport(Payload cap,const std::array<Id,2>& bodies,Id sequence,bool still){
    cap[3]='Q';unsigned offset=static_cast<unsigned>(cap.size())-25;
    for(const auto body:bodies)hideout::Put(cap,offset,body,8);
    hideout::Put(cap,offset,sequence,8);cap[offset]=still?1u:0u;return cap;
}
bool GaitMessage(Span bytes,const Session& s,Id now,const Verify& verify){
    const bool hub=hideout::Marker(bytes);
    if(!verify||!s.AudioReady(now)||!s.gaitBodies[0]||!s.gaitBodies[1]||hub!=s.hub.InHub()||bytes.size()!=(hub?hideout::Bytes:wire::Bytes))return false;
    const auto payload=bytes.first(bytes.size()-32);const auto at=payload.size()-9;
    if(payload.back()>1)return false;
    Id seq{};for(unsigned i=0;i<8;++i)seq|=Id(payload[at+i])<<(i*8);
    const bool still=payload.back()!=0;
    if(hub){
        const auto expected=GaitReport(hideout::Capability(!s.hub.context.link.host),s.gaitBodies,seq,still);
        if(!std::equal(expected.begin(),expected.end(),payload.begin())||!verify(hideout::Authenticate(expected,s.hub,false),bytes.last(32)))return false;
    }else{
        auto peer=s.link;peer.host=!peer.host;
        const auto expected=GaitReport(wire::Capability(peer),s.gaitBodies,seq,still);
        if(!std::equal(expected.begin(),expected.end(),payload.begin())||!verify(expected,bytes.last(32)))return false;
    }
    std::lock_guard guard(mutex);return SameAudio(s,now)&&session.gaitBodies==s.gaitBodies&&peerGait.Accept(seq,still,now);
}
bool Receive(Span bytes,Id now,const Verify& verify){
    if(!r15_audio::Marker(bytes))return false;
    const bool hub=hideout::Marker(bytes);
    Packet p{};
    Session snapshot{};
    if(bytes[3]=='Q'){GaitMessage(bytes,Snapshot(),now,verify);return true;}
    if(hub||bytes[3]=='C')snapshot=Snapshot();
    if(bytes[3]=='C'){
        const bool valid=hub?hideout::SupportsMaterial(bytes,snapshot.hub,now,verify):
                             snapshot.Ready(now)&&wire::SupportsMaterial(bytes,snapshot.link,now,verify);
        if(!valid){++counts.refused;return true;}
        std::lock_guard guard(mutex);
        if(SameAudio(snapshot,now)&&!peerGroundMaterial){peerGroundMaterial=true;lastMaterialOffer=0;}
        return true;
    }
    const bool opened=hub?hideout::Open(bytes,snapshot.hub,now,verify,p):
                      bytes[3]=='2'?wire::OpenMaterial(bytes,verify,p):wire::Open(bytes,verify,p);
    if(!opened){++counts.refused;return true;}
    history_log::Batch publication;
    std::lock_guard guard(mutex);
    const bool eligible=hub?SameAudio(snapshot,now):(session.Ready(now)&&wire::Accept(p,session.link,now));
    if(!hub&&!Ground(p.event))history_log::Keep(history_log::Action,"packet in",
        "hostBoot guestBoot run encounter host packet kind cue spawner ordinal current age",
        {p.link.hostBoot,p.link.joinBoot,p.link.run,p.link.encounter,session.link.host,p.serial,p.event.kind,
         p.event.cue,p.event.spawner,p.event.ordinal,eligible,p.age});
    if(!eligible||now<p.age||now-p.age<session.boundAt){
        ObserveAudio("receive refused",p.event,p.serial,now,eligible?2:1);++counts.refused;return true;
    }
    if(p.event.mix.emitter!=ground_mix::Emitter::None&&!peerGroundMaterial){peerGroundMaterial=true;lastMaterialOffer=0;}
    Window candidate=window;
    if(!candidate.Take(p.serial)){
        ObserveAudio("duplicate",p.event,p.serial,now);
        // Either protocol copy may arrive first. Once a contact has started,
        // its existing native process remains the only presentation.
        if(p.event.mix.emitter!=ground_mix::Emitter::None){
            for(auto& q:incoming)if(q.version==session.version&&q.signedSerial==p.serial&&!q.last&&
                q.e.mix.emitter==ground_mix::Emitter::None&&q.e.cue==p.event.cue&&q.e.mode==p.event.mode&&q.e.joint==p.event.joint){
                q.e.mix=p.event.mix;break;
            }
        }
        return true;
    }
    const bool added=In(p.event,now-p.age,now,p.serial);
    ObserveAudio(added?"received":"inbox full",p.event,p.serial,now,0,{},added?incomingToken:0,p.age);
    if(added){
        window=candidate;++counts.received;if(auto* layer=LayerFor(p.event.kind))++layer->received;
        if(Ground(p.event))groundLog::journal.Add(groundLog::Route::Received,session.peer,now,p.event.cue,p.event.joint,p.serial,now-p.age,0,p.event.mode);
    }
    return true;
}
void Send(Id now,const Sign& sign,const Tx& transmit){
    if(!active.load(std::memory_order_acquire)||!sign||!transmit)return;
    std::array<Packet,24> batch{};std::array<bool,24> legacy{},detailed{};
    unsigned count{};bool offer{},resting{};Id gait{};std::array<Id,2> bodies{};player_shots::HideoutGroundScope hub{};nr_enemy::Link encounter{};
    {
        history_log::Batch publication;
        std::lock_guard guard(mutex);
        if(!session.AudioReady(now))return;
        hub=session.hub;encounter=session.link;if(!hub.InHub())Flush(now);
        const auto ownerState=PhysicalGaitState(session.mine,now);
        resting=ownerState==player_gait::OwnerRest::State::Still;
        // Repeat the movement withdrawal through one full idle lease in case its first packet was lost.
        bodies=session.gaitBodies;
        if(resting)gaitMovingAt=0;else if(sentRest)gaitMovingAt=now;
        if(bodies[0]&&bodies[1]&&foot_emitter::ready.load()&&gaitSequence!=UINT64_MAX&&
           ((resting&&(!sentRest||!Recent(gaitSentAt,now,120)))||
            (!resting&&Recent(gaitMovingAt,now,350)&&(sentRest||!Recent(gaitSentAt,now,90))))){
            gait=++gaitSequence;gaitSentAt=now;sentRest=resting;
        }
        // An encounter advertises in response to authenticated material traffic.
        // Ordinary combat packets and legacy peers keep their existing cadence.
        if((hub.InHub()||peerGroundMaterial)&&foot_emitter::ready.load()&&!Recent(lastMaterialOffer,now,peerGroundMaterial?3000:180)){
            offer=true;lastMaterialOffer=now;
        }
        for(auto& out:outgoing){
            if(!out.serial)continue;
            if(!Recent(out.born,now,wire::Life)){out={};continue;}
            if(out.count&&(!Recent(out.last,now,wire::Life)||now-out.last<55))continue;
            const bool mix=out.e.mix.emitter!=ground_mix::Emitter::None;
            const unsigned total=mix&&!peerGroundMaterial?5u:3u;
            if(out.count>=total){out={};continue;}
            detailed[count]=mix&&out.count<3;
            // An unrecognized peer has two full opportunities to receive or
            // acknowledge the material form before an r108-compatible fallback.
            legacy[count]=!mix||(!peerGroundMaterial&&out.count>=2);
            batch[count++]={out.e,session.link,out.serial,static_cast<unsigned>(now-out.born)};
            out.last=now;if(++out.count==total)out={};
            if(count==batch.size())break;
        }
    }
    const Packet* sending=nullptr;
    const auto emit=[&](const auto& payload,const auto& tag){
        std::array<std::uint8_t,decltype(std::span(payload))::extent+32> bytes{};std::copy(payload.begin(),payload.end(),bytes.begin());
        std::copy(tag.begin(),tag.end(),bytes.begin()+payload.size());const bool sent=transmit(bytes);
        if(!sent)++counts.refused;
        if(sending)ObserveAudio(sent?"sent":"send failed",sending->event,sending->serial,now,0,{},0,sending->age);
    };
    const auto sendHub=[&](const auto& payload){emit(payload,sign(hideout::Authenticate(payload,hub,true)));};
    const auto sendEncounter=[&](const auto& payload){emit(payload,sign(payload));};
    if(gait){
        if(hub.InHub())sendHub(GaitReport(hideout::Capability(hub.context.link.host),bodies,gait,resting));
        else sendEncounter(GaitReport(wire::Capability(encounter),bodies,gait,resting));
    }
    if(offer){
        if(hub.InHub())sendHub(hideout::Capability(hub.context.link.host));
        else sendEncounter(wire::Capability(encounter));
    }
    for(unsigned i=0;i<count;++i){
        sending=&batch[i];
        if(hub.InHub()){
            if(detailed[i])sendHub(hideout::EncodeMaterial(batch[i],hub.context.link.host));
            if(legacy[i])sendHub(hideout::Encode(batch[i],hub.context.link.host));
        }else{
            if(detailed[i])sendEncounter(wire::EncodeMaterial(batch[i]));
            if(legacy[i])sendEncounter(wire::Encode(batch[i]));
        }
    }
}
static void PresentSounds(void* context,Id now,Enemy enemy,const player_shots::HideoutGroundScope* hub){
    if(!active.load(std::memory_order_acquire)||!context)return;
    const auto s=Snapshot();if(!s.AudioReady(now)||(hub?!hub->InHub()||!s.hub.Same(*hub):s.hub.InHub()))return;
    struct Work{Incoming event{};unsigned slot{};};
    std::array<Work,24> batch{};unsigned count{};
    {
        history_log::Batch publication;
        std::lock_guard guard(mutex);
        if(!SameAudio(s,now))return;
        if(!hub)Flush(now);
        for(unsigned i=0;i<incoming.size();++i){
            auto& q=incoming[i];if(!q.version)continue;
            if(!Recent(q.born,now,wire::Life)||q.version!=s.version){Expire(q,now);continue;}
            if(q.voiceTicket||now<q.ready||now-q.ready<25||(q.last&&Recent(q.last,now,45)))continue;
            q.last=now;batch[count++]={q,i};
            if(count==batch.size())break;
        }
    }
    for(unsigned i=0;i<count;++i){
        const auto& job=batch[i];const auto& e=job.event.e;
        const bool isGround=Ground(e);
        const bool isVoice=e.kind==Kind::Effort||e.kind==Kind::EnemyVoice||e.kind==Kind::Line;
        const bool isEnemy=e.kind==Kind::Impact||e.kind==Kind::EnemyVoice;
        const Body who=isEnemy?(enemy?BodyOf(enemy(context,e.spawner,e.ordinal)):Body{}):s.peer;
        const bool liveBody=who&&(!isEnemy||(who!=s.mine&&who!=s.peer))&&Resolve(who);
        {
            history_log::Batch publication;
            std::lock_guard guard(mutex);
            if(!SameAudio(s,now))return;
            auto& current=incoming[job.slot];
            if(current.token!=job.event.token)continue;
            ObserveAudio("resolve",e,current.signedSerial,now,liveBody,who,current.token,current.attempts);
            if(!liveBody){current.wait=Wait::Body;continue;}
            // An already-submitted replay must finish before a second stock process can cover it.
            // Voice coverage needs the resolved event and component, not just a layer.
            if(!isVoice&&(!current.pending.entry||(e.kind==Kind::Spatial&&!isGround))){
                Id matched{};
                const auto covered=Cover(who,e,now,false,current.token,isGround?current.born:0,&matched);
                ObserveAudio("coverage",e,current.signedSerial,now,Id(covered),who,current.token,matched);
                if(covered==SoundState::Ready){
                    if(auto* layer=LayerFor(e.kind))++layer->covered;
                    if(isGround)groundLog::journal.Add(groundLog::Route::MatchedNative,who,now,e.cue,e.joint,current.signedSerial,current.born,matched,e.mode);
                    RemoveIncoming(current);continue;
                }
                if(covered==SoundState::Pending){current.wait=Wait::Sound;continue;}
            }
        }
        const auto saved=GetLastError();const auto prev=replaying;replaying=true;
        SoundToken sound=job.event.pending;const bool waiting=sound.entry!=0;
        SoundState result{};
        ping_voice::Submission submission{};
        VoiceResult outcome=VoiceResult::Waiting;
        if(waiting)result=r20_melee_audio::Readiness(sound.State(),true);
        else if(isVoice)
            result=InvokeVoice(who,e,0,0,&submission,false,false,job.slot,job.event.token,&outcome)?SoundState::Ready:SoundState::Failed;
        else{
            AttachScope call({history_log::Next(),e.cue,e.joint,0,0,job.event.signedSerial,job.event.token,e.mode});
            result=InvokeSound(who,e,(job.event.attempts&1)!=0,sound,hub!=nullptr);
        }
        replaying=prev;SetLastError(saved);
        ObserveAudio(outcome==VoiceResult::Covered?"voice covered":waiting?"readiness":"submit",e,job.event.signedSerial,now,Id(result),who,job.event.token,
            e.kind==Kind::Effort||e.kind==Kind::EnemyVoice?
                Id(result==SoundState::Ready?ping_voice::Submission::Submitted:submission):sound.generation);
        history_log::Batch publication;
        std::lock_guard guard(mutex);
        if(!SameAudio(s,now))return;
        auto& current=incoming[job.slot];
        if(current.token!=job.event.token)continue;
        if(isVoice){
            if(outcome==VoiceResult::Waiting){current.wait=Wait::Replay;continue;}
            if(outcome==VoiceResult::Covered){
                ++counts.duplicates;
                if(auto* layer=LayerFor(e.kind))++layer->covered;
            }else{
                ++current.attempts;
                outcome=voiceHistory.Finish(current.voiceTicket,outcome);
                if(outcome==VoiceResult::Rejected){
                    current.voiceTicket=0;current.wait=Wait::Replay;++counts.voicesRejected;++counts.refused;continue;
                }
                if(e.kind==Kind::Line)++linesPlayed;
                if(outcome==VoiceResult::Accepted)++counts.voicesSubmitted;
                else ++counts.voicesUncertain;
            }
            RemoveIncoming(current);continue;
        }
        if(!waiting)++current.attempts;
        if(result==SoundState::Pending){
            current.pending=sound;current.wait=Wait::Sound;
            if(isGround&&!waiting){
                current.submitted=now;lastReplayedSound=now;
                groundLog::journal.Add(groundLog::Route::Pending,who,now,e.cue,e.joint,current.signedSerial,current.born,0,e.mode,0,0,0,0.f,sound.generation,sound.State());
            }
            continue;
        }
        current.pending={};
        if(result==SoundState::Ready){
            if(e.kind==Kind::Spatial&&sound.entry)lastReplayedSound=now;
            const Id submitted=current.submitted?current.submitted:now;
            Noted(who,e,isGround?submitted:now,true,sound,SoundState::Ready,current.born,current.signedSerial,current.nativeMatched);
            if(isGround)groundLog::journal.Add(groundLog::Route::Played,who,now,e.cue,e.joint,current.signedSerial,current.born,submitted,e.mode,0,0,0,0.f,sound.generation,sound.State(),
                                              0,foot_emitter::ready.load()?foot_emitter::Site(e.mix.emitter):0);
            if(hub&&ground_mix::Eligible(e.cue,e.joint,e.mode)&&(e.mix.emitter==ground_mix::Emitter::None||!foot_emitter::ready.load()))
                ++foot_emitter::genericPlayed;
            RemoveIncoming(current);counts.lastHeard=e.cue;
            if(auto* layer=LayerFor(e.kind))++layer->played;
            if(e.kind==Kind::Spatial){++counts.spatialHeard;if(ground::Cue(e.cue)){++counts.groundPlayed;counts.lastGroundPlayed=e.cue;}}
            else if(e.kind==Kind::Impact)++counts.impactsHeard;
        }else{current.wait=Wait::Replay;current.submitted=0;++counts.refused;}
    }
}
void Present(void* context,Id now,Enemy enemy){PresentSounds(context,now,enemy,nullptr);}
bool HideoutPending(){return hubIncoming.load(std::memory_order_acquire)!=0;}
void PresentHideout(void* context,Id now,const player_shots::HideoutGroundScope& hub){PresentSounds(context,now,nullptr,&hub);}
#include "player_shot_audio_presentation.inl"

std::string Status(){
    const auto n=[](const auto& a){return std::to_string(a.load(std::memory_order_relaxed));};
    const auto layer=[&](const Layer& a){
        return "{\"queued\":"+n(a.queued)+",\"fromStockCue\":"+n(a.stockCue)+",\"fromFallback\":"+n(a.fallbackCue)+
               ",\"lastQueuedCue\":"+n(a.lastCue)+",\"received\":"+n(a.received)+",\"local\":"+n(a.local)+
               ",\"nativeCovered\":"+n(a.covered)+",\"played\":"+n(a.played)+",\"expired\":"+n(a.expired)+",\"retired\":"+n(a.retired)+
               ",\"expiredMissingBody\":"+n(a.missingBody)+",\"expiredPending\":"+n(a.soundPending)+
               ",\"expiredAfterRefusal\":"+n(a.refused)+"}";
    };
    return "{\"installed\":"+std::string(installed?"true":"false")+",\"stationaryGaitDirectVerified\":"+(footEffectSpawnVerified.load()?"true":"false")+
        ",\"stationaryGaitAdditiveVerified\":"+(installed.load()&&additiveRestVerified.load()&&foot_emitter::ready.load()?"true":"false")+
        ",\"ownerIdleGaitNotRelayed\":"+n(ownerRestContacts)+",\"peerIdleNativeGaitSuppressed\":"+n(peerRestContacts)+
        ",\"groundMaterialEmitterVerified\":"+(foot_emitter::ready.load()?"true":"false")+
        ",\"encounterMaterialCaptured\":"+n(foot_emitter::encounterCaptured)+",\"encounterMaterialEmitterCompleted\":"+n(foot_emitter::encounterCompleted)+
        ",\"hideoutMaterialCaptured\":"+n(foot_emitter::captured)+",\"hideoutMaterialCaptureWithoutMix\":"+n(foot_emitter::captureWithoutMix)+
        ",\"hideoutMaterialEmitterCompleted\":"+n(foot_emitter::completed)+",\"hideoutMaterialGenericPlayed\":"+n(foot_emitter::genericPlayed)+",\"playerShotCaptured\":"+n(gunCaptured)+
        ",\"playerShotPublished\":"+n(gunPublished)+",\"playerShotAtMuzzle\":"+n(gunMuzzle)+",\"playerMuzzleCapture\":"+player_shot_muzzle::tally.Json()+",\"playerShotReady\":"+n(gunReady)+
        ",\"markedEllieWorkerMatches\":"+n(mark_speaker::overrides)+",\"importedMarkSubtitleLookups\":"+n(mark_speaker::captionMatches)+",\"playerShotBankPending\":"+n(gunPending)+",\"playerShotPistolFallbackReady\":"+n(gunFallback)+",\"playerShotStockMatched\":"+n(gunCovered)+
        ",\"playerShotListenerMixSuppressed\":"+n(gunLocalMix)+",\"playerShotSourceDropped\":"+n(gunLost)+",\"spatialCaptured\":"+n(counts.spatial)+
        ",\"groundCaptured\":"+n(counts.groundCaptured)+",\"groundPlayed\":"+n(counts.groundPlayed)+
        ",\"lastGroundCue\":"+n(counts.lastGround)+",\"lastGroundPlayedCue\":"+n(counts.lastGroundPlayed)+
        ",\"lastSpatialCue\":"+n(counts.lastSpatial)+",\"effortsCaptured\":"+n(counts.efforts)+
        ",\"effortsRecovered\":"+n(counts.recovered)+",\"debitLayers\":"+n(counts.contacts)+
        ",\"lastDebitMove\":"+n(counts.lastDebit)+",\"boundFlinchLayers\":"+n(counts.boundFlinchLayers)+
        ",\"unmatchedStockLayers\":"+n(counts.unmatchedStockLayers)+",\"received\":"+n(counts.received)+
        ",\"spatialPlayed\":"+n(counts.spatialHeard)+",\"voicesPlayed\":"+n(counts.voicesHeard)+
        ",\"voicesSubmitted\":"+n(counts.voicesSubmitted)+",\"voicesUncertain\":"+n(counts.voicesUncertain)+
        ",\"voicesRejected\":"+n(counts.voicesRejected)+",\"impactsPlayed\":"+n(counts.impactsHeard)+",\"lastPlayedCue\":"+n(counts.lastHeard)+
        ",\"wheelLinesSent\":"+n(linesSent)+",\"wheelLinesPlayed\":"+n(linesPlayed)+
        ",\"duplicates\":"+n(counts.duplicates)+",\"expired\":"+n(counts.expired)+",\"refused\":"+n(counts.refused)+
        ",\"groundJournal\":"+groundLog::journal.Status()+
        ",\"effort\":"+layer(layers[0])+",\"impact\":"+layer(layers[1])+",\"victimVoice\":"+layer(layers[2])+
        player_shot_visual::StatusFields()+player_fire_twelve_weeks::StatusFields()+"}";
}
} // namespace standalone::r15_audio
