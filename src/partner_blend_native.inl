namespace blend_probe {
namespace pb=standalone::partner_blend;
using pb::Id;
using Bone=std::array<float,12>;
struct Joint {unsigned index{},group{},lane{};Bone rest{};bool mapped{};};
struct Layout {
    Id rig{},resource{},hierarchy{},names{},rest{};
    unsigned hierarchyId{};
    std::array<Joint,pb::joints> joint{};
};
static std::array<pb::Plan,2> snapshots;
static const void* snapshotOwner{};
static Id snapshotEpoch{};
static Layout layout; // Protected by trace.worker.
static Layout Map(Id rig,Id resource){
    Layout m{};m.rig=rig;m.resource=resource;m.hierarchy=Rd<Id>(resource+0x50);
    m.names=Rd<Id>(resource+0x68);m.hierarchyId=SkelHierId(resource);
    if(!San(m.hierarchy)||!San(m.names)||!m.hierarchyId)return m;
    const unsigned ref=Rd<unsigned>(m.hierarchy+0x20),seg=Rd<unsigned>(m.hierarchy+0x2c);
    if(!ref||ref>=0x1000000||!seg||seg>=0x1000000)return m;
    const auto first=m.hierarchy+seg;
    const unsigned core=Rd<std::uint16_t>(first+0x12),named=Rd<unsigned>(resource+0x44);
    if(Rd<std::uint16_t>(first)||!core||core>4096||!named||named>4096)return m;
    m.rest=m.hierarchy+ref;
    using native_join::menu::Sid;
    constexpr std::array names{Sid("spinec"),Sid("l_clavicle"),Sid("r_clavicle"),Sid("l_shoulder"),
                               Sid("r_shoulder"),Sid("l_elbow"),Sid("r_elbow")};
    for(unsigned j=0;j<names.size();++j){
        auto& q=m.joint[j];
        q.mapped=effect_row_detail::JointIndex(m.names,named,names[j],q.index)&&q.index<core&&
                 ResolveFootEffectLane(resource,names[j],q.group,q.lane)&&q.group<256&&
                 SafeRW(m.rest+sizeof(Bone)*q.index,q.rest.data(),sizeof(Bone),false);
    }
    return m;
}
static void Arm(Id actor,Id ac,Id resource,Id list,Id result,Id frame,Id serial,player_draw::BaseSample base){
    if(!frame||!result||!Current()||!San(resource)||actor!=publishedActor[1].load()||
       Rd<Id>(actor+GO_ANIMCONTROL)!=ac)return;
    const Id rig=Rd<Id>(actor+0x1c0),handle=Rd<Id>(actor+0x80);
    const unsigned gen=publishedGeneration[1].load(),end=Rd<unsigned>(list+12);
    const Id begin=Rd<Id>(list);
    if(!gen||!San(handle)||!San(rig)||Rd<unsigned>(actor+0x94)!=gen||Rd<Id>(rig+0x28)!=resource||
       !San(begin)||result<begin+4||(result-begin)%4||end<4||end>UINT32_MAX/4)return;
    const auto offset=(result-begin)/4-1;
    if(offset>=end||end-offset>1280)return;
    thread_local std::array<unsigned,1280> words;
    const auto n=static_cast<unsigned>(end-offset);
    if(!SafeRW(result-4,words.data(),4*n,false))return;
    auto& t=pb::trace;
    std::unique_lock lock(t.worker,std::try_to_lock);
    if(!lock||serial!=pb::NR_BlendSerial.load())return;
    auto& s=t.pending;
    const auto owner=s_replay[remoteSlot].snapshotOwner;
    const auto epoch=applied.load();
    const auto& prior=s.key;
    const bool continuous=owner&&owner==snapshotOwner&&epoch==snapshotEpoch&&t.serial&&t.serial+1==serial&&
        t.serial==pb::NR_BlendDone.load()&&prior.actor==actor&&prior.handle==handle&&prior.generation==gen&&
        prior.rig==rig&&prior.resource==resource&&prior.frame<=frame&&frame-prior.frame<=1;
    if(!continuous)for(auto& saved:snapshots)saved.root=saved.count=0;
    snapshotEpoch=epoch;snapshotOwner=owner;
    const bool blended=s.plan.Decode(std::span(words).first(n),[](Id asset){
        if(!San(asset))return pb::Clip{};
        const auto data=Rd<Id>(asset+0x38);
        return pb::Clip{Rd<Id>(asset+0x18),Rd<unsigned>(asset+0x50),San(data)?Rd<unsigned>(data+4):0};
    },[](Id operand,bool capture){return NetReplayStoreIndex(remoteSlot,operand,capture);},snapshots.data());
    if(!s.plan.terminated)return;
    for(unsigned i=0;i<snapshots.size();++i)if(s.plan.captureMask&(1u<<i)){
        snapshots[i].count=0;snapshots[i].root=snapshots[i].Import(s.plan,s.plan.captured[i]);
    }
    t.command=0;t.serial=serial;s.key={actor,handle,gen,frame,rig,resource};
    pb::NR_BlendEnd.store(begin+4ull*(end-2));
    if(!blended)return;
    if(layout.rig!=rig||layout.resource!=resource||layout.hierarchy!=Rd<Id>(resource+0x50)||
       layout.names!=Rd<Id>(resource+0x68)||layout.hierarchyId!=SkelHierId(resource))layout=Map(rig,resource);
    s.inputs={};s.weighted=0;s.plan.receiver=layout.hierarchyId;
    s.publication=base.publication;s.route=static_cast<unsigned>(base.route);
    const auto at=s.plan.nodes[s.plan.root].offset;
    s.slots[0]=words[at+1];s.slots[1]=words[at+2];
    t.command=result-4+4ull*at;
    pb::NR_BlendCommand.store(t.command);
}
extern "C" void NR_MeasureBlend(Id command,Id ctx){
    const auto error=GetLastError();
    struct Restore {DWORD value;~Restore(){SetLastError(value);}} restore{error};
    auto& t=pb::trace;
    std::unique_lock lock(t.worker,std::try_to_lock);
    if(!lock||t.command!=command||t.serial!=pb::NR_BlendSerial.load()||pb::NR_BlendCommand.load()!=command)return;
    auto& s=t.pending;
    if(!San(ctx)||s.key.actor!=publishedActor[1].load()||s.key.frame!=DrawFrame()||
       Rd<Id>(s.key.actor+0x1c0)!=s.key.rig||Rd<unsigned>(s.key.actor+0x94)!=s.key.generation||
       Rd<Id>(s.key.rig+0x28)!=layout.resource)return;
    const auto descriptor=Rd<Id>(ctx+0x20),buffers=Rd<Id>(ctx+8),masks=Rd<Id>(ctx+0x10);
    if(!San(descriptor)||!San(buffers)||!San(masks))return;
    const unsigned stride=Rd<unsigned char>(descriptor+4),count=Rd<std::uint16_t>(descriptor);
    const unsigned first=Rd<std::uint16_t>(descriptor+6);
    if(!stride||!count||count>128)return;
    const auto& root=s.plan.nodes[s.plan.root];
    if(Rd<unsigned>(command)!=((root.op==8?6u:12u)<<16|root.op)||
       Rd<unsigned>(command+4)!=s.slots[0]||Rd<unsigned>(command+8)!=s.slots[1]||
       Rd<unsigned>(command+12)!=root.slot||Rd<unsigned>(command+16)!=root.mode||
       Rd<unsigned>(command+20)!=std::bit_cast<unsigned>(root.weight))return;
    unsigned budget=256;
    for(unsigned j=0;j<pb::joints;++j){
        const auto& q=layout.joint[j];
        if(!q.mapped||q.index<first||q.index-first>=count||q.index-first!=q.lane)continue;
        float w=root.weight;
        if(root.op==8||FootFeatherFactor(reinterpret_cast<const unsigned*>(command),layout.resource,q.group,q.lane,budget,w)){
            s.overlayWeight[j]=w;s.weighted|=1u<<j;
        }
        for(unsigned side=0;side<2;++side){
            pb::ObserveInput(s.inputs[side],j,q.group,q.lane,Id{stride}*s.slots[side],buffers,masks,q.rest,
                [](Id at,void* dst,size_t bytes){return SafeRW(at,dst,bytes,false);});
        }
    }
}
}
