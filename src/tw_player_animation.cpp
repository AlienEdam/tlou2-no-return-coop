// Player-only host for Twelve Weeks 461f22b. The original command generator,
// bit codec, ring, playback clock and snapshot emitter are compiled alongside it.
#include "r97_players.hpp"
#include "tw_movement.hpp"
#include "tw_player_paired.hpp"
#include "tw_face_stream_cache.hpp"
#include "tw_player_idle_face.hpp"
#include "../method6/src/online-multiplayer/world-sync/native-enemy-candidate-v15/player_assets.hpp"
#include "third_party/twelve_weeks_anim/anim.hpp"
#include "third_party/twelve_weeks_anim/anim-internal.hpp"
#include "third_party/twelve_weeks_anim/net-debug.hpp"
#include "../method6/src/online-multiplayer/world-sync/native-enemy-candidate-v15/r23_player_face.hpp"
#include <array>
#include <mutex>
#include <sstream>

uintptr_t g_base{};
bool g_animSyncEnabled=true;
void TwBeginCapture();
uintptr_t TwLookupExact(uint32_t source,uint64_t name);
#include "third_party/twelve_weeks_anim/anim-hooks.inl"

namespace {
constexpr int remoteSlot=0;
std::atomic<uint64_t> requested{1},applied{};
std::atomic<uintptr_t> publishedActor[2]{},publishedAC[2]{};
std::atomic<uint32_t> publishedGeneration[2]{};
std::atomic<standalone::r97_players::FrameSeat> currentSeat{};
std::atomic<float> deltaMs{};
using Tables=tw_anim_host::Tables;
struct Resource {Tables tables{};uint32_t generation{};};
std::mutex resources;
std::array<Resource,8> byGeneration{};
unsigned replaceResource{};
Tables peerTables{};
uintptr_t tableActor{};
struct FaceCounts {
    std::atomic<std::uint64_t> native{}, archive{}, unresolved{};
};
std::array<FaceCounts,std::size(tw_face_stream::Streams)> faceCounts{};
using standalone::tw_idle_face::History;
History faceHistory[2][std::size(tw_face_stream::Streams)];

bool Current(){return applied.load(std::memory_order_acquire)==requested.load(std::memory_order_acquire);}
void BindSeat(unsigned slot,uintptr_t actor){
    const auto ac=Rd<uintptr_t>(actor+GO_ANIMCONTROL);
    if(!San(actor)||!San(ac))return; // a temporary AC miss holds the previous binding
    publishedGeneration[slot].store(Rd<uint32_t>(actor+0x94),std::memory_order_relaxed);
    publishedActor[slot].store(actor,std::memory_order_relaxed);
    publishedAC[slot].store(ac,std::memory_order_release);
}
void ClearOnGameThread(){
    const auto epoch=requested.load(std::memory_order_acquire);
    if(epoch==applied.load(std::memory_order_acquire))return;
    NetClearRemoteAnimAll(true);
    s_replay[remoteSlot].snapWantSkel=0;
    NetSetSlotStreamAlive(remoteSlot,false);
    NetAnimDictReset();
    NetAnimResetSessionResiduals();
    tw_anim_host::ClearCapture();
    g_localAC=0;g_localAnimTable=0;g_localFgAnimData=0;
    for(int s=0;s<2;++s){publishedAC[s]=0;publishedActor[s]=0;publishedGeneration[s]=0;}
    {std::lock_guard lock(resources);peerTables={};tableActor=0;byGeneration={};replaceResource=0;}
    applied.store(epoch,std::memory_order_release);
}
void RefreshTables(uintptr_t actor,uintptr_t skeleton){
    const auto fg=Rd<uintptr_t>(actor+0x1c0);
    if(!skeleton&&San(fg))skeleton=Rd<uintptr_t>(fg+0x28);
    if(!San(skeleton))return;
    std::lock_guard lock(resources);
    if(tableActor==actor&&peerTables.skel==skeleton&&peerTables.fg==fg&&peerTables.table)return;
    peerTables=tw_anim_host::TablesForActor(actor,skeleton);
    tableActor=actor;
    const auto generation=Rd<uint32_t>(skeleton+SKEL_SKELID);
    if(!generation)return;
    auto* entry=std::find_if(byGeneration.data(),byGeneration.data()+byGeneration.size(),[&](const Resource& r){return generation==r.generation;});
    if(entry==byGeneration.data()+byGeneration.size())entry=&byGeneration[replaceResource++%byGeneration.size()];
    *entry={peerTables,generation};
}
void StampGameClock(){
    _InterlockedExchange(&g_nowMs,static_cast<long>(GetTickCount64()&0x7fffffffull));
    if(!g_gameThreadId)g_gameThreadId=GetCurrentThreadId();
}
}
namespace tw_anim_host {
bool Target(float& target){return standalone::tw_movement::peer.AnimationTarget(target);}
float DeltaMilliseconds(){return deltaMs.load(std::memory_order_relaxed);}
static Tables Overrides(Tables value,Tables fallback){
    // pa_cave tests each override independently. A missing receiver layer or
    // feather table still uses the original winmm local-player table.
    return {value.skel?value.skel:fallback.skel,value.table?value.table:fallback.table,
            value.fg?value.fg:fallback.fg};
}
Tables ReceiveTables(uint32_t generation){
    const Tables mine{g_localSkel,g_localAnimTable,g_localFgAnimData};
    const auto myGeneration=Rd<uint32_t>(mine.skel+SKEL_SKELID);
    if(!myGeneration||myGeneration==generation)return mine;
    std::lock_guard lock(resources);
    for(auto& entry:byGeneration){
        if(entry.generation!=generation||!entry.tables.skel)continue;
        if(Rd<uint32_t>(entry.tables.skel+SKEL_SKELID)==generation)return Overrides(entry.tables,mine);
        entry={};
    }
    return mine; // stock generation gate drops unknown or retired resources
}
Tables ReplayTables(uintptr_t actor,uintptr_t jobSkeleton){
    const Tables mine{g_localSkel,g_localAnimTable,g_localFgAnimData};
    const auto ours=Rd<uint32_t>(mine.skel+SKEL_SKELID),other=Rd<uint32_t>(jobSkeleton+SKEL_SKELID);
    if(!ours||!other||ours==other)return mine;
    RefreshTables(actor,jobSkeleton);
    std::lock_guard lock(resources);
    return Overrides(peerTables,mine);
}
// The same facial command can select different clips on different rigs. Dynamic
// stream chunks can also be absent from every registered table on this PC.
bool FaceClip(uintptr_t actor,uintptr_t skel,uintptr_t /*table*/,uint64_t name,uint32_t source,float& phase,uintptr_t& clip,bool& effectlessFaceChunk){
    effectlessFaceChunk=false;
    auto track=nr_player_face::FindTrack(name);
    if(!track)return false;
    const auto* bank=nr_player_face::Receiver(Rd<uint64_t>(actor+0x180),Rd<uint32_t>(skel+SKEL_SKELID),SkelHierId(skel));
    // The Young Ellie owner requests the adult eye set in the saved retail
    // encounter. Both skeletons contain the same nine eye rotations under
    // different names, with different destination joint indices. Resolve the
    // Young actor's own authored set, preserving each gaze sample and weight.
    const bool mappedGaze=name==standalone::tw_idle_face::AdultEyes&&source==0xaa644c88u&&bank&&bank->family=="ellie"&&
                          bank->skeleton==0x9a018a16u&&bank->hierarchy==0x1fc2728fu;
    if(mappedGaze){
        name=standalone::tw_idle_face::YoungEyes;
        source=bank->skeleton;
        track=nr_player_face::FindTrack(name);
    }
    const auto* end=std::end(tw_face_stream::Streams);
    const auto* stream=bank?std::find_if(std::begin(tw_face_stream::Streams),end,[&](const auto& candidate){
        return candidate.space==bank->skeleton&&candidate.hierarchy==bank->hierarchy;
    }):end;
    bool usedArchive=false;
    const auto describe=[](uintptr_t art,nr_player_face::Asset& asset){
        const auto data=Rd<uintptr_t>(art+0x38);
        if(!San(data))return false;
        asset={Rd<uint64_t>(art+0x18),Rd<uint32_t>(art+0x50),Rd<uint32_t>(data+4),Rd<uint16_t>(data+0x22)};
        return true;
    };
    const auto local=[&](const auto& accept){
        const auto receiverTable=nr_player_assets::BaseTable(actor,skel);
        if(accept(nr_player_assets::Clip(receiverTable,name)))return;
        nr_player_assets::LayerTables layers;
        layers.Capture(actor,skel,receiverTable);
        for(unsigned k=0;k<layers.count;++k)if(accept(nr_player_assets::Clip(layers.tables[k],name)))return;
        if(stream!=end&&source==stream->space){
            const auto chunk=tw_face_stream::Lookup(stream->space,stream->hierarchy,name);
            usedArchive=chunk&&accept(chunk);
        }
    };
    const auto selected=nr_player_face::Resolve(track,bank,source,phase,nullptr,&TwLookupExact,describe,local);
    clip=selected.pointer;
    if(clip)phase=selected.phase;
    if(stream!=end){
        // A numbered face chunk without events changes identity about once per
        // second. Including it in RegenEffects would reset other clips' event clocks.
        effectlessFaceChunk=usedArchive||(clip&&!Rd<uintptr_t>(clip+0x58)&&tw_face_stream::detail::Find(stream->clips,name));
        auto& counts=faceCounts[stream-std::begin(tw_face_stream::Streams)];
        auto& count=usedArchive?counts.archive:clip?counts.native:counts.unresolved;
        count.fetch_add(1,std::memory_order_relaxed);
    }
    return true;
}
}
namespace standalone::tw_idle_face {
static Layer Classify(unsigned bank,std::uint64_t name) noexcept {
    if(name==AdultEyes||name==YoungEyes)return Layer::Gaze;
    switch(name){
    case 0x0f63df40b3d09996ULL: // facial-ambi-single-blink--add
    case 0x941b82b399a5a5cbULL: // facial-half-blink--add
    case 0x36823e846ff439e6ULL: // facial-tense-single-blink--add
    case 0xe47ced23be37a4e0ULL: // facial-uneasy-single-blink--add
        return Layer::Blink;
    }
    struct Known {std::uint64_t sid{};unsigned bank{};Layer layer{Layer::Other};};
    static thread_local std::array<Known,64> cache{};
    auto& last=cache[(name^(name>>32))%cache.size()];
    if(last.sid!=name||last.bank!=bank){
        const auto list=tw_face_stream::Streams[bank].clips;
        const auto iter=std::lower_bound(list.begin(),list.end(),name,
            [](const auto& item,std::uint64_t sid){return item.sid<sid;});
        last={name,bank,iter!=list.end()&&iter->sid==name?Layer::Stream:Layer::Other};
    }
    return last.layer;
}


static void Observe(unsigned seat,const std::uint32_t* words,int length,std::uintptr_t skel,std::uint32_t stamp,std::uint32_t serial) noexcept {
    if(!Current()||!San(skel)||length<4)return;
    const auto rig=Rd<std::uint32_t>(skel+SKEL_SKELID);
    const auto* start=std::begin(tw_face_stream::Streams);
    const auto* end=std::end(tw_face_stream::Streams);
    const auto* stream=std::find_if(start,end,[rig](const auto& candidate){return candidate.space==rig;});
    if(stream==end)return;
    const auto bank=static_cast<unsigned>(stream-start);
    const Binding binding{publishedActor[seat].load(std::memory_order_acquire),
        publishedGeneration[seat].load(std::memory_order_relaxed),applied.load(std::memory_order_acquire)};
    if(!binding.actor)return;
    Marks marks{};
    bool mapped=false;
    for(int at=0;at<length;){
        const auto op=CmdOp(words[at]),size=CmdSize(words[at]);
        if(!size||size>static_cast<unsigned>(length-at))return;
        if(op==OP_CLIP&&size==6){
            std::uint64_t value{};
            std::memcpy(&value,words+at+2,sizeof(value));
            const auto name=seat?Rd<std::uint64_t>(value+0x18):value;
            const auto layer=Classify(bank,name);
            if(layer!=Layer::Other){
                float phase{};
                std::memcpy(&phase,words+at+5,sizeof(phase));
                if(std::isfinite(phase)&&phase>=0.f){
                    auto& mark=marks[static_cast<unsigned>(layer)];
                    mark.sid=name;
                    mark.phase=phase;
                    ++mark.occurrences;
                    mapped|=seat&&name==YoungEyes&&words[at+1]==0xaa644c88u;
                }
            }
        }
        at+=static_cast<int>(size);
    }
    faceHistory[seat][bank].Record(binding,stamp,marks,mapped,serial);
}
void OwnerTemplate(const std::uint32_t* words,int length,std::uintptr_t skeleton,std::uint32_t serial) noexcept {
    Observe(0,words,length,skeleton,GetTickCount(),serial);
}
void ObserverList(const std::uint32_t* words,int length,std::uintptr_t skeleton,std::uint32_t stamp,std::uint32_t serial) noexcept {
    Observe(1,words,length,skeleton,stamp,serial);
}
static void WriteHistory(std::ostringstream& out,const History& history){
    constexpr const char* labels[]{"numberedIdle","blink","gaze"};
    out<<'{';
    for(unsigned i=0;i<std::size(labels);++i){
        if(i)out<<',';
        const auto& count=history.counts[i];
        out<<'"'<<labels[i]<<"\":{\"frames\":"<<count.frames.load(std::memory_order_relaxed)
           <<",\"multipleInFrame\":"<<count.multiple.load(std::memory_order_relaxed)
           <<",\"phaseAdvances\":"<<count.phaseAdvances.load(std::memory_order_relaxed)
           <<",\"clipChanges\":"<<count.changedClip.load(std::memory_order_relaxed)<<'}';
    }
    out<<",\"mappedYoungGazeFrames\":"<<history.mappedGazeFrames.load(std::memory_order_relaxed)<<'}';
}
}
namespace standalone::r97_players {
void InstallFrames(uintptr_t game){g_base=game;}
void InitializeFaceStreams(const std::filesystem::path& gameDir) noexcept {
    tw_face_stream::Initialize(gameDir);
}
std::string FaceStreamStatus(){
    std::ostringstream out;
    out<<'[';
    for(std::size_t i=0;i<std::size(tw_face_stream::Streams);++i){
        const auto& stream=tw_face_stream::Streams[i];
        const auto& counts=faceCounts[i];
        const bool ready=tw_face_stream::Lookup(stream.space,stream.hierarchy,stream.clips.front().sid)!=0;
        if(i)out<<',';
        out<<"{\"skeleton\":"<<stream.space<<",\"archiveReady\":"<<(ready?"true":"false")
           <<",\"nativeGuardedClips\":"<<counts.native.load(std::memory_order_relaxed)
           <<",\"archiveChunks\":"<<counts.archive.load(std::memory_order_relaxed)
           <<",\"unresolvedGuardedClips\":"<<counts.unresolved.load(std::memory_order_relaxed)
           <<",\"ownerCaptured\":";
        tw_idle_face::WriteHistory(out,faceHistory[0][i]);
        out<<",\"observerCommitted\":";
        tw_idle_face::WriteHistory(out,faceHistory[1][i]);
        out<<'}';
    }
    out<<']';
    return out.str();
}
void SetFrameResolver(FrameSeat resolver){currentSeat.store(resolver,std::memory_order_release);}
void ResetFrames(){
    requested.fetch_add(1,std::memory_order_acq_rel);
}
void FrameDelta(float seconds){
    if(std::isfinite(seconds)&&seconds>=0.f)deltaMs.store(seconds*1000.f,std::memory_order_relaxed);
}
void StateAlive(bool alive){NetSetSlotStreamAlive(remoteSlot,alive);}
void FrameStart(){
    ClearOnGameThread();StampGameClock();
    // NetAnimTickEarly runs before the receive pump and own state capture.
    // The game thread alone allocates an anim worker's requested pose node.
    NetSnapNodeService();
}
void OwnerSpine(uintptr_t actor,float* spine20){
    if(!spine20)return;
    NetCaptureLocalAnim(actor,spine20);
    BindSeat(0,actor);
}
std::vector<uint8_t> CaptureFrame(uint32_t sequence,uint32_t rawMs){
    (void)sequence; // the authenticated envelope carries the same sequence as msg5
    if(!Current()||!publishedActor[0].load(std::memory_order_acquire))return {};
    AnimCmdPayload frame{};
    frame.bits=NetGetLocalAnimCmds(frame.data,kMaxAnimCmdBytes,&frame.skelId,&frame.dictEpoch);
    if(!frame.bits)return {};
    frame.sendMs=rawMs;
    const auto* first=reinterpret_cast<const uint8_t*>(&frame);
    return {first,first+NetAnimCmdWireSize(frame.bits)};
}
bool IngestFrame(uintptr_t actor,uint32_t seq,Span payload,double arrivalMs){
    constexpr auto head=offsetof(AnimCmdPayload,data);
    if(payload.size()<head||payload.size()>sizeof(AnimCmdPayload)||!std::isfinite(arrivalMs))return false;
    AnimCmdPayload header{};std::memcpy(&header,payload.data(),head);
    if(!header.bits||NetAnimCmdWireSize(header.bits)!=payload.size())return false;
    ClearOnGameThread();
    if(!Current()||!NetAnimRxIngest(remoteSlot,seq))return false;
    if(actor){
        NetApplyRemoteAnim(remoteSlot,actor,nullptr);
        BindSeat(1,actor);RefreshTables(actor,0);
    }
    auto& rep=s_replay[remoteSlot];
    const bool empty=rep.ringCount<=0;
    bool clear=false;
    const auto stamp=tw_movement::peer.Animation(seq,header.sendMs,arrivalMs,&clear,&empty);
    if(clear){
        _InterlockedExchange(&rep.ringCount,0);
        _InterlockedExchange(&rep.ringNewest,0);
        rep.pendingClear.fetch_or(kAnimClearAnimOwned|kAnimClearFxCache,std::memory_order_release);
    }
    NetSetRemoteAnimCmds(remoteSlot,payload.data()+head,header.bits,header.skelId,header.dictEpoch,stamp);
    return true;
}
void ApplyFrame(uintptr_t actor,const float* spine20,float weaponIk){
    ClearOnGameThread();
    if(!actor||!Current())return;
    NetApplyRemoteAnim(remoteSlot,actor,spine20);
    NetSetPuppetWeaponIk(remoteSlot,weaponIk);
    BindSeat(1,actor);RefreshTables(actor,0);
}
int __fastcall FrameRole(uintptr_t ac,uintptr_t& actor){
    if(!ac||!Current())return -1;
    const auto resolve=currentSeat.load(std::memory_order_acquire);
    for(unsigned s=0;s<2;++s){
        const auto previousAC=publishedAC[s].load(std::memory_order_acquire);
        if(!previousAC)continue;
        const auto previous=publishedActor[s].load(std::memory_order_relaxed);
        const auto now=resolve?resolve(s):previous;
        if(!now)continue;
        // For an ordinary job the two cached controls skip every non-player.
        if(now==previous&&previousAC==ac){actor=now;return static_cast<int>(s);}
        if(now==previous&&previousAC!=ac&&Rd<uintptr_t>(previous+GO_ANIMCONTROL)==previousAC)continue;
        if(Rd<uintptr_t>(now+GO_ANIMCONTROL)!=ac||Rd<uint32_t>(now+0x94)!=publishedGeneration[s].load(std::memory_order_relaxed))continue;
        actor=now;return static_cast<int>(s);
    }
    return -1;
}
uintptr_t __fastcall CreateFrame(bool remote,uintptr_t actor,uintptr_t ac,uintptr_t ctx,uintptr_t list,NativeCreate original){
    if(!original)return 0;
    const auto s=remote?1u:0u;
    if(!Current()||!actor||Rd<uintptr_t>(actor+GO_ANIMCONTROL)!=ac||
       Rd<uint32_t>(actor+0x94)!=publishedGeneration[s].load(std::memory_order_acquire))return original(ac,ctx,list);
    if(remote&&(NativeDodgePose(actor,GetTickCount64())||!tw_player_paired::Ordinary(actor))){
        if(s_replay[remoteSlot].npcAC==ac)s_replay[remoteSlot].ResetEffectHistory();
        return original(ac,ctx,list);
    }
    if(actor!=publishedActor[s].load(std::memory_order_acquire)||ac!=publishedAC[s].load(std::memory_order_acquire)){
        // Same physical player handle and generation, moved by the engine.
        // Re-key before the stock CreateAnimCmds dispatch as pa_relink does.
        const auto resolve=currentSeat.load(std::memory_order_acquire);
        if(!resolve||resolve(s)!=actor)return original(ac,ctx,list);
        BindSeat(s,actor);
        if(remote){s_replay[remoteSlot].npcObj=actor;s_replay[remoteSlot].npcAC=ac;}
        else g_localAC=ac;
    }
    if(!Current())return original(ac,ctx,list);
    return TwCreateAnimCmds(original,ac,ctx,list);
}
void PostFrame(uintptr_t actor){
    if(Current()&&actor&&publishedActor[1].load(std::memory_order_acquire)==actor)TwPostAnim(actor);
}
}
