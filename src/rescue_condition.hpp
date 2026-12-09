#pragma once
#include "lib/join-run/native_memory.hpp"
#include "enemy_evaluation_fiber.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <utility>
#include <bit>
#include <cmath>
#include <optional>
#include <ostream>

namespace standalone::rescue_condition {
using W=std::uint64_t;
using Value=std::optional<W>;
namespace mem=native_join::native;
inline constexpr char Source[]="t2r/src/game/scriptx/melee/buddy-standing/imports/buddy-standing-macros.dcx";
inline constexpr std::array<unsigned,9> Lines{1322,1323,1324,1326,1334,1342,1343,1345,1346};
inline constexpr std::array<const char*,9> Names{"attack data","defender symbol","physical victim alive","approach angle",
    "defender facing","helper character","defender character","helper weapon","defender weapon"};
inline constexpr std::array<unsigned,9> DebugCalls{27,47,68,106,150,172,194,220,246};
struct CharacterTest {unsigned next;const char* name;};
inline constexpr CharacterTest Types[]={
    {34,"is-player-abby?"},{39,"npc-enemy-abby?"},{52,"is-player-ellie?"},{57,"npc-enemy-ellie?"},
    {68,"net-is-active?"},{73,"is-player-base?"},{86,"npc-is-buddy?"},{98,"dina"},{110,"yara"},
    {122,"lev"},{134,"jesse"},{146,"tommy"},{158,"joel"},{170,"manny"},{182,"mel"},{194,"alice"},
    {207,"is-npc?"},{220,"npc-1h-blunt-fast?"},{233,"npc-1h-blade-fast?"},{246,"npc-2h-blunt-fast?"},
    {259,"npc-2h-blade-fast?"},{272,"npc-short-gun-fast?"},{285,"npc-long-gun-fast?"},
    {298,"npc-is-dog?"},{304,"npc-is-infected?"},{310,"npc-brute?"},{324,"npc-brute?"},
    {353,"npc-runner?"},{366,"npc-clicker?"},{379,"npc-shambler?"},{392,"npc-stalker?"},{397,"npc-super-stalker?"},
    {410,"npc-runner?"},{415,"npc-clicker?"},{420,"npc-shambler?"},{425,"npc-stalker?"},{430,"npc-super-stalker?"},
    {435,"npc-thrower?"},{448,"npc-bloater?"},{461,"npc-ratking?"},{474,"npc-is-infected?"},{487,"npc-is-dog?"}
};
static_assert(std::size(Types)<=64);
struct Participant {
    W actor{},boundActor{},typeReads{},typeTrue{};
    Value characterMask,characterResult,characterWeapon,weaponMask,weaponResult,weapon,weaponProcess,preferMelee,useNpcMelee;
};
struct Observation {
    unsigned line{};bool worker{};
    Value attackData,defenderSymbol,physicalDead,approach,approachLimit,facing,facingLimit;
    std::array<Participant,2> actors{};
};
inline void Json(std::ostream& out,const Observation& obs){
    const auto value=[&](Value v){if(v)out<<*v;else out<<"null";};
    const auto angle=[&](Value v){if(v){const auto n=std::bit_cast<float>(static_cast<std::uint32_t>(*v));if(std::isfinite(n)){out<<n;return;}}out<<"null";};
    out<<"{\"line\":";value(obs.line?Value{obs.line}:Value{});out<<",\"condition\":";
    const auto pos=std::find(Lines.begin(),Lines.end(),obs.line);
    if(pos!=Lines.end())out<<'"'<<Names[pos-Lines.begin()]<<'"';else out<<"null";
    out<<",\"lane\":\""<<(obs.worker?"worker":"caller")<<"\",\"attackData\":";value(obs.attackData);
    out<<",\"defenderSymbol\":";value(obs.defenderSymbol);out<<",\"physicalVictimDead\":";value(obs.physicalDead);
    out<<",\"approachDegrees\":";angle(obs.approach);out<<",\"approachLimitDegrees\":";angle(obs.approachLimit);
    out<<",\"defenderFacingDegrees\":";angle(obs.facing);out<<",\"defenderFacingLimitDegrees\":";angle(obs.facingLimit);
    for(unsigned i=0;i<2;++i){
        const auto& a=obs.actors[i];out<<(i?",\"defender\":{":",\"helper\":{")<<"\"actor\":"<<a.actor<<",\"boundActor\":"<<a.boundActor;
        out<<",\"characterMask\":";value(a.characterMask);out<<",\"characterMatched\":";value(a.characterResult);
        out<<",\"characterWeaponRead\":";value(a.characterWeapon);out<<",\"characterTests\":[";
        bool comma=false;for(unsigned j=0;j<std::size(Types);++j){const W bit=W{1}<<j;if(!(a.typeReads&bit))continue;
            if(comma)out<<',';comma=true;out<<"{\"test\":\""<<Types[j].name<<"\",\"value\":"<<((a.typeTrue&bit)?1:0)<<'}';}
        out<<"],\"weaponMask\":";value(a.weaponMask);out<<",\"weaponMatched\":";value(a.weaponResult);
        out<<",\"preferMelee\":";value(a.preferMelee);out<<",\"useNpcMelee\":";value(a.useNpcMelee);
        out<<",\"weapon\":";value(a.weapon);out<<",\"weaponProcess\":";value(a.weaponProcess);out<<'}';
    }
    out<<'}';
}
// The six shipped entry lambdas share two instruction images. The child checks
// have their own images. Only bytecode is hashed; relocated constants are excluded.
inline bool Program(W lambda,W code,unsigned words,W first,W second=0){
    W actual{},kind{},marker{};unsigned n{};
    if(!lambda||!code||!mem::Read(lambda,actual)||actual!=code||!mem::Read(lambda+16,kind)||kind!=0x02284cbb38b9cf89ULL||
       !mem::Read(lambda+40,marker)||marker!=0xdeadbeef1337f00dULL||!mem::Read(lambda+52,n)||n!=words)return false;
    std::array<W,32> chunk{};W hash=0xcbf29ce484222325ULL;
    for(unsigned i=0;i<n;){
        const unsigned count=(std::min)(32u,n-i);
        if(!mem::ReadBytes(code+i*8ull,chunk.data(),count*8ull))return false;
        const auto* bytes=reinterpret_cast<const unsigned char*>(chunk.data());
        for(unsigned j=0;j<count*8;++j)hash=(hash^bytes[j])*0x100000001b3ULL;
        i+=count;
    }
    return hash==first||(second&&hash==second);
}
struct Frame {
    W fn{},definition{},root{},code{},child{},childCode{};
    unsigned role{},expectLine{},previousChildPc{UINT32_MAX};bool weaponCheck{},awaitChild{};
    Observation obs{};
};
inline r21_enemy_evaluation::FiberValues<Frame*> frames;
extern "C" {extern std::atomic<unsigned> NrRescueFrameCount;}
inline Frame* Current(){const auto* f=frames.Current();return f?*f:nullptr;}
inline Value Register(W frame,unsigned slot){W v{};return mem::Read(frame+0x18+slot*8ull,v)?Value{v}:Value{};}
inline void Step(Frame& f,W frame,W code,unsigned pc){
    if(!f.root){
        W fn{};
        if(pc||!mem::Read(frame+8,fn)||fn!=f.fn||Register(frame,49)!=f.definition||
           Register(frame,50)!=f.obs.actors[0].actor||Register(frame,51)!=f.obs.actors[1].actor||
           !Program(fn,code,578,0xc61b6c352731d750ULL,0x2d24595a9e4aa7e3ULL))return;
        f.root=frame;f.code=code;
    }
    if(frame==f.root&&code==f.code){
        f.expectLine=0;f.awaitChild=false;f.child=0;
        const auto fail=std::find(DebugCalls.begin(),DebugCalls.end(),pc);
        if(fail!=DebugCalls.end())f.expectLine=Lines[fail-DebugCalls.begin()];
        switch(pc){
        case 16:f.obs.attackData=Register(frame,13);break;
        case 33:f.obs.defenderSymbol=Register(frame,2);break;
        case 57:f.obs.physicalDead=Register(frame,16);break;
        case 95:f.obs.approach=Register(frame,16);f.obs.approachLimit=Register(frame,17);break;
        case 139:f.obs.facing=Register(frame,16);f.obs.facingLimit=Register(frame,17);break;
        case 161:case 183:case 209:case 235:{
            f.role=pc==183||pc==235;f.weaponCheck=pc>=209;auto& a=f.obs.actors[f.role];
            if(Register(frame,49)!=a.actor)break;
            if(f.weaponCheck){a.weaponMask=Register(frame,50);a.preferMelee=Register(frame,51);a.useNpcMelee=Register(frame,52);}
            else a.characterMask=Register(frame,50);
            f.awaitChild=true;break;
        }
        case 162:case 184:f.obs.actors[pc==184].characterResult=Register(frame,16);break;
        case 210:case 236:f.obs.actors[pc==236].weaponResult=Register(frame,16);break;
        }
        return;
    }
    if(f.awaitChild&&pc==0){
        f.awaitChild=false;W fn{};const auto& a=f.obs.actors[f.role];
        if(mem::Read(frame+8,fn)&&Register(frame,49)==a.actor&&Register(frame,50)==(f.weaponCheck?a.weaponMask:a.characterMask)&&
           Program(fn,code,f.weaponCheck?1112:495,f.weaponCheck?0xa0439c45e66876bdULL:0xa985eded5dca6781ULL)){
            f.child=frame;f.childCode=code;f.previousChildPc=UINT32_MAX;
        }
    }
    if(frame!=f.child||code!=f.childCode)return;
    const auto previous=std::exchange(f.previousChildPc,pc);
    auto& actor=f.obs.actors[f.role];
    if(f.weaponCheck){
        if(pc==60)actor.weapon=Register(frame,4);
        if(pc==86)actor.weaponProcess=Register(frame,5);
    }else{
        // Several branch targets also follow an unexecuted type getter. A result belongs
        // to the script only when this very child executed its call or equality first.
        if(!pc||previous!=pc-1)return;
        if(pc==12)actor.characterWeapon=Register(frame,3);
        for(unsigned i=0;i<std::size(Types);++i)if(Types[i].next==pc){
            const auto value=Register(frame,3);if(!value)break;
            const W bit=W{1}<<i;actor.typeReads|=bit;if(static_cast<unsigned>(*value))actor.typeTrue|=bit;break;
        }
    }
}
inline void Failure(W count,const W* args){
    auto* f=Current();if(!f||!f->expectLine||f->obs.line||count!=3||!args)return;
    W source{},line{};std::array<char,sizeof Source> text{};
    if(mem::Read(reinterpret_cast<W>(args+2),line)&&line==f->expectLine&&mem::Read(reinterpret_cast<W>(args+1),source)&&
       source&&mem::Read(source,text)&&std::memcmp(text.data(),Source,sizeof Source)==0)f->obs.line=f->expectLine;
}
}
