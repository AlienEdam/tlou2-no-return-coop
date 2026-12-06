#pragma once
#include "../src/assault_clock_native.hpp"

namespace r70_assault_tests {
namespace ac=standalone::assault_clock;
namespace stock=ac::retail;
using ac::Id;
constexpr Id Map=0x825fdc90ULL,HudRecovery=0x4adb7a27f0cf87e9ULL,ManagerRecovery=0x1e9c2f8e21bf450aULL;
using Bytes=std::vector<std::uint8_t>;
inline bool Near(float a,float b){return std::fabs(a-b)<.0005f;}
template<class T> void Put(void* base,size_t off,T value){std::memcpy(static_cast<std::uint8_t*>(base)+off,&value,sizeof(value));}
struct NativeTimer {
    std::array<std::uint8_t,0x400> instance{};
    std::array<std::uint8_t,0xa0> process{},values{};
    std::array<std::uint8_t,16> schema{},list{},handle{};
    std::array<std::uint8_t,3*0x30> fields{};
    stock::Layout layout{};
    ac::Script script;
    explicit NativeTimer(ac::Script kind):script(kind){
        Put(instance.data(),0x18,kind==ac::Script::Hud?ac::Hud:ac::Manager);
        State(7);Put(instance.data(),0x58,handle.data());Put(instance.data(),0x60,7u);
        Put(handle.data(),8,process.data());Put(process.data(),0x94,7u);
        Put(instance.data(),0xa0,values.data());Put(schema.data(),8,list.data());
        Put(list.data(),4,ac::Count(script));Put(list.data(),8,fields.data());
        for(unsigned i=0;i<ac::Count(script);++i){
            Put(fields.data(),i*0x30,ac::Variables[ac::Index(script)][i]);
            Put(fields.data(),i*0x30+0x10,stock::TimerType);
            Put(fields.data(),i*0x30+0x18,static_cast<std::int16_t>(Offset(i)));
            Put(fields.data(),i*0x30+0x1a,static_cast<std::uint8_t>(1));
        }
    }
    NativeTimer(const NativeTimer&)=delete;
    unsigned Offset(unsigned i)const{return script==ac::Script::Hud?0x10+4*i:0x38+0x10*i;}
    void State(Id state){Put(instance.data(),0x38,state);}
    void Set(unsigned i,float value){Put(values.data(),Offset(i),value);}
    float Get(unsigned i)const{float result;std::memcpy(&result,values.data()+Offset(i),sizeof(result));return result;}
    stock::Sample Read(float delta){
        stock::Owner owner;stock::Sample sample{};
        Check(stock::OwnerOf(reinterpret_cast<Id>(instance.data()),owner)&&stock::SampleFields(owner,reinterpret_cast<Id>(schema.data()),delta,layout,sample),"read original game timer layout");
        return sample;
    }
    void Tick(ac::Channel& channel,ac::Link link,Id version,Id map,Id now,float delta){
        for(unsigned i=0;i<ac::Count(script);++i)if(!(instance[0x3d1]&(1u<<i)))Set(i,(std::max)(0.f,Get(i)-delta));
        const auto sample=Read(delta);
        channel.Tick(link,version,map,now,sample.frame,[&](unsigned field,float before,float target){return stock::Commit(sample,field,before,target);});
    }
};
inline void Units(){
    NativeTimer hud(ac::Script::Hud);hud.Set(0,3.f);
    const auto sample=hud.Read(.02f);
    Check(stock::Commit(sample,0,3.f,2.5f)&&!stock::Commit(sample,0,3.f,2.25f),"commit once to the observed local field");
    auto current=hud.Read(.02f);Put(hud.process.data(),0x94,8u);
    Check(!stock::Commit(current,0,2.5f,3.f),"recycled owner ignored");
    Put(hud.process.data(),0x94,7u);hud.State(9);
    Check(!stock::Commit(current,0,2.5f,3.f),"changed script phase ignored");
    hud.State(7);hud.instance[0x3d1]=1;
    Check(!stock::Commit(current,0,2.5f,3.f)&&hud.Read(.02f).frame.values[0].paused,"pause-change revalidated at commit");
    Put(hud.fields.data(),0x10,Id(1));stock::Sample refused{};
    Check(!stock::SampleFields(current.owner,reinterpret_cast<Id>(hud.schema.data()),.02f,hud.layout,refused),"changed descriptor refused");
    float target{};using D=ac::Decision;
    Check(ac::Compare(3.f,{3.05f,3,false},3,true,0,target)==D::Close&&ac::Compare(.25f,{1.f,3,false},3,true,0,target)==D::NearZero,"small drift and local near zero");
    Check(ac::Compare(1.f,{.5f,3,false},3,true,250,target)==D::NearZero&&ac::Compare(1.f,{5.f,3,false},3,true,0,target)==D::Large,"projected near zero and four second boundary");
    Check(ac::Compare(2.f,{2.8f,3,false},3,true,500,target)==D::Stale&&ac::Compare(2.f,{2.8f,3,false},2,true,0,target)==D::Serial,"sample age and restart boundary");
    Check(ac::Compare(2.f,{2.8f,3,true},3,true,499,target)==D::Apply&&Near(target,2.8f),"paused field retains host time");
    Check(ac::Compare(2.f,{2.8f,3,false},3,false,499,target)==D::Apply&&Near(target,2.8f),"stopped game clock retains host time");
    std::cout<<"PASS r70 Assault timers use the current owner, active descriptor, elapsed clock and restart thresholds\n";
}
inline void Endpoint(bool guest,unsigned port,std::string_view mode){
    const bool adverse=mode=="reordered";Check(adverse||mode=="jackson","known Assault clock test");
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"start Assault clock socket");
    namespace net=encounter_join;net::Udp udp(net::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    const auto peer=net::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    net::Digest key{};key[1]=45;nr_enemy::Signer signer(key);
    auto sign=[&](auto bytes){return signer.Mac(bytes);};
    auto verify=[&](auto bytes,auto supplied){const auto hash=sign(bytes);return std::equal(hash.begin(),hash.end(),supplied.begin(),supplied.end());};
    ac::Channel channel;NativeTimer hud(ac::Script::Hud),manager(ac::Script::Manager);
    const Id origin=guest?80000:4000;const Id version=guest?41:19;Id now=origin;Id map=Map;
    auto link=[&]{return ac::Link{2201,2202,3,1,now,true,!guest,true};};
    auto tick=[&](float hd,float md){hud.Tick(channel,link(),version,map,now,hd);manager.Tick(channel,link(),version,map,now,md);};
    auto receive=[&](const Bytes& bytes){return channel.Receive(bytes,link(),version,now,verify);};
    using Batch=std::array<Bytes,2>;
    auto exchange=[&](unsigned char phase){
        Batch batch{};const Bytes marker{phase};
        if(guest){
            Check(udp.Send(peer,marker),"request clock publications");
            for(auto& bytes:batch)bytes=r50_awareness_tests::Receive(udp,peer);
        }else{
            Check(r50_awareness_tests::Receive(udp,peer)==marker,"received guest request");
            unsigned index{};
            channel.SendSamples(link(),version,now,sign,[&](auto bytes){
                Check(index<batch.size(),"two observed scripts");batch[index++].assign(bytes.begin(),bytes.end());
                Check(udp.Send(peer,bytes),"send signed clock sample");});
            Check(index==2,"both clocks published");
        }
        return batch;
    };
    hud.Set(0,10.f);manager.Set(0,3.f);tick(0,0);
    now=origin+10;const auto old=exchange(1);
    if(guest)for(auto& bytes:old)Check(receive(bytes),"cache initial sample at guest clock origin");
    now=origin+100;tick(10,10);
    hud.State(HudRecovery);manager.State(ManagerRecovery);hud.Set(0,20.f);manager.Set(1,9.98f);
    now=origin+101;tick(0,0);
    Check(Near(hud.Get(0),20)&&Near(manager.Get(1),9.98f),"old phase cannot change new clocks");
    now=origin+34000;
    if(!guest)tick(1.61f,1.61f);
    now+=10;const auto first=exchange(2);
    if(guest){
        auto bad=first[0];bad.back()^=1;Check(!receive(bad),"changed MAC rejected");
        auto other=link();++other.encounter;
        Check(!channel.Receive(first[0],other,version,now,verify),"foreign encounter rejected");
        for(auto& bytes:first)Check(receive(bytes),"accept host recovery sample");
        for(auto& bytes:old)Check(!receive(bytes),"late first-wave sample rejected");
        now+=90;tick(2.07f,2.07f);
        Check(Near(hud.Get(0),18.29f)&&Near(manager.Get(1),8.27f),"recovery clocks applied through original local variable layout");
        now+=20;for(auto& bytes:first)Check(!receive(bytes),"duplicates do not refresh sample age");
        tick(.02f,.02f);Check(Near(hud.Get(0),18.27f)&&Near(manager.Get(1),8.25f),"correction does not restart or count twice");
    }
    now=origin+36000;
    if(!guest)tick(2.02f,2.f);
    now+=10;const auto second=exchange(3);
    if(guest){
        for(auto& bytes:second)Check(receive(bytes),"accept later recovery sample");
        now+=90;tick(1.895f,1.855f);
        Check(Near(hud.Get(0),16.27f)&&Near(manager.Get(1),6.27f),"negative corrections use the same timer restart");
    }
    if(adverse){
        now=origin+38000;
        if(!guest){manager.Set(1,8.33f);tick(.1f,0);}
        now+=10;const auto restarted=exchange(4);
        if(guest){
            for(auto& bytes:restarted)Check(receive(bytes),"receive host timer restart");
            // Equal state with a different restart cannot drive a still-positive local timer.
            tick(.01f,.01f);Check(Near(manager.Get(1),6.26f),"other restart cannot overwrite positive timer");
            now+=1;manager.Tick(channel,link(),version,map,now,10.f);Check(Near(manager.Get(1),0.f),"expired local timer stays at zero");
            now+=1;map=Map+1;tick(0,0);for(auto& bytes:restarted)Check(!receive(bytes),"reject another map");
            now+=1;map=Map;tick(0,0);for(auto& bytes:restarted)Check(!receive(bytes),"reject prior publication after map return");
            now+=2;NativeTimer other(ac::Script::Hud);other.State(HudRecovery);other.Set(0,15.f);
            other.Tick(channel,link(),version,map,now,0);now+=1;
        }
        now=origin+38100;if(!guest)tick(.02f,.02f);
        const auto late=exchange(5);
        if(guest){
            for(auto& bytes:late)Check(receive(bytes),"signed sample in overlapping lifetime");
            const auto previous=hud.Get(0);tick(.01f,.01f);Check(Near(hud.Get(0),previous-.01f),"two script owners cannot accept an adjustment");
            now+=1001;tick(.01f,.01f);Check(Near(hud.Get(0),previous-.02f),"expired sample cannot alter the remaining owner");
        }
    }
    std::cout<<channel.Json()<<"\n";WSACleanup();
}
}
