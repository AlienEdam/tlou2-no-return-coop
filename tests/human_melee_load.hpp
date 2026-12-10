#pragma once
#include <barrier>
#include <chrono>
#include <thread>

// Ten mapped stock humans share the same player and clock, just as the live
// jobs do. Only one pair owns that player at any time.
namespace human_melee_hook_tests {
namespace load {
using Clock=std::chrono::steady_clock;
constexpr unsigned Humans=10,Hz=64,Frames=60*Hz,StoresPerFrame=4;
using ns=std::chrono::nanoseconds;
inline void* __fastcall BoundPose(void* bound,standalone::animation::Body* out){
    std::memcpy(out,static_cast<const char*>(bound)+0x30,sizeof *out);return out;
}
inline U __fastcall Position(U actor,const void* vec){
    std::memcpy(reinterpret_cast<void*>(actor+0x130),vec,12);return 29;
}

__declspec(noinline) inline void* __fastcall IdleExact(void* out,unsigned bones,U clip){return Fixture::Exact(out,bones,clip);}
__declspec(noinline) inline U __fastcall IdleTable(U table,void* out,U clip){return Fixture::Table(table,out,clip);}
struct Timing {double stock{},hooked{},added{};};
inline auto IdleLookups(Fixture& f){
    Fixture::active=&f;Check(!hm::activeLookups.load()&&!hm::selections.load(),"no active human melee at either idle lookup");
    auto init=MH_Initialize();Check(init==MH_OK||init==MH_ERROR_ALREADY_INITIALIZED,"initialize fixture detours");
    auto exact=reinterpret_cast<void*>(&IdleExact),table=reinterpret_cast<void*>(&IdleTable);
    Check(MH_CreateHook(exact,reinterpret_cast<void*>(&mt::ExactLookupHook),reinterpret_cast<void**>(&mt::exactLookup))==MH_OK&&
          MH_CreateHook(table,reinterpret_cast<void*>(&mt::TableLookupHook),reinterpret_cast<void**>(&mt::tableLookup))==MH_OK,"bind both real replacements to fixture stock");
    constexpr unsigned calls=400000,rounds=9;
    const auto one=[&](unsigned kind){
        mt::ExactLookup volatile exactEntry=&IdleExact;
        mt::TableLookup volatile tableEntry=&IdleTable;
        std::array<U,3> out{};const auto before=f.lookups;U wrong{};
        const auto start=Clock::now();
        if(!kind)for(unsigned i=0;i<calls;++i)wrong|=reinterpret_cast<U>(exactEntry(out.data(),64,Move+1))^Addr(out);
        else for(unsigned i=0;i<calls;++i)wrong|=tableEntry(19,out.data(),Move+2)^Addr(out);
        const auto elapsed=std::chrono::duration<double,std::nano>(Clock::now()-start).count()/calls;
        Check(!wrong&&out[2]==f.art[kind].at()&&f.lookups-before==calls,"every idle lookup returns the same stock output");
        return elapsed;
    };
    std::array<std::array<std::array<double,rounds>,3>,2> samples{};
    for(int round=-1;round<static_cast<int>(rounds);++round){
        for(unsigned pass=0;pass<2;++pass){
            const bool on=(round+1+pass)%2==0;
            for(auto* site:{exact,table}){
                const auto status=on?MH_EnableHook(site):MH_DisableHook(site);
                Check(status==MH_OK||(!on&&status==MH_ERROR_DISABLED)||(on&&status==MH_ERROR_ENABLED),"select comparable fixture lookup path");
            }
            for(unsigned kind=0;kind<2;++kind){
                const auto elapsed=one(kind);
                if(round>=0)samples[kind][on?1:0][round]=elapsed;
            }
        }
    }
    Check(MH_RemoveHook(exact)==MH_OK&&MH_RemoveHook(table)==MH_OK,"restore both fixture lookups");
    mt::exactLookup=&Fixture::Exact;mt::tableLookup=&Fixture::Table;
    std::array<Timing,2> result{};
    for(unsigned k=0;k<2;++k){
        auto& s=samples[k];for(unsigned r=0;r<rounds;++r)s[2][r]=s[1][r]-s[0][r];
        for(auto& series:s)std::sort(series.begin(),series.end());
        result[k]={s[0][rounds/2],s[1][rounds/2],s[2][rounds/2]};
    }
    return result;
}
inline void Refresh(std::span<Fixture*> group){
    auto link=en::channel.Raw();link.at=GetTickCount64();en::channel.LinkState(link);
    static U serial=1;
    nr_enemy::Packet offer{nr_enemy::Kind::Offer,!link.host,901,902,++serial,link.run,link.encounter};
    offer.capabilities=nr_enemy::CapAuthority;Check(en::channel.Receive(offer,link.at),"fresh peer observation throughout the load");
    en::Sources sources{};unsigned i{};
    for(auto* f:group){
        const auto v=en::book.TrialView(f->Spawner(),0);
        sources[i++]={v.key,f->human.Address(),f->human.handle.generation};
        em::HumanSample sample{};sample.scope=en::scopeVersion.load();sample.id=f->LocalId();sample.tick=link.at;
        sample.generation=f->human.handle.generation;sample.melee=Move;sample.flags=em::Melee;
        em::humanSamples[f->rosterSlot].store(sample);
    }
    en::PublishSources(sources,i,link.host,en::scopeVersion.load(),link.at);
}
struct Worker {
    U longestHookNs{},longestSyncNs{},longestAttemptNs{},writers{},draws{};
    template<class Fn> void Measure(Fn fn){
        hm::hookAttemptNs=0;
        const auto start=Clock::now();fn();
        const auto elapsed=std::chrono::duration_cast<ns>(Clock::now()-start).count();
        longestHookNs=(std::max)(longestHookNs,static_cast<U>(elapsed));
        longestSyncNs=(std::max)(longestSyncNs,hm::hookAttemptNs);
    }
    void Run(Fixture& f,std::barrier<>& frame){
        Fixture::active=&f;hm::measureAttempts=true;
        for(unsigned number=0;number<Frames;++number){
            frame.arrive_and_wait();
            const bool selected=number/8%Humans==f.index;
            if(selected&&number%8==0){
                f.Cast(0,0);
                Measure([&]{Check(pd::Commit(reinterpret_cast<void*>(f.descriptor.at()))==f.action.Address()&&GetLastError()==472,"stock constructor preserved under load");});
            }
            std::array<float,16> matrix{};
            std::memcpy(matrix.data(),reinterpret_cast<void*>(f.rig[1].at()+0x40),64);
            for(unsigned i=0;i<StoresPerFrame/2;++i){
                matrix[12]=i?1.5f:1.25f;
                Measure([&]{Check(standalone::rendered_native::Transform<5>(f.human.Address(),matrix.data()+12)==29,"stock world position return under load");});
                Measure([&]{standalone::motion_writes::Publish(f.rig[1].at()+0x40,Addr(matrix),false);});
                writers+=2;
            }
            Measure([&]{standalone::rendered_native::AfterJob(reinterpret_cast<void*>(f.job.at()));});++draws;
            if(selected&&number%8==0)Measure([&]{standalone::rendered_native::AfterSeat(f.bodies[0],true);});
            if(selected&&number%8==3){
                Measure([&]{fb::Tick(f.action.Address(),0,.5f,0,1,0);});
                Measure([&]{Check(mt::EndHook(f.ctl[1].at(),0)==61,"stock release preserved under load");});
            }
            frame.arrive_and_wait();
        }
        longestAttemptNs=hm::longestAttemptNs;hm::measureAttempts=false;
    }
};
inline void Drain(std::ostream& out){
    // The protected extension is the last member of the real serialized batch.
    // Keep this offline test artifact small by omitting the ordinary scorecard rows.
    em::journal.Drain([&](const std::string& line){
        const auto start=line.find(",\"humanMeleeTrace\":");
        if(start!=std::string::npos){out.put('{');out.write(line.data()+start+1,static_cast<std::streamsize>(line.size()-start-1));}
        return true;
    });
}
}
inline void Load(const char* path){
    using namespace load;
    auto world=std::make_unique<Fixture>();std::array<std::unique_ptr<Fixture>,Humans-1> owned;
    std::array<Fixture*,Humans> group{};group[0]=world.get();
    for(unsigned i=1;i<Humans;++i){owned[i-1]=std::make_unique<Fixture>(world.get(),i);group[i]=owned[i-1].get();}
    hm::native::Configure(true);
    const auto timing=IdleLookups(*world);
    standalone::animation::fixtureBoundPose=&BoundPose;
    standalone::rendered_native::stockTransform[5]=&Position;
    world->Link(true,group);Refresh(group);
    for(auto* f:group)standalone::rendered_native::AfterJob(reinterpret_cast<void*>(f->job.at()));
    std::ofstream capture(std::string(path)+".jsonl",std::ios::binary);Drain(capture);
    std::atomic<bool> stop{};U drains{};
    std::thread consumer([&]{
        do{std::this_thread::sleep_for(std::chrono::milliseconds(250));Drain(capture);++drains;}while(!stop.load());
        Drain(capture);
    });
    std::array<Worker,Humans> workers{};std::array<std::thread,Humans> threads;
    std::barrier frame(Humans+1);
    for(unsigned i=0;i<Humans;++i)threads[i]=std::thread([&,i]{workers[i].Run(*group[i],frame);});
    std::array<std::array<U,2>,Frames> windows{};
    const auto began=Clock::now();
    for(unsigned n=0;n<Frames;++n){
        std::this_thread::sleep_until(began+ns((n+1)*1000000000ULL/Hz));
        if(n%4==0)Refresh(group);
        const U drawFrame=21+n;Put(world->manager.at()+0x48,drawFrame);
        for(auto* f:group)Put(f->model.at()+0x50,drawFrame);
        windows[n][0]=hm::native::Now();frame.arrive_and_wait();frame.arrive_and_wait();windows[n][1]=hm::native::Now();
    }
    for(auto& thread:threads)thread.join();
    const double seconds=std::chrono::duration<double>(Clock::now()-began).count();
    stop=true;consumer.join();
    std::ofstream bounds(std::string(path)+".frames");
    for(const auto& w:windows)bounds<<w[0]<<' '<<w[1]<<'\n';
    bounds.close();Check(bounds.good(),"saved native-clock frame brackets");
    capture.close();Check(capture.good()&&drains>=2,"concurrent drain saved the protected records");

    // Stock can retire both controller slots before either actor's first draw.
    // The read-only draw observer must record that positive ending separately.
    Fixture::active=world.get();Refresh(group);world->Cast(0,0);
    Check(pd::Commit(reinterpret_cast<void*>(world->descriptor.at()))==world->action.Address(),"accepted retirement control");
    Fixture::End(world->ctl[1].at(),0);
    const U endFrame=Frames+21;Put(world->manager.at()+0x48,endFrame);Put(world->model.at()+0x50,endFrame);
    standalone::rendered_native::AfterJob(reinterpret_cast<void*>(world->job.at()));
    std::ofstream ended(std::string(path)+".ended.jsonl",std::ios::binary);Drain(ended);
    Check(pd::Commit(reinterpret_cast<void*>(world->descriptor.at()))==world->action.Address(),"accepted release control");
    world->retireOnRelease=true;
    Check(mt::EndHook(world->ctl[1].at(),0)==61,"stock release after a generation change");
    Drain(ended);
    Block<512> replacementRig=group[1]->rig[1];
    for(unsigned control=1;control<=2;++control){
        auto& f=*group[control];Fixture::active=&f;Refresh(group);f.Cast(0,0);
        Check(pd::Commit(reinterpret_cast<void*>(f.descriptor.at()))==f.action.Address(),"accepted bound human before stock transition");
        if(control==1)Put(f.human.Address()+0x1c0,replacementRig.at());
        else Check(en::book.ConfirmHostDeath(en::book.TrialView(f.Spawner(),0).key,GetTickCount64()),"confirmed roster death before first draw");
        Put(world->manager.at()+0x48,endFrame+control);Put(f.model.at()+0x50,endFrame+control);
        standalone::rendered_native::AfterJob(reinterpret_cast<void*>(f.job.at()));Drain(ended);
    }
    ended.close();
    Check(ended.good(),"saved positive stock ending");
    U writers{},draws{},stock{},hits{},ends{},maxHook{},maxSync{},maxAttempt{};
    for(unsigned i=0;i<Humans;++i){
        const auto& w=workers[i];const auto& f=*group[i];writers+=w.writers;draws+=w.draws;
        stock+=f.stocks;hits+=f.hits;ends+=f.ends;
        maxHook=(std::max)(maxHook,w.longestHookNs);maxSync=(std::max)(maxSync,w.longestSyncNs);maxAttempt=(std::max)(maxAttempt,w.longestAttemptNs);
    }
    Check(writers==Frames*Humans*StoresPerFrame&&draws==Frames*Humans&&stock==Frames/8+4&&ends==Frames/8+2&&hits==Frames/8,"all stock workload calls completed");
    std::ofstream out(path);
    out<<std::setprecision(10)<<"{\"humans\":"<<Humans<<",\"producerThreads\":"<<Humans<<",\"frames\":"<<Frames
       <<",\"hz\":"<<Hz<<",\"wallSeconds\":"<<seconds<<",\"drains\":"<<drains<<",\"stockSelections\":"<<stock-4
       <<",\"stockHits\":"<<hits<<",\"stockEnds\":"<<ends-2<<",\"drawCalls\":"<<draws<<",\"writerCalls\":"<<writers
       <<",\"longestWholeHookNs\":"<<maxHook<<",\"longestHookSyncNs\":"<<maxSync<<",\"longestAttemptNs\":"<<maxAttempt
       <<",\"lookupCallsPerRound\":400000,\"pairedRounds\":9,\"lookup\":[";
    for(unsigned k=0;k<2;++k){if(k)out<<',';out<<"{\"stockNs\":"<<timing[k].stock<<",\"detourNs\":"<<timing[k].hooked<<",\"pairedAddedNs\":"<<timing[k].added<<'}';}
    out<<"]}\n";out.close();Check(out.good(),"saved load and idle measurements");
    std::cout<<"PASS r365 idle exact and table clip lookups preserve stock through actual detours\n";
}
}
