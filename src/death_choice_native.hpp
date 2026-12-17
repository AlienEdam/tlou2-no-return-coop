// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "death_choice.hpp"
#include "retail_pins.hpp"
#include "coop_revive_health.hpp"
namespace standalone::death_choice {
namespace hp=coop_revive_health;
namespace mem=native_join::native;
extern "C" {
    void* NR_ChoiceNext[11]{};
    void NR_ChoiceAttack();void NR_ChoiceTable();void NR_ChoiceMove();
    void NR_ChoiceGround();void NR_ChoiceAir();void NR_ChoiceDeath();
    void NR_ChoicePhysics();void NR_ChoiceFallback();void NR_ChoiceFallRef();
}
inline Life Subject(Id body){
    if(!body)return {};
    if(body==hp::ownerBody.load())return hp::TraceLife(body);
    if(body==hp::partnerBody.load())return hp::TraceLife(body,1);
    return {};
}
extern "C" void NR_ChoiceNote(unsigned i,const Id* args,Id caller){
    const auto saved=GetLastError();
    constexpr const char* names[]{"attack-choice","lookup","row-action","state-action","ground-fall","air-fall",
        "death-entry","physicalize","fallback","match","fall-reference"};
    Id body{},controller{};
    if(i==7||i==8)body=args[0];
    else if(i==6)mem::Read(args[0]+8,body);
    else if(mem::Read(args[0]+0x118,body)&&(!body||!mem::Read(body+0x2fd0,controller)||controller!=args[0]))body=0;
    auto life=Subject(body);
    if(!life.body&&i==8&&mem::Read(args[0]+0x118,body)&&body&&mem::Read(body+0x2fd0,controller)&&controller==args[0])
        life=Subject(body);
    if(life.body){
        Id first{};
        if(i==2||i==3)mem::Read(args[1],first);
        Record(life,names[i],{caller-mem::game,args[0],args[1],args[2],args[3],first},true);
        hp::Pools(life,"choice-health",true);
        if(i==0||i==4||i==5||i==10)Posture(life);
    }
    SetLastError(saved);
}
// Only the ordinary stock calls enter here. Both pinned functions have
// register-only integer arguments and return a row pointer or null.
using Select=Id(__fastcall*)(Id,Id,Id,Id);
inline Id __fastcall Lookup(Id player,Id attack,Id resource,Id out){
    const auto saved=GetLastError();
    const auto life=Subject(player);
    Scope selection(life,"lookup",{attack,resource,reinterpret_cast<Id>(_ReturnAddress())-mem::game});
    SetLastError(saved);
    const auto row=reinterpret_cast<Select>(NR_ChoiceNext[1])(player,attack,resource,out);
    const auto after=GetLastError();Id clip{};std::uint8_t flag{};
    if(row)mem::Read(row,clip);
    const bool known=out&&mem::Read(out,flag);
    Record(life,"lookup-return",{row,clip,known?Id(flag):UINT64_MAX},true);
    SetLastError(after);return row;
}
inline Id __fastcall Match(Id inputs,Id attack,Id list,Id fourth){
    const auto caller=reinterpret_cast<Id>(_ReturnAddress());
    const auto original=reinterpret_cast<Select>(NR_ChoiceNext[9]);
    if(caller!=mem::game+0xb59b38||!active.life.body)return original(inputs,attack,list,fourth);
    const auto saved=GetLastError();
    std::array<Id,12> context{};
    if(inputs&&mem::Read(inputs,context))Record(active.life,"lookup-input",context,true);
    SetLastError(saved);
    const auto row=original(inputs,attack,list,fourth);
    const auto after=GetLastError();Id clip{},rows{},count{};
    if(row)mem::Read(row,clip);
    // A resource handle need not be a resident array. Never assign a row
    // number unless count, base, alignment and extent all agree.
    const bool indexed=list&&mem::Read(list,count)&&count&&count<=4096&&mem::Read(list+8,rows)&&
        rows&&row>=rows&&(row-rows)%136==0&&(row-rows)/136<count;
    Record(active.life,"match-return",{list,row,clip,indexed?(row-rows)/136:UINT64_MAX},true);
    SetLastError(after);return row;
}
inline void Install(Id base){
    if(!enabled)return;
    clockUs=[]()->Id{return enemy_motion::Micros(tw_movement::NowMs());};
    frameNow=[]()->Id{return enemies::WaveFrame();};
    coop_revive::downObserved=&hp::DownObserved;
    void* targets[]{(void*)&NR_ChoiceAttack,(void*)&Lookup,(void*)&NR_ChoiceTable,(void*)&NR_ChoiceMove,
        (void*)&NR_ChoiceGround,(void*)&NR_ChoiceAir,(void*)&NR_ChoiceDeath,(void*)&NR_ChoicePhysics,
        (void*)&NR_ChoiceFallback,(void*)&Match,(void*)&NR_ChoiceFallRef};
    const auto& pins=retail::death_choice::Pins;
    static_assert(std::size(targets)==pins.size());
    for(unsigned i=0;i<pins.size();++i){
        if(pin_match::Matches(base,pins[i])&&MH_CreateHook(reinterpret_cast<void*>(base+pins[i].rva),
             targets[i],&NR_ChoiceNext[i])==MH_OK)hooks.fetch_or(1u<<i);
    }
}
}
