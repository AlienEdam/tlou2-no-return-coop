// The ordinary animation copy job has a separate 3x4 skin output for each
// segment. Observe the writer's destination after the stock job completes.
namespace drawing {
using namespace backpack_track;
struct Craft {Ptr actor{};unsigned generation{};std::uint64_t tick{};std::uint8_t clip{};float phase{},seconds{};};
inline std::atomic<Craft> craft{};
struct Target {
    Binding binding{};Ptr object{},group{},asset{},hier{},locals{},models{};unsigned joint{};
    std::uint64_t worn{},until{},outfit{};Handle child{};unsigned childSlot{};bool loose{};Stage stage{};Sample expected{};
};
inline Binding DrawBinding(Handle seat,bool loose){
    auto b=Bound(seat);
    if(b.prop||loose)return b;
    b=Controller(seat);std::uint8_t active{};
    if(!b.actor||mem::Resolve(b.propHandle)||!mem::Read(b.control+0x190,active)||active)return {};
    return b;
}
inline bool SameDrawBinding(const Binding& a,const Binding& b){
    if(a.prop||b.prop)return SameInstance(a,b);
    return a.actor&&a.actor==b.actor&&a.control==b.control&&Same(a.owner,b.owner)&&a.propHandle==b.propHandle;
}
inline bool SameDraw(const Target& a,const Target& b){
    return a.outfit==b.outfit&&a.child==b.child&&a.worn==b.worn&&SameDrawBinding(a.binding,b.binding)&&a.object==b.object&&a.group==b.group&&a.asset==b.asset&&
        a.hier==b.hier&&a.locals==b.locals&&a.models==b.models&&a.joint==b.joint&&a.loose==b.loose&&a.stage==b.stage;
}
struct Observation {Target target{};std::uint64_t tick{};Sample sample{};Bag locator{};std::uint64_t drawRow{};};
struct Floor {Ptr actor{},object{};unsigned generation{};std::uint64_t tick{};Point position{};};
inline std::atomic<Ptr> watched[2]{},watchedModels[2]{};
inline std::atomic<Target> targets[2]{};
inline std::atomic<Observation> latest[2]{};
inline std::atomic<Floor> floors[2]{};
inline bool NamedIndex(const MeshView& v,std::uint64_t name,unsigned& joint){
    static thread_local struct Cache {Ptr asset{},names{},hier{};std::uint64_t name{};unsigned index{},count{};} cache[4]{};
    static thread_local unsigned cursor{};
    for(const auto& entry:cache)if(entry.asset==v.asset&&entry.names==v.table&&entry.hier==v.hier&&
        entry.name==name&&entry.count==v.named){joint=entry.index;return joint<v.named;}
    unsigned index=0;
    for(;index<v.named;++index){std::uint64_t sid{};if(!mem::Read(v.table+16ull*index,sid))return false;if(sid==name)break;}
    cache[cursor++%4]={v.asset,v.table,v.hier,name,index,v.named};joint=index;return index<v.named;
}
using WornName=std::uint64_t(*)(Ptr);
inline Target Watch(unsigned seat,const Binding& bag,bool loose,Stage stage,const Sample& expected,std::uint64_t now,WornName wornName=WornPart){
    using measure::WatchGate;
    const auto missed=[seat](WatchGate why){
        measure::WatchResult(why,seat);watched[seat].store(0);return Target{};
    };
    Target target{};target.binding=bag;target.object=loose?bag.prop:bag.actor;target.loose=loose;target.stage=stage;
    target.expected=expected;target.until=now+180;
    if(bag.actor)mem::Read(bag.actor+0x180,target.outfit);
    if(!loose){
        target.worn=wornName(bag.actor);DrawParts body{};
        if(!target.worn||!Parts(bag.actor,body)||SubmittedPart(body,target.worn)!=DrawState::Visible){
            Children kids{};bool found=false;
            if(ChildrenOf(bag.actor,kids))for(unsigned which=0;which<2;++which){
                unsigned slot{};std::uint64_t name{};
                if(!StockChild(bag.actor,kids,which,slot,name)||!name)break;
                const auto child=ChildAt(kids,slot);DrawParts parts{};
                if(!child||child==bag.actor||child==bag.prop||!Parts(child,parts)||SubmittedPart(parts)!=DrawState::Visible)continue;
                auto candidate=bag;candidate.prop=child;unsigned spine{};
                if(!NamedIndex(MeshOf(candidate),Sid("spinec"),spine))continue;
                if(!mem::Read(kids.rows+0x28ull*slot+8,target.child)||mem::Resolve(target.child)!=child)continue;
                target.object=child;target.childSlot=slot;target.worn=0;found=true;break;
            }
            if(!found)return missed(WatchGate::WornSurface);
        }
    }
    auto rig=bag;rig.prop=target.object;const auto view=MeshOf(rig);
    if(!view.rows)return missed(WatchGate::Rig);
    if(!NamedIndex(view,Sid("spinec"),target.joint))return missed(WatchGate::Joint);
    if(!mem::Read(view.group+0xf0,target.models)||!target.models)return missed(WatchGate::Models);
    measure::WatchResult(loose?WatchGate::LooseReady:WatchGate::WornReady,seat);
    target.group=view.group;target.asset=view.asset;target.hier=view.hier;target.locals=view.rows;
    targets[seat].store(target);watchedModels[seat].store(target.models);watched[seat].store(view.rows);return target;
}
inline bool Visible(unsigned seat,const Target& t){
    if(!SameDrawBinding(DrawBinding(mem::Seat(seat),t.loose),t.binding))return false;
    if(t.child.slot){
        Children kids{};
        if(!ChildrenOf(t.binding.actor,kids)||ChildAt(kids,t.childSlot)!=t.object||mem::Resolve(t.child)!=t.object)return false;
    }
    Ptr group{},asset{};DrawParts draw{};
    if(!mem::Read(t.object+0x1c0,group)||group!=t.group||!mem::Read(group+0x28,asset)||asset!=t.asset||
        !Parts(t.object,draw)||SubmittedPart(draw,t.worn)!=DrawState::Visible)return false;
    const auto live=DrawBinding(mem::Seat(seat),t.loose);return SameDrawBinding(live,t.binding)&&live.active==t.loose&&live.visible==t.loose;
}
struct Output {Ptr palette{},inverse{},entry{},header{};unsigned segment{};};
inline bool OutputFor(const Target& t,Ptr ctx,Ptr src,unsigned seg,Ptr entries,Output& out){
    Ptr asset{},hier{},header{},sourceFirst{},base{};std::uint32_t offset{},bindOffset{},done{};
    std::uint16_t first{},count{},start{},available{};std::uint8_t segments{};
    if(seg>=32||!mem::Read(ctx+0xc8,done)||(done&(1u<<seg))||!mem::Read(ctx+0x10,asset)||asset!=t.asset||
       !mem::Read(asset+0x50,hier)||hier!=t.hier||!mem::Read(hier+0x16,segments)||seg>=segments||
       !mem::Read(hier+0x2c,offset)||!offset||offset>0x1000000)return false;
    const auto desc=hier+offset+32ull*seg;
    if(!mem::Read(desc,first)||!mem::Read(desc+0x10,count)||!count||t.joint<first||t.joint-first>=count||
       !mem::Read(src+0x38,sourceFirst)||!sourceFirst||!mem::Read(sourceFirst,start)||!mem::Read(sourceFirst+0x10,available)||
       first<start||first-start+count>available||!mem::Read(src+0x28,header)||!header||
       !mem::Read(header+0x28,bindOffset)||!bindOffset||bindOffset>0x1000000)return false;
    const Ptr entry=entries+32ull*seg+16;
    if(!mem::Read(entry,base)||!base)return false;
    out={base+48ull*(t.joint-first),header+bindOffset+48ull*t.joint,entry,base,seg};return true;
}
inline bool ReadDraw(unsigned seat,const Target& t,Ptr ctx,const Output& job,Sample& seen,std::uint64_t now,orientation::Skin& submitted){
    Ptr palette{};unsigned done{};auto& [inv,skin,world]=submitted;
    native_join::Body actor{};
    if(!mem::Read(ctx+0xc8,done)||!(done&(1u<<job.segment))||!mem::Read(job.entry,palette)||palette!=job.header||
       !Visible(seat,t)||!mem::Read(job.inverse,inv)||!mem::Read(job.palette,skin)||!mem::Read(t.group+0x40,world)||
       !player_math::ValidMatrix(world,1000000)||!measure::SkinOrigin(inv,skin,world,seen.world)||!RenderWorld(t.binding.actor,actor))return false;
    const auto q=Rotation(actor);
    const auto rel=player_math::Rotate({-q[0],-q[1],-q[2],q[3]},
        {seen.world[0]-actor.v[0],seen.world[1]-actor.v[1],seen.world[2]-actor.v[2],0});
    std::copy_n(rel.begin(),3,seen.relative.begin());
    seen.enabled=seen.drawn=true;seen.loose=t.loose;seen.stage=t.stage;
    seen.clip=t.expected.clip;seen.phase=t.expected.phase;seen.seconds=t.expected.seconds;
    const auto floor=floors[seat].load();
    const float dx=floor.position[0]-seen.world[0],dz=floor.position[2]-seen.world[2];
    if(floor.actor==t.binding.actor&&floor.object==t.object&&floor.generation==t.binding.owner.generation&&
       now>=floor.tick&&now-floor.tick<=300&&dx*dx+dz*dz<=.075f*.075f){
        seen.height=seen.world[1]-floor.position[1];seen.floor=true;
    }
    return Valid(seen);
}
}
inline bool ObserveBagPalette(CopyPalette copy,void* context,void* other,void* input,unsigned seg,unsigned flags,std::uint64_t& result){
    using namespace drawing;
    if(!(flags&8)||seg>=32||!input||!context||!drawTrackPeer.load(std::memory_order_relaxed))return false;
    const Ptr a=watched[0].load(),b=watched[1].load();if(!a&&!b)return false;
    measure::watchedSkinJobs.fetch_add(1,std::memory_order_relaxed);
    const auto saved=GetLastError();const Ptr ctx=reinterpret_cast<Ptr>(context),src=reinterpret_cast<Ptr>(input);
    Ptr entries{},local{},model{};
    if(!mem::Read(ctx+0x40,entries)||!entries||!mem::Read(entries,local)||!mem::Read(entries+8,model)){
        SetLastError(saved);return false;
    }
    const bool own=a&&((local&&local==a)||(model&&model==watchedModels[0].load()));
    const bool peer=b&&((local&&local==b)||(model&&model==watchedModels[1].load()));
    if(own==peer){SetLastError(saved);return false;}
    const unsigned seat=own?0:1;const auto target=targets[seat].load();Output output{};
    measure::matchingBuffers[seat].fetch_add(1,std::memory_order_relaxed);
    if((local&&target.locals!=local)||GetTickCount64()>=target.until||(model&&model!=target.models)||
       !OutputFor(target,ctx,src,seg,entries,output)){
        measure::rejectedPlan[seat].fetch_add(1,std::memory_order_relaxed);SetLastError(saved);return false;
    }
    const backpack_job::Ticket ticket{seat,backpack_job::active[seat].load(std::memory_order_acquire)};
    SetLastError(saved);result=copy(context,other,input,seg,flags);const auto error=GetLastError();
    const auto now=GetTickCount64();Sample seen{};orientation::Skin submitted{};
    const auto current=targets[seat].load();
    if(watched[seat].load()==target.locals&&SameDraw(current,target)&&now<target.until&&ReadDraw(seat,target,ctx,output,seen,now,submitted)){
        Bag locator{target.binding.art,target.loose,target.binding.option};
        native_join::Body actor{},prop{};
        if(!seat&&target.loose&&ReadBoundWorld(target.binding.actor,actor)&&ReadBoundWorld(target.binding.prop,prop))Relative(actor,prop,locator);
        const auto row=orientation::Palette(ticket,target.binding,target.loose,target.asset,submitted,now);
        latest[seat].store({target,now,seen,locator,row});++measure::paletteReads[seat];
        if(!seen.floor)++measure::floorMisses[seat];
        measure::Record(seat,seen,target.expected);
        if(target.loose&&seen.stage==Stage::Holding){
            const auto& owner=target.expected;
            const bool paired=seat&&owner.drawn&&owner.loose&&owner.stage==seen.stage;
            evidence::outfits.Draw({target.outfit,target.binding.art,seat==0},seen.relative,seen.floor,
                                   paired?&owner.relative:nullptr,paired&&owner.floor);
        }
    }else ++measure::paletteMisses[seat];
    SetLastError(error);return true;
}
#include "partner_backpack_probe_skin.inl"
// Only the retail call with a populated source reaches this wrapper. The
// scheduler's other call passes a null source and cannot write a skin.
inline std::uint64_t __fastcall CopyDrawnSegment(void* context,void* other,void* input,unsigned segment,unsigned flags){
    if(!drawTrackPeer.load(std::memory_order_relaxed))return stockSkinCopy(context,other,input,segment,flags);
    measure::paletteDispatches.fetch_add(1,std::memory_order_relaxed);
    const auto copy=[&]{
        std::uint64_t result{};
        if(ObserveBagPalette(stockSkinCopy,context,other,input,segment,flags,result))return result;
        return stockSkinCopy(context,other,input,segment,flags);
    };
    if(!probe_skin::locals.load(std::memory_order_relaxed))return copy();
    const auto saved=GetLastError();
    const auto probe=probe_skin::Before(reinterpret_cast<Ptr>(context),reinterpret_cast<Ptr>(input),segment,flags);
    SetLastError(saved);
    const auto result=copy();
    if(probe.serial){
        const auto error=GetLastError();probe_skin::After(probe,reinterpret_cast<Ptr>(context));SetLastError(error);
    }
    return result;
}
inline void CaptureDraw(Handle owner,partner_hideout::Inventory& v,std::uint64_t* selected){
    using namespace drawing;
    auto& track=v.track;track.enabled=true;
    const auto bag=DrawBinding(owner,v.bag.off);const auto now=GetTickCount64();const auto layer=craft.load();
    if(v.phase==partner_hideout::InventoryPhase::Unknown||!Same(owner,mem::Seat(0))||!bag.actor||
       v.bag.art!=bag.art||bag.active!=v.bag.off||bag.visible!=v.bag.off){
        if(v.bag.off){
            auto event=BagEvent(bag,0,track.clip);event.art=v.bag.art;event.actorGeneration=owner.generation;
            evidence::Note(evidence::Gate::OwnerBinding,event);
        }
        watched[0]=0;return;
    }
    if(partner_hideout::Acting(v.phase)&&layer.actor==bag.actor&&layer.generation==owner.generation&&now>=layer.tick&&now-layer.tick<130){
        track.clip=layer.clip;track.phase=layer.phase;track.seconds=layer.seconds;
    }
    if(v.bag.off){
        evidence::Note(track.clip?evidence::Gate::OwnerClip:evidence::Gate::OwnerClipMissing,BagEvent(bag,0,track.clip));
        if(!track.clip){
            evidence::ownerRequest.store({bag.actor,bag.art,owner.generation,static_cast<unsigned>(v.phase)});
            evidence::ownerListUntil.store(now+100,std::memory_order_release);
        }else evidence::ownerListUntil.store(0,std::memory_order_release);
    }else evidence::ownerListUntil.store(0,std::memory_order_release);
    track.loose=v.bag.off;
    track.stage=track.clip?Clips[track.clip-1].stage:static_cast<Stage>(static_cast<unsigned>(v.phase)-1);
    const auto target=Watch(0,bag,v.bag.off,track.stage,track,now);
    const auto draw=latest[0].load();
    if(!target.object||now<draw.tick||now-draw.tick>100||!SameDraw(draw.target,target))return;
    if(draw.sample.clip!=track.clip)return;
    track=draw.sample;
    if(selected)*selected=draw.drawRow;
    if(partner_hideout::Track(draw.locator))v.bag=draw.locator;
}
struct PlayRequest {Binding bag{};backpack_track::Sample sample{};std::uint64_t until{},binding{},outfit{};bool revealedWithoutProof{};std::uint64_t openingEpoch{};};
inline std::atomic<std::uint64_t> openingEpoch{1};
inline std::atomic<PlayRequest> playRequest{};
inline evidence::Event PlayEvent(const PlayRequest& request,std::uint64_t clip=0,float travel=0){
    const auto& bag=request.bag;
    return {bag.art,request.binding,GetTickCount64(),clip,bag.owner.generation,bag.propHandle.generation,
            request.sample.clip,travel,request.outfit,bag.art};
}
struct ClipProof {Handle player{},prop{};std::uint64_t binding{},until{};std::uint8_t clip{};std::uint64_t openingEpoch{};};
inline std::atomic<ClipProof> clipProof{};
inline bool Proved(const PlayRequest& r,std::uint64_t now){
    const auto proof=clipProof.load();return proof.binding==r.binding&&proof.openingEpoch==r.openingEpoch&&proof.clip==r.sample.clip&&
        Same(proof.player,r.bag.owner)&&Same(proof.prop,r.bag.propHandle)&&now<proof.until;
}
