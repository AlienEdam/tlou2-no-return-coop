// The archive supplies the first refusal sequence, model-change frame and
// first divergent frame. The handle contents and command bytes are simulated.
namespace infected_binding_tests {
using namespace r58_twin_native;
using Id=std::uint64_t;
struct Case {const char* name;Id spawner;std::uint16_t occurrence;unsigned generation,change,draw,sequence;};
constexpr Case cases[]{
    {"S0",5454861603677196160ull,0,51552,12814,12818,584},
    {"S1",5454861603677196160ull,1,51581,12815,12819,591},
    {"S2",5454861603677196160ull,2,51631,12823,12825,629},
    {"S3",5454861603677196160ull,3,51658,12823,12825,630},
    {"R0",8410816843716098218ull,0,51532,12791,12799,469},
    {"R1",8410816843716098218ull,1,51608,12815,12818,592}
};
static Id frame{};
void Run(){
    namespace ob=standalone::ordinary_binding;
    namespace oa=standalone::ordinary_animation;
    const auto previous=standalone::ordinary_transition::frameClock.exchange(+[](){return frame;});
    Begin(true,58866);phase=9.f;
    cmd::Record source{};
    Require(!JobDrewHost()&&cmd::Take(0,mapped.key.scope,nr_replay::NowUs(),source),"capture source job");
    Begin(false,58866);
    const auto initial=mapped;
    namespace trace=standalone::infected_binding;
    auto* storage=static_cast<Id*>(VirtualAlloc(nullptr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    Require(storage!=nullptr,"allocate simulated handle page");
    unsigned scope=84000,hostJobs{},oldLife{},refused{};
    for(const auto& c:cases){
        mapped=initial;mapped.key={++scope,c.spawner,c.occurrence};mapped.generation=c.generation;
        mapped.room={815,819,15,2,1};
        ob::Gate gate;gate.Open(4);mapped.admission={&gate,4};
        auto* handle=storage;handle[1]=mapped.actor;mapped.nativeHandle=Address(handle[0]);
        Set(actor.actor,0x80,mapped.nativeHandle);Set(actor.actor,0x94,c.generation);
        Set(actor.actor,0x180,mapped.look);Set(actor.actor,0x1b0,Id{0x20000});
        Set(actor.actor,0x1b8,Address(actor.control));
        const auto publish=[&](oa::Life state=oa::Life::Bound){
            const oa::Slot row{c.spawner,c.occurrence,{state,"fixture roster"}};
            cmd::SetActors(std::span(&mapped,1),false,scope,Count(),{},std::span(&row,1));cmd::Refresh(scope,Count());
        };
        frame=c.change-1;publish();
        const auto wall=nr_replay::NowUs();
        for(unsigned i=0;i<=6;++i){
            const auto ago=(6-i)*Step;
            Require(root::Push(mapped.key,i+1,FirstUs+i*Step,{},Count()-ago/1000,wall-ago),"ordinary clock");
        }
        publish();
        const auto epoch=nr_replay::captureBindings[0].load();
        auto packet=source;packet.captureUs=FirstUs;packet.spawner=c.spawner;packet.ordinal=c.occurrence;
        packet.sequence=c.sequence;
        const auto send=[&]{return cmd::ReceiveAuthenticated(scope,packet,{},Count())==cmd::Arrival::Stored;};
        // Isolate the lost endpoint. No other playable list is supplied during this gap.
        auto moved=actor.actor;
        alignas(16) std::array<std::byte,32> control{};
        Set(moved,0x1b0,Id{0x30000});Set(moved,0x1b8,Address(control));
        frame=c.change;handle[1]=Address(moved);
        const auto stored=send();
        for(;frame<c.draw;++frame)cmd::Refresh(scope,Count());
        const auto job=[&]{return JobDrewHost(false,false,0,Address(control));};
        const auto peer=job();hostJobs+=peer;
        std::printf("EARLY %s %u %u %u stored=%d host=%d\n",c.name,c.change,c.draw,c.sequence,stored,peer);
        Require(stored==peer,"actual submitted job agrees with receipt");
        Require(peer,"verified same-life move must submit a host job");
        const trace::Post post{frame,handle[1],mapped.nativeHandle,Address(actor.instance),0x30000,mapped.id,c.generation};
        unsigned reads{};
        const auto sample=[&](auto& local){++reads;local={1,2,3,4,5,6};return Id{12345};};
        trace::journal.Finish(post,sample);
        trace::journal.Finish(post,sample);
        Require(reads==1,"same-frame post attaches only once");
        Require(!send()&&!JobDrewHost(),"duplicate and stale controller refused");
        Require(nr_replay::enemyLastGood[0].pick[0]==packet.sequence,"exact command, no older hold");
        const auto stream=nr_replay::streamRevision[0].load();
        mapped.actor=handle[1];publish();
        Require(nr_replay::captureBindings[0]==epoch&&nr_replay::permission[0].actor==mapped.actor&&
                nr_replay::streamRevision[0]==stream&&job(),"script follows without losing portable history");
        auto before=nr_replay::poseRevision[0].load();
        Set(moved,0x1b0,Id{0x40000});++frame;
        Require(job()&&nr_replay::poseRevision[0]!=before&&nr_replay::streamRevision[0]==stream,
                "model-only change invalidates snapshots and keeps portable commands");
        Set(moved,0x1b8,Address(actor.control));
        Require(JobDrewHost(),"same body follows new controller before refresh");
        Set(moved,0x1b8,Address(control));
        auto other=moved;
        auto reject=[&](const char* why){
            ++frame;++packet.sequence;
            Require(!send(),why);
            oldLife+=job();++refused;
        };
        DWORD old{};
        Require(VirtualProtect(storage,4096,PAGE_NOACCESS,&old)!=0,"make handle unreadable");
        reject("unreadable handle");
        Require(VirtualProtect(storage,4096,PAGE_READWRITE,&old)!=0,"restore handle");
        Require(!send(),"unreadable handle must fence the rejected sequence");
        handle[1]=0;reject("empty handle");
        handle[1]=Address(other);
        Set(other,0x94,c.generation+1);reject("slot reuse");
        Set(other,0x94,c.generation);Set(other,0xc0,mapped.id+1);reject("different ID");
        Set(other,0xc0,mapped.id);Set(other,0x180,mapped.look+1);reject("different look");
        Set(other,0x180,mapped.look);Set(other,0x80,Id{});reject("wrong back pointer");
        Set(other,0x80,mapped.nativeHandle);Set(other,0xc,1u);reject("removed");
        Set(other,0xc,0u);Set(other,0x1c0,Id{});reject("missing rig");
        Set(other,0x1c0,Address(actor.instance));gate.Publish(true);reject("unresolved lease");gate.Open(4);
        SetRig(LocalSkin,OtherSkin,true);reject("different visible skeleton");SetRig(LocalSkin,LocalSkin,false);
        handle[1]=mapped.actor;
        Require(!send(),"restoring the body cannot reopen the refused sequence");
        ++packet.sequence;Require(send()&&job(),"a fresh compatible list resumes");
        publish(oa::Life::Terminal);reject("roster death");
        publish();reject("same occurrence stays terminal");
        cmd::SetActors({},false,scope,Count());cmd::Refresh(scope,Count());
    }
    Require(VirtualFree(storage,0,MEM_RELEASE)!=0,"release handle page");
    const auto events=trace::journal.Json();
    Require(events.find("handle unreadable")!=std::string::npos,"trace failed handle read");
    std::puts("PASS r620 unreadable handle refuses receipt and draw, then fences the sequence");
    auto ring=std::make_unique<trace::Journal>();
    trace::Event e{};e.draw=true;e.handle=1;e.binding=1;e.current=2;e.frame=3;
    ring->Record(e);
    unsigned wrong{};
    const auto late=[&](auto&){++wrong;return Id{9};};
    ring->Finish({4,2,1},late);
    ring->Finish({3,2,1},late);
    for(unsigned i=1;i<=2200;++i){e.model=i;ring->Record(e);ring->Record(e);}
    ring->Finish({3,2,1,0,2200,0,1},late);
    const auto wrapped=ring->Json();
    Require(!wrong&&wrapped.find("\"total\":2201,")!=std::string::npos&&
        wrapped.find("\"serial\":128,")!=std::string::npos&&wrapped.find("\"serial\":129,")==std::string::npos&&
        wrapped.find("\"serial\":2201,")!=std::string::npos,"bounded history drops duplicates and refuses wrong post");
    std::puts("PASS r620 trace checks same-frame joints, stale posts, generations, duplicates and ring wrap");
    standalone::ordinary_transition::frameClock=previous;
    Require(hostJobs==std::size(cases)&&oldLife==0&&refused==72,"six recovered jobs and zero old-life draws");
    std::puts("PASS r620 six early receipt and draw gaps, portable history, 72 refusals and zero old-life jobs");
}
}
