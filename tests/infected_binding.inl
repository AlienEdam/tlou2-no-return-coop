#include <chrono>
#include "../src/result_trace_file.hpp"
#include <thread>
#include "../src/host_motion.hpp"
#include "../src/infected_binding_file.hpp"
namespace standalone::infected_binding {
struct JournalFixture {
    static void StorageLimits(){
        using namespace recordings;
        WIN32_FIND_DATAW entry{};
        const auto name=Name(MAXDWORD,UINT64_MAX);
        Require(Matches(name)&&!Matches(name+L".bak")&&!Matches(Name(0,1))&&!Matches(Name(1,0))&&
            !Matches(std::wstring(Prefix)+L"01.2.bin")&&!Matches(std::wstring(Prefix)+L"1.18446744073709551616.bin"),
            "only canonical recorder names");
        Budget budget;
        entry.nFileSizeHigh=1;
        Require(budget.Add(entry)==Storage::Ready,"unrelated large file");
        wcscpy_s(entry.cFileName,name.c_str());
        entry.dwFileAttributes=FILE_ATTRIBUTE_DIRECTORY;
        Require(budget.Add(entry)==Storage::Ready,"matching folder");
        entry.dwFileAttributes=FILE_ATTRIBUTE_NORMAL;
        Require(Budget{}.Add(entry)==Storage::Full,"large file uses both size words");
        entry.nFileSizeHigh=0;
        entry.nFileSizeLow=static_cast<DWORD>(BudgetBytes/2);
        Require(budget.Add(entry)==Storage::Ready,"first half of budget");
        --entry.nFileSizeLow;
        Require(budget.Add(entry)==Storage::Ready&&budget.remaining==1,"one byte below budget");
        entry.nFileSizeLow=1;
        Require(budget.Add(entry)==Storage::Full,"exact budget");
        Budget many;
        entry.nFileSizeLow=0;
        for(unsigned i=0;i<MaxEntries;++i)Require(many.Add(entry)==Storage::Ready,"bounded listing");
        Require(many.Add(entry)==Storage::Unavailable,"partial listing stops recording");
        for(auto reason:{Storage::Full,Storage::Unavailable}){
            Journal j;
            j.Record({},Accepted);
            j.Drain([&](const auto&){j.StopStorage(reason);return false;});
            j.Record({},Accepted);
            j.Drain([](const auto&){Require(false,"storage stop lasts all run");return true;});
            Require(!j.saved_.load()&&!j.writeErrors_.load()&&j.batch_.empty()&&
                j.Json().find(reason==Storage::Full?"storage full":"storage unavailable")!=std::string::npos,
                "storage refusal is distinct from a cap or a retry");
        }
        std::puts("PASS r620 exact recording names, 512 MiB boundary and permanent stop on incomplete listing");
    }
    static void Stress(){
        Journal j;
        const auto& book=*result_trace::current.load();
        const auto& stats=book.files[result_trace::Binding];
        const auto before=stats.lost.load();
        auto compare=[&](Id lost){
            std::ostringstream status;
            result_trace::WriteCounters(status,book);
            const auto text=status.str();
            const auto start=text.find("\"binding\":{");
            Require(start!=text.npos&&text.find("\"lost\":"+std::to_string(before+lost)+",",start)<text.find('}',start)&&
                result_trace::Encode(book,1,2,3,4).find("\"files\":"+text)!=text.npos&&
                j.dropped_==lost&&stats.lost==before+lost&&!stats.evictedUnits,"binding journal/status/helper drops");
        };
        const auto stalled=j.Claim();
        Event e{};e.frame=12;
        for(unsigned i=0;i<Journal::Capacity;++i)j.Record(e,Accepted);
        e.serial=stalled;j.Record(e,Refused);
        j.Drain([](const auto&){return false;});
        compare(1);
        j.Drain([](const auto& rows){
            Require(rows.size()==Journal::Capacity+1&&rows.front().kind==Invalid&&
                rows.back().kind==Accepted&&rows.back().serial==rows.size(),"wrapped writer cannot replace newer row");
            return true;
        });
        compare(1);
        const auto claimed=j.Claim();
        j.slots_[claimed%Journal::Capacity].stamp=Journal::Busy|claimed;
        j.Drain([](const auto& rows){
            Require(rows.size()==1&&rows[0].kind==Invalid,"busy row must be invalid");return true;
        });
        compare(2);
        Require(j.dropped_==2&&j.writeErrors_==1,"dropped rows and retry");
        std::puts("PASS r810 binding wrap, retry and busy slot, journal/status/helper lost=2 evicted=0");
        std::array<std::thread,4> threads;
        for(unsigned i=0;i<threads.size();++i)threads[i]=std::thread([&,i]{
            for(unsigned k=0;k<2000;++k){
                Event item{};item.tick=i;item.frame=k;item.sequence=i*2000+k;j.Record(item,Accepted);
            }
        });
        for(auto& worker:threads)worker.join();
        j.Drain([&](const auto& rows){
            Require(rows.size()==8000,"all producer rows");
            Id next=claimed;
            for(const auto& r:rows)Require(r.serial==++next&&r.seal==Seal(r)&&r.kind==Accepted&&
                r.sequence==r.tick*2000+r.frame,"serial order and intact payload");
            return true;
        });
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
#include "infected_permission.inl"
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
    std::vector<trace::Fact> facts;
    const auto drain=[&]{
        trace::journal.Drain([&](const auto& batch){
            facts.insert(facts.end(),batch.begin(),batch.end());return true;
        });
    };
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
        drain();
        const auto writes=[&]{
            drain();return std::count_if(facts.begin(),facts.end(),[&](const auto& f){
                return f.life==life&&f.kind==trace::RootWrite;
            });
        };
        const transition::XYZ pose{1,2,3};
        const auto submit=[&](bool success){
            auto writer=[&](const auto& wanted,const auto& current){return success&&wanted==pose&&current();};
            if(!transition::SubmitHostRoot(map,frame,pose,[]{return true;},writer))return false;
            transition::journal.Root(map,frame,hm::SiteNames[unsigned(hm::Site::Presenter)],0,pose,{},pose);
            return true;
        };
        transition::journal.Root(map,frame,"stock navigation",0,pose,pose,pose);
        Require(!submit(false)&&writes()==0,"stock navigation and refused write are not placements");
        const bool before=c.generation%2==0;
        if(before)Require(submit(true),"placement before stock");
        const auto peer=job();
        if(!before){
            Require(writes()==0,"stock alone has no placement");
            Require(submit(true),"placement after stock");
        }
        Require(writes()==1,"completed zero-time write without transition enrollment");
        std::printf("PLACED %u %u %s host presentation source=0 navigation=0\n",c.generation,c.draw,before?"before":"after");
        std::printf("EARLY %s %u %u %u stored=%d host=%d\n",c.name,c.change,c.draw,c.sequence,stored,peer);
        Require(!stored&&!peer&&History()==beforeMove,"moved receipt refused, original history unchanged");
        Require(trace::journal.At(life).key.generation==c.generation,"separate lives");
        Require(!job(),"second stock job in frame");
        ++frame;Require(!job(),"second stock frame");
        handle[1]=mapped.actor;
        Require(!send(),"original fence covers delayed duplicate");
        ++packet.sequence;Require(send(),"fresh registered list accepted");
        ++frame;publish();Require(JobDrewHost(),"host returns");
        drain();
        const auto write=[&](unsigned offset,Id v){std::memcpy(reinterpret_cast<unsigned char*>(retired)+offset,&v,8);};
        const auto start=facts.size();
        write(0x1b0,0x80000);
        for(unsigned i=0;i<4;++i){
            ++frame;++packet.sequence;Require(send(),"stored with same replacement model");
            publish();Require(JobDrewHost(),"host on same replacement model");
            if(i==1){++frame;Require(!JobDrewHost(false,true),"unrelated local wound job");}
        }
        drain();
        for(auto i=start;i<facts.size();++i)Require(!facts[i].check,"model-only sample is not a failure");
        Set(actor.skel,0x48,73u);
        const auto permit=nr_replay::permission[0].until.exchange(0);
        ++frame;Require(!JobDrewHost(),"cached joint count mismatch stays stock");
        nr_replay::permission[0].until=permit;
        drain();
        Require(facts.back().check==trace::JointMismatch&&facts.back().outcome==trace::RigRefusal&&
            (facts.back().flags>>4)==unsigned(nr_replay::HoldReason::Permit),"cached rig and permit reported separately");
        ++frame;Require(!JobDrewHost(),"joint count mismatch stays stock");
        Set(actor.skel,0x48,72u);
        drain();
        Require(facts.back().kind==trace::DrawResult&&facts.back().check==trace::JointMismatch&&
            facts.back().site==trace::NoRead&&facts.back().outcome==trace::RigRefusal,"original full rig refusal");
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
        {
            trace::Draw draw(Address(actor.control),Count());
            nr_census::MovedReceiver(0,Address(actor.control),Count());
            draw.Identify(0);
            Require(draw.e.failed==trace::HandleRead&&draw.e.firstRead==trace::SearchHandle,"first moved receiver read");
            draw.StockResult(1);
        }
        {
            trace::Event verify{};trace::Scope capture(&verify);
            Require(!nr_census::LivePublisher(mapped.nativeHandle,mapped.id,mapped.look,c.generation,Address(actor.control))&&
                verify.firstRead==trace::VerifyHandle&&verify.failed==trace::HandleRead,"moved verification read");
        }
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
            trace::journal.Record(e,trace::Accepted);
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

        if(&c==cases)for(auto proof:{trace::Sample::Passed,unsigned(trace::Identity)}){
            namespace ih=standalone::infected_history;
            unsigned step{};
            auto check=[&](Id body,unsigned code){Require(!nr_replay::HierarchyOf(body,&step)&&step==code,"hierarchy failure site");};
            check(1,1);write(0x1c0,0);check(mapped.actor,2);write(0x1c0,1);check(mapped.actor,3);
            write(0x1c0,Address(actor.instance));Set(actor.instance,0x28,Id{});check(mapped.actor,4);
            Set(actor.instance,0x28,Id{1});check(mapped.actor,5);Set(actor.instance,0x28,resource);
            publish();const auto first=ih::issued.load();
            Set(actor.skel,0x50,Id{});check(mapped.actor,6);handle[1]=Address(moved);publish();
            const auto denial=ih::ring[(first+1)%ih::ring.size()].row;
            Require(denial.kind==9&&denial.life==life&&denial.frame==frame&&denial.seq==c.generation&&
                (denial.detail&1023)==(6+16+64+256)&&(Id(denial.frames)<<32|denial.layout)==Address(moved),"permit detail");
            Require(ih::ring[(first+2)%ih::ring.size()].row.detail==(262u|(6u<<16)),"reset retains denial");
            handle[1]=mapped.actor;Set(actor.skel,0x50,hierarchy);++frame;
            if(proof==unsigned(trace::Identity))write(0xc0,0);
            trace::Event next{};trace::Begin(next,0,epoch,Count());next.Fail(trace::Rig);trace::Commit(next);
            const auto after=ih::ring[(first+3)%ih::ring.size()].row;
            Require(after.kind==9&&after.frame==frame&&after.detail==(23|(proof<<5))&&after.seq==c.generation&&
                (Id(after.frames)<<32|after.layout)==mapped.actor,"next frame reuses existing inspection");
            Require(!trace::followHierarchy[life][frame&1],"one observation per frame");
            write(0xc0,mapped.id);publish();
            if(proof==unsigned(trace::Identity))std::puts("PASS r681 readable hierarchy retains failed ID check");
            else std::puts("PASS r681 hierarchy null and unreadable at all three links, moved handle and exact next frame");
        }
        const auto retire=[&](oa::Life state){
            const oa::Slot retiredRow{c.spawner,c.occurrence,{state,"fixture retired"}};
            cmd::SetActors({},false,scope,Count(),{},std::span(&retiredRow,1));cmd::Refresh(scope,Count());
            ++packet.sequence;Require(!send(),"late arrival stays fenced");
        };
        publish(oa::Life::Removed);
        ++packet.sequence;Require(!send(),"removed roster still has a slot");
        retire(oa::Life::Removed);
        retire(oa::Life::Terminal);
        drain();
        Require(facts.back().kind==trace::Terminal&&facts.back().life==life&&
            facts[facts.size()-2].kind==trace::RetiredArrival&&facts[facts.size()-3].kind==trace::RetiredArrival,"retired arrivals");
        if(&c==&cases[std::size(cases)-1]){
            ++mapped.generation;publish();retire(oa::Life::Terminal);
            drain();Require(facts.back().kind==trace::Terminal&&!facts.back().life,"reuse attribution unknown");
        }
    }
    Require(VirtualFree(storage,0,MEM_RELEASE)!=0,"release handle page");
    Require(trace::journal.Json().find("\"dropped\":0")!=std::string::npos,"no lost fixture events");
    for(const auto& f:facts)Require(f.serial&&f.seal==trace::Seal(f)&&f.kind!=trace::Invalid,"valid event");
    wchar_t folder[MAX_PATH]{};
    if(GetEnvironmentVariableW(L"NR_BINDING_FIXTURE",folder,MAX_PATH)){
        trace::File file;
        Require(file.Append(folder,facts),"write fixture facts");
    }
    std::puts("PASS r620 six early refusals, original fences, stock jobs and host returns");
    std::puts("PASS r620 completed placements in both orders, no credit for refused writes or stock navigation");
    std::puts("PASS r620 separate component changes, terminal, removed and unknown reused arrivals");
    std::puts("PASS r620 original joint count refusal and moved search and verification reads");
    {
        trace::Journal changes;
        trace::Event e{};e.inspected=true;e.life=changes.Enroll({2,3,4,5,6,7},8,{1,2,3});
        for(unsigned model:{4u,5u,5u,2u}){
            e.observed={1,model,3};changes.Record(e,trace::Accepted);
        }
        changes.Drain([](const auto& rows){
            Require(rows.size()==7&&rows[1].components==2&&rows[3].kind==trace::Component&&
                rows[6].kind==trace::Component,"second model replacement and restoration captured");
            return true;
        });
    }
    trace::JournalFixture::StorageLimits();
    trace::JournalFixture::Stress();
    {
        trace::Event e{};trace::Scope observe(&e);
        trace::Observed(false,trace::Instance);
        {
            trace::Retry retry;
            trace::Test(trace::Observed(false,trace::HandleBody),trace::HandleRead);
        }
        Require(e.failed==trace::HandleRead&&e.firstRead==trace::HandleBody,"retry guard owns its read");
        e.ResetCheck();trace::Observed(false,trace::Instance);
        {
            trace::Retry retry;
            trace::Observed(false,trace::VisibleId);retry.Finish(false);
        }
        Require(e.firstRead==trace::VisibleId&&!e.recovered,"second probe owns its read");
    }
    std::puts("PASS r620 cached joint refusal retains permit and retries keep their own reads");
    std::puts("PASS r620 serials across four producers, stale and busy rows invalid, failed append retried");
    CheckMovedPermission(initial,source);
    cmd::EnableDeathPresentation(0,false);
    standalone::ordinary_transition::frameClock=previous;
}
}
