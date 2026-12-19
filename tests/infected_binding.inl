#include <thread>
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
static std::atomic<bool> dead{};
static bool __fastcall Dead(Id){return dead;}
static auto History(){
    const auto& q=nr_replay::rx[0];
    std::vector<unsigned char> bytes(sizeof(q));
    std::memcpy(bytes.data(),&q,bytes.size());
    return bytes;
}
void Run(){
    namespace ob=standalone::ordinary_binding;
    namespace oa=standalone::ordinary_animation;
    const auto previous=standalone::ordinary_transition::frameClock.exchange(+[](){return frame;});
    Begin(true,58866);phase=9.f;
    cmd::Record source{};
    Require(!JobDrewHost()&&cmd::Take(0,mapped.key.scope,nr_replay::NowUs(),source),"capture source job");
    Begin(false,58866);
    const auto initial=mapped;
    namespace retail=standalone::enemy_death::retail;
    const auto base=reinterpret_cast<Id>(&Dead)-retail::Predicate;
    cmd::EnableDeathPresentation(base,true);
    Set(actor.actor,0,base+retail::Classes[0]);Set(actor.actor,0x610,Address(dead));
    namespace trace=standalone::infected_binding;
    auto* storage=static_cast<Id*>(VirtualAlloc(nullptr,8192,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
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
        auto* retired=storage+512;
        std::memcpy(retired,actor.actor.data(),actor.actor.size());
        mapped.actor=handle[1]=Address(*retired);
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
        const auto beforeMove=History();
        packet.sequence-=2;
        dead=true;
        Require(!send()&&nr_replay::twinReceivers[0].fence==packet.sequence&&History()==beforeMove,"dead before first draw");
        dead=false;
        Require(!send(),"dead packet fenced");
        ++packet.sequence;Set(moved,0x610,Id{});
        Require(!send()&&nr_replay::twinReceivers[0].fence==packet.sequence&&History()==beforeMove,"unknown before first draw");
        Set(moved,0x610,Address(dead));
        Require(!send(),"unknown packet fenced");
        ++packet.sequence;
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
        Require(reads==1,"sample retained independently");
        DWORD old{};
        Require(VirtualProtect(retired,4096,PAGE_NOACCESS,&old)!=0,"retire old body");
        Require(!send()&&!JobDrewHost(),"duplicate and stale controller refused");
        Require(VirtualProtect(retired,4096,PAGE_READWRITE|PAGE_GUARD,&old)!=0,"watch retired body");
        MEMORY_BASIC_INFORMATION page{};
        Require(!send()&&VirtualQuery(retired,&page,sizeof(page))&&(page.Protect&PAGE_GUARD),"duplicate never touched retired page");
        Require(VirtualProtect(retired,4096,PAGE_READWRITE,&old)!=0,"restore body");
        const auto seen=trace::journal.Json();
        const auto at=seen.rfind("{\"serial\":",seen.rfind("\"stage\":\"draw\""));
        const auto stale=seen.substr(at,seen.find('}',at)-at);
        Require(stale.find("\"requestedBody\":"+std::to_string(mapped.actor))!=std::string::npos&&
                stale.find("\"current\":"+std::to_string(handle[1]))!=std::string::npos,"old request and actual occupant");
        Require(nr_replay::enemyLastGood[0].pick[0]==packet.sequence,"exact command, no older hold");
        const auto stream=nr_replay::streamRevision[0].load();
        mapped.actor=handle[1];publish();
        Require(nr_replay::captureBindings[0]==epoch&&nr_replay::permission[0].actor==mapped.actor&&
                nr_replay::streamRevision[0]==stream&&job(),"script follows without losing portable history");
        auto before=nr_replay::poseRevision[0].load();
        Set(moved,0x1b0,Id{0x40000});++frame;
        Require(job()&&nr_replay::poseRevision[0]!=before&&nr_replay::streamRevision[0]==stream,
                "model-only change invalidates snapshots and keeps portable commands");
        auto& lock=nr_replay::humanRxLocks[0];
        AcquireSRWLockExclusive(&lock);
        SetRig(LocalSkin,0,true);
        const bool held=job();
        Set(moved,0x1b8,Address(actor.control));
        const bool wrong=JobDrewHost();
        const bool retry=JobDrewHost();
        SetRig(LocalSkin,LocalSkin,true);
        const bool verified=JobDrewHost();
        ReleaseSRWLockExclusive(&lock);
        SetRig(LocalSkin,LocalSkin,false);
        Require(held&&!wrong&&!retry&&verified,"busy hold requires visible proof after controller change");
        Require(JobDrewHost(),"same body follows new controller before refresh");
        Set(moved,0x1b8,Address(control));
        auto other=moved;
        auto reject=[&](const char* why){
            ++frame;++packet.sequence;
            Require(!send(),why);
            oldLife+=job();++refused;
        };
        auto revision=nr_replay::poseRevision[0].load();
        handle[1]=Address(other);++packet.sequence;
        Require(send()&&nr_replay::poseRevision[0]!=revision,"receipt alone observes departure");
        revision=nr_replay::poseRevision[0].load();
        handle[1]=mapped.actor;++packet.sequence;
        Require(send()&&nr_replay::poseRevision[0]!=revision&&nr_replay::streamRevision[0]==stream,
                "receipt alone observes return without losing commands");
        Require(VirtualProtect(storage,4096,PAGE_NOACCESS,&old)!=0,"make handle unreadable");
        reject("unreadable handle");
        const auto unreadable=trace::journal.Json();
        const auto unknown=unreadable.substr(unreadable.rfind("{\"serial\":"));
        Require(unknown.find("\"current\":null")!=std::string::npos&&unknown.find("\"stage\":\"draw\"")!=std::string::npos,
                "unmatched controller reports unknown occupant");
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
        // A second reader cannot join once the writer is queued. Change
        // only then, with the original reader still holding the queue.
        for(unsigned mode=0;mode<4;++mode){
            publish();handle[1]=Address(other);++packet.sequence;
            const auto history=History();
            AcquireSRWLockShared(&lock);
            bool accepted{};
            std::thread writer([&]{accepted=send();});
            bool queued{};
            std::thread observer([&]{
                const auto end=Count()+2000;
                while(Count()<end){
                    if(!TryAcquireSRWLockShared(&lock)){queued=true;break;}
                    ReleaseSRWLockShared(&lock);SwitchToThread();
                }
            });
            observer.join();
            if(mode==0)handle[1]=mapped.actor;
            if(mode==1)Set(other,0x94,c.generation+1);
            if(mode==2)gate.Publish(true);
            bool published=true;
            if(mode==3){
                dead=true;
                published=nr_census::standaloneEnemyFrame.load()(0,handle[1],epoch,Count(),nr_census::EnemyJob::BeforeMoved);
                dead=false;
            }
            ReleaseSRWLockShared(&lock);
            writer.join();
            Require(queued&&published&&!accepted&&History()==history&&nr_replay::twinReceivers[0].fence==packet.sequence,
                    "waiting writer must refuse and preserve queue, dictionary and last sequence");
            Set(other,0x94,c.generation);gate.Open(4);handle[1]=mapped.actor;
            Require(!send(),"a refused waiting writer fences the sequence");
        }
        publish(oa::Life::Terminal);reject("roster death");
        publish();reject("same occurrence stays terminal");
        cmd::SetActors({},false,scope,Count());cmd::Refresh(scope,Count());
    }
    Require(VirtualFree(storage,0,MEM_RELEASE)!=0,"release handle page");
    const auto events=trace::journal.Json();
    Require(events.find("handle unreadable")!=std::string::npos,"trace failed handle read");
    std::puts("PASS r620 unreadable handle refuses receipt and draw, then fences the sequence");
    std::puts("PASS r620 dead and unknown before first draw keep the original queue and fence each sequence");
    std::puts("PASS r620 24 queued writers reject occupant, generation, lease and death changes with identical history");
    std::puts("PASS r620 busy holds require first visible proof, duplicate skips inaccessible body, receipt round trip invalidates poses");
    auto ring=std::make_unique<trace::Journal>();
    trace::Event e{};e.draw=true;e.handle=1;e.binding=1;e.requested=e.current=2;e.frame=3;
    e.result="host";e.identity="handle points elsewhere";e.follow="verified";
    e.requestedControl=7;e.sequence=4;ring->Record(e);
    e.requestedControl=8;e.sequence=5;ring->Record(e);
    ring->Finish({3,2,1},[](auto&){return Id{888};});
    ring->Finish({3,2,1},[](auto&){return Id{777};});
    unsigned unrelated{};
    const auto unexpected=[&](auto&){++unrelated;return Id{1};};
    ring->Finish({4,2,1},unexpected);
    ring->Finish({3,2,1,0,0,0,1},unexpected);
    Require(!unrelated,"ignore late and recycled post");
    const auto reversed=ring->Json();
    const auto firstPost=reversed.find("\"stage\":\"post\"");
    Require(firstPost!=std::string::npos&&reversed.find("\"serial\":2,")<firstPost&&
        reversed.find("\"finalCoreHash\":888")>firstPost&&reversed.find("\"finalCoreHash\":777")!=std::string::npos&&
        reversed.find("\"finalCoreHash\":888")<reversed.find("\"finalCoreHash\":777")&&
        reversed.find("\"jobAssociation\":null")<firstPost,"reversed posts stay unassigned");
    e.draw=false;e.result="stored";
    for(unsigned i=1;i<=2200;++i){e.fence=i;ring->Record(e);ring->Record(e);}
    const auto wrapped=ring->Json();
    Require(wrapped.find("\"total\":4404,")!=std::string::npos&&wrapped.find("\"total\":4400,\"accepted\":4400")!=std::string::npos&&
        wrapped.find("\"serial\":128,")!=std::string::npos&&wrapped.find("\"serial\":129,")==std::string::npos&&
        wrapped.find("\"serial\":4404,")!=std::string::npos,"reason totals survive ring wrap and repeated failures");
    std::puts("PASS r620 trace keeps two builders and reversed posts separate and counts repeated failures across wrap");
    cmd::EnableDeathPresentation(0,false);
    standalone::ordinary_transition::frameClock=previous;
    Require(hostJobs==std::size(cases)&&oldLife==0&&refused==72,"six recovered jobs and zero old-life draws");
    std::puts("PASS r620 six early receipt and draw gaps, portable history, 72 refusals and zero old-life jobs");
}
}
