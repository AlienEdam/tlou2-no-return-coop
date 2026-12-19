#pragma once
#include "deadly_bite_hooks.hpp"
#include "assault_director_script.hpp"
#include <utility>
#include "lib/run-join/encounter-join/pins.hpp"

namespace standalone::melee_strike_guard {
namespace vm=assault_director::script;
namespace mem=native_join::native;
using Id=std::uint64_t;
using Pin=encounter_start_pin::Target;
inline constexpr std::array Pins{
    Pin{"inventory best melee handle",0xbc5d70,80,0x225958cade19ec5bULL},
    Pin{"weapon key from current item",0x1163d80,14,0xd71c32482f1066b4ULL},
    Pin{"retail weapon definition registry",0x1163da0,115,0xd694aace316d9164ULL},
    Pin{"best melee script getter",0xcb2e60,0x68,0x5979c5d173b513c0ULL}
};
inline bool ClaimStart(bool* issued){
    return !issued||!std::exchange(*issued,true);
}
inline const char* Missing(Id key,Id definition,Id component){
    if(!key)return "copy best melee weapon unavailable";
    if(!definition)return "copy weapon gameplay definition unavailable";
    return component?nullptr:"copy melee component unavailable";
}
// Use the inventory belonging to this seat. The script getter takes no actor
// and can select the physical player when invoked outside a player context.
inline const char* CheckCopy(mem::Handle seat,std::uintptr_t actor){
    using Best=mem::Handle*(__fastcall*)(std::uintptr_t,mem::Handle*);
    using Lookup=std::uintptr_t(__fastcall*)(Id);
    const auto base=mem::game;
    Id inventory{},table{},method{},weapon{},key{},definition{},component{},again{};
    mem::Handle h{};
    if(!actor||actor==mem::Player(0)||mem::Seat(1)!=seat||mem::Resolve(seat)!=actor||
       !mem::Read(actor+0x2ec8,inventory)||!inventory||!mem::Read(inventory,table)||table!=base+0x2cb9600||
       !mem::Read(table+0x78,method)||method!=base+Pins[0].rva)return "copy melee inventory binding unavailable";
    __try{
        if(reinterpret_cast<Best>(method)(inventory,&h)!=&h)return "copy melee handle unavailable";
        weapon=mem::Resolve(h);
        if(weapon&&mem::Read(weapon+0x840,key)&&key){
            definition=reinterpret_cast<Lookup>(base+Pins[2].rva)(key);
            if(definition&&!mem::Read(definition+0x30,component))component=0;
        }
    }__except(EXCEPTION_EXECUTE_HANDLER){return "copy melee inventory query failed";}
    if(mem::Seat(1)!=seat||mem::Resolve(seat)!=actor||!mem::Read(actor+0x2ec8,again)||again!=inventory||
       (weapon&&mem::Resolve(h)!=weapon))return "copy melee weapon binding changed";
    return Missing(key,definition,component);
}
inline unsigned Byte(Id w,unsigned index){return static_cast<unsigned>((w>>(index*8))&255);}
inline bool Symbol(Id op,std::span<const Id> symbols,unsigned type,Id value){
    const auto index=static_cast<unsigned>((op>>16)&65535);
    return vm::OpOf(op)==type&&index<symbols.size()&&symbols[index]==value;
}
struct Arm {unsigned value{},key{};};
// Two stock branches read normal or upgraded damage through the same component.
inline bool DamageArm(std::span<const Id> b,std::span<const Id> pool,unsigned field,Arm& arm){
    if(b.size()<13||!Symbol(b[0],pool,vm::Lookup,assault_director::Sid("lookup-weapon-gameplay-def"))||
       !Symbol(b[1],pool,vm::Lookup,assault_director::Sid("get-player-best-melee-weapon")))return false;
    const auto v=Byte(b[0],1),k=Byte(b[1],1),zero=Byte(b[3],1);
    if(!v||!k||v==k||zero==k||b[2]!=vm::Ins(vm::FastCall,k,k)||b[3]!=vm::Ins(vm::U16,zero)||
       b[4]!=vm::Ins(vm::Move,Byte(b[4],1),k)||b[5]!=vm::Ins(vm::Move,Byte(b[4],1)+1,zero)||
       b[6]!=vm::Ins(vm::FastCall,v,v,2)||b[7]!=vm::Ins(93,v)||b[8]!=vm::Ins(vm::AddImm,v,v,0x30)||
       b[9]!=vm::Ins(15,v,v)||b[10]!=vm::Ins(93,v)||b[11]!=vm::Ins(vm::AddImm,v,v,field)||
       b[12]!=vm::Ins(14,v,v))return false;
    arm={v,k};return true;
}
inline bool GuardComparison(std::span<const Id> code,std::span<const Id> pool,unsigned i,std::vector<Id>& out){
    if(i+45>=code.size())return false;
    Arm upgraded{},ordinary{};
    if(!DamageArm(code.subspan(i),pool,0x98,upgraded)||!DamageArm(code.subspan(i+14),pool,0x94,ordinary)||
       upgraded.value!=ordinary.value||vm::OpOf(code[i+13])!=vm::Branch||vm::Dest(code[i+13])!=i+27||
       !Symbol(code[i+27],pool,vm::Lookup,assault_director::Sid("player-upgrade-active?"))||
       !Symbol(code[i+28],pool,vm::Symbol,assault_director::Sid("strike-attack-increase-damage"))||
       !Symbol(code[i+39],pool,vm::Lookup,assault_director::Sid("get-character-health")))return false;
    const auto cmp=code[i+43];
    const auto result=Byte(cmp,1),health=Byte(code[i+39],1);
    if(cmp!=vm::Ins(31,result,result,health)||code[i+42]!=vm::Ins(vm::FastCall,health,health,1)||
       code[i+44]!=vm::Ins(vm::Move,upgraded.value,result)||
       code[i+32]!=vm::Ins(vm::Move,result,upgraded.value)||code[i+37]!=vm::Ins(vm::Move,result,upgraded.value))return false;
    if(out.empty())out.assign(code.begin(),code.end());
    const auto failed=static_cast<unsigned>(out.size());
    out.push_back(vm::Ins(vm::U16,result));
    out.push_back(vm::To(vm::Ins(vm::Branch),i+44));
    const auto guardArm=[&](unsigned at,Arm a){
        // Check the returned key before lookup. The original zero-argument setup
        // resumes at the same instruction index on success.
        out[at+3]=vm::To(vm::Ins(vm::Branch),static_cast<unsigned>(out.size()));
        out.push_back(vm::To(vm::Ins(vm::IfNot,0,a.key),failed));
        out.push_back(code[at+3]);
        out.push_back(vm::To(vm::Ins(vm::Branch),at+4));
        for(unsigned offset:{7u,10u})out[at+offset]=vm::To(vm::Ins(vm::IfNot,0,a.value),failed);
    };
    guardArm(i,upgraded);guardArm(i+14,ordinary);
    return true;
}
using Script=Id*(__fastcall*)(Id*,std::uintptr_t,unsigned,const Id*);
inline Script stockScript{};
inline Id* __fastcall Eligible(Id* out,std::uintptr_t function,unsigned count,const Id* args){
    const auto error=GetLastError();
    const auto stock=[&]{SetLastError(error);return stockScript(out,function,count,args);};
    vm::Lambda fn{};
    if(count!=12||!mem::Read(function,fn))return stock();
    if(fn.kind!=assault_director::Sid("function")||
       fn.name!=assault_director::Sid("melee-event-run-func")||fn.marker!=0xdeadbeef1337f00dULL||
       !fn.code||fn.count<46||fn.count>8192||fn.symbols!=fn.code+8ULL*fn.count||
       fn.size%4||fn.size<12+4ULL*fn.count||fn.size>12+4ULL*(fn.count+512))return stock();
    if(deadly_bite::visits.Any()){
        const auto* visit=deadly_bite::visits.Current();
        if(visit&&visit->dispatch&&visit->program==function){
            const auto& k=visit->permit.key;
            const auto now=GetTickCount64();
            // All six archived functions use the same 91 instructions. Keep
            // the lookup, forced branch, hint and return path byte-for-byte.
            struct Copy {Id tag{assault_director::Sid("script-lambda")};vm::Lambda header{};
                std::array<Id,103> words{};} copy;
            std::array<Id,12> arguments{};
            if(visit->answered&&fn.count==91&&fn.size==12+4*103&&args&&
               mem::ReadBytes(reinterpret_cast<Id>(args),arguments.data(),sizeof(arguments))&&
               arguments[1]==k.enemy&&arguments[2]==k.player&&arguments[11]==visit->action&&
               mem::ReadBytes(fn.code,copy.words.data(),sizeof(copy.words))&&
               vm::Fingerprint(std::span(copy.words).first(91))==0x949b015ee09fd8f1ULL&&
               copy.words[96]==assault_director::Sid("get-character-health")&&deadly_bite::Permitted(*visit,now)){
                copy.words[42]=vm::Ins(vm::U16,12);
                copy.header=fn;copy.header.code=reinterpret_cast<Id>(copy.words.data());
                copy.header.symbols=copy.header.code+91*8;
                function=reinterpret_cast<Id>(&copy.header);
                deadly_bite::Note(k,now,"script health question, zero if flag clear");
            }else deadly_bite::Note(k,now,visit->failure?"script health stock":"end script stock");
            auto* result=stock();
            deadly_bite::Errors preserve;
            deadly_bite::Note(k,GetTickCount64(),out&&result==out?(*out?"script true":"script false"):"script unavailable");
            return result;
        }
    }
    const size_t n=(fn.size-12)/4-fn.count;
    std::array<Id,512> pool{};
    if(!n||!mem::ReadBytes(fn.symbols,pool.data(),8*n))return stock();
    const auto symbols=std::span(pool).first(n);
    if(std::find(symbols.begin(),symbols.end(),assault_director::Sid("get-player-best-melee-weapon"))==symbols.end())return stock();
    std::vector<Id> code(fn.count);
    if(!mem::ReadBytes(fn.code,code.data(),8*code.size()))return stock();
    vm::Program program;
    for(unsigned pc=0;pc+45<fn.count;++pc)
        if(GuardComparison(code,symbols,pc,program.body))pc+=44;
    if(program.body.empty())return stock();
    // The stock VM consumes this local immutable program during this invocation.
    // Asset pointers in its constant pool stay with their originating call.
    fn.count=static_cast<unsigned>(program.body.size());
    program.body.insert(program.body.end(),symbols.begin(),symbols.end());
    fn.code=reinterpret_cast<Id>(program.body.data());fn.symbols=fn.code+8ULL*fn.count;
    fn.size=12+4*program.body.size();program.fn=fn;
    SetLastError(error);return stockScript(out,reinterpret_cast<Id>(&program.fn),count,args);
}
}
