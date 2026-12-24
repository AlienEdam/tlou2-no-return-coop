// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <thread>

namespace shot_test {
namespace cf=standalone::continuous_fire;
namespace stream=standalone::player_fire_flame;
#ifdef NR_LIMB_READ_TEST
inline unsigned stockCalls{},beforeStock{};
inline void __fastcall StockEmission(Id,const void*,const void*,Id,Id,bool){
    ++stockCalls;beforeStock=limb_read_tests::current->count;SetLastError(137);
}
inline void PhysicalReads(){
    namespace lr=standalone::limb_record;
    std::array<Id,48> actor{},manager{};
    const auto body=reinterpret_cast<Id>(actor.data());
    std::array<Id,2> entry{0,body};
    actor[0x80/8]=reinterpret_cast<Id>(entry.data());actor[0x90/8]=Id{3}<<32;actor[0xc0/8]=31;
    manager[0x118/8]=FlamethrowerItem;
    const auto stock=stream::stockPhysical;
    stream::stockPhysical=StockEmission;
    for(bool nested:{false,true})for(bool record:{false,true}){
        lr::ScopedCapture outer;
        if(nested)outer.Cover();
        Check(lr::Deciding()==nested,"physical enclosing decision");
        cf::enabled=record;
        const auto calls=stockCalls;
        limb_read_tests::Tape tape{};
        limb_read_tests::current=&tape;
        stream::PhysicalHook(reinterpret_cast<Id>(manager.data()),nullptr,nullptr,stream::Shell,body,true);
        const auto error=GetLastError();
        limb_read_tests::current=nullptr;
        Check(error==137&&stockCalls==calls+1&&!beforeStock,"physical stock boundary");
        Check(tape.count==(record&&!nested?7u:0u),"physical recorder read during a decision");
    }
    stream::stockPhysical=stock;
    std::cout<<"PASS continuous fire physical pre-stock and nested reads 0, later reads 7, stock result preserved\n";
}
#endif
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
inline void Expiry(){
    // Both queues on the same channel. Retry and leave presentation pending
    // at the inclusive deadline, then expire via each caller, including exits.
    for(unsigned path=0;path<4;++path){
        Endpoint a(true),b(false);
        Event e{};e.kind=Kind::Flame;e.cue=FlamethrowerItem;e.objectId=61;e.style=1;
        Check(a.ch.Publish(a.ch.Current(Start),e,Start)&&b.ch.Publish(b.ch.Current(Start),e,Start),"publish both");
        const auto incoming=b.Send(Start);
        Check(incoming.size()==1&&a.Rx(incoming.front(),Start)&&a.Send(Start).size()==1,"pending both ways");
        const auto pending=[](const Event&,const BodyPair&,SoundAttempt& attempt){
            Check(attempt.ageMs==800,"inclusive deadline");
            return Presentation::Pending;
        };
        a.Bind(Start+800);
        const auto before=cf::network.total.load();
        Check(a.Send(Start+800).size()==1,"delayed retry");
        a.ch.Present(Start+800,pending);
        Check(cf::network.total==before+2,"no early expiry");
        const auto now=Start+801;
        if(path!=3)a.Bind(now);
        if(path==0)Check(a.ch.Publish(a.ch.Current(now),e,now),"publish after expiry");
        if(path==1)Check(a.Send(now).empty(),"retry expired");
        if(path==2)Check(!a.Rx(incoming.front(),now),"duplicate after expiry");
        if(path==3)a.ch.Present(now,pending);
        for(unsigned j=0;j<2;++j){
            const auto n=before+3+j;
            cf::Row r{};
            Check(cf::network.slots[n%cf::network.slots.size()].Get(n,r)&&r.tick==now&&
                  std::string_view(r.event)==(j?"send expired":"receive expired")&&
                  r.values[r.count-4]==61&&r.values[r.count-3]==1&&r.values[r.count-1]==801,"expiry age and serial");
        }
    }
}
inline void HandPoses(){
    using Fault=stream::HandFault;using Pose=native_join::Body;
    const Pose root{{381.f,25.f,608.f,1.f,0.f,.110307f,0.f,.993898f}};
    const auto judge=[&](Pose hand,Fault want,const char* why,Pose body){
        float distance{};Check(stream::JudgeHand(hand,body,distance)==want,why);
    };
    Pose hand=root;hand.v[0]+=.4f;hand.v[1]+=1.3f;
    // An attached actor's w was recorded at -6.3 in paired play.
    for(float hw:{0.f,1.f,2.f,-6.337501f})for(float bw:{1.f,2.f,-6.337501f}){
        auto h=hand,b=root;h.v[3]=hw;b.v[3]=bw;judge(h,Fault::None,"w is not position",b);
    }
    judge({{0,0,0,1,0,0,0,1}},Fault::Far,"a missing joint's default pose cannot draw",root);
    auto bad=hand;bad.v[0]=std::numeric_limits<float>::quiet_NaN();judge(bad,Fault::NonFinite,"nonfinite hand",root);
    bad=hand;bad.v[2]=200000.f;judge(bad,Fault::Range,"hand out of the world",root);
    bad=hand;bad.v[7]=0.f;judge(bad,Fault::Rotation,"hand without rotation",root);
    bad=root;bad.v[7]=0.f;judge(hand,Fault::Rotation,"unreadable partner",bad);
    bad=hand;bad.v[0]=root.v[0]+3.1f;judge(bad,Fault::Far,"hand away from partner",root);
}
inline void VisualAttempts(){
    const auto gear=cf::gear.total.load();
    auto n=cf::effects.total.load();
    const auto expect=[&](const char* event,const std::array<Id,16>& values){
        ++n;
        cf::Row row{};
        Check(cf::effects.slots[n%cf::effects.slots.size()].Get(n,row)&&row.tick==Start&&
              std::string_view(row.event)==event&&row.count==values.size()&&row.values==values,
              "visual result lost the held weapon or hand outcome");
    };
    stream::VisualAttempt a{1,8,32,3,FlamethrowerItem,4};
    a.Record(Start,"piece capacity");
    expect("piece capacity",{1,8,0,0,0,0,32,3,FlamethrowerItem,4,stream::Hand,0,0,0,0,0});
    a.lookupAttempted=true;
    a.Record(Start,a.Failure());
    expect("locator failed",{1,8,0,0,0,0,32,3,FlamethrowerItem,4,stream::Hand,1,0,0,0,0});
    a.lookupReturned=true;
    for(Id loc:{0ull,32ull,0x10001ull}){
        a.locatorPresent=loc!=0;
        const auto hand=stream::HandPose(loc,0x20000);
        a.poseChecked=hand.checked;
        Check(!hand.Valid()&&!hand.checked,"invalid locator skipped pose validation");
        a.Record(Start,a.Failure());
        expect(loc?"invalid locator":"null locator",{1,8,0,0,0,0,32,3,FlamethrowerItem,4,stream::Hand,1,1,loc!=0,0,0});
    }
    a.poseChecked=true;
    a.Record(Start,a.Failure());
    expect("bad hand pose",{1,8,0,0,0,0,32,3,FlamethrowerItem,4,stream::Hand,1,1,1,1,0});
    a.poseValid=true;
    for(Id gen:{4ull,17ull}){
        a.weaponGeneration=gen;
        a.Record(Start,"particle",stream::Muzzle,true,0,false);
        expect("particle",{1,8,stream::Muzzle,1,0,0,32,3,FlamethrowerItem,gen,stream::Hand,1,1,1,1,1});
        a.Record(Start,"particle",stream::Shell,true,1ull<<32,true);
        expect("particle",{1,8,stream::Shell,1,1ull<<32,1,32,3,FlamethrowerItem,gen,stream::Hand,1,1,1,1,1});
    }
    HandPoses();
    Check(cf::gear.total==gear&&cf::effects.total==n,"one result per attempt without a gear poll");
    std::cout<<"PASS continuous fire keeps the held weapon and distinguishes skipped and failed hand checks without a gear poll\n";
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
    Expiry();
    VisualAttempts();
    const auto gear=cf::gear.total.load(),fx=cf::effects.total.load();
    cf::Gear sample{12,8,3,HostLook,3,FlamethrowerItem,FlamethrowerItem,1,0,1,1};
    for(Id t=0;t<97000;t+=50)cf::Equipment(Start+t,sample);
    Check(cf::gear.total==gear+97&&cf::effects.total==fx&&cf::Watching(Start+102949),"coalesced gear keeps full tail");
    sample.attached=0;cf::Equipment(Start+96951,sample);
    Check(cf::gear.total==gear+98,"gear change without heartbeat delay");
    cf::Journal<8> history;
    for(unsigned i=1;i<=16;++i)history.Add(i,"fixture","n",i);
    cf::Row row{};
    Check(!history.slots[0].Get(16,row)&&history.slots[0].Get(8,row)&&row.values[0]==8,"never erase published evidence");
    std::ostringstream snapshot;
    Check(history.Write(snapshot)&&snapshot.str().find("\"lost\":8,\"firstLostMs\":9")!=std::string::npos,"report incomplete history");
    Check(cf::Status(Start+102950).find("\"incomplete\":1")!=std::string::npos&&
          cf::Status(Start+102951).find("\"incomplete\":0")!=std::string::npos,"pending tail boundary");
#ifdef NR_LIMB_READ_TEST
    PhysicalReads();
#endif
    cf::Journal<16> racing;
    const auto writer=[&]{for(Id i=1;i<=20000;++i)racing.Add(i,"test","value complement",i,~i);};
    std::thread one(writer),two(writer);
    for(unsigned i=0;i<20000;++i){
        const auto n=i%16+1;
        if(racing.slots[n%16].Get(n,row))Check(row.values[0]==~row.values[1],"partial journal read");
    }
    one.join();two.join();
    Check(racing.total==40000,"concurrent producer accounting");
    for(unsigned n=1;n<=16;++n)Check(racing.slots[n%16].Get(n,row)&&row.values[0]==~row.values[1],"concurrent prefix lost");
    std::cout<<"PASS continuous fire both queues expire at 801 ms on four paths, gear coalesces and published history survives overflow\n";
    std::cout<<"PASS continuous fire observer keeps wire and receiver decisions, bounded concurrent snapshots\n";
}
} // namespace shot_test
