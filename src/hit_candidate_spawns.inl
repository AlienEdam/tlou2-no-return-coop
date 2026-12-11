// Included inside enemy_wound_surface with the existing manager, pose and actor accessors.
namespace candidate {
namespace hc=hit_candidates;
namespace skin=hit_visuals::skin;
using Body=identity::Body;
using Binding=hit_visuals::Owner::Binding;
struct Place {
    Id epoch{},group{},joint{};
    Body body{},owner{};
    Pose world{},local{};
    bool located{},relative{},ownerKnown{};
    hit_visuals::Key hit{};Id start{};bool ownerProvided{true};bool liveParent{};
};
struct Observing {
    hit_visuals::Key hit;Body victim;Id start;
    inline static enemy_wound_fiber::Slot<const Observing> current;
    const Observing* prior{};bool enabled{};
    Observing(hit_visuals::Key k,Body b,Id at):hit(k),victim(b),start(at),enabled(hc::settings.load(std::memory_order_relaxed)!=0){
        hit.child=0;if(enabled)prior=current.Set(this);
    }
    ~Observing(){if(enabled)current.Set(prior);}
};
inline bool Near(Pose a,Pose b){
    if(Distance2(a.point,b.point)>.0025f)return false;
    float dot{};for(unsigned i=0;i<4;++i)dot+=a.rotation[i]*b.rotation[i];
    return std::abs(dot)>.995f;
}
inline bool Placed(const Pose& expected,const Pose& actual){
    if(Distance2(expected.point,actual.point)>.000001f)return false;
    float dot{},left{},right{};
    for(unsigned i=0;i<4;++i){
        const float a=expected.rotation[i],b=actual.rotation[i];dot+=a*b;left+=a*a;right+=b*b;
    }
    return left>0&&right>0&&dot*dot>=.99998f*left*right;
}
inline bool Same(const Place& a,const Place& b){
    if(a.epoch!=b.epoch||a.group!=b.group||!a.ownerKnown||!b.ownerKnown||a.owner!=b.owner||a.ownerProvided!=b.ownerProvided||
       (a.body&&b.body&&a.body!=b.body)||a.joint!=b.joint)return false;
    if(a.body&&a.body==b.body&&a.relative&&b.relative)return Near(a.local,b.local);
    return a.located&&b.located&&Near(a.world,b.world);
}
struct Claim {
    Id serial{};Ptr slot{};unsigned generation{};bool covered{},pending{},uncertain{};
    Particle Handle()const{return {slot,generation};}
    Claim(Id id=0,Particle prior={},bool existing=false,bool waiting=false,bool unknown=false):
        serial(id),slot(prior.slot),generation(prior.generation),covered(existing),pending(waiting),uncertain(unknown){}
};
class Ledger {
    struct Row {Place place{};Id serial{},at{};Particle handle{};bool remote{},busy{},used{};};
    std::mutex gate_;std::array<Row,128> rows_{};Id serial_{},lostUntil_{};
public:
    Claim Start(const Place& p,Id now,bool remote){
        std::lock_guard lock(gate_);
        Row* free=nullptr;Row* match=nullptr;bool uncertain=false;
        for(auto& r:rows_){
            if(!r.serial||(!r.busy&&now>=r.at&&now-r.at>=enemy_wounds::LifetimeMs)){
                if(!free)free=&r;continue;
            }
            if(r.place.epoch!=p.epoch||r.place.group!=p.group||r.remote==remote||r.used)continue;
            const bool signedPair=p.hit.damage&&r.place.hit.damage;
            if(signedPair&&p.hit!=r.place.hit)continue;
            const Id onset=p.start?p.start:now,other=r.place.start?r.place.start:r.at;
            const bool sameWindow=(std::max)(onset,other)-(std::min)(onset,other)<=hit_visuals::CandidateMs;
            // The signed physical hit and resource take precedence when stock chose a different
            // local frame. Receipts cover one call each, including repeated items of the same group.
            if(signedPair||(sameWindow&&Same(r.place,p))){
                if(!match||r.serial<match->serial)match=&r;
            }else if(remote&&(!r.place.body||r.place.body==p.body)){
                // Stock may have placed this hit differently or supplied an unreadable frame.
                // It cannot be assigned to a different victim with certainty.
                uncertain=true;
            }
        }
        if(match){
            if(remote&&match->busy)return {0,{},false,true};
            match->used=true;return {0,match->handle,true};
        }
        if(remote&&(uncertain||now<lostUntil_))return {0,{},false,false,true};
        if(!free){if(!remote)lostUntil_=now+enemy_wounds::LifetimeMs;return {0,{},false,false,true};}
        *free={p,++serial_,now,{},remote,true,false};return {serial_};
    }
    void Finish(Id serial,Particle handle,bool success){
        if(!serial)return;
        std::lock_guard lock(gate_);for(auto& r:rows_)if(r.serial==serial){
            if(success){r.handle=handle;r.busy=false;}else r={};
            return;
        }
    }
};
inline Ledger ledger;

inline bool Localize(Ptr base,Body target,Place& p){
    const Ptr actor=identity::Resolve(target);Pose anchor{};
    if(!actor||!p.located)return false;
    if(p.joint){
        const auto row=skin::JointRow(base,actor,p.joint);Frame frame{};
        if(!row||!skin::JointFrame(base,row,frame)||!ReadPose(base,reinterpret_cast<Ptr>(&frame),anchor))return false;
    }else if(!ReadPose(base,actor+0x100,anchor))return false;
    p.local=Relative(anchor,p.world);p.body=target;p.relative=true;return true;
}
inline Place Inspect(Ptr base,Id epoch,Id group,const Frame* frame,const Particle* owner,bool& supported){
    Place p{};p.epoch=epoch;p.group=group;p.ownerProvided=owner!=nullptr;
    Particle h{};const auto address=reinterpret_cast<Ptr>(frame);
    if(owner&&identity::Read(reinterpret_cast<Ptr>(owner),h)){
        if(h.slot&&h.generation)p.owner=enemy_wound_actor::ResolveHandle(reinterpret_cast<Ptr>(&h));
        p.ownerKnown=(!h.slot&&!h.generation)||bool(p.owner);
    }else p.ownerKnown=!owner;
    p.located=candidatePose(base,address,p.world);
    supported=p.located&&Detached(base,address);
    if(p.located&&!supported){
        Id key{};Ptr actor{};
        const Ptr row=identity::Read(address+8,key)?skin::Transform(base,key):0;
        p.liveParent=row!=0;
        if(row&&identity::Read(row+0x68,actor)){
            p.joint=skin::JointName(base,actor,row);
            if(p.joint)p.body=identity::BodyOf(actor);
            supported=p.joint&&Localize(base,p.body,p);
        }
    }
    return p;
}
// Only the pinned attached impact producer supplies a portable instantaneous world pose.
template<class ToLocal> bool BindFrame(Ptr base,Place& p,const Binding& hit,bool supported,bool attachedImpact,ToLocal localize){
    if(p.relative)return supported&&p.body==hit.victim;
    if(!p.located)return false;
    if(supported)return localize(base,hit.victim,p);
    if(!attachedImpact||!p.liveParent||!hit.atImpact||!p.ownerProvided||!p.ownerKnown||p.owner)return false;
    // A named but nonportable stock joint can still supply an instantaneous impact.
    // Only the verified victim's own parent is interchangeable with its root here.
    if(p.joint&&(!p.body||p.body!=hit.victim))return false;
    auto root=p;root.joint=0;
    if(!localize(base,hit.victim,root))return false;
    p=root;return true;
}
template<class Stock,class InspectFrame> Particle* OnStock(Ptr base,hit_visuals::Room room,Id now,Id group,const Frame* frame,
        const Particle* owner,Particle* out,const Source* src,Stock stock,InspectFrame inspect,hit_spray_refusals::Producer caller={}){
    const DWORD incoming=GetLastError();
    bool supported=false;auto p=inspect(base,room.generation,group,frame,owner,supported);
    const auto* observer=Observing::current.Get();
    if(observer){p.hit=observer->hit;p.start=observer->start;
        if(!p.relative&&supported)Localize(base,observer->victim,p);}
    Binding hit{};
    const bool physical=src&&!src->peer&&(src->trace||src->pellet);
    if(!observer&&(!src||!src->peer)&&p.located&&!enemy_wounds::presenting){
        hit=hit_visuals::owner.CandidateBinding(group,enemy_wounds::Scope(room.link),
            {p.world.point[0],p.world.point[1],p.world.point[2]},p.owner,now,
            src?src->trace:0,src?src->pellet:0,p.relative?p.body:Body{});
    }
    const bool inspectedSupported=supported,initiallyRelative=p.relative;
    const bool initiallyOnVictim=initiallyRelative&&p.body==hit.victim;
    const bool attachedImpact=caller.rva==ImpactSpawnReturn&&caller.line==90;
    if(hit.ticket)supported=BindFrame(base,p,hit,supported,attachedImpact,Localize);
    if(!hit.ticket&&!p.relative){
        auto target=src&&src->victim?identity::BodyOf(src->victim):Body{};
        if(target&&supported)Localize(base,target,p);
    }
    const bool local=physical||hit.ticket;
    // Use the same coordinate space for a stock emitter observed on the receiving PC.
    // This changes only its local duplicate ledger, never its actual stock arguments.
    if(!local&&group==hc::groups[0]&&attachedImpact&&!p.relative&&p.liveParent&&p.joint&&p.body&&
       p.ownerProvided&&p.ownerKnown&&!p.owner){
        auto root=p;root.joint=0;
        if(Localize(base,p.body,root))p=root;
    }
    const auto reservation=local?Claim{}:ledger.Start(p,now,false);
    if(reservation.covered&&out){
        *out=LiveParticle(reservation.Handle(),group)?reservation.Handle():Particle{};
        ++hc::counts[hc::Index(group)].deduped;SetLastError(incoming);return out;
    }
    auto* result=stock();const DWORD error=GetLastError();
    Particle h{};const bool live=out&&result==out&&identity::Read(reinterpret_cast<Ptr>(out),h)&&LiveParticle(h,group);
    ledger.Finish(reservation.serial,h,live);
    if(hit.ticket){
        if(!live)hc::Refuse(group,hc::NoEmitter);
        else if(!supported||!p.relative||identity::Resolve(hit.victim)==0){
            hc::Refuse(group,hc::FrameUnknown);
            if(group==hc::groups[0]){
                hit_spray_refusals::journal.Record({now,hit.ticket,caller,p.joint,p.liveParent,hit.atImpact,
                    p.ownerProvided,p.ownerKnown,bool(p.owner),p.located,inspectedSupported,initiallyRelative,
                    initiallyOnVictim,supported,p.relative,supported&&p.relative?0:-1});
            }
        }
        else if(!p.ownerKnown||(p.owner&&p.owner!=hit.victim&&p.owner!=hit.shooter))hc::Refuse(group,hc::OwnerUnknown);
        else{
            hc::Recipe f{group,p.joint,p.local.point,p.local.rotation,
                !p.ownerProvided?hc::Owner::Null:!p.owner?hc::Owner::Empty:p.owner==hit.victim?hc::Owner::Victim:hc::Owner::Shooter};
            hit_visuals::owner.Candidate(hit,f,now);
        }
    }
    SetLastError(error);return result;
}
inline bool Make(Ptr base,Ptr row,Pose pose,Frame& frame){
    loc::detail::Parent parent{};alignas(16) native_join::Body body{};
    std::copy(pose.point.begin(),pose.point.end(),body.v.begin());std::copy(pose.rotation.begin(),pose.rotation.end(),body.v.begin()+4);
    __try{
        return reinterpret_cast<loc::detail::InitParent>(base+loc::ParentConstructor.rva)(&parent,reinterpret_cast<void*>(row))==&parent&&
            reinterpret_cast<loc::detail::MakeFrame>(base+loc::FrameConstructor.rva)(&frame,&body,&parent)==&frame;
    }__except(NR_FREEZE_FILTER(130,EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool SetWorld(Ptr base,Frame& frame,Pose pose){
    using Set=void(__fastcall*)(Frame*,const native_join::Body*);
    alignas(16) native_join::Body body{};
    std::copy(pose.point.begin(),pose.point.end(),body.v.begin());std::copy(pose.rotation.begin(),pose.rotation.end(),body.v.begin()+4);
    __try{reinterpret_cast<Set>(base+0x133e9f0)(&frame,&body);return true;}
    __except(NR_FREEZE_FILTER(130,EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool Issue(Ptr base,const Frame& frame,Id group,const Particle* owner,Particle& result){
    Defaults opts;
    __try{
        return spawn(base+Particles,&result,&frame,group,owner,&opts,reinterpret_cast<const char*>(base+0x2db49c0),0x69f)==&result&&
            LiveParticle(result,group);
    }__except(NR_FREEZE_FILTER(130,EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline enemy_wounds::Verdict Show(Ptr actor,Body body,const hc::Recipe& f,Id epoch,Id now){
    const auto n=hc::Index(f.group);
    if(!hc::Enabled(n))return {Decision::Refused,"hit candidate switch off"};
    const auto base=installed.load();
    if(!base||!Loaded(base,f.group))return {Decision::Pending,"candidate resource loading"};
    if(identity::Resolve(body)!=actor)return {Decision::Refused,"candidate victim retired"};
    const auto owner=f.owner==hc::Owner::Victim?body:f.owner==hc::Owner::Shooter?
        enemy_wound_actor::ResolveHandle(base+0x41227c0):Body{};
    if((f.owner==hc::Owner::Victim||f.owner==hc::Owner::Shooter)&&!owner)return {Decision::Refused,"candidate owner unavailable"};
    Pose local{f.point,f.rotation},anchor{},world{};Ptr row{};Frame frame{};
    const auto address=reinterpret_cast<Ptr>(&frame);
    if(f.joint){
        row=skin::JointRow(base,actor,f.joint);
        if(!row||!skin::JointFrame(base,row,frame)||!ReadPose(base,address,anchor))return {Decision::Refused,"candidate joint unavailable"};
    }else if(!ReadPose(base,actor+0x100,anchor))return {Decision::Refused,"candidate victim frame unavailable"};
    const auto expected=World(anchor,local);
    if(!b::Bounded(expected.point,100000.f)||!b::Rotation(expected.rotation)||
       !(row?SetWorld(base,frame,expected):Make(base,0,expected,frame))||!ReadPose(base,address,world)||
       !Placed(expected,world))
        return {Decision::Refused,"candidate victim frame unavailable"};
    Id parent{};
    if(row&&(!identity::Read(address+8,parent)||skin::Transform(base,parent)!=row||!skin::OnModel(actor,row)))
        return {Decision::Refused,"candidate joint unavailable"};
    Place place{epoch,f.group,f.joint,body,owner,world,local,true,true,true};
    if(const auto* observer=Observing::current.Get()){place.hit=observer->hit;place.start=observer->start;}
    place.ownerProvided=f.owner!=hc::Owner::Null;
    const auto claim=ledger.Start(place,now,true);
    if(claim.pending)return {Decision::Pending,"local candidate spawn in progress"};
    if(claim.covered){++hc::counts[n].deduped;return {Decision::Presented,nullptr,"stock already presented candidate"};}
    if(!claim.serial)return {Decision::Refused,"local candidate coverage uncertain"};
    Particle result{};
    const bool current=identity::Resolve(body)==actor&&(!owner||identity::Resolve(owner))&&
        hit_visuals::channel.CandidateRoom(GetTickCount64()).generation==epoch;
    const Particle localOwner{owner.entry,owner.generation};
    const bool ok=current&&Issue(base,frame,f.group,place.ownerProvided?&localOwner:nullptr,result);
    // An indeterminate native result must never be retried.
    ledger.Finish(claim.serial,result,current);
    if(!ok)return {Decision::Refused,"candidate native submission unverified"};
    ++hc::counts[n].presented;return {Decision::Presented,nullptr,"candidate emitter verified"};
}
}
