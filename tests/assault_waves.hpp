#pragma once
#include "../src/assault_waves.hpp"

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
inline void Units(){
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
