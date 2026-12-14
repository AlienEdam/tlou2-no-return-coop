// Compiled in the native animation fixture translation unit to exercise the same game-job callbacks.
namespace r58_twin_native {
using Tape=std::array<cmd::Record,6>;
constexpr std::uint32_t LocalSkin=0x2696d0b4,OtherSkin=0x74ee4562,FirstUs=3120000,Step=16000;
static LocalRig actor;
static std::array<std::uint8_t,0x70> visibleSkin{};
static bool host{};
static unsigned stockCalls{};
static float phase{};
static cmd::Actor mapped{};

void SetRig(std::uint32_t jobId,std::uint32_t visibleId,bool overrideSkin){
    Set(actor.skel,0x34,jobId);Set(actor.skel,0x48,72u);
    Set(visibleSkin,0x34,visibleId);
    Set(actor.instance,0x1b0,overrideSkin?Address(visibleSkin):std::uintptr_t{});
    Set(actor.clip,nr_census::ClipSkelId,jobId);
    Set(actor.clip,nr_census::ClipNameId,std::uint64_t{99});
}
std::uintptr_t __fastcall NativeJob(std::uintptr_t,std::uintptr_t,std::uintptr_t list){
    auto& job=*reinterpret_cast<Job*>(list);auto words=reinterpret_cast<std::uint32_t*>(job.buffer);
    const std::array<std::uint32_t,10> native{nr_census::MakeCmd(nr_census::OpHeader,2),1,
        nr_census::MakeCmd(nr_census::OpClip,6),0,0,0,0,nr_replay::U(host?phase:41.f),nr_census::MakeCmd(nr_census::OpTerm,2),0};
    std::memcpy(words,native.data(),sizeof(native));
    const auto clip=Address(actor.clip);std::memcpy(words+4,&clip,sizeof(clip));
    job.cursor=10;++stockCalls;return list+12;
}
void Begin(bool isHost,std::uint64_t enemy){
    host=isHost;nr_census::original=&NativeJob;
    nr_census::armed=true;nr_replay::on=true;nr_replay::enemySendEveryList=true;
    root::EnableFrameClock(true);
    const auto guestId=enemy==58866?54788ull:706ull;
    mapped={{0x5801,0x9250,static_cast<std::uint16_t>(enemy==58866?7:8)},Address(actor.actor),
        isHost?enemy:guestId,91,6,false,false,isHost?guestId:enemy};
    mapped.human=enemy==70001;nr_replay::humans=true;
    mapped.ordinaryTwin=true;Set(actor.actor,0x94,mapped.generation);Set(actor.actor,0xc0,mapped.id);
    SetRig(LocalSkin,LocalSkin,false);
    cmd::SetActors(std::span(&mapped,1),isHost,mapped.key.scope,Count());cmd::Refresh(mapped.key.scope,Count());
}
bool JobDrewHost(bool changeDuringLookup=false,bool woundOpportunity=false,std::uintptr_t jobSkeleton=0,std::uintptr_t jobControl=0){
    std::array<std::uint32_t,128> words{};Job job{Address(words),static_cast<unsigned>(words.size())};const auto before=stockCalls;
    auto skel=jobSkeleton?jobSkeleton:Address(actor.skel);
    auto lookup=[&](std::uint32_t id,std::uint64_t clip){
        if(changeDuringLookup)Set(visibleSkin,0x34,OtherSkin);
        std::uint32_t clipSkeleton{};nr_replay::ReadD(Address(actor.clip)+nr_census::ClipSkelId,clipSkeleton);
        return id==clipSkeleton&&clip==99?Address(actor.clip):std::uintptr_t{};
    };
    bool fromPeer{};
    const auto result=nr_census::BuildJob(jobControl?jobControl:Address(actor.control),Address(skel),Address(job),lookup,woundOpportunity,&fromPeer);
    Require(result&&job.cursor==10,"game job must finish once with a usable list");
    std::uintptr_t actual{};std::memcpy(&actual,words.data()+4,sizeof(actual));
    Require(actual==Address(actor.clip),"game received the clip from this process");
    const bool stock=stockCalls==before+1;
    Require(fromPeer==!stock,"the recorded writer matches the actual native invocation");
    Require(stock||stockCalls==before,"native builder called twice");
    if(!host)Require(stock==(nr_replay::F(words[7])==41.f),"destination clip phase identifies who built the submitted commands");
    return !stock;
}
Tape Capture(){
    Tape tape{};
    for(unsigned i=0;i<tape.size();++i){
        // A source with an unpublished or changed appearance explicitly releases its last delivered poses.
        const auto source=i==1?OtherSkin:LocalSkin;
        SetRig(source,i==3?OtherSkin:source,i==3);
        if(i==4)Set(actor.skel,0x48,0u);
        phase=static_cast<float>(i+2);
        Require(!JobDrewHost()&&cmd::Take(0,mapped.key.scope,nr_replay::NowUs(),tape[i]),"capture a new host job through the ordinary publisher");
        tape[i].captureUs=FirstUs+i*Step;
        const auto* bytes=tape[i].payload.data();auto size=tape[i].payload.size();nr_replay::human::Rig sent{};
        Require(nr_replay::human::Unwrap(bytes,size,sent),"published list or native marker decodes");
        const bool unknown=i==3||i==4;
        Require(unknown?(!size&&!sent):(size&&sent.skeleton==source),"authenticated payload preserves the source skin or releases it");
    }
    Require(nr_replay::twinUnknownSource==2,"two independent sources of missing rig proof");
    return tape;
}
void OpeningFrames(const Tape& tape){
    const auto initial=mapped;
    unsigned testScope{};
    const auto publish=[](std::uint64_t now){
        cmd::SetActors(std::span(&mapped,1),false,mapped.key.scope,now);
        cmd::Refresh(mapped.key.scope,now);
    };
    const auto fresh=[&]{
        mapped=initial;mapped.key.scope+=++testScope;mapped.room={815,819,15,2,1};
        publish(Count());
    };
    const auto send=[&](const cmd::Record& frame){
        return cmd::ReceiveAuthenticated(mapped.key.scope,frame,{},Count());
    };
    const auto roots=[](root::Key key,std::uint32_t start){
        const auto wall=nr_replay::NowUs(),ms=Count();
        for(unsigned i=0;i<=6;++i){
            const auto ago=(6-i)*Step;
            Require(root::Push(key,i+1,start+i*Step,{},ms-ago/1000,wall-ago),"opening test movement sample");
        }
    };
    auto stored=cmd::StoredLists();
    fresh();
    Require(send(tape[2])==cmd::Arrival::Buffered&&send(tape[0])==cmd::Arrival::Buffered,"out-of-order opening commands wait for their clock");
    Require(send(tape[2])==cmd::Arrival::Refused,"a repeated opening sequence has one place in the queue");
    auto other=mapped.key;++other.occurrence;
    roots(other,FirstUs);publish(Count());
    Require(cmd::StoredLists()==stored&&!JobDrewHost(),"another enemy's movement cannot show a pending clip");
    roots(mapped.key,FirstUs);publish(Count());
    Require(cmd::StoredLists()==stored+2&&JobDrewHost(),"both original commands are stored in source order and the guest draws the host clip");
    Require(send(tape[0])==cmd::Arrival::Refused,"a replay cannot apply a committed opening twice");

    fresh();stored=cmd::StoredLists();
    Require(send(tape[0])==cmd::Arrival::Buffered,"opening list precedes an immediate newly arrived command");
    roots(mapped.key,FirstUs);
    Require(send(tape[2])==cmd::Arrival::Stored&&cmd::StoredLists()==stored+2,"flush the earlier table before the next incoming command");

    fresh();stored=cmd::StoredLists();
    Require(send(tape[0])==cmd::Arrival::Buffered&&send(tape[3])==cmd::Arrival::Buffered,"native release supersedes pending animation");
    Require(send(tape[0])==cmd::Arrival::Refused,"an earlier clip cannot undo a pending native release");
    roots(mapped.key,FirstUs);publish(Count());
    Require(cmd::StoredLists()==stored+1&&!JobDrewHost(),"a source release before the first root leaves the guest job in control");

    fresh();stored=cmd::StoredLists();
    Require(send(tape[0])==cmd::Arrival::Buffered,"bind a new opening list");
    mapped.ownedHere=true;publish(Count());
    mapped.ownedHere=false;roots(mapped.key,FirstUs);publish(Count());
    Require(cmd::StoredLists()==stored&&!JobDrewHost(),"P2 starting a local move cancels the queued host clip");

    fresh();
    Require(send(tape[0])==cmd::Arrival::Buffered,"opening list before body replacement");
    ++mapped.peerId;publish(Count());roots(mapped.key,FirstUs);publish(Count());
    Require(cmd::StoredLists()==stored&&!JobDrewHost(),"a replacement binding never inherits its predecessor's opening");

    fresh();
    Require(send(tape[0])==cmd::Arrival::Buffered,"opening list before expiration");
    publish(Count()+151);roots(mapped.key,FirstUs);publish(Count());
    Require(cmd::StoredLists()==stored,"a delayed root cannot revive an expired action");

    fresh();
    Require(send(tape[0])==cmd::Arrival::Buffered,"same enemy with an unrelated source time");
    roots(mapped.key,FirstUs+2000000);publish(Count());
    Require(cmd::StoredLists()==stored&&!JobDrewHost(),"the same key with a distant source clock cannot revive a stale action");

    fresh();auto invalid=tape[0];invalid.payload.resize(1);
    Require(send(invalid)==cmd::Arrival::Refused,"truncated rig metadata cannot occupy an opening slot");
    mapped.room={};publish(Count());
    Require(send(tape[0])==cmd::Arrival::Refused,"unconfirmed enemy bindings cannot hold opening animation");
}
void Replay(const Tape& tape){
    const auto wall=nr_replay::NowUs();
    const auto first=wall-7*Step-32000;
    auto positionAt=[&](unsigned i){
        root::Pose pose{};pose.position[0]=static_cast<float>(3+i);
        const auto at=first+i*Step;
        Require(root::Push(mapped.key,i+1,FirstUs+i*Step,pose,Count()-(wall-at)/1000,at),"accept a new position even when the drawing job uses local animation");
    };
    // The renderer looks behind the newest root. Warm it past the test clips before exercising arbitrary packet reordering.
    for(unsigned i=0;i<=6;++i)positionAt(i);
    auto submit=[&](unsigned i){
        const auto ms=Count();
        Require(cmd::ReceiveAuthenticated(mapped.key.scope,tape[i],{},ms)==cmd::Arrival::Stored,"receive a verified ordinary host command");
        cmd::Refresh(mapped.key.scope,Count());
    };
    submit(0);
    Require(JobDrewHost(),"known matching skeleton with the default resource draws the remote animation");
    SetRig(LocalSkin,OtherSkin,true);
    Require(!JobDrewHost(),"visible skeleton can differ from the job resource before another packet arrives");
    SetRig(LocalSkin,LocalSkin,true);
    Require(!JobDrewHost(true),"a change during clip lookup returns to the local job before committing");
    SetRig(LocalSkin,LocalSkin,true);
    if(mapped.human)submit(1);
    else{
        const auto stored=cmd::StoredLists();
        Require(cmd::ReceiveAuthenticated(mapped.key.scope,tape[1],{},Count())==cmd::Arrival::Refused&&
                cmd::StoredLists()==stored&&JobDrewHost(),"a foreign sender skeleton cannot replace the last matched infected list");
        SetRig(LocalSkin,OtherSkin,true);
    }
    Require(!JobDrewHost(),"both nonzero Jackson skeletons differ on this runner");
    root::Display before{},after{};
    Require(root::Sample(mapped.key,nr_replay::NowUs(),before),"guest can still resolve the runner's position");
    positionAt(7);
    const auto deadline=Count()+125;
    do{
        Sleep(1);
        Require(root::Sample(mapped.key,nr_replay::NowUs(),after),"guest root persists across a native drawing job");
    }while(after.pose.position[0]<=before.pose.position[0]+.01f&&Count()<deadline);
    Require(after.pose.position[0]>before.pose.position[0]+.01f&&!JobDrewHost(),"host root advances while the guest still animates the same runner locally");
    auto untagged=tape[2];untagged.payload.erase(untagged.payload.begin(),untagged.payload.begin()+nr_replay::human::HeaderBytes);
    Require(cmd::ReceiveAuthenticated(mapped.key.scope,untagged,{},Count())==cmd::Arrival::Refused,"an untagged list cannot acquire the ordinary renderer");
    SetRig(LocalSkin,LocalSkin,true);
    submit(2);
    Require(JobDrewHost(),"source returns to the current local skeleton");
    if(!mapped.human){
        Require(!JobDrewHost(false,true),"the wound can give one ordinary native graph its turn");
        Require(JobDrewHost(),"the following ordinary command uses the owner's still-available graph");
    }
    Require(cmd::ReceiveAuthenticated(mapped.key.scope,tape[1],{},Count())==cmd::Arrival::Refused&&JobDrewHost(),"an older mismatched list cannot blank a newer matching draw");
    submit(3);
    Require(!JobDrewHost(),"unknown source appearance clears the previously held host clip");
    submit(4);
    Require(!JobDrewHost(),"unknown joint layout leaves the guest's native animation active");
    submit(5);
    Require(JobDrewHost(),"same-skeleton drawing recovers after consecutive native markers");
    Require(cmd::ReceiveAuthenticated(mapped.key.scope,tape[3],{},Count())==cmd::Arrival::Refused&&JobDrewHost(),"a late native marker cannot cancel recovery");
    SetRig(LocalSkin,0,true);
    Require(!JobDrewHost(),"a present visible resource with no ID cannot fall back to the job resource");
    SetRig(LocalSkin,LocalSkin,true);
    // A receiver may reuse a previous list while the clock lock is busy. That path must also check the current body.
    AcquireSRWLockExclusive(&nr_replay::humanRxLocks[0]);
    SetRig(LocalSkin,OtherSkin,true);
    const bool held=JobDrewHost();
    ReleaseSRWLockExclusive(&nr_replay::humanRxLocks[0]);
    Require(!held,"a last-good hold cannot feed a different visible skeleton");
    Require(nr_replay::twinNativeJobs>=6,"ordinary job refusals are visible in the paired recorder");
    mapped.ownedHere=true;
    cmd::SetActors(std::span(&mapped,1),false,mapped.key.scope,Count());cmd::Refresh(mapped.key.scope,Count());
    Require(!JobDrewHost()&&!cmd::Store(mapped.key.scope,tape.back()),"P2 retains its local attack and refuses host animation while it owns the runner");
}
}
