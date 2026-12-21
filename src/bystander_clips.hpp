#pragma once
#include "combat_observation.hpp"
#include "root_write.hpp"
#include "rescue_alignment.hpp"
#include "bystander_pair.hpp"
#include "bystander_clip_pins.hpp"
#include "lib/enemy/native.hpp"
#include <bit>
#include <initializer_list>
#include <optional>
#include <string_view>

namespace standalone::bystander::clips {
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
    template<class Gate=std::true_type> bool Invoke(Call which,std::initializer_list<Id> args,Id& value,Gate gate={})const{
        Id result[2]{};
        constexpr melee_trace::Tap taps[]{melee_trace::ChannelLocator,melee_trace::Animate,melee_trace::TapCount,melee_trace::StopClip,
            melee_trace::Duration,melee_trace::Place,melee_trace::Phase,melee_trace::BoundWorld};
        const auto entity=args.size()?*args.begin():0;
        int subject=-1;
        if(melee_trace::memory.load()&&entity)
            for(int i=0;i<3;++i)if(melee_trace::bodies[i].scope.load()==melee_trace::currentScope.load()&&melee_trace::bodies[i].id.load()==entity)subject=i;
        melee_trace::Call edge(taps[which],entity,args.size()>1?args.begin()[1]:0,args.size()>2?args.begin()[2]:0,args.size()>3?args.begin()[3]:0,_ReturnAddress(),subject);
        if(!base||!context||!r15_context::OwnsIdleFrame()||!gate()||
           !nr_enemy::GuardedNative(reinterpret_cast<Native>(base+Pins[which].rva),result,args.size(),args.begin(),context))return false;
        value=edge.Result(result[0]);return true;
    }
    float Seconds(Id entity,Id clip,bool observe=false)const{
        Id result{};
        const bool invoked=entity&&clip&&Invoke(Length,{entity,clip},result);
        const float seconds=std::bit_cast<float>(static_cast<std::uint32_t>(result));
        const bool valid=invoked&&Duration(seconds);
        if(observe)history_log::Keep(history_log::Bite,"script length","actor clip invoked result secondsBits accepted",
            {entity,clip,invoked,result,seconds,valid},!invoked?"lookup failed":!valid?"invalid script duration":"");
        return valid?seconds:0;
    }
    std::optional<float> CurrentPhase(Id entity,Id clip,bool* queried=nullptr)const{
        Id result{};std::optional<float> measured;
        if(queried)*queried=false;
        if(entity&&clip&&Invoke(GetPhase,{entity,2,clip},result)){
            const float phase=std::bit_cast<float>(static_cast<std::uint32_t>(result));
            if(queried)*queried=std::isfinite(phase)&&phase<=1.01f;
            if(std::isfinite(phase)&&phase>=0&&phase<=1.01f)measured=(std::min)(phase,1.f);
        }
        if(entity&&rescue_alignment::Watching()){
            rescue_alignment::Row r("clip",3,measured?"measured":"unavailable");
            r.clip=clip;r.phase=measured.value_or(-1.f);rescue_alignment::journal.Add(r,entity,true);
        }
        return measured;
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
        out.position[3]=1;const bool ok=ValidPose(out);
        if(ok&&rescue_alignment::Watching()){
            rescue_alignment::Row r("projection",3,ap==Pose{}?"identity":"placed");r.clip=clip;r.phase=phase;r.Pose(out);
            rescue_alignment::journal.Add(r,entity,true);
        }
        return ok;
    }
    bool Place(Id entity,const Pose& pose)const{
        BoundFrame bf{};bf.local=pose;Id result{};
        rescue_alignment::Operation op("script locator",entity,Pins[SetLocator].rva,true);
        op.Pose("asked",pose);
        if(!entity||!root_write::Pose(root_write::Writer::ScriptLocator,ValidPose(pose))){
            op.Emit("finished",{},false);return false;
        }
        op.Pose("issued",pose);
        const bool ok=Invoke(SetLocator,{entity,reinterpret_cast<Id>(&bf)},result);
        op.Emit("finished",{},ok);
        return ok;
    }
    template<class Current,class Gate=std::true_type> bool PlayLayer(Id entity,Id clip,const Pose* reference,float phase,float blend,Current current,Gate gate={},Id* command=nullptr)const{
        rescue_alignment::Operation op("layer",entity,Pins[Animate].rva,true);
        rescue_alignment::Row layer;layer.clip=clip;layer.phase=phase;layer.flags=rescue_alignment::Critical;
        if(reference)layer.Pose(*reference);
        layer.sequence=std::bit_cast<std::uint32_t>(blend);
        op.Emit("asked",layer);
        const auto refused=[&](unsigned stage){
            if(command)obs::Note(obs::Bite,"command refused","actor clip stage",{entity,clip,stage});
            layer.detail=stage;op.Emit("finished",layer,false);return false;};
        if(reference&&!root_write::Pose(root_write::Writer::ScriptLocator,ValidPose(*reference)))return refused(1);
        BoundFrame bf{};if(reference)bf.local=*reference;
        const unsigned count=1u+(reference?1u:0u)+(phase>.0005f?1u:0u);
        Id array{},table{};
        if(!Invoke(Allocate,{sidSingleFrame,16,count,1},array)||!native_join::native::Read(array,table)||!table)return refused(2);
        struct Argument {std::uint32_t key{},reserved{};Id value{};};
        std::array<Argument,3> args{};args[0]={28,0,std::bit_cast<std::uint32_t>(blend)};
        if(reference)args[1]={10,0,reinterpret_cast<Id>(&bf)};
        if(phase>.0005f)args[count-1]={58,0,std::bit_cast<std::uint32_t>(phase)};
        for(unsigned i=0;i<count;++i){
            Id entry{};
            if(!native_join::native::Read(table+i*sizeof(Id),entry)||!entry||!native_join::native::Write(entry,args[i]))return refused(3);
        }
        Id result{};
        if(!current())return refused(4);
        op.Emit("issued",layer);
        const bool invoked=Invoke(Animate,{entity,clip,array},result,gate);
        const bool ok=invoked&&result&&result!=UINT64_MAX;
        if(command)obs::Note(obs::Bite,"animation return","actor clip phaseBits invoked result accepted",
            {entity,clip,phase,invoked,result,ok});
        if(ok&&command)*command=result;
        op.Emit("finished",layer,ok);
        if(entity&&rescue_alignment::Watching()){
            rescue_alignment::Row r("layer",3,ok?"accepted":"refused");r.phase=phase;r.clip=clip;
            if(reference)r.Pose(*reference);
            r.sequence=std::bit_cast<std::uint32_t>(blend);
            rescue_alignment::journal.Add(r,entity,true,true);
        }
        return ok;
    }
    template<class Current> bool PlayLayer(Id entity,Id clip,const Pose* reference,float phase,float blend,Current current,Id* command)const{
        return PlayLayer(entity,clip,reference,phase,blend,current,std::true_type{},command);
    }
    bool Play(Id entity,Id clip,const Pose& reference,float phase,float blend)const{
        return PlayLayer(entity,clip,&reference,phase,blend,[]{return true;});
    }
    bool Fade(Id entity,Id clip,float blend=.3f)const{
        Id result{};const bool ok=entity&&clip&&Invoke(Stop,{entity,2,std::bit_cast<std::uint32_t>(blend),clip,0},result);
        if(entity&&rescue_alignment::Watching()){
            rescue_alignment::Row r("fade",3,ok?"accepted":"refused");r.clip=clip;
            rescue_alignment::journal.Add(r,entity,true,true);
        }
        return ok;
    }
    inline static constexpr Id sidSingleFrame=[]{
        Id hash=14695981039346656037ULL;
        for(char c:std::string_view("single-frame"))hash=(hash^static_cast<unsigned char>(c))*1099511628211ULL;
        return hash;
    }();
};
}
