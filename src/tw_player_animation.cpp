// Player-only host for Twelve Weeks 461f22b. The original command generator,
// bit codec, ring, playback clock and snapshot emitter are compiled alongside it.
#include "players.hpp"
#include "rescue_turn.hpp"
#include "rescue_trace.hpp"
#include "partner_draw_inputs.hpp"
#include "finisher_handback.hpp"
#include "finisher_presentation.hpp"
#include "playback_options.hpp"
#include "partner_blend_trace.hpp"
#include "partner_body_stream.hpp"
#include "third_party/twelve_weeks_anim/anim-effect-feather.hpp"
#include "third_party/twelve_weeks_anim/anim-effect-rows.hpp"
#include "coop_revive_performers.hpp"
#include "tw_movement.hpp"
#include "tw_player_paired.hpp"
#include "tw_face_stream_cache.hpp"
#include "tw_player_idle_face.hpp"
#include "lib/method6/enemy/player_assets.hpp"
#include "third_party/twelve_weeks_anim/anim.hpp"
#include "third_party/twelve_weeks_anim/anim-internal.hpp"
#include "partner_head_native.hpp"
#include "partner_head_history.hpp"
#include "partner_hideout_native.hpp"
#include "partner_backpack.hpp"
#include "third_party/twelve_weeks_anim/net-debug.hpp"
#include "lib/method6/enemy/player_face.hpp"
#include <array>
#include <mutex>
#include <sstream>

namespace standalone::player_draw {
extern "C" {
    std::atomic<Id> NR_ProgramEnd[100]{},NR_ProgramSerial[100]{},NR_CompletedProgram[100]{},NR_ProgramCaller{};
    std::atomic<std::uint32_t> NR_DeathPrograms,NR_WoundPrograms{},NR_HumanPrograms{};
    EndPass NR_StockProgramEnd{};
}
}
namespace standalone::partner_blend {
extern "C" {
    std::atomic<Id> NR_BlendCommand{},NR_BlendEnd{},NR_BlendSerial{},NR_BlendDone{};
    Entry NR_BlendOriginal{};
}
}
uintptr_t g_base{};
bool g_animSyncEnabled=true;
struct PartnerSampleIdentity {uintptr_t handle{};unsigned generation{};uint64_t epoch{};long publication{};};
static std::atomic<PartnerSampleIdentity> partnerSample{};
void TwBeginCapture();
uintptr_t TwLookupExact(uint32_t source,uint64_t name);
#include "third_party/twelve_weeks_anim/anim-hooks.inl"
#include "coop_revive_track_backend.inl"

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
std::array<FaceCounts,std::size(tw_face_stream::Banks)> faceCounts{};
using standalone::tw_idle_face::History;
History faceHistory[2][std::size(tw_face_stream::Banks)];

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
uintptr_t PartnerBody(uintptr_t actor,uintptr_t ac,uintptr_t skeleton,uint64_t clip,uint32_t source,const char*& reason,standalone::partner_clips::Search& search){
    reason="binding unavailable";
    if(!actor||!skeleton||!source||!clip)return 0;
    const auto instance=Rd<uintptr_t>(actor+0x1c0);
    const auto generation=Rd<uint32_t>(actor+0x94);
    const auto hierarchy=Rd<uintptr_t>(skeleton+0x50);
    const auto hierarchyId=Rd<uint32_t>(hierarchy+4);
    const auto current=[&]{
        return Current()&&actor==publishedActor[1].load()&&actor!=publishedActor[0].load()&&
            ac==Rd<uintptr_t>(actor+GO_ANIMCONTROL)&&generation==publishedGeneration[1].load()&&
            generation==Rd<uint32_t>(actor+0x94)&&instance==Rd<uintptr_t>(actor+0x1c0)&&
            skeleton==Rd<uintptr_t>(instance+0x28)&&hierarchy==Rd<uintptr_t>(instance+0xd8)&&
            hierarchy==Rd<uintptr_t>(skeleton+0x50);
    };
    if(!hierarchyId||!generation||!current())return 0;
    reason="no compatible layer table";
    const auto from=[&](uintptr_t table){
        const auto art=nr_player_assets::Clip(table,clip);
        if(art)++search.returned;
        const auto data=art?Rd<uintptr_t>(art+0x38):0;
        if(art)reason=data?"resident candidate incompatible or rebound":"asset data unavailable";
        else if(reason==std::string_view("no compatible layer table"))reason="name absent from searched layers";
        return data&&Rd<uint32_t>(art+0x50)==source&&Rd<uint32_t>(data+4)==hierarchyId&&
            Rd<uint16_t>(data+0x22)>=2&&current()?art:uintptr_t{};
    };
    const auto base=TablesForActor(actor,skeleton).table;
    const auto tableType=Rd<uintptr_t>(base);
    const auto count=Rd<uint32_t>(ac+AC_NUMLAYERS);
    const auto entries=Rd<uintptr_t>(ac+AC_LAYERARR);
    if(!tableType||!San(entries)||count>64)return 0;
    for(unsigned i=0;i<count;++i){
        const auto entry=entries+i*LE_STRIDE;
        if(!Rd<uint8_t>(entry+LE_VALID))continue;
        const auto layer=Rd<uintptr_t>(entry+LE_PTR);
        const auto table=Rd<uintptr_t>(layer+0x10);
        if(!table)continue;
        if(Rd<uintptr_t>(table)!=tableType){++search.unmatchedType;continue;}
        ++search.searched;
        const auto art=from(table);
        if(art&&entries==Rd<uintptr_t>(ac+AC_LAYERARR)&&i<Rd<uint32_t>(ac+AC_NUMLAYERS)&&
           Rd<uint8_t>(entry+LE_VALID)&&layer==Rd<uintptr_t>(entry+LE_PTR)&&table==Rd<uintptr_t>(layer+0x10)&&current())
            return art;
    }
    return 0;
}
static uintptr_t StreamSeed(uintptr_t actor,uintptr_t ac,uintptr_t skeleton,uint64_t first,uint32_t source){
    auto art=TwLookupExact(source,first);
    if(!San(art)){
        standalone::partner_clips::Search search{};
        const char* reason{};
        art=PartnerBody(actor,ac,skeleton,first,source,reason,search);
    }
    return San(art)&&Rd<uint64_t>(art+0x18)==first&&Rd<unsigned>(art+0x50)==source?art:0;
}
NumberedRole FindNumberedRole(uintptr_t actor,uintptr_t ac,uintptr_t job,uintptr_t art){
    namespace stream=standalone::body_stream;
    namespace pkg=standalone::partner_packages;
    if(!San(art))return {};
    const auto parent=Rd<uint64_t>(art+0x18);
    const auto source=Rd<unsigned>(art+0x50);
    const auto bank=pkg::ExactPackage(parent,source);
    const auto first=stream::Extend(parent,"-chunk-0");
    if(!bank.name||!std::string_view(bank.name).starts_with("anim-melee-")||!pkg::Allowed(bank.name)||
       pkg::ExactPackage(first,source).name!=bank.name)return {};
    NumberedRole role{parent,source,SkelHierId(job),PerformerFrameCount(art)};
    const auto seed=StreamSeed(actor,ac,job,first,source);
    const auto data=Rd<uintptr_t>(seed+0x38);
    if(San(data)&&Rd<unsigned>(data)==0x41430102u&&Rd<unsigned>(data+4)==role.hierarchy)
        role.seedFrames=PerformerFrameCount(seed);
    return role;
}
standalone::clicker_pose::ClipFrame NumberedRoleFrame(const NumberedRole& role,const TrackedAnim& track){
    namespace stream=standalone::body_stream;
    const auto data=Rd<uintptr_t>(track.anim+0x38);
    if(!role.parent||role.seedFrames<2||role.seedFrames>32||role.frames<2||
       Rd<uint64_t>(track.anim+0x18)!=track.sid||Rd<unsigned>(track.anim+0x50)!=role.source||
       !San(data)||Rd<unsigned>(data)!=0x41430102u||Rd<unsigned>(data+4)!=role.hierarchy)return {};
    const unsigned stride=role.seedFrames-1;
    const auto prefix=stream::Extend(role.parent,"-chunk-");
    for(unsigned ordinal=0,start=0;ordinal<=99&&start<role.frames-1u;++ordinal,start+=stride){
        char digits[3];
        const auto end=std::to_chars(digits,digits+3,ordinal).ptr;
        if(stream::Extend(prefix,{digits,static_cast<size_t>(end-digits)})!=track.sid)continue;
        const unsigned count=std::min<unsigned>(role.seedFrames,role.frames-start);
        if(PerformerFrameCount(track.anim)!=count||!std::isfinite(track.phase)||track.phase<0.f||track.phase>count-1u)return {};
        return {start+track.phase,role.frames};
    }
    return {};
}
uintptr_t StreamedBody(uintptr_t actor,uintptr_t ac,uintptr_t skeleton,uint64_t clip,uint32_t source,bool& identified,bool* queued){
    namespace stream=standalone::body_stream;
    identified=false;
    const auto parent=stream::CachedParent(clip,source);
    if(!parent.id)return 0;
    const auto generation=publishedGeneration[1].load();
    const auto bound=[&]{
        return Current()&&actor&&actor==publishedActor[1].load()&&actor!=publishedActor[0].load()&&
            generation&&generation==Rd<unsigned>(actor+0x94)&&ac==publishedAC[1].load()&&
            ac==Rd<uintptr_t>(actor+GO_ANIMCONTROL)&&skeleton&&
            skeleton==Rd<uintptr_t>(Rd<uintptr_t>(actor+0x1c0)+0x28);
    };
    if(!bound())return 0;
    const auto first=stream::Extend(parent.id,"-chunk-0");
    const auto art=StreamSeed(actor,ac,skeleton,first,source);
    if(!art){
        auto& monitor=standalone::partner_packages::monitor;
        monitor.LookupResult(monitor.Token(actor,generation),first,source,Rd<unsigned>(skeleton+SKEL_SKELID),
                             false,GetTickCount64(),standalone::partner_packages::ExactPackage);
        return 0;
    }
    const auto data=Rd<uintptr_t>(art+0x38);
    if(!San(data)||Rd<unsigned>(data)!=0x41430102u)return 0;
    const auto hierarchy=Rd<unsigned>(data+4);
    if(!hierarchy)return 0;
    thread_local std::array<stream::Request,8> known{};
    auto& request=known[parent.id%known.size()];
    if(request.parent!=parent.id||request.source!=source||request.hierarchy!=hierarchy){
        const auto rel=Rd<int64_t>(art);
        if(!rel||rel < -0x4000000||rel>0x4000000)return 0;
        stream::Request candidate{parent.id,source,hierarchy,{},parent.bank.name};
        size_t n=0;
        for(;n<candidate.name.size();++n){
            const auto c=Rd<char>(art+rel+n);
            if(!c)break;
            if(!(c=='-'||c=='_'||c=='.'||(c>='0'&&c<='9')||(c>='a'&&c<='z')||(c>='A'&&c<='Z')))return 0;
            candidate.name[n]=c;
        }
        if(n==candidate.name.size())return 0;
        const std::string_view name(candidate.name.data(),n);
        if(!name.ends_with("-chunk-0")||stream::archive::StringId(name)!=first)return 0;
        candidate.name[n-8]=0;
        if(stream::archive::StringId(candidate.name.data())!=parent.id)return 0;
        request=candidate;
    }
    const auto asset=stream::Lookup(request,clip,queued);
    identified=bound(); // The request belongs to this actor and authored hierarchy.
    return identified?asset:0;
}
// The first numbered clip is resident. Give the worker its authored stream
// while that clip is playing, before the receiver needs the next chunk.
bool WarmBodySeed(uintptr_t actor,uintptr_t ac,uintptr_t skeleton,uint64_t clip,uint32_t source){
    namespace stream=standalone::body_stream;
    struct Seed {uint64_t clip{},next{};uint32_t source{},hierarchy{};bool queued{};};
    thread_local std::array<Seed,64> cache{};
    auto& seed=cache[(clip^(clip>>32)^source)%cache.size()];
    if(seed.clip!=clip||seed.source!=source){
        seed={clip,0,source};
        uint64_t parent=clip;
        for(char c:std::string_view("0-knuhc-"))parent=(parent*0xce965057aff6957bull)^c;
        const auto bank=standalone::partner_packages::ExactPackage(parent,source);
        if(bank.name&&std::string_view(bank.name).starts_with("anim-melee-")&&
           standalone::partner_packages::ExactPackage(clip,source).name==bank.name)
            seed.next=stream::Extend(parent,"-chunk-1");
    }
    if(!seed.next)return false;
    const auto hierarchy=SkelHierId(skeleton);
    if(!hierarchy)return false;
    if(seed.hierarchy!=hierarchy){seed.hierarchy=hierarchy;seed.queued=false;}
    if(!seed.queued){
        bool identified=false;
        StreamedBody(actor,ac,skeleton,seed.next,source,identified,&seed.queued);
    }
    return seed.queued;
}
// The same facial command can select different clips on different rigs. Dynamic
// stream chunks can also be absent from every registered table on this PC.
bool FaceClip(uintptr_t actor,uintptr_t skel,uintptr_t /*table*/,uint64_t name,uint32_t source,float& phase,uintptr_t& clip,bool& effectlessFaceChunk,const char*& reason){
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
    const auto* stream=bank?tw_face_stream::ForRig(bank->skeleton,bank->hierarchy):nullptr;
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
        if(stream&&source==stream->space&&tw_face_stream::Contains(tw_face_stream::Numbered,name)){
            tw_face_stream::Request(*stream);
            const auto chunk=tw_face_stream::Lookup(*stream,name);
            usedArchive=chunk&&accept(chunk);
        }
    };
    const auto selected=nr_player_face::Resolve(track,bank,source,phase,nullptr,&TwLookupExact,describe,local);
    clip=selected.pointer;
    if(!clip)reason=!bank?"no matching face rig":!stream?"no matching face stream":
        source!=stream->space?"different face stream namespace":"no accepted face variant";
    if(clip)phase=selected.phase;
    if(stream){
        // A numbered face chunk without events changes identity about once per
        // second. Including it in RegenEffects would reset other clips' event clocks.
        effectlessFaceChunk=usedArchive||(clip&&!Rd<uintptr_t>(clip+0x58)&&tw_face_stream::Contains(tw_face_stream::Numbered,name));
        auto& counts=faceCounts[stream-tw_face_stream::Banks];
        auto& count=usedArchive?counts.archive:clip?counts.native:counts.unresolved;
        count.fetch_add(1,std::memory_order_relaxed);
    }
    return true;
}
}
namespace standalone::backpack_track {
void OwnerLayer(std::uintptr_t ac,std::uint8_t clip,float frame,unsigned n,float fps) noexcept {
    namespace bag=partner_backpack;
    if(!clip||n<2||!std::isfinite(fps)||fps<1||fps>240||!std::isfinite(frame)||frame<0||frame>n-1||
       !Current()||!ac||publishedAC[0].load()!=ac)return;
    const auto actor=publishedActor[0].load();const auto generation=publishedGeneration[0].load();
    if(actor&&generation&&Rd<unsigned>(actor+0x94)==generation)
        bag::drawing::craft.store({actor,generation,GetTickCount64(),clip,frame/(n-1),float(n-1)/fps});
}
}
namespace standalone::tw_idle_face {
static Layer Classify(std::uint64_t name) noexcept {
    struct Known {std::uint64_t sid{}; Layer layer{Layer::Other};};
    static thread_local std::array<Known,64> cache{};
    auto& last=cache[(name^(name>>32))%cache.size()];
    if(last.sid!=name){
        using namespace tw_face_stream;
        last={name,Contains(Numbered,name)?Layer::Stream:Contains(Blinks,name)?Layer::Blink:
                   Contains(Gazes,name)?Layer::Gaze:Layer::Other};
    }
    return last.layer;
}

static void Observe(unsigned seat,const std::uint32_t* words,int length,std::uintptr_t skel,std::uint32_t stamp,std::uint32_t serial) noexcept {
    if(!Current()||!San(skel)||length<4)return;
    const auto rig=Rd<std::uint32_t>(skel+SKEL_SKELID);
    const auto* stream=tw_face_stream::ForRig(rig,SkelHierId(skel));
    if(!stream)return;
    const auto bank=static_cast<unsigned>(stream-tw_face_stream::Banks);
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
            const auto layer=Classify(name);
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
// Retain the actual names and source namespaces in a physical player's completed
// template when an open bag has no matching craft sample. Nothing is sent on the wire.
static void ObserveMissingCraft(const std::uint32_t* words,int length){
    namespace e=partner_backpack::evidence;
    const auto until=e::ownerListUntil.load(std::memory_order_acquire);
    if(!until||!words||length<4)return;
    const auto now=GetTickCount64();
    if(now>=until||!Current())return;
    const auto request=e::ownerRequest.load();
    if(request.phase>=e::ownerLists.size()||publishedActor[0].load()!=request.actor||
       publishedGeneration[0].load()!=request.generation)return;
    static thread_local e::OwnerRequest previous{};static thread_local std::uint64_t next{};
    if(previous.actor==request.actor&&previous.generation==request.generation&&previous.phase==request.phase&&
       previous.art==request.art&&now<next)return;
    previous=request;next=now+200;
    e::OwnerList list{};list.request=request;list.tick=now;
    for(int at=0;at<length;){
        const auto size=CmdSize(words[at]);
        if(!size||size>static_cast<unsigned>(length-at))return;
        if(CmdOp(words[at])==OP_CLIP&&size==6){
            std::uint64_t sid{};std::memcpy(&sid,words+at+2,sizeof(sid));
            const auto source=words[at+1];
            const auto end=list.clips.begin()+list.count;
            if(std::none_of(list.clips.begin(),end,[&](const auto& clip){return clip.sid==sid&&clip.source==source;})){
                if(list.count<list.clips.size())list.clips[list.count++]={sid,source};
                else ++list.omitted;
            }
        }
        at+=size;
    }
    e::ownerLists[request.phase].store(list);
}
void OwnerTemplate(const std::uint32_t* words,int length,std::uintptr_t skeleton,std::uint32_t serial) noexcept {
    ObserveMissingCraft(words,length);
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
void ServeFaceStreams(const std::filesystem::path& gameDir,std::stop_token stop) {
    tw_face_stream::Serve(gameDir,stop,body_stream::Service);
}
std::string BodyStreamStatus(){
    std::ostringstream out;
    out<<"{\"requests\":"<<body_stream::requests.load()<<",\"ready\":"<<body_stream::ready.load()
       <<",\"failed\":"<<body_stream::failed.load()<<",\"exactLookups\":"<<body_stream::hits.load()<<",\"streams\":[";
    decltype(body_stream::slots) rows;
    {std::lock_guard lock(body_stream::mutex);rows=body_stream::slots;}
    bool first=true;
    for(const auto& row:rows){
        if(!row.request.parent)break;
        if(!first)out<<',';
        first=false;
        out<<"{\"parent\":\""<<std::hex<<row.request.parent<<std::dec<<"\",\"bank\":"<<std::quoted(row.request.bank)
           <<",\"source\":"<<row.request.source<<",\"hierarchy\":"<<row.request.hierarchy
           <<",\"requestTick\":"<<row.requestedAt<<",\"finishedTick\":"<<row.finishedAt
           <<",\"result\":"<<std::quoted(row.result)<<'}';
    }
    out<<"]}";
    return out.str();
}
std::string FaceStreamStatus(){
    std::ostringstream out;
    out<<'[';
    for(std::size_t i=0;i<std::size(tw_face_stream::Banks);++i){
        const auto& stream=tw_face_stream::Banks[i];
        const auto& counts=faceCounts[i];
        const auto ready=tw_face_stream::ReadyMembers(stream);
        if(i)out<<',';
        out<<"{\"skeleton\":"<<stream.space<<",\"archiveReady\":"<<(stream.count&&ready==stream.count?"true":"false")
           <<",\"archiveMembersReady\":"<<ready<<",\"archiveMembersTotal\":"<<stream.count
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
void SentHead(const partner_head::SampleKey& key,const partner_head::Pose& pose,partner_head::Selection target){
    partner_head::history.Sent(key,pose,target);
}
void ReceivedHead(const partner_head::SampleKey& key,const partner_head::Pose& pose){
    partner_head::history.Received(key,pose);
}
std::string HeadPoseStatus(){
    const auto local=partner_head::physicalRig.load(std::memory_order_relaxed);
    const auto source=partner_head::lastOwnerRig.load(std::memory_order_relaxed);
    const auto target=partner_head::lastDisplayRig.load(std::memory_order_relaxed);
    std::ostringstream out;
    out<<"{\"captured\":"<<partner_head::captured.load(std::memory_order_relaxed)
       <<",\"physicalSkeleton\":"<<(local>>32)<<",\"physicalHierarchy\":"<<static_cast<std::uint32_t>(local)
       <<",\"applied\":"<<partner_head::accepted.load(std::memory_order_relaxed)
       <<",\"rigRefused\":"<<partner_head::refusedRig.load(std::memory_order_relaxed)
       <<",\"ownerSkeleton\":"<<(source>>32)<<",\"ownerHierarchy\":"<<static_cast<std::uint32_t>(source)
       <<",\"displaySkeleton\":"<<(target>>32)<<",\"displayHierarchy\":"<<static_cast<std::uint32_t>(target)
       <<",\"hideoutOwnerPoseSamples\":"<<partner_hideout::samples.load()
       <<",\"hideoutObserverPoseWrites\":"<<partner_hideout::writes.load()
       <<",\"hideoutTurns\":";
    partner_head::history.Write(out);
    out<<",\"ownerSpecificBackpack\":";partner_backpack::WriteReceipt(out);out<<'}';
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
void OwnerPostFrame(uintptr_t actor){
    const auto epoch=applied.load();
    if(!Current()||!actor||publishedActor[0].load()!=actor)return;
    const auto generation=publishedGeneration[0].load();
    if(partner_hideout::collectFor.load(std::memory_order_relaxed)==actor&&
       revive_tracks::drawing.AllowsOrdinary(0,actor,generation,GetTickCount64())){
        const auto now=GetTickCount64();
        const auto look=Rd<std::uint64_t>(actor+0x180);
        const auto body=partner_hideout::Capture(actor,partner_hideout::inventoryActor.load(std::memory_order_relaxed)==actor);
        if(partner_hideout::Valid(body)&&revive_tracks::drawing.AllowsOrdinary(0,actor,generation,GetTickCount64())&&publishedActor[0].load()==actor&&Rd<unsigned>(actor+0x94)==generation&&
           Rd<std::uint64_t>(actor+0x180)==look&&Current()&&epoch==applied.load()){
            partner_hideout::owner.Put({actor,generation,look,epoch,now,body});++partner_hideout::samples;
        }
    }
    const auto before=partner_head::ReadTarget(actor);
    auto solved=partner_head::ReadSolved(actor,epoch,GetTickCount64());
    solved.target.at=solved.at;
    if(before.partnerLook&&before==partner_head::ReadTarget(actor))
        solved.target={solved.at,before.partnerLook,before.object,before.interest};
    if(solved.actor&&Current()&&applied.load()==epoch&&publishedActor[0].load()==actor&&
       publishedGeneration[0].load()==solved.generation)partner_head::completed.Set(solved);
}
void CollectHideout(uintptr_t actor){
    if(partner_hideout::collectFor.exchange(actor)!=actor)partner_hideout::owner.Clear();
}
partner_hideout::Pose SolvedHideout(uintptr_t actor){
    return partner_hideout::owner.Get(actor,Rd<unsigned>(actor+0x94),Rd<std::uint64_t>(actor+0x180),applied.load(),GetTickCount64());
}
static partner_hideout::Buffer inventoryDisplay;
void CollectInventory(uintptr_t actor){
    if(partner_hideout::inventoryActor.exchange(actor)!=actor)partner_hideout::owner.Clear();
}
void RefreshInventoryProp(uintptr_t actorOrProp){partner_backpack::RefreshMesh(actorOrProp);}
void ShowInventory(uintptr_t actor,const partner_hideout::Pose& pose){
    if(!actor||!partner_hideout::Valid(pose)){inventoryDisplay.Clear();return;}
    inventoryDisplay.Put({actor,Rd<unsigned>(actor+0x94),Rd<std::uint64_t>(actor+0x180),applied.load(),GetTickCount64(),pose});
}
void BeforeInventoryAttachments(uintptr_t actor){
    if(!actor||publishedActor[1].load()!=actor||ExclusiveFrame(actor))return;
    const auto gen=publishedGeneration[1].load();
    if(!revive_tracks::drawing.AllowsOrdinary(1,actor,gen,GetTickCount64()))return;
    const auto look=Rd<std::uint64_t>(actor+0x180),epoch=applied.load();
    const auto pose=inventoryDisplay.Get(actor,gen,look,epoch,GetTickCount64());
    if(pose.rig&&partner_hideout::Apply(actor,pose,[&]{
        return Current()&&publishedActor[1].load()==actor&&Rd<unsigned>(actor+0x94)==gen&&
               Rd<std::uint64_t>(actor+0x180)==look&&applied.load()==epoch&&
               revive_tracks::drawing.AllowsOrdinary(1,actor,gen,GetTickCount64())&&!ExclusiveFrame(actor);
    }))++partner_backpack::inventoryBodyWrites;
}
void ShowHideout(uintptr_t actor,const partner_hideout::Pose& p){
    if(!partner_hideout::Valid(p)){partner_hideout::observer.Clear();return;}
    partner_hideout::observer.Put({actor,Rd<unsigned>(actor+0x94),Rd<std::uint64_t>(actor+0x180),applied.load(),GetTickCount64(),p});
}
bool SolvedHead(uintptr_t actor,partner_head::Pose& head,float* spine20,partner_head::Selection* target){
    if(target)*target={};
    head={};
    if(!Current()||!actor||!spine20||publishedActor[0].load()!=actor)return false;
    const auto v=partner_head::completed.Get(actor,Rd<unsigned>(actor+0x94),Rd<std::uint64_t>(actor+0x180),applied.load(),GetTickCount64());
    if(!v.actor)return false;
    if(target)*target=v.target;
    head=v.pose;std::copy(v.spine.begin(),v.spine.end(),spine20);return true;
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
    const auto prior=rep.rxGen;
    const auto previousTrace=partner_input::animationPacket;
    partner_input::animationPacket=partner_input::Actor(actor);partner_input::animationPacket.seq=seq;
    NetSetRemoteAnimCmds(remoteSlot,payload.data()+head,header.bits,header.skelId,header.dictEpoch,stamp);
    partner_input::animationPacket=previousTrace;
    if(finisher_presentation::noEmptyPose&&rep.rxGen!=prior){
        const auto handle=actor?Rd<uintptr_t>(actor+0x80):0;
        partnerSample.store({handle,actor?Rd<unsigned>(actor+0x94):0,applied.load(),rep.rxGen});
    }
    return true;
}
void ApplyFrame(uintptr_t actor,const float* spine20,float weaponIk,const partner_head::Pose* head,bool supportGrip,partner_head::SampleKey sample){
    ClearOnGameThread();
    if(!actor||!Current())return;
    NetApplyRemoteAnim(remoteSlot,actor,spine20);
    NetSetPuppetWeaponIk(remoteSlot,weaponIk);
    BindSeat(1,actor);RefreshTables(actor,0);
    const auto generation=publishedGeneration[1].load();
    const auto now=GetTickCount64();
    s_replay[remoteSlot].supportGrip.store({actor,generation,supportGrip?now+100:0});
    if(head)s_replay[remoteSlot].managedSpine.store(true,std::memory_order_release);
    if(!head){partner_head::display.Retire();partner_head::history.Retire();return;}
    const partner_head::Snapshot request{actor,generation,applied.load(),Rd<std::uint64_t>(actor+0x180),now,*head,{},sample};
    partner_head::history.BeginRequest();
    if(partner_head::Valid(*head))partner_head::display.Set(request);
    partner_head::history.Request(request);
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
bool StillDrawingPerformer(uintptr_t actor,uintptr_t ac,const clicker_pose::Demand& previous){
    clicker_pose::Demand current{};
    const auto get=performerDemand.load(std::memory_order_acquire);
    const auto seat=currentSeat.load();
    return Current()&&actor&&actor==publishedActor[1].load()&&(ac==publishedAC[1].load()||(seat&&seat(1)==actor))&&
           Rd<uintptr_t>(actor+GO_ANIMCONTROL)==ac&&Rd<uint32_t>(actor+0x94)==publishedGeneration[1].load()&&
           get&&get(actor,GetTickCount64(),current)&&clicker_pose::SameStage(previous,current);
}
struct SnapshotEvidence {
    std::array<player_draw::Fact,2> store{},relaxed{},unmasked{};
    const void* owner{};
    uintptr_t actor{},rig{};
    Id scope{},epoch{},sequence{},completion{},frame{};
    unsigned generation{};
};
// A store can carry a fact across one or more draws only through an uninterrupted
// chain of completed programs for this exact partner binding.
static std::atomic<Id> partnerJobs{};
static player_draw::Fact CommandLayer(uintptr_t list,uintptr_t result,uintptr_t resource,bool diagnostic=false,
                                     SnapshotEvidence* snapshots=nullptr,bool* completeOut=nullptr,bool* bodyPredicate=nullptr,bool* maskPredicate=nullptr,unsigned* outputWriter=nullptr,standalone::rescue_trace::Layer* chosen=nullptr,
                                     standalone::rescue_trace::Program* proof=nullptr,const standalone::rescue_trace::Bite* bite=nullptr,Id rig=0){
    using player_draw::Fact;
    const auto base=Rd<uintptr_t>(list);const auto end=Rd<unsigned>(list+12);
    if(!San(base)||result<base+4||(result-base)%4||end>UINT32_MAX/4)return Fact::Unknown;
    const auto first=(result-base)/4-1;
    if(first>=end||end-first>kMaxAnimCmdDwords)return Fact::Unknown;
    thread_local std::array<std::uint32_t,kMaxAnimCmdDwords> words;
    const auto n=end-first;
    if(!SafeRW(result-4,words.data(),4*n,false))return Fact::Unknown;
    const auto hierarchy=SkelHierId(resource);
    const auto resolve=[&](Id asset){
        const auto data=San(asset)?Rd<uintptr_t>(asset+0x38):0;
        const auto clip=hierarchy&&San(data)&&Rd<unsigned>(data+4)==hierarchy?Rd<Id>(asset+0x18):0;
        return !clip?Fact::Unknown:nr_player_face::FindTrack(clip)?Fact::Unknown:Fact::Yes;
    };
    const auto program=std::span<const std::uint32_t>(words).first(n);
    if(chosen&&proof&&bite)
        *chosen=standalone::rescue_trace::CommandLayer(program,result-4,bite->life.body,rig,resource,hierarchy,
            &bite->fit,*proof,standalone::standing_draw::Memory{},[](Id name){return !!nr_player_face::FindTrack(name);});
    else if(chosen)*chosen=standalone::rescue_trace::Contributing(program,[&](Id asset)->Id{
        return resolve(asset)==Fact::Yes?Rd<Id>(asset+0x18):0;
    });
    if(!diagnostic)return player_draw::OutputLayer(program,resolve);
    bool complete{};
    const auto layer=player_draw::RecordedLayer(program,resolve,[&](Id operand,bool capture,Fact value){
        if(!snapshots)return Fact::Unknown;
        const int i=NetReplayStoreIndex(remoteSlot,operand,capture);
        if(i<0)return Fact::Unknown;
        if(capture)snapshots->store[i]=value;
        return snapshots->store[i];
    },complete,false,outputWriter);
    if(bodyPredicate&&complete){
        const auto symbolic=[&](Id asset){
            if(!San(asset))return Fact::Unknown;
            const auto sid=Rd<Id>(asset+0x18);
            return sid&&!nr_player_face::FindTrack(sid)?Fact::Yes:Fact::Unknown;
        };
        const auto probe=[&](bool assumeFeather){
            bool checked{};
            return player_draw::RecordedLayer(program,symbolic,[&](Id operand,bool capture,Fact value){
                if(!snapshots)return Fact::Unknown;
                const int i=NetReplayStoreIndex(remoteSlot,operand,capture);
                if(i<0)return Fact::Unknown;
                auto& store=assumeFeather?snapshots->unmasked:snapshots->relaxed;
                if(capture)store[i]=value;
                return store[i];
            },checked,assumeFeather);
        };
        const auto relaxed=probe(false);
        *bodyPredicate=layer==Fact::Unknown&&relaxed==Fact::Yes;
        if(maskPredicate)*maskPredicate=probe(true)==Fact::Yes&&relaxed==Fact::Unknown&&layer==Fact::Unknown;
    }
    if(completeOut)*completeOut=complete;
    return layer;
}
// Observe the final emitted program. A clip bit survives only a proven path
// to the delivered slot. Opaque snapshots and feather coverage stay unknown.
static bool PackageLayers(uintptr_t list,uintptr_t result,uintptr_t resource,uintptr_t publishedEnd,Id token,partner_packages::Layers& layers){
    using namespace partner_packages;
    using player_draw::Fact;
    thread_local Monitor::Targets targets;
    if(!monitor.TargetsFor(token,targets))return false;
    const auto base=Rd<uintptr_t>(list);const auto end=Rd<unsigned>(list+12);
    if(!San(base)||result<base+4||(result-base)%4||end>UINT32_MAX/4||end<2||base+4ull*(end-2)!=publishedEnd)return false;
    const auto first=(result-base)/4-1;
    if(first>=end||end-first>kMaxAnimCmdDwords)return false;
    thread_local std::array<unsigned,kMaxAnimCmdDwords> words;
    const auto n=end-first;
    if(!SafeRW(result-4,words.data(),4*n,false))return false;
    const auto hierarchy=SkelHierId(resource),receiver=Rd<unsigned>(resource+SKEL_SKELID);
    bool complete{};
    layers=player_draw::RecordedOutput(std::span<const unsigned>(words).first(n),[&](Id asset)->Layers{
        const auto data=San(asset)?Rd<uintptr_t>(asset+0x38):0;
        if(!hierarchy||!San(data)||Rd<unsigned>(data+4)!=hierarchy)return {};
        const auto name=Rd<Id>(asset+0x18);
        if(!name||nr_player_face::FindTrack(name))return {};
        return {Fact::Yes,targets.Match(name,Rd<unsigned>(asset+0x50),receiver)};
    },[](Id,bool,Layers){return Layers{};},complete,Layers{},Layers{Fact::No,0},partner_packages::Blend);
    return complete;
}
static Id DrawFrame(){
    const auto manager=Rd<uintptr_t>(g_base+0x4250bb0+sizeof(void*));
    return San(manager)?Rd<Id>(manager+0x48):0;
}
static void RememberRole(uintptr_t actor,uintptr_t ac,uintptr_t ctx,clicker_pose::Demand d,Id now){
    if(d.role!=clicker_pose::Role::Finisher)return;
    const auto frame=performerLastFrame[static_cast<unsigned>(d.role)].load();
    const auto count=static_cast<unsigned>(frame>>32);
    const auto sample=std::bit_cast<float>(static_cast<std::uint32_t>(frame));
    const auto instance=Rd<uintptr_t>(actor+0x1c0),resource=Rd<uintptr_t>(ctx);
    const auto hierarchy=Rd<uintptr_t>(resource+0x50);
    if(count<2||!std::isfinite(sample)||sample<0||sample>count-1||!San(instance)||!San(resource)||!San(hierarchy)||
       Rd<uintptr_t>(instance+0x28)!=resource||Rd<uintptr_t>(instance+0xd8)!=hierarchy)return;
    d.phase=sample/static_cast<float>(count-1);d.measured=true;
    knifeReturn.store({actor,ac,instance,resource,hierarchy,applied.load(),now,publishedGeneration[1].load(),d});
}
bool ReturningPerformer(uintptr_t actor,uintptr_t ac,const clicker_pose::Demand& d){
    auto k=knifeReturn.load();const auto now=GetTickCount64();
    if(!k.confirmed){
        if(!k.programSerial||player_draw::NR_CompletedProgram[1].load()!=k.programSerial)return false;
        auto confirmed=k;confirmed.confirmed=true;
        if(!knifeReturn.compare_exchange_strong(k,confirmed))return false;
        k=confirmed;
    }
    const auto watch=player_draw::watches[1].load();
    // END has its own serial, but retains the signed episode. A new stage always wins.
    const bool stage=watch.scope==d.scope&&watch.episode==d.action&&(watch.wire==d.stage||watch.ended);
    return stage&&Current()&&k.at&&now>=k.at&&now-k.at<=500&&clicker_pose::SameStage(k.pose,d)&&
        k.actor==actor&&k.control==ac&&k.epoch==applied.load()&&actor==publishedActor[1].load()&&
        Rd<uintptr_t>(actor+GO_ANIMCONTROL)==ac&&Rd<unsigned>(actor+0x94)==k.generation&&
        publishedGeneration[1].load()==k.generation&&Rd<uintptr_t>(actor+0x1c0)==k.instance&&
        Rd<uintptr_t>(k.instance+0x28)==k.resource&&Rd<uintptr_t>(k.instance+0xd8)==k.hierarchy&&
        Rd<uintptr_t>(k.resource+0x50)==k.hierarchy&&tw_player_paired::Ordinary(actor);
}
uintptr_t VictimProgram(uintptr_t actor,uintptr_t control,uintptr_t ctx,uintptr_t list,
                       const clicker_pose::Demand& demand,VictimCurrent current,bool& missing){
    return DrawPlayerRole(actor,control,ctx,list,demand,missing,false,0,current);
}
static uintptr_t VerifiedPartnerHandle(uintptr_t actor){
    const auto handle=Rd<uintptr_t>(actor+0x80);
    const auto resolve=currentSeat.load(std::memory_order_acquire);
    return San(handle)&&Rd<uintptr_t>(handle+8)==actor&&resolve&&resolve(1)==actor&&resolve(0)!=actor?handle:0;
}
static uintptr_t CreateBaseFrame(bool remote,uintptr_t actor,uintptr_t ac,uintptr_t ctx,uintptr_t list,NativeCreate original,player_draw::BaseSample& baseSample){
    if(!original)return 0;
    const auto s=remote?1u:0u;
    if(!Current()||!actor||Rd<uintptr_t>(actor+GO_ANIMCONTROL)!=ac||
       Rd<uint32_t>(actor+0x94)!=publishedGeneration[s].load(std::memory_order_acquire))return original(ac,ctx,list);
    const bool guardedPartner=remote&&finisher_presentation::noEmptyPose;
    const auto handle=guardedPartner?VerifiedPartnerHandle(actor):0;
    if(guardedPartner){
        finisher_presentation::NextPartnerDraw(handle,publishedGeneration[1].load(),GetTickCount64());
        if(!handle)return original(ac,ctx,list);
    }
    if(remote&&standalone::playback_options::Holds(actor,GetTickCount64()))return original(ac,ctx,list);
    partner_clips::Draw misses;
    // Report the builder used on this invocation alongside its completed graph.
    using Route=player_draw::BaseRoute;
    struct Outcome {
        partner_clips::Draw& draw;
        player_draw::BaseSample& sample;
        ~Outcome(){
            if(draw.bindList)sample.route=Route::Bind;
            else if(draw.held)sample.route=draw.receiverDraw?Route::Held:Route::RoleHold;
            else if(draw.published)sample={Route::Fresh,draw.publication};
        }
    } outcome{misses,baseSample};
    if(remote){
        misses.packageBinding=partner_packages::monitor.Token(actor,publishedGeneration[1].load());
        misses.tick=GetTickCount64();
        const auto watch=player_draw::DrawWatch(1,misses.tick);
        if(watch.scope&&misses.tick<=watch.through&&!watch.ended){misses.move=watch.move;misses.action=watch.episode;}
    }
    bool sharedStanding=false;
    clicker_pose::Demand demand{};
    if(remote&&g_animSyncEnabled&&actor==publishedActor[1].load(std::memory_order_acquire)){
        const auto resolve=performerDemand.load(std::memory_order_acquire);
        const auto now=GetTickCount64();
        auto& rep=s_replay[remoteSlot];
        if(coop_revive_play::performers::drawing.For(actor,publishedGeneration[1].load(),now)){
            // The current revive explicitly plays both actors on this machine.
            // Keep the native command list through the hold and its confirmed exit.
            if(rep.npcObj==actor&&rep.npcAC==ac)rep.ResetEffectHistory();
            ++coop_revive_play::performers::observedNative;
            return original(ac,ctx,list);
        }
        const bool haveDemand=resolve&&resolve(actor,now,demand);
        if(haveDemand){
            const auto watch=player_draw::DrawWatch(1,now);
            misses.move=watch.scope==demand.scope&&watch.episode==demand.action&&watch.wire==demand.stage?watch.move:0;
            misses.action=demand.action;
        }
        sharedStanding=haveDemand&&demand.role==clicker_pose::Role::GrabbedPlayer&&demand.sharedStandingLayer;
        if(sharedStanding)knifeReturn.store({});
        if(haveDemand&&!sharedStanding){
            const unsigned kind=static_cast<unsigned>(demand.role);
            if(demand.role!=clicker_pose::Role::Finisher||!clicker_pose::SameStage(knifeReturn.load().pose,demand))knifeReturn.store({});
            if(rep.npcObj==actor&&rep.npcAC==ac){
                rep.ConsumePendingClear();
                const long gen=rep.rxGen,bank=rep.rxBank;
                const long length=(bank==0||bank==1)?rep.rxLenB[bank]:0;
                if(!(gen&1)&&length>0&&length<=static_cast<long>(kMaxAnimCmdDwords)&&
                   clicker_pose::Fresh(demand,now,rep.rxAcceptedAt[bank])){
                    std::memcpy(rep.rxScratch,rep.rxCmd[bank],static_cast<size_t>(length)*4);
                    _ReadWriteBarrier();
                    bool unavailable=false;
                    if(rep.rxGen==gen&&Current()&&rep.npcObj==actor&&rep.npcAC==ac){
                        // A fresh single sample bypasses ordinary pose interpolation and audio.
                        const auto result=ReplayOntoNpc(ac,ctx,list,rep.rxScratch,static_cast<int>(length),
                                                       remoteSlot,nullptr,unavailable,&demand,false,nullptr,&misses);
                        if(result){baseSample.route=Route::SignedRole;RememberRole(actor,ac,ctx,demand,now);++performerAccepted[kind];return result;}
                    }
                }
            }
            if((demand.role==clicker_pose::Role::GrabbedPlayer||demand.measured)&&
               clicker_pose::Sample{demand.phase,demand.seconds}.Valid()){
                bool missing=false;
                bool needsNative=false;
                const auto result=DrawPlayerRole(actor,ac,ctx,list,demand,missing,false,0,nullptr,&needsNative);
                if(needsNative){++performerNative[kind];return original(ac,ctx,list);}
                if(result){baseSample.route=Route::SignedRole;RememberRole(actor,ac,ctx,demand,now);++performerRoleDrawn[kind];return result;}
                if(missing){
                    ++performerMissingAsset[kind];
                    const auto rig=Rd<uint32_t>(Rd<uintptr_t>(ctx)+SKEL_SKELID);
                    misses.Missing(demand.clip,rig,rig,partner_clips::Route::Role);
                }
            }else ++performerNoPhase[kind];
            ++performerNative[kind];
            if(handle&&rep.npcObj==actor&&rep.npcAC==ac)
                return TwCreateAnimCmds(original,ac,ctx,list,nullptr,handle,publishedGeneration[1].load(),applied.load(),true,&misses);
            return original(ac,ctx,list);
        }
        auto tail=knifeReturn.load();
        if(tail.at&&tail.actor==actor&&tail.control==ac&&tail.epoch==applied.load()&&
           tail.generation==publishedGeneration[1].load()&&now>=tail.at&&now-tail.at<=500&&tw_player_paired::Ordinary(actor)){
            const bool boundReplay=rep.npcObj==actor&&rep.npcAC==ac;
            if(boundReplay)rep.ConsumePendingClear();
            const long gen=rep.rxGen,bank=rep.rxBank;
            const long len=(bank==0||bank==1)?rep.rxLenB[bank]:0;
            if(boundReplay&&ReturningPerformer(actor,ac,tail.pose)&&!(gen&1)&&len>0&&len<=static_cast<long>(kMaxAnimCmdDwords)&&rep.rxAcceptedAt[bank]>tail.at){
                std::memcpy(rep.rxScratch,rep.rxCmd[bank],static_cast<size_t>(len)*4);
                _ReadWriteBarrier();
                bool unavailable=false;
                if(rep.rxGen==gen&&Current()){
                    const auto result=ReplayOntoNpc(ac,ctx,list,rep.rxScratch,static_cast<int>(len),remoteSlot,
                                                    nullptr,unavailable,nullptr,true,nullptr,&misses);
                    if(result){
                        rep.storeMs[0]=rep.storeMs[1]=0;rep.snapshotGeneration=0;
                        baseSample.route=Route::Recovery;knifeReturn.compare_exchange_strong(tail,KnifeReturn{});++finisherRecoveryBody;return result;
                    }
                }
            }
            const auto native=original(ac,ctx,list);
            const auto layer=CommandLayer(list,native,Rd<uintptr_t>(ctx));
            if(layer==player_draw::Fact::Yes)knifeReturn.compare_exchange_strong(tail,KnifeReturn{});
            else if(layer==player_draw::Fact::No&&Rd<uintptr_t>(ctx)==tail.resource&&ReturningPerformer(actor,ac,tail.pose)){
                bool missing=false;
                if(const auto held=DrawPlayerRole(actor,ac,ctx,list,tail.pose,missing,true,native)){misses.held=true;++finisherRecoveryHeld;return held;}
                if(missing){const auto rig=Rd<uint32_t>(Rd<uintptr_t>(ctx)+SKEL_SKELID);misses.Missing(tail.pose.clip,rig,rig,partner_clips::Route::Role);}
            }
            ++finisherRecoveryNative;return native;
        }
    }
    if(remote&&(NativeDodgePose(actor,GetTickCount64())||!tw_player_paired::Ordinary(actor))){
        if(sharedStanding)++grabSharedStock;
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
    if(sharedStanding)++grabSharedReplay;
    return TwCreateAnimCmds(original,ac,ctx,list,sharedStanding?&demand:nullptr,handle,
        handle?publishedGeneration[1].load():0,handle?applied.load():0,false,remote?&misses:nullptr,handle?DrawFrame():0);
}
static coop_revive_play::performers::DrawingLease authoredRemote;
bool ExclusiveFrame(uintptr_t actor){
    const auto gen=Rd<unsigned>(actor+0x94);
    const auto now=GetTickCount64();
    return (authoredRemote.Active()&&authoredRemote.For(actor,gen,now))||
           (coop_revive_play::performers::drawing.Active()&&coop_revive_play::performers::drawing.For(actor,gen,now));
}
void RetirePostFrame(bool owner){
    if(owner)partner_hideout::owner.Clear();else{partner_hideout::observer.Clear();inventoryDisplay.Clear();}
    if(owner)partner_head::completed.Retire();
    else{partner_head::display.Retire();partner_head::history.Retire();s_replay[remoteSlot].supportGrip.store({});NetSetPuppetWeaponIk(remoteSlot,0.f);}
}
static uintptr_t BuildFrame(bool remote,uintptr_t actor,uintptr_t ac,uintptr_t ctx,uintptr_t list,NativeCreate original,player_draw::BaseSample& baseSample){
    if(!revive_tracks::drawing.active.load(std::memory_order_acquire))return CreateBaseFrame(remote,actor,ac,ctx,list,original,baseSample);
    const unsigned seat=remote?1:0,gen=publishedGeneration[seat].load();const auto now=GetTickCount64();
    const auto f=revive_tracks::drawing.Get(seat,actor,gen,now);
    if(!f.actor||!Current()||actor!=publishedActor[seat].load()||ac!=Rd<uintptr_t>(actor+GO_ANIMCONTROL))
        return CreateBaseFrame(remote,actor,ac,ctx,list,original,baseSample);
    const auto before=Rd<unsigned>(list+12);
    // Advance and capture the ordinary graph on both roles. Its pose remains underneath
    // the temporary full-body track, ready on the first frame of a cancellation.
    const auto result=CreateBaseFrame(remote,actor,ac,ctx,list,original,baseSample);
    const auto skel=Rd<uintptr_t>(ctx);
    if(result&&f.clip<std::size(revive_tracks::Clips)&&revive_tracks::Renderable(g_base,skel,revive_tracks::Clips[f.clip])){
        const auto p=revive_tracks::Overlay(revive_tracks::Assets(),f,now,Rd<unsigned>(result),[](unsigned i){return reinterpret_cast<uintptr_t>(&revive_tracks::ArtItems[i]);});
        const auto fresh=revive_tracks::drawing.Get(seat,actor,gen,GetTickCount64());
        if(fresh.attempt==f.attempt&&fresh.clip==f.clip&&publishedActor[seat].load()==actor&&
           Rd<unsigned>(actor+0x94)==gen&&Rd<uintptr_t>(ctx)==skel&&revive_tracks::Append(list,result,before,p)){
            ++revive_tracks::draws[seat];if(remote)authoredRemote.store({actor,gen,now+100});
        }
    }
    return result;
}
#include "partner_blend_native.inl"
uintptr_t __fastcall CreateFrame(bool remote,uintptr_t actor,uintptr_t ac,uintptr_t ctx,uintptr_t list,NativeCreate original){
    const unsigned seat=remote?1:0;const auto began=GetTickCount64();
    const auto watch=player_draw::DrawWatch(seat,began);const bool observed=watch.scope&&began<=watch.through;
    const auto sequence=remote?++partnerJobs:0;
    thread_local SnapshotEvidence previous;
    const auto completed=player_draw::NR_CompletedProgram[seat].load();
    const auto attempt=standalone::rescue_trace::BeginProgram(seat);
    player_draw::NR_ProgramEnd[seat].store(0);
    const auto packageToken=observed&&remote?partner_packages::monitor.Token(actor,publishedGeneration[1].load()):0;
    const auto injury=standalone::rescue_trace::watch[seat].load();
    const bool observeChoice=injury.body&&injury.body==actor&&injury.generation==publishedGeneration[seat].load();
    const auto bite=observeChoice?standalone::rescue_trace::bite[seat].load():standalone::rescue_trace::Bite{};
    const bool fitted=observeChoice&&bite.life==injury&&bite.fit&&bite.fit.controller==ac&&began<=bite.until;
    const auto frame=(observed||observeChoice)?DrawFrame():0;
    player_draw::BaseSample baseSample{remote?player_draw::BaseRoute::Stock:player_draw::BaseRoute::Unknown};
    const auto probeFrame=remote&&partner_blend::enabled.load(std::memory_order_relaxed)?DrawFrame():0;
    Id probeSerial{};
    if(remote){
        partner_blend::NR_BlendCommand.store(0);partner_blend::NR_BlendEnd.store(0);
        probeSerial=++partner_blend::NR_BlendSerial;
    }
    const auto c=remote?partner_input::Actor(actor):partner_input::Context{};
    const auto result=BuildFrame(remote,actor,ac,ctx,list,original,baseSample);
    if(rescue_turn::enabled.load(std::memory_order_acquire)&&result&&list&&actor&&publishedActor[seat].load()==actor){
        const auto error=GetLastError();
        rescue_turn::Program program{};
        const auto gen=publishedGeneration[seat].load();
        if(rescue_turn::Watching(program,remote,gen,began)&&Rd<unsigned>(actor+0x94)==gen){
            program.key.frame=DrawFrame();
            program.baseRoute=static_cast<unsigned>(baseSample.route);
            const auto base=Rd<uintptr_t>(list);
            const auto end=Rd<unsigned>(list+12);
            if(San(base)&&result>=base+4&&(result-base)%4==0){
                const auto first=(result-base)/4-1;
                if(first<end&&end-first<=kMaxAnimCmdDwords){
                    thread_local std::array<unsigned,kMaxAnimCmdDwords> words;
                    const auto n=static_cast<unsigned>(end-first);
                    if(SafeRW(result-4,words.data(),n*4,false)){
                        rescue_turn::Inspect(program,words.data(),n,[](uint64_t art){
                            return San(art)?rescue_turn::Track{Rd<uint64_t>(art+0x18),PerformerFrameCount(art)}:
                                rescue_turn::Track{};
                        });
                        if(publishedActor[seat].load()==actor&&Rd<unsigned>(actor+0x94)==gen)
                            rescue_turn::programs.Add(program);
                    }
                }
            }
        }
        SetLastError(error);
    }
    if(remote&&result){
        if(c.life.actor){
            const auto base=Rd<uintptr_t>(list);const auto end=Rd<unsigned>(list+12);
            if(San(base)&&result>=base+4&&(result-base)%4==0){
                const auto first=(result-base)/4-1;
                if(first<end&&end-first<=kMaxAnimCmdDwords){
                    thread_local std::array<unsigned,kMaxAnimCmdDwords> traceWords;
                    const auto n=static_cast<unsigned>(end-first);
                    if(SafeRW(result-4,traceWords.data(),n*4,false)){
                        partner_input::Command(c,partner_input::Stage::DrawCommand,traceWords.data(),n);
                    }
                }
            }
        }
    }
    if(probeFrame&&probeFrame==DrawFrame())blend_probe::Arm(actor,ac,Rd<Id>(ctx),list,result,probeFrame,probeSerial,baseSample);
    if(frame&&watch==player_draw::DrawWatch(seat,began)&&actor==publishedActor[seat].load()&&
       ac==Rd<uintptr_t>(actor+GO_ANIMCONTROL)&&publishedGeneration[seat].load()==Rd<unsigned>(actor+0x94)){
        const auto rig=Rd<uintptr_t>(actor+0x1c0),resource=Rd<uintptr_t>(ctx);
        const auto epoch=applied.load();
        const auto generation=publishedGeneration[seat].load();
        const auto owner=remote?s_replay[remoteSlot].snapshotOwner:nullptr;
        SnapshotEvidence current{};
        if(owner&&previous.owner==owner&&previous.actor==actor&&previous.rig==rig&&previous.scope==watch.scope&&
           previous.epoch==epoch&&previous.generation==generation&&previous.sequence+1==sequence&&
           previous.frame<=frame&&frame-previous.frame<=1&&previous.completion&&previous.completion==completed)
            {current.store=previous.store;current.relaxed=previous.relaxed;current.unmasked=previous.unmasked;}
        current.owner=owner;current.actor=actor;current.rig=rig;current.scope=watch.scope;
        current.epoch=epoch;current.generation=generation;current.sequence=sequence;current.frame=frame;
        bool complete{},bodyPredicate{},maskPredicate{};
        unsigned outputWriter{};standalone::rescue_trace::Layer chosen{0,0,0,true};
        standalone::rescue_trace::Program proof{};
        const auto layer=CommandLayer(list,result,resource,true,remote?&current:nullptr,&complete,&bodyPredicate,&maskPredicate,
                                      remote?&outputWriter:nullptr,observeChoice?&chosen:nullptr,&proof,fitted?&bite:nullptr,rig);
        if(complete&&layer==player_draw::Fact::No)baseSample.emptyOutputWriter=outputWriter;
        const auto base=Rd<uintptr_t>(list);const auto count=Rd<unsigned>(list+12);
        const auto tailBefore=remote?knifeReturn.load():KnifeReturn{};
        const bool pendingHandback=remote&&tailBefore.programSerial&&!tailBefore.confirmed&&tailBefore.at<=began&&began-tailBefore.at<=500;
        const bool newTail=remote&&tailBefore.actor==actor&&tailBefore.control==ac&&tailBefore.at>=began;
        const auto legacy=(pendingHandback||newTail)?CommandLayer(list,result,resource):player_draw::Fact::Unknown;
        // Preserve the completion latch a pending gameplay handback would see on the original path.
        const bool publish=legacy!=player_draw::Fact::Unknown||(!pendingHandback&&(complete||layer!=player_draw::Fact::Unknown));
        player_draw::graphs[seat].store({actor,generation,frame,rig,watch.scope,watch.wire,0,player_draw::Fact::Unknown,false,false,baseSample});
        if(publish&&rig&&Rd<uintptr_t>(rig+0x28)==resource&&San(base)&&count>=2&&
           Rd<unsigned>(base+4ull*(count-2))==0x00020004&&frame==DrawFrame()){
            const auto serial=player_draw::NR_ProgramSerial[seat].fetch_add(1)+1;
            player_draw::graphs[seat].store({actor,publishedGeneration[seat].load(),frame,rig,watch.scope,watch.wire,serial,layer,bodyPredicate,maskPredicate,baseSample});
            if(observeChoice)standalone::rescue_trace::graph[seat].store({injury,frame,serial,rig,chosen,attempt,proof});
            const auto publishedEnd=base+4ull*(count-2);
            player_draw::NR_ProgramEnd[seat].store(publishedEnd);
            if(remote&&complete){current.completion=serial;previous=current;}
            if(observed&&newTail&&legacy==player_draw::Fact::Yes){
                auto tail=knifeReturn.load();
                if(!tail.programSerial&&tail.actor==actor&&tail.control==ac&&tail.at>=began&&
                   tail.pose.stage==watch.wire&&tail.pose.scope==watch.scope){
                    auto pending=tail;pending.programSerial=serial;knifeReturn.compare_exchange_strong(tail,pending);
                }
            }
            if(packageToken&&Current()&&packageToken==partner_packages::monitor.Token(actor,generation)){
                partner_packages::Layers layers{};
                if(PackageLayers(list,result,resource,publishedEnd,packageToken,layers)&&frame==DrawFrame())
                    partner_packages::graph.store({packageToken,frame,serial,rig,layers.clips,layers.body==player_draw::Fact::No,publishedEnd});
            }
        }
    }
    return result;
}
static void TraceDraw(uintptr_t actor,partner_input::Stage stage){
    const auto c=partner_input::Actor(actor);
    if(!c.life.actor||Rd<unsigned>(actor+0x94)!=c.life.generation)return;
    const auto rig=Rd<uintptr_t>(actor+0x1c0);
    if(!San(rig))return;
    const auto hierarchy=Rd<uintptr_t>(rig+0xd8),rows=Rd<uintptr_t>(rig+0xe0);
    if(!San(hierarchy)||!San(rows))return;
    partner_input::Draw(c,stage,reinterpret_cast<const partner_input::Joint*>(rows),Rd<uint16_t>(hierarchy+0x10));
}
void TraceEvaluated(uintptr_t actor,bool jobInput){
    TraceDraw(actor,jobInput?partner_input::Stage::JobInput:partner_input::Stage::DrawBefore);
}
void PostFrame(uintptr_t actor){
    if(Current()&&actor&&publishedActor[1].load(std::memory_order_acquire)==actor){
        if(ExclusiveFrame(actor)){RetirePostFrame(false);return;}
        const auto fg=Rd<uintptr_t>(actor+0x1c0),art=San(fg)?Rd<uintptr_t>(fg+0x28):0;
        const auto named=San(art)?Rd<uintptr_t>(art+0x68):0;
        const auto at=GetTickCount64();
        const auto gen=Rd<unsigned>(actor+0x94);
        const auto outfit=Rd<std::uint64_t>(actor+0x180),binding=applied.load();
        partner_head::Snapshot expired{};
        bool busy{};
        const auto publication=partner_head::history.Publication();
        const auto pose=partner_head::display.Get(actor,gen,outfit,binding,at,&expired,&busy);
        const auto request=partner_head::history.Requested(publication,actor,gen,outfit,binding,at);
        const auto& replay=s_replay[remoteSlot];
        unsigned count=replay.managedSpine.load(std::memory_order_acquire)?4u:5u;
        if(San(named)){
            count=4;
            // Legacy peers can still drive a fifth row after their animation
            // passes the native same-skeleton gate and that row is the neck.
            const auto rig=Rd<unsigned>(art+0x34);
            if(!pose.actor&&rig&&replay.acceptedSkeleton.load(std::memory_order_acquire)==rig&&Rd<unsigned>(art+0x44)>5&&
               Rd<std::uint64_t>(named+16*5)==native_join::menu::Sid("neck"))count=5;
        }
        TwPostAnim(actor,count);
        const auto generation=publishedGeneration[1].load();
        const auto look=Rd<std::uint64_t>(actor+0x180),epoch=applied.load();
        const auto idle=partner_hideout::observer.Get(actor,generation,look,epoch,GetTickCount64());
        if(idle.rig&&partner_hideout::Apply(actor,idle,[&]{return revive_tracks::drawing.AllowsOrdinary(1,actor,generation,GetTickCount64())&&
            Current()&&publishedActor[1].load()==actor&&
            Rd<unsigned>(actor+0x94)==generation&&Rd<std::uint64_t>(actor+0x180)==look&&epoch==applied.load();}))++partner_hideout::writes;
        BeforeInventoryAttachments(actor);
        const auto current=[&]{return Current()&&binding==applied.load()&&
            publishedActor[1].load()==actor&&publishedGeneration[1].load()==gen;};
        const bool written=pose.actor&&partner_head::WriteSolved(actor,pose,current);
        partner_head::history.Display(request,pose,expired,busy,written,current);
        TraceDraw(actor,partner_input::Stage::DrawAfter);
    }
}
}
