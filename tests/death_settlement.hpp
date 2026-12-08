#pragma once
#include "shared_death.hpp"
#include "enemy_wound_observer.hpp"

namespace death_settlement_tests {
using namespace shared_death_tests;
inline void Run(){
    using namespace encounter_join;
    // Host-confirmed stalker 1. The guest's first four controller samples were
    // 0, 63, 125 and 188 ms after its first offer; its native death took 26141 ms.
    constexpr Id notice=514611546;
    for(unsigned seat:{1u,2u}){
        Delays delays;
        auto action=move;
        unsigned starts{},ends{},changes{};
        for(unsigned offset:{0u,63u,125u,188u,437u,875u,1313u,1750u,3999u,4000u,10000u,26141u}){
            if(offset>0&&offset<=188)++action.generation;
            Observation sample{action,seat};
            sample.signedPlayback=true;
            auto d=delays.Observe(subject,sample,notice+offset,notice);
            starts+=d.startedOn!=0;ends+=d.endedMove!=0;changes+=d.continued;
            auto read=ClassifyNativeDeath(80,subject.generation,sample,[&](auto){return std::optional{d};},[]{return true;});
            Check((read.state==MeleeAtDeath::LocalPair)==(offset<4000),"only the original notice owns the four-second window");
            if(offset>=4000)Check(read.action.instance==action.instance&&d.expired,"release revalidates the actual stock action");
        }
        Check(starts==1&&ends==1&&changes==3,"four recorded allocations form one hold and one exit on either seat");
        Delays late;
        auto admitted=late.Observe(subject,{move,seat},notice+3900,notice);
        Check(admitted.wait&&!late.Observe(subject,{move,seat},notice+4000,notice).wait,"late first poll keeps the original deadline");
    }
    std::cout<<"PASS r323 a signed death has one four-second window across controller changes on both seats\n";

    namespace w=standalone::enemy_wounds;
    namespace wire=r262_enemy_wound_delivery_tests;
    for(bool host:{false,true}){
        constexpr Id now=2000;
        auto tx=std::make_unique<w::Channel>(),rx=std::make_unique<w::Channel>();
        const auto owner=wire::Room(host,now),peer=wire::Room(!host,now);
        tx->Set(owner,now);rx->Set(peer,now);wire::Pair(*tx,*rx,now);
        const auto scope=w::Scope(owner.link);
        const w::Outcome stock[]{wire::Spray(),wire::Injury()};
        for(const auto& observed:stock)
            Check(tx->QueueEffect(scope,wire::A,observed,now,45,now).serial!=0,"stock output queued");
        auto packets=wire::Take(*tx,now);
        wire::Deliver(*rx,packets,now);wire::Deliver(*rx,packets,now);
        w::WoundFrame frame;
        unsigned presented{};
        rx->Drain(now,[&](const w::Header& h,const w::Outcome& f,Id epoch,unsigned& generation){
            Check(epoch==peer.generation&&h.target==wire::A&&f==stock[h.type==1?0:1],"receiver got the physical stock payload");
            generation=91;
            w::Body body{};body.generation=generation;
            frame.Remember(h,body,epoch);++presented;
            return w::Verdict{w::Decision::Presented,"stock presentation on living body","fixture stock return"};
        });
        unsigned reads{},zeros{};
        auto read=[&](const w::WoundFrame::Applied& a){++reads;return a.body.generation==91?0:-1;};
        auto note=[&](const w::WoundFrame::Applied& a){++zeros;rx->AfterFrameDeath(a.h,a.epoch,now,a.body.generation);};
        frame.Finish(read,note);frame.Finish(read,note);
        const auto dump=rx->Json();
        Check(presented==2&&reads==2&&zeros==2&&dump.find("\"presentedBeforeSameFrameDeath\":1")!=std::string::npos,
              "two witnessed outputs preceded the native zero on the same body");
        w::Body stale{};stale.generation=92;frame.Remember({},stale,peer.generation);frame.Finish(read,note);
        Check(zeros==2,"an unavailable or recycled observer cannot supply the zero-HP readback");
    }
    std::cout<<"PASS r323 signed lethal blood and injury precede the measured zero HP on either receiver\n";
}
}
