// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <thread>

namespace shot_test {
namespace cf=standalone::continuous_fire;
namespace stream=standalone::player_fire_flame;
inline std::vector<Data> FireSchedule(bool host,bool trace){
    cf::enabled=trace;
    Endpoint a(host),b(!host);
    stream::Source source;
    stream::Receiver receiver;
    Id next{};std::vector<Data> bytes;
    for(unsigned ms:{0u,1u,80u,250u,251u,500u,550u,570u,800u}){
        const auto now=Start+ms;
        a.Bind(now);b.Bind(now);
        const bool trigger=ms>=1&&ms<500;
        const int fuel=ms<80?10:ms<550?9:0;
        cf::Input(now,now,18,trigger);
        const bool firing=source.Firing(13,fuel,trigger,now);
        source.Tick(firing,now,next,[&](const Event& e){return a.ch.Publish(a.ch.Current(now),e,now);});
        stream::Observe(now,now,a.bodies,{{FlamethrowerItem,stream::Ammo,11,"held"},fuel,true,trigger,firing,source.on,source.id},source.drop);
        for(const auto& packet:a.Send(now)){
            bytes.push_back(packet);
            b.Rx(packet,now);
            Check(!b.Rx(packet,now),"duplicate stream ignored");
        }
        b.ch.Present(now,[&](const Event& e,const BodyPair&,SoundAttempt& attempt){
            const bool accepted=receiver.Accept(e.objectId,attempt.serial,e.style!=0,attempt.ageMs,now);
            bytes.push_back({std::uint8_t(accepted),std::uint8_t(receiver.Active(now)),e.style});
            return accepted?Presentation::Played:Presentation::Dropped;
        });
        bytes.push_back({std::uint8_t(source.on),std::uint8_t(receiver.Active(now)),std::uint8_t(next)});
    }
    Check(receiver.closed&&!source.on&&next==1,"one start, refresh and stop");
    return bytes;
}
inline void ContinuousFire(){
    for(bool host:{false,true}){
        const auto before=cf::order.load();
        const auto plain=FireSchedule(host,false);
        Check(cf::order==before,"off does not publish");
        Check(FireSchedule(host,true)==plain&&cf::order>before,"identical bytes and state on both seats");
    }
    auto json=cf::Status();
    for(const auto* stage:{"player-is-firing","published","received","duplicate","played","held"})
        Check(json.find(stage)!=std::string::npos,"trace missed a stage");
    cf::Journal<8> ring;
    for(unsigned i=1;i<=16;++i)ring.Add(i,"fixture","n",i);
    cf::Row row{};
    Check(!ring.slots[0].Get(8,row)&&ring.slots[0].Get(16,row)&&row.values[0]==16,"wrapped rows are distinct");
    std::ostringstream snapshot;ring.Write(snapshot);
    Check(snapshot.str().find("\"wrapped\":8")!=std::string::npos,"report bounded overwrite");
    cf::Journal<16> racing;
    const auto writer=[&]{for(Id i=1;i<=20000;++i)racing.Add(i,"test","value complement",i,~i);};
    std::thread one(writer),two(writer);
    for(unsigned i=0;i<20000;++i){
        const auto n=racing.total.load();
        if(n&&racing.slots[n%16].Get(n,row))Check(row.values[0]==~row.values[1],"partial journal read");
    }
    one.join();two.join();
    Check(racing.total==40000,"concurrent producer accounting");
    std::cout<<"PASS continuous fire observer keeps wire and receiver decisions, bounded concurrent snapshots\n";
}
} // namespace shot_test
