#pragma once
#include <chrono>
#include <iomanip>
#include <ostream>

namespace replica_job_cost {
namespace tests=replica_bound_frame_tests;
namespace locator=tw_player_locator_tests;
namespace ea=standalone::enemy_animation;
namespace rn=standalone::rendered_native;
using Clock=std::chrono::steady_clock;
struct Job {
    alignas(16) std::array<std::byte,0x1d0> data{};
    std::uintptr_t actor{};
};
inline std::ostream* output{};
inline double Batch(std::span<Job> jobs,ea::Callback callback){
    const auto start=Clock::now();
    for(unsigned frame=0;frame<100;++frame)for(auto& job:jobs){
        tests::dispatchActor=job.actor;
        for(auto type:{8u,16u,32u})callback(type,job.data.data(),false);
    }
    return std::chrono::duration<double,std::nano>(Clock::now()-start).count()/(300.0*jobs.size());
}
inline void Measure(const char* name,std::span<Job> jobs,bool admitted,unsigned characters){
    // Alternate paired measurements to cancel the fixture stock callback and loop overhead.
    std::array<double,15> full{},stock{},delta{};
    Batch(jobs,&rn::AroundJob);
    for(unsigned i=0;i<delta.size();++i){
        if(i%2){full[i]=Batch(jobs,&rn::AroundJob);stock[i]=Batch(jobs,ea::original);}
        else{stock[i]=Batch(jobs,ea::original);full[i]=Batch(jobs,&rn::AroundJob);}
        delta[i]=full[i]-stock[i];
    }
    std::sort(full.begin(),full.end());std::sort(stock.begin(),stock.end());std::sort(delta.begin(),delta.end());
    *output<<name<<','<<admitted<<','<<characters<<','<<jobs.size()<<','<<std::fixed<<std::setprecision(2)
           <<full[7]<<','<<stock[7]<<','<<delta[7]<<','<<delta.back()<<','<<std::setprecision(6)<<delta[7]*jobs.size()*3/1000000.0<<'\n';
}
inline std::atomic<std::uint64_t> checksum{};
__declspec(noinline) inline double ReaderBatch(rn::PoseReader reader,Job& job){
    constexpr unsigned calls=8192;
    alignas(16) native_join::Body world{};std::uint64_t sum{};
    const auto start=Clock::now();
    for(unsigned i=0;i<calls;++i){
        reader(reinterpret_cast<void*>(job.actor+0x100),&world);
        sum+=std::bit_cast<std::uint32_t>(world.v[0]);
    }
    const auto ns=std::chrono::duration<double,std::nano>(Clock::now()-start).count()/calls;
    checksum.fetch_xor(sum,std::memory_order_relaxed);return ns;
}
inline void ExtraCosts(Job& job,const std::array<ea::Map,ea::Slots>& maps){
    std::array<double,15> read{},publish{};
    for(unsigned i=0;i<read.size();++i){
        const auto plain=ReaderBatch(rn::stockLegPose,job);
        read[i]=ReaderBatch(&rn::LegIkPose,job)-plain;
        const auto start=Clock::now();
        for(unsigned n=0;n<512;++n)ea::MapActors(maps,12,false);
        publish[i]=std::chrono::duration<double,std::nano>(Clock::now()-start).count()/512.;
    }
    std::sort(read.begin(),read.end());std::sort(publish.begin(),publish.end());
    *output<<"signed reader per call,0,30,1,0,0,"<<read[7]<<','<<read.back()<<",0\n"
           <<"stable map publication per frame,0,30,1,0,0,"<<publish[7]<<','<<publish.back()<<",0\n";
}
inline void Scene(locator::Fixture& f,const standalone::replica_bound_frame::Frame& good){
    std::vector<std::unique_ptr<locator::Playable>> objects;
    std::array<Job,30> jobs{};
    std::array<ea::Map,ea::Slots> maps{};
    const auto setup=[&](unsigned i,locator::Playable& actor){
        jobs[i].actor=locator::Address(actor.data);
        locator::Store(jobs[i].actor+0x100,good);locator::Store(jobs[i].actor+0xc0,std::uint64_t{82+i});
        locator::Store(locator::Address(jobs[i].data)+0x1b8,actor.handle);
    };
    setup(0,f.local);setup(1,f.remote);
    for(unsigned i=2;i<jobs.size();++i){
        auto& body=*objects.emplace_back(std::make_unique<locator::Playable>(locator::Address(f.vtable),2,100+i));
        setup(i,body);
        if(i<14){
            auto& m=maps[i-2];m.actor=jobs[i].actor;m.handle=body.handle.slot;
            m.generation=body.handle.generation;m.scope=771;m.id=82+i;
        }
    }
    *output<<"category,admitted,characters,timedCharacters,fullNs,stockNs,netNs,upperBatchNs,netFrameMs\n";
    for(bool admitted:{false,true}){
        standalone::tw_player_root_owner::passActor.store(admitted?jobs[1].actor:0);
        auto entries=std::span<Job>(jobs);
        ea::MapActors(maps,12,true);
        Measure("host-owned enemies",entries.subspan(2,12),admitted,30);
        ea::MapActors(maps,12,false);
        Measure("physical player",entries.first(1),admitted,30);
        Measure("ambient",entries.subspan(14),admitted,30);
        Measure("remote player",entries.subspan(1,1),admitted,30);
        Measure("mapped enemies",entries.subspan(2,12),admitted,30);
        for(unsigned n:{20u,25u,30u})Measure("guest mix",entries.first(n),admitted,n);
    }
    for(unsigned i=0;i<12;++i){
        const auto& saved=rn::jobFrames[i];
        locator::Require(saved.life.actorId==maps[i].id&&saved.life.generation==maps[i].generation,
                         "timed guest mix exercised every mapped enemy checkpoint");
    }
    locator::Require(rn::jobFrames.back().life.actorId==83,"timed guest mix exercised partner checkpoint");
    ExtraCosts(jobs[1],maps);
    auto invalid=good;invalid.local.v[0]=std::numeric_limits<float>::quiet_NaN();
    locator::Store(jobs[1].actor+0x100,invalid);
    Measure("recurring invalid remote player",std::span<Job>(jobs).subspan(1,1),true,30);
    tests::dispatchActor=jobs[1].actor;
    rn::AroundJob(16,jobs[1].data.data(),false);
    locator::Require(tests::stockSawFinite&&tests::consumedX==good.local.v[0]&&tests::stores==0,
                     "timed recurring fault supplies the private pose without a shared store");
}
}
