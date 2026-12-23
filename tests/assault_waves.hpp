#pragma once
#include "../src/assault_waves.hpp"
#include <cstring>

namespace r55_wave_tests {
namespace aw=standalone::assault_waves;
using encounter_start::Box;
using Id=aw::Id;
class Hud {
    aw::Room room_;
    aw::Journal journal_;
public:
    explicit Hud(aw::Room room):room_(room){}
    void Boundary(Id symbol){journal_.Add(room_,aw::Broadcast(symbol));}
    void Counts(bool ordinal,int value,int total,bool opening=false,Id eventFiber=0){
        Box count{static_cast<Id>(value),0,encounter_start::IntTag,0};
        Box flag{opening?1u:0u,0,encounter_start::BoolTag,0};
        Box n{static_cast<std::uint32_t>(total),0,encounter_start::IntTag,0};
        const Id first=reinterpret_cast<Id>(&count),last=reinterpret_cast<Id>(&n);
        std::array<Id,5> args{ordinal?aw::UpdateWave:aw::UpdateEnemies,aw::Widget,first,
            ordinal?last:reinterpret_cast<Id>(&flag),last};
        auto observation=aw::DecodeHud(std::span(args).first(ordinal?4u:5u),[](Id pointer,Box& out){return native_join::native::Read(pointer,out);});
        Check(observation.kind!=(aw::Kind::None),"stock-style script HUD message is decoded");
        if(eventFiber&&observation.kind==aw::Kind::Population)observation.npcDiedVictim=aw::DeathVictim(eventFiber,[](auto address,auto& v){return native_join::native::Read(address,v);});
        journal_.Add(room_,observation);
    }
    std::string Json(){return journal_.Json();}
};
inline void Forwarding(){
    for(Id sentinel:{Id{UINT32_MAX},Id{UINT64_MAX}}){
        aw::Boxes boxes{{{0,12,2,13},{0,21,1,22},{sentinel,34,2,35}}};
        const auto before=boxes;
        std::array<Id,5> args{aw::UpdateEnemies,aw::Widget,reinterpret_cast<Id>(&boxes[0]),
            reinterpret_cast<Id>(&boxes[1]),reinterpret_cast<Id>(&boxes[2])};
        const auto input=args;
        aw::Boxes copy{};unsigned reads{};
        const auto event=aw::DecodeHud(args,[&](Id at,Box& b){++reads;return native_join::native::Read(at,b);},&copy);
        Check(event==aw::Event{aw::Kind::Population,0,-1}&&reads==3,"one decode of the original zero");
        Id result{},alternate{},vm{};
        auto stock=[&](Id* out,Id count,const Id* argv,void* context){
            Check(out==&result&&count==5&&context==&vm&&argv!=args.data()&&argv[2]!=args[2],"current HUD call");
            for(unsigned i:{0u,1u,3u,4u})Check(argv[i]==args[i],"unchanged argument");
            const auto replacement=*reinterpret_cast<const Box*>(argv[2]);
            Check(replacement.payload==7&&replacement.metadata==12&&replacement.tag==2&&replacement.tail==13,"only payload changes");
            *out=23;return &alternate;
        };
        Check(aw::ForwardCount(stock,&result,args.data(),&vm,args,copy[0],7)==&alternate&&result==23,"stock result preserved");
        Check(args==input&&!std::memcmp(boxes.data(),before.data(),sizeof(boxes)),"VM values never written");
        boxes={};Id later{};
        aw::SendZero([&](Id* out,Id count,const Id* argv,void* context){
            Check(out!=&result&&context==&later&&count==5&&argv[0]==input[0]&&argv[1]==input[1],"current release context");
            for(unsigned i=0;i<3;++i)
                Check(argv[2+i]!=args[2+i]&&!std::memcmp(reinterpret_cast<const void*>(argv[2+i]),&before[i],sizeof(Box)),
                      "fresh typed stack arguments preserve sentinel and metadata");
            *out=98;return out;
        },&later,copy);
        Check(result==23,"scratch does not alias gate output");
    }
    aw::Journal log;
    const aw::Room room{{7,8,5,1},9,false};
    log.Add(room,{aw::Kind::Population,0,-1,42},100,1);
    log.Add(room,{aw::Kind::Release},350);
    const auto raw=log.Json();
    Check(raw.find("\"tick\":100,\"value\":0,\"total\":-1,\"displayed\":1")!=std::string::npos&&
          raw.find("\"tick\":350,\"displayed\":0")!=std::string::npos&&
          raw.find("npcDiedVictim")==raw.rfind("npcDiedVictim")&&raw.find("npcDiedVictim")!=std::string::npos,
          "one raw death and a distinct display release");
    std::cout<<"PASS r776 Assault HUD preserves typed boxes, raw deaths and stock results\n";
}
inline void Units(){
    Forwarding();
    constexpr Id A=170,B=180,C=190;
    Box alive{1,0,2,0},flag{0,0,1,0},total{UINT64_MAX,0,2,0};
    const auto read=[&](Id at,Box& out){
        if(at==A)out=alive;else if(at==B)out=flag;else if(at==C)out=total;else return false;
        return true;
    };
    std::array<Id,5> args{aw::UpdateEnemies,aw::Widget,A,B,C};
    const auto decode=[&]{return aw::DecodeHud(args,read);};
    Check(decode()==aw::Event{aw::Kind::Population,1,-1},"sign-extended -1 on death refresh");
    total.payload=UINT32_MAX;Check(decode().kind==aw::Kind::Population,"32-bit -1 on death refresh");
    total.payload=0;Check(decode().kind==aw::Kind::None,"unknown sentinel");
    flag.payload=1;Check(decode()==aw::Event{aw::Kind::Opening,1,0},"keep an observed living surplus even when the authored total is zero");
    total.payload=3;Check(decode()==aw::Event{aw::Kind::Opening,1,3},"opening population");
    args[1]=12;Check(decode().kind==aw::Kind::None,"other widgets cannot claim an Assault update");args[1]=aw::Widget;
    flag.tag=2;Check(decode().kind==aw::Kind::None,"schema tags checked");flag.tag=1;
    args[2]=44;Check(decode().kind==aw::Kind::None,"unreadable box");args[2]=A;
    args[0]=aw::UpdateWave;Check(decode().kind==aw::Kind::None,"exact arity required");args[3]=C;
    const auto ord=[&]{return aw::DecodeHud(std::span(args).first(4),read);};
    Check(ord()==aw::Event{aw::Kind::Ordinal,1,3},"wave ordinal and wave total");
    alive.payload=0;Check(ord().kind==aw::Kind::None,"zero ordinal");alive.payload=4;
    Check(ord().kind==aw::Kind::None,"earlier total cannot establish this wave");
    Check(aw::Broadcast(aw::Widget).kind==aw::Kind::None,"unrelated broadcast");
    aw::Journal j;j.Add({},aw::Broadcast(aw::End));Check(j.Json()=="{\"total\":0,\"history\":[]}","invalid room refused");
    for(unsigned i=0;i<130;++i)j.Add({{9,12,1,1},17,true},aw::Broadcast(aw::Start));
    Check(j.Json().find("\"total\":130,\"history\":[{\"serial\":3,")!=std::string::npos,"bounded ordered history exposes first retained serial");
    std::cout<<"PASS r55 Assault wave broadcasts and typed HUD script events\n";
}
}
