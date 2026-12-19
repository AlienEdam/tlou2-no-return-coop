// Use the real inspector and retry opcode with private VM registers.
namespace wave_gate_fixture {
namespace gate=nr_appearance::gate;
namespace look=standalone::r97_look;
using Id=std::uint64_t;
inline thread_local Id frameBase{};
inline bool __fastcall Tls(unsigned){return true;}
inline void __fastcall Frame(unsigned,Id* out){*out=frameBase;}
bool Invoke(look::Vm adapter,look::Waiting query,Id* frame,const Id* args,Id& out,bool inspect){
    const auto saved=gate::original;const auto old=gate::waiting;
    const auto has=gate::hasTls;const auto get=gate::getTls;const bool ready=gate::ready;
    const auto previous=frameBase;
    gate::original=adapter;gate::waiting=query;gate::ready=true;gate::hasTls=Tls;gate::getTls=Frame;
    frameBase=reinterpret_cast<Id>(frame);
    const auto game=nr_appearance::native::game;
    gate::Function object{game+0x2e5c490,game+0x6295a0};
    Id code=28|(1ULL<<16)|(5ULL<<24);
    Id lambda[8]{reinterpret_cast<Id>(&code),0,0x02284cbb38b9cf89ULL,0,0,0xdeadbeef1337f00dULL,1ULL<<32};
    frame[0]=inspect?1:0;frame[1]=reinterpret_cast<Id>(lambda);frame[3]=0;frame[4]=reinterpret_cast<Id>(&object);
    std::copy_n(args,5,frame+0x1a0/8);
    Id registers[6]{};std::copy_n(args,5,registers+1);
    const bool ok=look::Dispatch(&object,registers+1,5,frame+3,&object,0x14b741d);
    out=frame[3];
    gate::original=saved;gate::waiting=old;gate::ready=ready;gate::hasTls=has;gate::getTls=get;frameBase=previous;
    if(!ok||registers[0]>1||(registers[0]&&(frame[0]||out)))throw std::runtime_error("wave VM result or retry opcode");
    return registers[0]==1;
}
}
