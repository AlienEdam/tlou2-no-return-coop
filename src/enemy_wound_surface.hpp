#pragma once
#include "hit_spray_refusals.hpp"
#include "enemy_wound_blood_scope.hpp"
#include "hit_visual_mask.hpp"
#include "hit_visual_emitters.hpp"
#include "enemy_wound_surface_pins.hpp"
#include "enemy_wound_surface_geometry.hpp"
#include "enemy_wound_wire.hpp"
#include "enemy_wound_actor.hpp"
#include "tw_player_locator.hpp"
#include "player_shot_surface_fields.hpp"
#include <intrin.h>

namespace standalone::enemy_wound_surface {
namespace identity=r15_audio::identity;
namespace loc=tw_player_locator;
namespace b=enemy_wound_blood;
using Decision=enemy_wounds::Decision;
using Frame=loc::detail::BoundFrame;
using DecalFn=void(__fastcall*)(Ptr,Id,Id,Ptr,Ptr,float);
struct alignas(16) Defaults {
    std::array<unsigned,24> words{};
    Defaults(){words[0x2c/4]=words[0x3c/4]=1;words[0x4c/4]=words[0x50/4]=UINT32_MAX;}
};
using SpawnFn=Particle*(__fastcall*)(Ptr,Particle*,const Frame*,Id,const Particle*,const void*,const char*,unsigned);
inline constexpr Ptr Particles=0x92d9720,Decals=0x93c7950;
inline std::atomic<Ptr> installed{};
inline SpawnFn spawn{};
inline DecalFn decal{};
inline std::mutex gate;
using CoveredActor=ActorKey<identity::Body>;
inline Coverage<CoveredActor> covered;
inline Submissions<CoveredActor> inFlight;
struct Submission {
    Id ticket{};
    ~Submission(){if(ticket){std::lock_guard lock(gate);inFlight.Finish(ticket);}}
};
inline std::atomic<Id> bodyFrameMiss{},unpairedOutputs{};
inline std::atomic<Id> ownerSprays{},ownerStamps{},workerStamps{},netSprays{},netStamps{},nativeMatches{},suppressedChild{};
inline std::string Status(){
    const auto n=[](const auto& x){return std::to_string(x.load(std::memory_order_relaxed));};
    return "{\"bodyOrEffectPoseMiss\":"+n(bodyFrameMiss)+",\"outputWithoutMappedTarget\":"+n(unpairedOutputs)+",\"ownerEmitters\":"+n(ownerSprays)+",\"ownerCpuStamps\":"+n(ownerStamps)+",\"workerCpuStamps\":"+
        n(workerStamps)+",\"networkEmitters\":"+n(netSprays)+",\"networkCpuStamps\":"+n(netStamps)+
        ",\"nativeMatches\":"+n(nativeMatches)+",\"replicaDerivedStampsSuppressed\":"+n(suppressedChild)+"}";
}
inline Id VisualEpoch(Id now){const auto room=hit_visuals::channel.Current(now);return room.generation?room.generation:enemy_wounds::Epoch();}
inline bool Ready(){return installed.load(std::memory_order_acquire)!=0;}
inline bool ReadPose(Ptr base,Ptr frame,Pose& pose){
    using Read=native_join::Body*(__fastcall*)(Ptr,native_join::Body*);
    alignas(16) native_join::Body body{};
    __try{
        if(!FrameParentReadable(frame,base+0x8f0b080)||reinterpret_cast<Read>(base+0x133db30)(frame,&body)!=&body||!enemy_wound_actor::CanonicalPose(body))return false;
        std::copy_n(body.v.begin(),4,pose.point.begin());std::copy_n(body.v.begin()+4,4,pose.rotation.begin());
        return b::Rotation(pose.rotation);
    }__except(NR_FREEZE_FILTER(130, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool Detached(Ptr base,Ptr frame){
    using Parent=bool(__fastcall*)(Ptr);
    __try{return FrameParentReadable(frame,base+0x8f0b080)&&!reinterpret_cast<Parent>(base+0x133e2e0)(frame);}
    __except(NR_FREEZE_FILTER(130, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool LiveParticle(Particle handle,Id group){
    Ptr object{},definition{},again{};unsigned generation{};Id sid{},asset{};
    return handle.slot&&handle.generation&&identity::Read(handle.slot,object)&&object&&identity::Read(object,generation)&&
        generation==handle.generation&&identity::Read(object+0x30,sid)&&sid==group&&
        identity::Read(object+0x48,definition)&&definition&&identity::Read(definition+8,asset)&&asset==group&&
        identity::Read(handle.slot,again)&&again==object&&identity::Read(object,generation)&&generation==handle.generation;
}
struct Response {Ptr fx{},stamp{};};
inline Response Material(Ptr base,const Fields& f,Id& surfaceClass){
    using Find=Ptr(__fastcall*)(Id);
    using Select=Response*(__fastcall*)(Response*,Id,int,bool);
    Response result{};surfaceClass=0;
    __try{
        if(!f.material)return result;
        const Ptr resource=reinterpret_cast<Find>(base+0x1650490)(f.material);
        if(!resource||!identity::Read(resource+0x50,surfaceClass)||!surfaceClass)return {};
        if(reinterpret_cast<Select>(base+0x11a4770)(&result,surfaceClass,f.effectClass,f.noMesh!=0)!=&result)return {};
        return result;
    }__except(NR_FREEZE_FILTER(130, EXCEPTION_EXECUTE_HANDLER)){return {};}
}
inline bool Approved(Ptr base,const Fields& f,Ptr* authored=nullptr){
    const bool stock=b::Known(f.kind,f.group);
    if(!f.material)return stock;
    Id surfaceClass{};const auto result=Material(base,f,surfaceClass);
    if(!result.fx)return stock;
    if(authored)identity::Read(result.fx+0x70,*authored);
    if(stock)return true;
    if(surfaceClass!=b::Sid("flesh-decal"))return false;
    if(f.kind==Kind::WorldDecal){Id group{};return result.stamp&&identity::Read(result.stamp+0x10,group)&&group==f.group;}
    for(const unsigned offset:{0x18u,0x20u,0x28u,0x30u}){
        Id group{};if(identity::Read(result.fx+offset,group)&&group==f.group)return true;
    }
    Ptr table{},entries{};int count{};
    if(!identity::Read(result.fx+0x40,table)||!table||!identity::Read(table,count)||count<0||count>64||
       !identity::Read(table+8,entries)||!entries)return false;
    for(int i=0;i<count;++i){Id group{};float chance{};const auto row=entries+16ull*static_cast<unsigned>(i);
        if(identity::Read(row,group)&&group==f.group&&identity::Read(row+8,chance)&&chance>0)return true;}
    return false;
}
struct alignas(16) Param {int type{};unsigned reserved{};Id name{};float scalar{};std::array<unsigned,3> pad{};Quad value{};};
static_assert(sizeof(Param)==0x30);
inline constexpr std::array<Id,5> ParamNames{
    0x595fdfaf4b4dc2a8ULL,0x9a4d031403cbc9aaULL,0x9478712cfd65735aULL,0xa4fb95b39470ccb5ULL,0xe759d515a0dbffe3ULL};
inline enemy_wound_fiber::ReplayIdentity materialParams;
using StampFn=bool(__fastcall*)(Ptr,const Particle*,const Frame*,const Quad*);
inline StampFn stamp{};
struct StampWitness {Id group{};Ptr frame{},face{};bool accepted{};Ptr slot{};unsigned generation{};};
inline enemy_wound_fiber::Slot<StampWitness> stamping;
struct ParentShot {
    Particle handle{};Ptr object{};Id group{},at{},epoch{};
    Source source{};identity::Body shooter{},victim{};bool replayed{},traceOnly{};
};
inline std::array<ParentShot,192> parents{};inline unsigned parentNext{};
inline std::atomic<Id> traceParentsUntil{};
inline void Remember(Particle h,const Fields& f,const Source& src,identity::Body victim,bool replayed,Id now,Id epoch,bool traceOnly=false){
    // Only projectile/gore emitters establish lineage. The decal manager pools destination handles across shots.
    if((!epoch&&!traceOnly)||(traceOnly&&(!src.trace||src.peer))||f.kind!=Kind::Spray||!h.slot||!victim)return;
    ParentShot row{h,0,f.group,now,epoch,src,identity::BodyOf(src.shooter),victim,replayed,traceOnly};
    if(!identity::Read(h.slot,row.object)||!row.object)return;
    std::lock_guard lock(gate);parents[parentNext++%parents.size()]=row;
    if(traceOnly)traceParentsUntil.store((std::max)(traceParentsUntil.load(),now+6000),std::memory_order_release);
}
inline ParentShot Worker(Ptr base,Ptr caller,Ptr returnSlot,Id now,Id epoch){
    if(!base||caller!=base+0x1b64773||!returnSlot||(!epoch&&now>traceParentsUntil.load(std::memory_order_acquire)))return {};
    // At this sole collision-worker call, caller RSP+0x70 is the source instance
    // returned for the current queue element's source pool index. The destination particle is unrelated.
    Ptr object{};if(!identity::Read(returnSlot+8+0x70,object)||!object)return {};
    ParentShot result{};
    {std::lock_guard lock(gate);for(const auto& row:parents)
        if(row.object==object&&(row.traceOnly||(epoch&&row.epoch==epoch))&&now>=row.at&&now-row.at<=6000&&row.at>=result.at)result=row;}
    if(!result.object||!LiveParticle(result.handle,result.group)||identity::Resolve(result.victim)!=result.source.victim||
       (!result.source.peer&&identity::Resolve(result.shooter)!=result.source.shooter))return {};
    return result;
}
inline bool __fastcall StampHook(Ptr manager,const Particle* particle,const Frame* frame,const Quad* color){
    const auto base=installed.load(std::memory_order_acquire);
    auto* witness=stamping.Get();
    const bool expected=witness&&reinterpret_cast<Ptr>(_ReturnAddress())==base+0x1d0460a&&manager==base+Particles&&
        witness->frame==reinterpret_cast<Ptr>(frame)&&witness->face==reinterpret_cast<Ptr>(color);
    const bool ok=stamp(manager,particle,frame,color);
    if(ok&&expected){const auto err=GetLastError();Particle h{};
        if(identity::Read(reinterpret_cast<Ptr>(particle),h)&&LiveParticle(h,witness->group)){witness->accepted=true;witness->slot=h.slot;witness->generation=h.generation;}
        SetLastError(err);}
    return ok;
}
inline void CallStamp(DecalFn stock,Ptr manager,const Fields& f,Ptr frame,Ptr face,StampWitness& w){
    w={f.group,frame,face,false};auto* prior=stamping.Set(&w);
    __try{stock(manager,f.group,f.mesh,frame,face,f.scale);}
    __finally{stamping.Set(prior);}
}
struct Values {
    enemy_wound_fiber::ReplayIdentity::Scope binding;
    explicit Values(Ptr p):binding(materialParams,p){}
};
inline bool GetParams(Ptr source,Fields& f){
    if(!source)return true;
    std::array<Param,5> rows{};if(!identity::Read(source,rows))return false;
    for(unsigned i=0;i<rows.size();++i)
        if(rows[i].type!=(i==3?2:1)||rows[i].name!=ParamNames[i])return false;
    for(unsigned i=0;i<3;++i)f.parameter[i]=rows[i].value;
    f.parameter[3]=rows[4].value;f.amount=rows[3].scalar;f.hasParams=1;return true;
}
inline std::array<Param,5> PackParams(const Fields& f){
    std::array<Param,5> rows{};
    for(unsigned i=0;i<rows.size();++i){rows[i].type=i==3?2:1;rows[i].name=ParamNames[i];}
    for(unsigned i=0;i<3;++i)rows[i].value=f.parameter[i];
    rows[3].scalar=f.amount;rows[4].value=f.parameter[3];return rows;
}
inline bool Observe(Ptr base,const Source& source,Id group,Ptr frame,Fields& out,bool fromEmitter=false){
    Pose actual{},root{};
    const auto reject=[&](const char* reason){gunshot_trace::journal.Note(source.trace,reason,group);return false;};
    const bool needsRoot=out.kind==Kind::Spray||!fromEmitter;
    if(!source.victim||!ReadPose(base,frame,actual)||(needsRoot&&!ReadPose(base,source.victim+0x100,root))){
        ++bodyFrameMiss;return reject("blood frame unreadable");
    }
    if(needsRoot&&Distance2(root.point,actual.point)>(out.kind==Kind::Spray?64.f:24.f*24.f))return reject("blood outside contact range");
    out.group=group;out.material=source.material;out.effectClass=source.effectClass;out.noMesh=source.noMesh;
    if(!Approved(base,out))return reject("blood group or material rejected");
    if(out.kind==Kind::Spray){
        actual=Relative(root,actual);
        if(!GetParams(materialParams,out))return reject("particle parameters unreadable");
    }
    out.point=actual.point;out.rotation=actual.rotation;
    return b::Valid(out)||reject("blood transform or parameters rejected");
}
inline void Witness(const Source& src,identity::Body body,const Fields& f,Particle particle,Id now,Id epoch,bool traceOnly=false){
    if(!body||identity::Resolve(body)!=src.victim){gunshot_trace::journal.Note(src.trace,"blood victim retired",f.group);return;}
    if((src.pellet||src.trace)&&!src.peer&&!enemy_wounds::presenting){
        if(auto kept=hit_visuals::owner.Stock(src.trace,src.pellet,identity::BodyOf(src.shooter),body,hit_visuals::Captured(f),now,src.parentOrdinal)){
            if(kept->waiting){auto origin=src;origin.parentOrdinal=kept->component;Remember(particle,f,origin,body,false,now,epoch);}
            return;
        }
    }
    const auto stage=f.kind==Kind::Spray?"native blood emitter":"native world stamp";
    if(traceOnly||!epoch||epoch!=VisualEpoch(now)){
        enemy_wounds::CaptureResult delivery{};
        if(!traceOnly&&!epoch&&!src.peer&&src.trace)
            delivery=enemy_wounds::Capture(src.shooter,src.victim,f,now,src.trace);
        gunshot_trace::journal.Output(src.trace,stage,f.group,delivery.serial,f);
        Remember(particle,f,src,body,false,now,epoch,true);
        if(delivery.serial){if(f.kind==Kind::Spray)++ownerSprays;else ++ownerStamps;return;}
        gunshot_trace::journal.Note(src.trace,traceOnly?"parent emitter had no signed delivery":"blood peer epoch unavailable",f.group);return;
    }
    if(src.peer){
        std::lock_guard lock(gate);covered.Add({body,epoch},f,false,now,particle);
    }else{
        const auto delivery=enemy_wounds::Capture(src.shooter,src.victim,f,now,src.trace);
        gunshot_trace::journal.Output(src.trace,stage,f.group,delivery.serial,f);
        if(!delivery.serial){
            if(!delivery.waiting)++unpairedOutputs;
            gunshot_trace::journal.Note(src.trace,delivery.reason,f.group);
            Remember(particle,f,src,body,false,now,epoch,!delivery.waiting);return;
        }
        if(f.kind==Kind::Spray)++ownerSprays;else ++ownerStamps;
    }
    Remember(particle,f,src,body,false,now,epoch);
}
inline bool MatchedPeer(const Source& src,Id now){
    return src.peer&&enemy_wounds::PeerCapable(enemy_wounds::Feature::Blood,now);
}
inline bool ObservedSkin(Ptr base,const Source& src,Ptr frame,hit_visuals::Skin& skin){
    Id key{};Pose actual{},anchor{};Frame origin{};
    if(!identity::Read(frame+8,key)||!ReadPose(base,frame,actual))return false;
    const auto row=hit_visuals::skin::Transform(base,key);
    skin.joint=hit_visuals::skin::JointName(base,src.victim,row);
    if(!skin.joint||!hit_visuals::skin::JointFrame(base,row,origin)||!ReadPose(base,reinterpret_cast<Ptr>(&origin),anchor))return false;
    const auto local=Relative(anchor,actual);
    skin.group=hit_visuals::BulletMask;skin.point=local.point;skin.rotation=local.rotation;
    if(const auto* source=hit_visuals::mask::active.Get();source&&source->actor==src.victim){
        if(!source->complete||(source->recipe.joint&&source->recipe.joint!=skin.joint)){
            gunshot_trace::journal.Note(src.trace,"mask has unrepresented authored parameters or joint",skin.group);return false;}
        skin.count=source->recipe.count;skin.params=source->recipe.params;
    }
    return hit_visuals::Valid(skin);
}
inline auto candidatePose=ReadPose;
inline auto candidateClock=GetTickCount64;
inline std::array<unsigned,4> ProducerSites(Ptr base){
    void* frames[16]{};
    const auto count=CaptureStackBackTrace(0,16,frames,nullptr);
    std::array<unsigned,4> sites{};
    std::size_t n=0;
    for(unsigned i=0;i<count&&n<sites.size();++i){
        const auto pc=reinterpret_cast<Ptr>(frames[i]);
        if(pc>base&&pc-base<0x3000000)sites[n++]=static_cast<unsigned>(pc-base);
    }
    return sites;
}
inline auto candidateProducer=ProducerSites;
inline bool Loaded(Ptr base,Id group);
#include "hit_candidate_spawns.inl"
inline Particle* __fastcall SpawnHook(Ptr manager,Particle* out,const Frame* frame,Id group,const Particle* owner,const void* opts,
                                      const char* file,unsigned line){
    const DWORD incoming=GetLastError();
    const auto returnSite=reinterpret_cast<Ptr>(_ReturnAddress());
    const auto stock=[&]{SetLastError(incoming);return spawn(manager,out,frame,group,owner,opts,file,line);};
    const auto base=installed.load(std::memory_order_acquire);
    const auto* active=Current();
    if(!base||manager!=base+Particles)return stock();
    const bool selected=hit_candidates::settings.load(std::memory_order_relaxed)&&hit_candidates::Enabled(hit_candidates::Index(group));
    const auto room=selected?hit_visuals::channel.CandidateRoom(candidateClock()):hit_visuals::Room{};
    const auto direct=[&]{
        if(!room.generation)return stock();
        SetLastError(incoming);
        return candidate::OnStock(base,room,candidateClock(),group,frame,owner,out,active,stock,candidate::Inspect,
            {returnSite>=base&&returnSite-base<0x3000000?returnSite-base:0,line});
    };
    const auto* physical=gunshot_trace::active.Get();
    if((active&&!active->peer&&(active->trace||active->pellet))||physical){
        hit_visuals::ScopedEntry(active&&active->trace?active->trace:(physical?physical->token:0),
            active?active->pellet:0,candidateClock());
    }
    if(auto* mask=hit_visuals::mask::replay.Get();mask&&group==hit_visuals::BulletMask&&out){
        const auto who=enemy_wound_actor::ResolveHandle(reinterpret_cast<Ptr>(owner));Id originalFrame{};
        const auto expected=identity::BodyOf(mask->actor);
        if(!expected||(who?who!=expected:!identity::Read(reinterpret_cast<Ptr>(frame)+8,originalFrame)||
            !hit_visuals::skin::OnModel(mask->actor,hit_visuals::skin::Transform(base,originalFrame))))return direct();
        if(mask->attempted){*out=mask->result;return out;}
        mask->attempted=true;
        auto* result=spawn(manager,out,mask->frame,group,&mask->owner,opts,file,line);const auto error=GetLastError();
        mask->verified=result==out&&identity::Read(reinterpret_cast<Ptr>(out),mask->result)&&LiveParticle(mask->result,group);
        SetLastError(error);return result;
    }
    const auto observedSpawn=[&](Id trace,Id pellet,const char* source){
        auto* result=direct();const auto error=GetLastError();
        if(group&&(trace||pellet)){
            Particle handle{};
            if(result==out&&out)identity::Read(reinterpret_cast<Ptr>(out),handle);
            hit_visuals::EmitterSample sample{{},0,group,0,handle.slot,trace,pellet,handle.generation,source};
            sample.tick=GetTickCount64();sample.caller=returnSite>=base&&returnSite-base<0x3000000?returnSite-base:0;
            sample.returnedOut=out&&result==out;sample.nativeLine=int(line);
            hit_visuals::RecordEmitter(sample);
        }
        SetLastError(error);return result;
    };
    if(active&&room.generation)return observedSpawn(active->trace,active->pellet,"stock hit candidate");
    if(!active){
        if(const auto* contact=gunshot_trace::active.Get();contact&&!stamping.Get())
            gunshot_trace::journal.Note(contact->token,"particle outside verified blood source",group);
        const auto* contact=gunshot_trace::active.Get();
        if(stamping.Get())return direct();
        if(contact)return observedSpawn(contact->token,0,"unattributed contact particle");
        const auto now=candidateClock();
        if(!group||now>hit_visuals::watchUntil.load(std::memory_order_acquire))return direct();
        Pose pose{};
        const bool located=candidatePose(base,reinterpret_cast<Ptr>(frame),pose);
        Particle spawnOwner{};
        if(located&&owner&&!identity::Read(reinterpret_cast<Ptr>(owner),spawnOwner))spawnOwner={};
        const auto ownerBody=located&&spawnOwner.slot?enemy_wound_actor::ResolveHandle(reinterpret_cast<Ptr>(&spawnOwner)):identity::Body{};
        auto* result=direct();const DWORD error=GetLastError();
        Particle h{};
        if(out&&result==out)identity::Read(reinterpret_cast<Ptr>(out),h);
        hit_visuals::EmitterSample sample{{},0,group,0,h.slot,0,0,h.generation,"nearby candidate only"};
        sample.tick=now;sample.world={pose.point[0],pose.point[1],pose.point[2]};sample.rotation=pose.rotation;
        sample.caller=returnSite>=base&&returnSite-base<0x3000000?returnSite-base:0;
        sample.nativeLine=int(line);sample.returnedOut=out&&result==out;
        sample.ownerActorSlot=ownerBody.entry;sample.ownerActorGeneration=ownerBody.generation;
        sample.ownerSlot=spawnOwner.slot;sample.ownerGeneration=spawnOwner.generation;
        if(hit_candidates::settings.load(std::memory_order_relaxed)&&hit_candidates::Index(group)<hit_candidates::groups.size())
            sample.candidateLive=LiveParticle(h,group);
        hit_visuals::NearbySpawn(sample,located,[base]{return candidateProducer(base);});
        SetLastError(error);return result;
    }
    const auto saved=GetLastError();
    if(stamping.Get()){SetLastError(saved);return direct();}
    if(group==hit_visuals::BulletMask&&hit_visuals::available){
        hit_visuals::Component component{};component.kind=hit_visuals::Kind::Skin;
        const bool observed=ObservedSkin(base,*active,reinterpret_cast<Ptr>(frame),component.skin);
        if(observed&&active->peer&&out&&hit_visuals::channel.Current(GetTickCount64()).generation){*out={};SetLastError(saved);return out;}
        SetLastError(saved);auto* result=observedSpawn(active->trace,active->pellet,"stock mask candidate");const auto after=GetLastError();Particle handle{};
        if(observed&&!active->peer&&out&&result==out&&identity::Read(reinterpret_cast<Ptr>(out),handle)&&LiveParticle(handle,group))
            hit_visuals::owner.Stock(active->trace,active->pellet,identity::BodyOf(active->shooter),identity::BodyOf(active->victim),component,GetTickCount64());
        SetLastError(after);return result;
    }
    Fields f{};f.kind=Kind::Spray;
    if(!group||(!b::Known(Kind::Spray,group)&&!active->material)){
        gunshot_trace::journal.Note(active->trace,"particle group without blood provenance",group);
        SetLastError(saved);return observedSpawn(active->trace,active->pellet,"unclassified stock particle");
    }
    if(!Observe(base,*active,group,reinterpret_cast<Ptr>(frame),f)){
        SetLastError(saved);return observedSpawn(active->trace,active->pellet,"stock frame or material refused");
    }
    if(active->peer&&out&&hit_visuals::channel.Current(GetTickCount64()).generation){
        *out={};SetLastError(saved);return out;
    }
    const auto who=identity::BodyOf(active->victim);
    const auto now=GetTickCount64(),epoch=VisualEpoch(now);
    if(!epoch&&!active->trace&&!active->pellet){SetLastError(saved);return direct();}
    // A matching live network particle can satisfy the stock caller's handle contract.
    Submission submission;
    if(out&&who&&MatchedPeer(*active,now)){
        std::lock_guard lock(gate);Particle previous{};
        if(covered.Take({who,epoch},f,true,now,previous)&&LiveParticle(previous,group)){
            *out=previous;++nativeMatches;SetLastError(saved);return out;
        }
        submission.ticket=inFlight.Start({who,epoch},f,false);
    }
    SetLastError(saved);auto* result=observedSpawn(active->trace,active->pellet,"stock spray candidate");const auto after=GetLastError();Particle h{};
    if(result==out&&identity::Read(reinterpret_cast<Ptr>(out),h)&&LiveParticle(h,group))Witness(*active,who,f,h,now,epoch);
    else gunshot_trace::journal.Note(active->trace,"particle returned no live emitter",group);
    SetLastError(after);return result;
}
inline bool SubmitDecal(DecalFn stock,Ptr manager,Id group,Id mesh,Ptr frame,Ptr face,float scale,Ptr caller,Ptr stack){
    const auto base=installed.load(std::memory_order_acquire);
    if(!base||manager!=base+Decals)return false;
    const auto now=GetTickCount64(),epoch=VisualEpoch(now);
    const auto parent=Worker(base,caller,stack,now,epoch);
    const auto* src=caller==base+0x1b64773?(parent.object?&parent.source:nullptr):Current();
    if(!src){
        if(const auto* contact=gunshot_trace::active.Get())gunshot_trace::journal.Note(contact->token,"stamp outside verified blood source",group);
        return false;
    }
    if(!group||!b::ResourceKey(mesh)){gunshot_trace::journal.Note(src->trace,"stamp lacks group or surface",group);return false;}
    if(!epoch&&!src->trace)return false;
    const auto saved=GetLastError();
    Fields f{};f.kind=Kind::WorldDecal;f.mesh=mesh;f.scale=scale;f.hasFace=face?1:0;
    if(!Detached(base,frame)||(face&&!identity::Read(face,f.face))){
        gunshot_trace::journal.Note(src->trace,"stamp has attached or unreadable surface",group);return false;
    }
    if(!Observe(base,*src,group,frame,f,parent.object!=0))return false;
    if(src->peer&&hit_visuals::channel.Current(now).generation){SetLastError(saved);return true;}
    const auto body=identity::BodyOf(src->victim);
    // A replay-created emitter's local collision would guess a landing. Only the
    // originating player's accepted CPU projection is authoritative for this emitter.
    if(parent.replayed&&body&&MatchedPeer(*src,now)){++suppressedChild;SetLastError(saved);return true;}
    Submission submission;
    if(body&&MatchedPeer(*src,now)){
        std::lock_guard lock(gate);Particle ignored{};
        if(covered.Take({body,epoch},f,true,now,ignored)){++nativeMatches;SetLastError(saved);return true;}
        if(inFlight.Busy({body,epoch},f,true)){++nativeMatches;SetLastError(saved);return true;}
        submission.ticket=inFlight.Start({body,epoch},f,false);
    }
    StampWitness w{};SetLastError(saved);CallStamp(stock,manager,f,frame,face,w);const auto after=GetLastError();
    if(!src->peer&&(src->trace||src->pellet))hit_visuals::RecordEmitter({{},0,group,0,
        w.slot,src->trace,src->pellet,w.generation,"stock pooled stamp"});
    if(w.accepted){Witness(*src,body,f,{},now,epoch,parent.traceOnly);if(parent.object)++workerStamps;}
    else gunshot_trace::journal.Note(src->trace,"CPU stamp did not accept",group);
    SetLastError(after);return true;
}
inline bool Loaded(Ptr base,Id group){
    using Find=Ptr(__fastcall*)(Ptr,Id);
    Ptr dict{},entry{},resource{},data{};
    __try{
        return group&&identity::Read(base+Particles+0x70,dict)&&dict&&
            (entry=reinterpret_cast<Find>(base+0x207e140)(dict,group))!=0&&
            identity::Read(entry+0x78,resource)&&resource&&identity::Read(resource,data)&&data;
    }__except(NR_FREEZE_FILTER(130, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline enemy_wounds::Verdict Draw(Ptr base,Ptr victim,const Fields& f,Ptr authored,Particle& result){
    using Parent=loc::detail::Parent;using Set=bool(__fastcall*)(Ptr,const Particle*,void*,int);
    using Art=bool(__fastcall*)(Ptr,const Particle*,Ptr);
    Pose world{};
    if(!OutputPose(f,[&](Pose& root){return ReadPose(base,victim+0x100,root);},world))return {Decision::Pending,"blood target frame unavailable"};
    alignas(16) native_join::Body pose{};
    std::copy(world.point.begin(),world.point.end(),pose.v.begin());std::copy(world.rotation.begin(),world.rotation.end(),pose.v.begin()+4);
    Parent parent{};Frame frame{};Particle empty{};Defaults defaults;auto params=PackParams(f);
    __try{
        if(reinterpret_cast<loc::detail::InitParent>(base+loc::ParentConstructor.rva)(&parent,nullptr)!=&parent||
           reinterpret_cast<loc::detail::MakeFrame>(base+loc::FrameConstructor.rva)(&frame,&pose,&parent)!=&frame)
            return {Decision::Refused,"native blood frame construction failed"};
        if(f.kind==Kind::WorldDecal){
            StampWitness w{};CallStamp(decal,base+Decals,f,reinterpret_cast<Ptr>(&frame),f.hasFace?reinterpret_cast<Ptr>(&f.face):0,w);
            result={w.slot,w.generation};
            return w.accepted?enemy_wounds::Verdict{Decision::Presented}:enemy_wounds::Verdict{Decision::Refused,"stock decal rejected the projection"};
        }
        if(spawn(base+Particles,&result,&frame,f.group,&empty,&defaults,reinterpret_cast<const char*>(base+0x2db49c0),0x69f)!=&result||
           !LiveParticle(result,f.group))return {Decision::Refused,"stock particle manager returned no matching live emitter"};
        if(authored)reinterpret_cast<Art>(base+0x1b5d4f0)(base+Particles,&result,authored);
        if(f.hasParams)reinterpret_cast<Set>(base+0x1b5d2b0)(base+Particles,&result,params.data(),5);
        return Decision::Presented;
    }__except(NR_FREEZE_FILTER(130, EXCEPTION_EXECUTE_HANDLER)){return {Decision::Refused,"native blood renderer faulted"};}
}
inline enemy_wounds::Verdict Present(Ptr victim,const Fields& f,bool perHit=false,Particle* issued=nullptr){
    const auto base=installed.load(std::memory_order_acquire);
    if(!base||!b::Valid(f))return {Decision::Refused,"invalid observer blood effect"};
    Ptr authored{};if(!Approved(base,f,&authored))return {Decision::Refused,"blood group unavailable on local material"};
    const auto body=identity::BodyOf(victim);
    if(!body||identity::Resolve(body)!=victim)return {Decision::Refused,"blood target identity changed"};
    const auto now=GetTickCount64(),epoch=VisualEpoch(now);if(!epoch)return {Decision::Refused,"blood negotiation ended"};
    Particle h{};const CoveredActor key{body,epoch};
    if(f.kind==Kind::Spray&&!Loaded(base,f.group))return {Decision::Pending,"blood particle resource loading"};
    Submission submission;bool matched=false;
    {std::lock_guard lock(gate);
        matched=!perHit&&covered.Take(key,f,false,now,h);
        if(!matched){
            if(inFlight.Busy(key,f,false))return {Decision::Pending,"matching blood submission in progress"};
            submission.ticket=inFlight.Start(key,f,true);
            if(!submission.ticket)return {Decision::Pending,"blood submission slots occupied"};
        }
    }
    if(matched){
        if(f.kind==Kind::Spray&&LiveParticle(h,f.group))
            Remember(h,f,{0,victim,0,f.material,f.effectClass,f.noMesh,true},body,true,now,epoch);
        ++nativeMatches;return {Decision::Presented,nullptr,"matching local blood submission"};
    }
    if(identity::Resolve(body)!=victim||epoch!=VisualEpoch(now))return {Decision::Refused,"blood target or room changed"};
    const auto drawn=Draw(base,victim,f,authored,h);
    if(issued)*issued=h;
    if(drawn!=Decision::Presented)return drawn;
    if(!perHit){std::lock_guard lock(gate);covered.Add(key,f,true,now,h);}
    if(f.kind==Kind::Spray){++netSprays;Remember(h,f,{0,victim,0,f.material,f.effectClass,f.noMesh,true},body,true,now,epoch);}
    else ++netStamps;
    return {Decision::Presented,nullptr,f.kind==Kind::Spray?"stock emitter handle verified":"stock surface submission accepted"};
}
inline void Install(Ptr base,DecalFn stock){
    if(Ready()||!stock||!Verify(base))return;
    if(MH_CreateHook(reinterpret_cast<void*>(base+SpawnRva),reinterpret_cast<void*>(&SpawnHook),
                     reinterpret_cast<void**>(&spawn))!=MH_OK)return;
    if(MH_CreateHook(reinterpret_cast<void*>(base+0x1b54570),reinterpret_cast<void*>(&StampHook),
                     reinterpret_cast<void**>(&stamp))!=MH_OK){
        MH_RemoveHook(reinterpret_cast<void*>(base+SpawnRva));spawn=nullptr;return;
    }
    decal=stock;installed.store(base,std::memory_order_release);
}
} // namespace standalone::enemy_wound_surface
