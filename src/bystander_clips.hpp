#pragma once
#include "bystander_pair.hpp"
#include "tw_player_inputs.hpp"
#include "lib/enemy/native.hpp"
#include <bit>
#include <initializer_list>
#include <optional>
#include <string_view>

namespace standalone::bystander::clips {
using Pin=tw_player_inputs::detail::Pin;
enum Call : unsigned {Expected,Animate,Allocate,Stop,Length,SetLocator,GetPhase,World};
inline constexpr std::array<Pin,8> Pins{{
    {"get-channel-locator-from-ap-ref",0xd42130,32,0x18bed1d130d631a4ULL},
    {"animate_",0x1879350,32,0xa5aaae95cd951e7aULL},
    {"#%alloc-array",0x14b62d0,32,0xcda825955cc73e33ULL},
    {"stop-animating",0x1880000,32,0x3c22594d7d39bd56ULL},
    {"get-animation-duration",0x187b610,32,0xe327a8a9ba6a7603ULL},
    {"set-object-locator",0xd5b8c0,32,0xc8972fba6c73cdf8ULL},
    {"get-animation-phase",0x187bd70,32,0x3c22e94d7d3ab206ULL},
    {"world locator of BoundFrame",0x133db30,32,0x409a6291ccc05f06ULL}
}};
inline bool Verify(std::uintptr_t base){
    return std::all_of(Pins.begin(),Pins.end(),[&](const auto& pin){return tw_player_inputs::detail::Matches(base,pin);});
}
struct alignas(16) BoundFrame {
    std::uint32_t tag[2]{0x7fcccccc,0x7fcccccc};
    Id binding{};
    std::array<float,8> parent{0,0,0,0,0,0,0,1};
    Pose local{};
};
static_assert(sizeof(BoundFrame)==0x50&&offsetof(BoundFrame,local)==0x30);
using Native=std::uint64_t*(__fastcall*)(std::uint64_t*,std::uint64_t,const std::uint64_t*,void*);
struct Script {
    std::uintptr_t base{};
    void* context{};
    bool Invoke(Call which,std::initializer_list<Id> args,Id& value)const{
        Id result[2]{};
        constexpr melee_trace::Tap taps[]{melee_trace::ChannelLocator,melee_trace::Animate,melee_trace::TapCount,melee_trace::StopClip,
            melee_trace::Duration,melee_trace::Place,melee_trace::Phase,melee_trace::BoundWorld};
        const auto entity=args.size()?*args.begin():0;
        int subject=-1;
        if(melee_trace::memory.load()&&entity)
            for(int i=0;i<3;++i)if(melee_trace::bodies[i].scope.load()==melee_trace::currentScope.load()&&melee_trace::bodies[i].id.load()==entity)subject=i;
        melee_trace::Call edge(taps[which],entity,args.size()>1?args.begin()[1]:0,args.size()>2?args.begin()[2]:0,args.size()>3?args.begin()[3]:0,_ReturnAddress(),subject);
        if(!base||!context||!r15_context::OwnsIdleFrame()||
           !nr_enemy::GuardedNative(reinterpret_cast<Native>(base+Pins[which].rva),result,args.size(),args.begin(),context))return false;
        value=edge.Result(result[0]);return true;
    }
    float Seconds(Id entity,Id clip)const{
        Id result{};if(!entity||!clip||!Invoke(Length,{entity,clip},result))return 0;
        const float seconds=std::bit_cast<float>(static_cast<std::uint32_t>(result));
        return Duration(seconds)?seconds:0;
    }
    std::optional<float> CurrentPhase(Id entity,Id clip)const{
        Id result{};if(!entity||!clip||!Invoke(GetPhase,{entity,2,clip},result))return {};
        const float phase=std::bit_cast<float>(static_cast<std::uint32_t>(result));
        return std::isfinite(phase)&&phase>=0&&phase<=1.01f?std::optional<float>{(std::min)(phase,1.f)}:std::nullopt;
    }
    bool Aligned(Id entity,Id clip,const Pose& ap,float phase,Pose& out)const{
        BoundFrame bf{};bf.local=ap;Id result{};
        if(!entity||!clip||!ValidPose(ap)||!Invoke(Expected,{entity,clip,reinterpret_cast<Id>(&bf),
            std::bit_cast<std::uint32_t>(phase),0x509903bb65ac341eULL,0x05fed8d7a1d8cf89ULL},result))return false;
        std::array<std::uint32_t,2> tags{};
        if(!native_join::native::Read(result,tags)||tags[0]!=bf.tag[0]||tags[1]!=bf.tag[1])return false;
        using GetWorld=const Pose*(__fastcall*)(const void*,float*);
        alignas(16) float buffer[16]{};
        melee_trace::Call worldTrace(melee_trace::BoundWorld,entity,clip,result,melee_trace::Bits(phase),_ReturnAddress(),melee_trace::SubjectById(entity));
        const auto world=reinterpret_cast<GetWorld>(base+Pins[World].rva)(reinterpret_cast<const void*>(result),buffer);
        if(!native_join::native::Read(reinterpret_cast<Id>(world),out))return false;
        worldTrace.Result(world);worldTrace.Data(melee_trace::Reference,melee_trace::Bits(out.position[0],out.position[1]),melee_trace::Bits(out.position[2],out.rotation[0]),melee_trace::Bits(out.rotation[1],out.rotation[2]),melee_trace::Bits(out.rotation[3]),bf.binding);
        out.position[3]=1;return ValidPose(out);
    }
    bool Place(Id entity,const Pose& pose)const{
        BoundFrame bf{};bf.local=pose;Id result{};
        return entity&&ValidPose(pose)&&Invoke(SetLocator,{entity,reinterpret_cast<Id>(&bf)},result);
    }
    template<class Current> bool PlayLayer(Id entity,Id clip,const Pose* reference,float phase,float blend,Current current)const{
        BoundFrame bf{};if(reference)bf.local=*reference;
        const unsigned count=1u+(reference?1u:0u)+(phase>.0005f?1u:0u);
        Id array{},table{};
        if(!Invoke(Allocate,{sidSingleFrame,16,count,1},array)||!native_join::native::Read(array,table)||!table)return false;
        struct Argument {std::uint32_t key{},reserved{};Id value{};};
        std::array<Argument,3> args{};args[0]={28,0,std::bit_cast<std::uint32_t>(blend)};
        if(reference)args[1]={10,0,reinterpret_cast<Id>(&bf)};
        if(phase>.0005f)args[count-1]={58,0,std::bit_cast<std::uint32_t>(phase)};
        for(unsigned i=0;i<count;++i){
            Id entry{};
            if(!native_join::native::Read(table+i*sizeof(Id),entry)||!entry||!native_join::native::Write(entry,args[i]))return false;
        }
        Id result{};return current()&&Invoke(Animate,{entity,clip,array},result)&&result&&result!=UINT64_MAX;
    }
    bool Play(Id entity,Id clip,const Pose& reference,float phase,float blend)const{
        return PlayLayer(entity,clip,&reference,phase,blend,[]{return true;});
    }
    void Fade(Id entity,Id clip,float blend=.3f)const{
        Id result{};if(entity&&clip)Invoke(Stop,{entity,2,std::bit_cast<std::uint32_t>(blend),clip,0},result);
    }
    inline static constexpr Id sidSingleFrame=[]{
        Id hash=14695981039346656037ULL;
        for(char c:std::string_view("single-frame"))hash=(hash^static_cast<unsigned char>(c))*1099511628211ULL;
        return hash;
    }();
};
}
