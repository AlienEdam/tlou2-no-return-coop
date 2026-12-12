#pragma once
#include "assault_director_script.hpp"
#include "retail_pins.hpp"

namespace standalone::melee_blend_guard {
namespace vm=assault_director::script;
using Id=std::uint64_t;
// The sixteen stock lambdas use the same instructions. Each resource supplies
// its own follow-on move and both float constants in the trailing pool.
inline constexpr std::array Stock{
    vm::Ins(vm::Move,0,49),vm::Ins(vm::Move,1,50),vm::Ins(vm::Move,2,51),
    vm::Ins(vm::Move,3,52),vm::Ins(vm::Move,4,53),vm::Ins(vm::Move,5,54),vm::Ins(vm::Move,6,55),
    vm::Ins(vm::Move,7,1),vm::Ins(93,7),vm::Ins(vm::U16,8,0x28,1),vm::Ins(1,7,7,8),
    vm::Ins(15,7,7),vm::Ins(93,7),vm::Ins(vm::AddImm,7,7,0x88),vm::Ins(81,7,7),
    vm::Ins(vm::Symbol,8,0),vm::Ins(vm::Equal,7,7,8),vm::Ins(vm::IfNot,20,7),
    vm::Ins(64,7,1),vm::Ins(vm::Branch,21),vm::Ins(64,7,2),vm::Ins(vm::Ret,7,7)
};
struct Program {
    Id tag{assault_director::Sid("script-lambda")};
    vm::Lambda fn{};
    std::array<Id,26+3> words{};
};
inline bool Prepare(std::uintptr_t function,unsigned count,Program& program){
    auto& fn=program.fn;
    if(count!=7||!vm::mem::Read(function,fn)||fn.kind!=assault_director::Sid("function")||
       fn.name!=assault_director::Sid("melee-blend-func")||fn.marker!=0xdeadbeef1337f00dULL||!fn.code)return false;
    const bool followOn=fn.count==Stock.size()&&fn.size==12+4*(Stock.size()+3);
    const bool roleClip=fn.count==26&&(fn.size==124||fn.size==128);
    if(!followOn&&!roleClip)return false;
    const auto codeBytes=sizeof(Id)*fn.count;
    const auto words=(fn.size-12)/4;
    if(fn.symbols!=fn.code+codeBytes||!vm::mem::ReadBytes(fn.code,program.words.data(),words*sizeof(Id)))return false;
    if(followOn){
        if(!std::equal(Stock.begin(),Stock.end(),program.words.begin()))return false;
        program.words[8]=program.words[12]=program.words[17];
    }else{
        // The previous definition's attacker role (+0x68) may be absent.
        // Both verified comparisons read its clip at +0x20. The two bodies
        // differ only in the constant selected after a failed comparison.
        const auto expected=words==28?0x721212224f77c9f9ULL:0x964270c4b48717deULL;
        if(vm::Fingerprint(std::span<const Id>(program.words.data(),fn.count))!=expected)return false;
        program.words[13]=program.words[16]=program.words[21];
    }
    fn.code=reinterpret_cast<Id>(program.words.data());
    fn.symbols=fn.code+codeBytes;
    return true;
}
using Script=Id*(__fastcall*)(Id*,std::uintptr_t,unsigned,const Id*);
inline Script stockScript{};
inline Id* __fastcall Blend(Id* out,std::uintptr_t function,unsigned count,const Id* args){
    const auto error=GetLastError();
    Program program;
    if(Prepare(function,count,program))function=reinterpret_cast<Id>(&program.fn);
    SetLastError(error);
    return stockScript(out,function,count,args);
}
}
