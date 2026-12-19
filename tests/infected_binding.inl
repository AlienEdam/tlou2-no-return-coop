#include <chrono>
#include <thread>
#include "../src/host_motion.hpp"
namespace standalone::infected_binding {
struct JournalFixture {
    static void Overlap(Journal& j,Event failure){
        std::atomic<unsigned> stage{};
        std::thread worker([&]{
            j.Account(failure);
            stage.store(1);stage.notify_one();
            stage.wait(1);
            j.Publish(failure);
        });
        stage.wait(0);
        Event draw{};draw.life=failure.life;draw.draw=true;draw.stock=true;draw.frame=81;draw.result=Stock;
        j.Record(draw);
        draw.stock=false;draw.result=Host;j.Record(draw);
        // Close another gap at a different stock count before the original
        // detail writer resumes. Only the first return belongs to that row.
        Event later{};later.life=failure.life;later.failed=Generation;j.Record(later);
        draw.stock=true;draw.result=Stock;
        for(unsigned i=0;i<2;++i){++draw.frame;j.Record(draw);}
        draw.stock=false;draw.result=Held;j.Record(draw);
        stage.store(2);stage.notify_one();worker.join();
    }
    static void Busy(Journal& j,bool busy){
        if(busy)j.busy_.test_and_set();else j.busy_.clear();
    }
};
}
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
    unsigned scope=84000;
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
        trace::Event noSender{};trace::Begin(noSender,0,epoch,Count());noSender.draw=true;
        noSender.Fail(trace::Occupant);trace::Sample{noSender}.Diagnose();
        Require(noSender.cause==trace::Move&&noSender.would==trace::Unknown,"missing sender stays unknown");
        const auto stored=send();
        for(;frame<c.draw;++frame)cmd::Refresh(scope,Count());
        const auto job=[&]{return JobDrewHost(false,false,0,Address(control));};
        namespace transition=standalone::ordinary_transition;
        namespace hm=standalone::host_motion;
        struct Map {Id scope,id,actor;unsigned generation;};
        const Map map{scope,mapped.id,handle[1],c.generation};
        const auto life=trace::registrations[0].life.load();
        auto& row=trace::journal.At(life);
        const transition::XYZ pose{1,2,3};
        const auto submit=[&](bool success){
            auto writer=[&](const auto& wanted,const auto& current){return success&&wanted==pose&&current();};
            if(!transition::SubmitHostRoot(map,frame,pose,[]{return true;},writer))return false;
            transition::journal.Root(map,frame,hm::SiteNames[unsigned(hm::Site::Presenter)],0,pose,{},pose);
            return true;
        };
        transition::journal.Root(map,frame,"stock navigation",0,pose,pose,pose);
        Require(!submit(false)&&row.lastRoot==0,"stock navigation and refused write are not placements");
        const bool before=c.generation%2==0;
        if(before)Require(submit(true),"placement before stock");
        const auto peer=job();
        if(!before){
            Require(row.paired==0,"stock alone has no placement");
            Require(submit(true),"placement after stock");
        }
        Require(row.paired==frame,"completed zero-time write without transition enrollment");
        std::printf("PLACED %u %u %s host presentation source=0 navigation=0\n",c.generation,c.draw,before?"before":"after");
        std::printf("EARLY %s %u %u %u stored=%d host=%d\n",c.name,c.change,c.draw,c.sequence,stored,peer);
        Require(!stored&&!peer&&History()==beforeMove,"moved receipt refused, original history unchanged");
        Require(row.key.generation==c.generation&&row.failures>=1,"separate enemy totals");
        Require(!job()&&row.stock==1,"two stock jobs count as one frame");
        ++frame;Require(!job()&&row.stock==2,"second stock frame");
        handle[1]=mapped.actor;
        Require(!send(),"original fence covers delayed duplicate");
        ++packet.sequence;Require(send(),"fresh registered list accepted");
        ++frame;publish();Require(JobDrewHost(),"host returns");
        Require(row.returns>=1,"host closed gap");
        const auto write=[&](unsigned offset,Id v){std::memcpy(reinterpret_cast<unsigned char*>(retired)+offset,&v,8);};
        const auto failures=row.failures.load(),returns=row.returns.load();
        write(0x1b0,0x80000);
        for(unsigned i=0;i<4;++i){
            ++frame;++packet.sequence;Require(send(),"stored with same replacement model");
            publish();Require(JobDrewHost(),"host on same replacement model");
            if(i==1){++frame;Require(!JobDrewHost(false,true),"unrelated local wound job");}
        }
        Require(failures==row.failures&&returns==row.returns&&!unsigned(row.pending.load()),"successful model change never opened a gap");
        write(0x1b0,0x20000);
        ++frame;Require(!JobDrewHost(false,false,1),"unreadable job hierarchy");
        auto other=actor.skel;
        Set(other,0x50,Id{0x50000});
        ++frame;Require(!JobDrewHost(false,false,Address(other)),"readable wrong hierarchy");
        ++packet.sequence;
        SetRig(LocalSkin,OtherSkin,true);Require(!send(),"rig mismatch");
        SetRig(LocalSkin,LocalSkin,false);
        ++packet.sequence;
        auto original=packet.payload;
        const auto flags=nr_replay::human::HeaderBytes+10;
        Require(original.size()>flags&&original.front()==nr_replay::human::Frame,"ordinary test envelope");
        packet.payload[flags]=0;
        packet.payload[nr_replay::human::HeaderBytes+5]^=1;
        Require(!send(),"missing table");
        packet.payload=original;
        ++packet.sequence;
        dead=true;handle[1]=Address(moved);Require(!send(),"dead occupant");dead=false;
        ++packet.sequence;Set(moved,0x94,c.generation+1);Require(!send(),"reused generation");
        Set(moved,0x94,c.generation);
        ++packet.sequence;SetRig(LocalSkin,OtherSkin,true);Require(!send(),"moved incompatible override");
        SetRig(LocalSkin,LocalSkin,false);
        DWORD old{};
        auto* pages=static_cast<unsigned char*>(VirtualAlloc(nullptr,8192,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
        Require(pages!=nullptr,"override fixture");
        auto* instance=pages+4096-0x100;
        const auto resource=Address(actor.skel);
        std::memcpy(instance+0x28,&resource,sizeof(resource));
        Set(moved,0x1c0,Address(*instance));
        Require(VirtualProtect(pages+4096,4096,PAGE_NOACCESS,&old)!=0,"inaccessible override");
        ++packet.sequence;Require(!send(),"unreadable override with matching base");
        handle[1]=mapped.actor;
        write(0x1c0,Address(*instance));
        ++packet.sequence;Require(send(),"original unreadable override recovers via matching base");
        write(0x1c0,Address(actor.instance));
        Set(moved,0x1c0,Address(actor.instance));
        Require(VirtualFree(pages,0,MEM_RELEASE)!=0,"release override");
        Require(VirtualProtect(storage,4096,PAGE_NOACCESS,&old)!=0,"inaccessible handle");
        ++packet.sequence;Require(!send(),"inaccessible handle refusal");
        Require(VirtualProtect(storage,4096,PAGE_READWRITE,&old)!=0,"restore handle");
        handle[1]=mapped.actor;
        alignas(16) std::array<std::byte,32> unknown{};
        Require(!JobDrewHost(false,false,0,Address(unknown)),"unknown controller stays stock");
        trace::Event late{};
        trace::Begin(late,0,epoch,Count());late.draw=true;late.result=trace::Stock;late.stock=true;
        {
            trace::Scope watch(&late);
            auto& receiver=nr_replay::twinReceivers[0];
            Require(receiver.Live(mapped.actor,epoch),"live first sample");
            const auto generation=c.generation+1;
            std::memcpy(reinterpret_cast<unsigned char*>(retired)+0x94,&generation,4);
            Require(!receiver.Live(mapped.actor,epoch),"generation changed at submission");
            std::memcpy(reinterpret_cast<unsigned char*>(retired)+0x94,&c.generation,4);
            trace::Fail(trace::Rig);
        }
        Require(late.failed==trace::Generation,"preserve first late failure");
        trace::Commit(late);
        const auto observe=[&](trace::Cause cause){
            trace::Event e{};trace::Begin(e,0,epoch,Count());
            trace::Sample{e}.Diagnose();Require(e.cause==cause,"isolated component change");
            trace::journal.Record(e);
        };
        write(0x1b8,Address(control));observe(trace::ControlOnly);write(0x1b8,Address(actor.control));
        write(0x1b0,0x80000);observe(trace::ModelOnly);write(0x1b0,0x20000);
        Id hierarchy{};Require(nr_replay::ReadQ(resource+0x50,hierarchy),"base hierarchy");
        Set(actor.skel,0x50,Id{0x80000});observe(trace::HierarchyOnly);Set(actor.skel,0x50,hierarchy);
        if(&c==cases){
            for(unsigned i=0;i<2;++i){
                handle[1]=i?Address(moved):mapped.actor;
                const auto begin=std::chrono::steady_clock::now();
                unsigned reads{};
                for(unsigned j=0;j<20000;++j){
                    trace::Event e{};trace::Begin(e,0,epoch,Count());e.sender=LocalSkin;
                    if(i)e.Fail(trace::Occupant);
                    trace::Sample{e}.Diagnose();reads+=e.reads;
                }
                const auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-begin);
                std::printf("BIND_COST moved=%u reads=%u ns/sample=%.1f\n",i,reads/20000,elapsed.count()/20000.);
            }
            handle[1]=mapped.actor;
        }
        const auto prior=row.failures.load();
        const auto retire=[&](oa::Life state){
            const oa::Slot retiredRow{c.spawner,c.occurrence,{state,"fixture retired"}};
            cmd::SetActors({},false,scope,Count(),{},std::span(&retiredRow,1));cmd::Refresh(scope,Count());
            ++packet.sequence;Require(!send(),"late arrival stays fenced");
        };
        publish(oa::Life::Removed);
        ++packet.sequence;Require(!send(),"removed roster still has a slot");
        retire(oa::Life::Removed);
        retire(oa::Life::Terminal);
        Require(row.removedArrivals==2&&row.terminalArrivals==1&&row.failures==prior,"retired arrivals separate from live failures");
        if(&c==&cases[std::size(cases)-1]){
            ++mapped.generation;publish();retire(oa::Life::Terminal);
            Require(row.terminalArrivals==1,"reused occurrence has no unique life");
        }
    }
    Require(VirtualFree(storage,0,MEM_RELEASE)!=0,"release handle page");
    const auto events=trace::journal.Json();
    std::printf("BIND_JSON %s\n",events.c_str());
    for(const auto* label:{"handle unreadable","would allow","would refuse","dead or removed","different identity",
            "rig refusal","missing clip table","duplicate or old","\"stockBeforeHost\":2"})
        Require(events.find(label)!=std::string::npos,label);
    Require(events.find("\"unknownTerminal\":1")!=std::string::npos,"ambiguous terminal reported");
    std::puts("PASS r620 completed zero-time host presentation before and after stock, no stock navigation credit");
    std::puts("PASS r620 persistent model over four stores and host draws plus unrelated stock opens zero gaps");
    std::puts("PASS r620 retired arrivals counted separately and reused occurrence left unknown");
    std::puts("PASS r620 six early gaps retain parent refusals, fences, stock jobs and host returns");
    std::puts("PASS r620 unreadable override, dead body, reuse, late generation and component-only changes recorded");
    auto ring=std::make_unique<trace::Journal>();
    trace::Event e{};e.life=ring->Enroll({1,2,3,4,5,6},7,8,{});e.slot=0;e.draw=true;
    e.requested=e.current=7;e.frame=3;e.result=trace::Host;
    ring->Record(e);ring->Record(e);
    ring->Finish({3,7,4,9,10,3,6},[](auto&){return Id{888};});
    ring->Finish({3,7,4,9,10,3,6},[](auto&){return Id{777};});
    auto reversed=ring->Json();
    Require(reversed.find("\"finalCoreHash\":888")!=std::string::npos&&reversed.find("\"finalCoreHash\":777")!=std::string::npos&&
        reversed.find("\"jobAssociation\":null")!=std::string::npos,"posts unassigned");
    e.draw=false;e.failed=trace::Occupant;e.cause=trace::Move;e.result=trace::Ownership;e.would=trace::Allow;
    for(unsigned i=0;i<4400;++i)ring->Record(e);
    trace::JournalFixture::Busy(*ring,true);
    ring->Record(e);
    trace::Event stock{};stock.draw=true;stock.stock=true;stock.frame=8;stock.result=trace::Stock;
    ring->Record(stock);stock.life=e.life;ring->Record(stock);ring->Record(stock);
    ring->Root(1,3,6,8);
    stock.frame=10;ring->Record(stock);
    stock.stock=false;stock.result=trace::Held;ring->Record(stock);
    trace::JournalFixture::Busy(*ring,false);
    auto summary=ring->Json();
    Require(summary.size()<=1024*1024&&summary.find("\"unidentifiedDraws\":1")!=std::string::npos&&
        summary.find("\"dropped\":5")!=std::string::npos&&summary.find(",4401,4401,4401,0,8802,")!=std::string::npos&&
        summary.find("\"stockBeforeHost\":2")!=std::string::npos,"stock counts and recoveries survive busy history");
    std::printf("BIND_WRAP bytes=%zu\n",summary.size());
    std::puts("PASS r620 trace counts 4401 failures through wrap and dropped events, two distinct stock frames and one return");
    auto overlap=std::make_unique<trace::Journal>();
    e.life=overlap->Enroll({2,3,4,5,6,7},8,9,{});e.sequence=987;
    trace::JournalFixture::Overlap(*overlap,e);
    const auto result=overlap->Json();
    const auto pos=result.find("\"sequence\":987,");
    Require(pos!=std::string::npos&&result.find("\"stockBeforeHost\":1",pos)<result.find('}',pos)&&
            result.find("\"returns\":2")!=std::string::npos&&result.find("\"dropped\":0")!=std::string::npos&&
            result.find(",1,1,0,0,1,")!=std::string::npos,"late publication matches first return and totals");
    std::printf("BIND_OVERLAP %s\n",result.c_str());
    std::puts("PASS r620 delayed failure row and totals agree across two overlapping host returns");
    cmd::EnableDeathPresentation(0,false);
    standalone::ordinary_transition::frameClock=previous;
}
}
