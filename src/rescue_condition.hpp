#pragma once
#include "lib/join-run/native_memory.hpp"
#include "enemy_evaluation_fiber.hpp"
#include "rescue_event.hpp"
#include "rescue_reference.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <utility>
#include <bit>
#include <cmath>
#include <optional>
#include <ostream>
#include <iomanip>

namespace standalone::rescue_condition {
using W=std::uint64_t;
using Value=std::optional<W>;
namespace mem=native_join::native;
inline constexpr char Source[]="t2r/src/game/scriptx/melee/buddy-standing/imports/buddy-standing-macros.dcx";
inline constexpr std::array<unsigned,16> Lines{1322,1323,1324,1326,1334,1342,1343,1345,1346,1348,1350,1351,1353,1379,1381,1383};
inline constexpr std::array<const char*,16> Names{"attack data","defender symbol","physical victim alive","approach angle",
    "defender facing","helper character","defender character","helper weapon","defender weapon",
    "infected alive","stock range","victim struggle","struggle reference","line of motion","navigation clearance","save already active"};
inline constexpr std::array<unsigned,16> DebugCalls{27,47,68,106,150,172,194,220,246,266,350,372,483,511,547,572};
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
// Only calls reached in the fingerprinted root are sampled. Registers 49 onward
// contain the arguments passed by the script, including implicit player symbols.
struct CallSite {unsigned pc;const char* name;};
inline constexpr CallSite Calls[]={
    {56,"physical dead"},{80,"approach locator"},{82,"approach forward"},{84,"approach reversed forward"},
    {90,"approach separation"},{93,"approach angle"},{116,"defender locator"},{121,"helper locator"},
    {125,"facing target locator"},{132,"facing look-at"},{137,"facing angle"},{161,"helper character"},
    {183,"defender character"},{209,"helper weapon"},{235,"defender weapon"},{255,"infected alive"},
    {277,"distance"},{361,"victim struggle"},{387,"infected reference locator"},{392,"cache infected reference"},
    {401,"current attack"},{406,"current attack for reference"},{416,"physical player reference"},{421,"cache player reference"},
    {430,"current attack"},{435,"current attack for reference"},{445,"physical player reference"},{450,"cache player reference"},
    {461,"infected reference locator"},{466,"cache infected reference"},{471,"invalid reference mode"},
    {500,"line of motion"},{526,"cached navigation reference"},{536,"navigation clearance"},
    {559,"active save fact"},{561,"invert active save fact"}};
struct CallRead {std::array<W,6> args{};unsigned count{},readMask{};Value result;bool reached{};};
struct Observation {
    rescue_event::Sample struggle{};
    unsigned line{};bool worker{},rootMatched{},failedPredicate{};
    W move{},predicate{},ordinal{},fiber{};
    Value ratingResult,scriptResult,commonHelper,helperArg;
    std::array<char,192> source{};
    std::array<W,3> failureArgs{};
    std::array<W,16> predicateArgs{};bool argsRead{};
    Value branchPc,branchOpcode,branchRegister,branchValue;
    Value comparisonPc,comparisonOpcode,leftOperand,rightOperand;
    const char* bindRefusal{};const char* bindRole{};const char* rootRefusal{};
    W factReadQpc{};
    Value lastRootPc,distance,rangeMin,rangeMax,referenceMode,attackType,requiredAttackType,referenceResult;
    std::array<CallRead,std::size(Calls)> calls{};
    Value attackData,defenderSymbol,physicalDead,approach,approachLimit,facing,facingLimit;
    std::array<Participant,2> actors{};
};
inline void Json(std::ostream& out,const Observation& obs){
    const auto value=[&](Value v){if(v)out<<*v;else out<<"null";};
    const auto angle=[&](Value v){if(v){const auto n=std::bit_cast<float>(static_cast<std::uint32_t>(*v));if(std::isfinite(n)){out<<n;return;}}out<<"null";};
    out<<"{\"move\":"<<obs.move<<",\"predicate\":"<<obs.predicate<<",\"ordinal\":"<<obs.ordinal
       <<",\"fiber\":"<<obs.fiber<<",\"ratingResult\":";value(obs.ratingResult);
    out<<",\"scriptResult\":";value(obs.scriptResult);out<<",\"commonHelperProcess\":";value(obs.commonHelper);
    out<<",\"helperArg\":";value(obs.helperArg);out<<",\"failureArgs\":["<<obs.failureArgs[0]<<','<<obs.failureArgs[1]<<','<<obs.failureArgs[2]<<']';
    out<<",\"predicateArgs\":";
    if(obs.argsRead){out<<'[';for(unsigned i=0;i<obs.predicateArgs.size();++i){if(i)out<<',';out<<obs.predicateArgs[i];}out<<']';}
    else out<<"null";
    out<<",\"lastBranchPc\":";value(obs.branchPc);out<<",\"branchOpcode\":";value(obs.branchOpcode);
    out<<",\"branchRegister\":";value(obs.branchRegister);out<<",\"branchValue\":";value(obs.branchValue);
    out<<",\"lastComparisonPc\":";value(obs.comparisonPc);out<<",\"comparisonOpcode\":";value(obs.comparisonOpcode);
    out<<",\"leftOperand\":";value(obs.leftOperand);out<<",\"rightOperand\":";value(obs.rightOperand);
    out<<",\"source\":";if(obs.source[0])out<<std::quoted(obs.source.data());else out<<"null";
    out<<",\"line\":";value(obs.line?Value{obs.line}:Value{});out<<",\"condition\":";
    const auto pos=std::find(Lines.begin(),Lines.end(),obs.line);
    if(obs.rootMatched&&pos!=Lines.end())out<<'"'<<Names[pos-Lines.begin()]<<'"';else out<<"null";
    out<<",\"lane\":\""<<(obs.worker?"worker":"caller")<<"\",\"attackData\":";value(obs.attackData);
    out<<",\"defenderSymbol\":";value(obs.defenderSymbol);out<<",\"physicalVictimDead\":";value(obs.physicalDead);
    out<<",\"approachDegrees\":";angle(obs.approach);out<<",\"approachLimitDegrees\":";angle(obs.approachLimit);
    out<<",\"defenderFacingDegrees\":";angle(obs.facing);out<<",\"defenderFacingLimitDegrees\":";angle(obs.facingLimit);
    out<<",\"rootMatched\":"<<(obs.rootMatched?"true":"false")<<",\"lastRootPc\":";value(obs.lastRootPc);
    const auto label=[&](const char* text){if(text)out<<'"'<<text<<'"';else out<<"null";};
    out<<",\"outcome\":";label(obs.line?"condition failed":obs.ratingResult.value_or(0)?"passed":obs.bindRefusal?"bind refused":!obs.predicate?"rating ended before predicate":!obs.rootMatched?"root unmatched":"unrecognised exit");
    out<<",\"bindRefusal\":";label(obs.bindRefusal);out<<",\"bindRole\":";label(obs.bindRole);
    out<<",\"rootRefusal\":";label(obs.rootRefusal);
    out<<",\"distanceM\":";angle(obs.distance);out<<",\"minimumM\":";angle(obs.rangeMin);out<<",\"maximumM\":";angle(obs.rangeMax);
    out<<",\"referenceMode\":";value(obs.referenceMode);out<<",\"currentAttackType\":";value(obs.attackType);
    out<<",\"requiredAttackType\":";value(obs.requiredAttackType);out<<",\"referenceResult\":";value(obs.referenceResult);
    if(obs.factReadQpc)out<<",\"activeSaveReadQpc\":"<<obs.factReadQpc;
    out<<",\"operandCalls\":[";bool first=true;
    for(unsigned i=0;i<std::size(Calls);++i){
        const auto& call=obs.calls[i];if(!call.reached)continue;
        if(!first)out<<',';first=false;
        out<<"{\"name\":\""<<Calls[i].name<<"\",\"pc\":"<<Calls[i].pc<<",\"args\":[";
        for(unsigned j=0;j<call.count;++j){if(j)out<<',';value(call.readMask&(1u<<j)?Value{call.args[j]}:Value{});}
        out<<"],\"returned\":";value(call.result);out<<'}';
    }
    out<<']';
    if(obs.struggle.asked){out<<",\"struggleEvent\":";obs.struggle.Json(out);}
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
    rescue_event::OwnerOffer ownerOffer{};
    W struggleFrame{},struggleCode{},eventRows{};
    unsigned eventReturnPc{};
    bool awaitStruggle{},eventCall{},inEventScan{};
    W fn{},definition{},root{},code{},child{},childCode{};
    bool generic{};
    unsigned callIndex{UINT32_MAX},returnSlot{},role{},expectLine{},previousChildPc{UINT32_MAX};bool weaponCheck{},awaitChild{};
    Observation obs{};
    rescue_reference::Row reference{};
};
inline r21_enemy_evaluation::FiberValues<Frame*> frames;
extern "C" {extern std::atomic<unsigned> NrRescueFrameCount;}
inline Frame* Current(){const auto* f=frames.Current();return f?*f:nullptr;}
inline Value Register(W frame,unsigned slot){W v{};return mem::Read(frame+0x18+slot*8ull,v)?Value{v}:Value{};}
inline void FinishReference(Frame& f){
    auto& r=f.reference;const auto& o=f.obs;
    if(!r.tick)r.Sample(0);
    r.matchedRoot=o.rootMatched;r.line=o.line;r.mode=o.referenceMode;
    r.event=o.struggle.event;r.returnedEvent=o.struggle.returned;r.ownerFallback=o.struggle.usedOwnerEvent;
    r.offerUsed=f.ownerOffer.sequence;r.reference=o.referenceResult;
    for(unsigned i=0;i<std::size(Calls);++i){
        const auto& c=o.calls[i];if(!c.reached)continue;
        const auto pc=Calls[i].pc;
        if(pc==401||pc==406){
            auto& l=pc==401?r.first:r.second;
            l.reached=true;if(c.readMask&1)l.argument=c.args[0];l.result=c.result;
        }
        if(pc==416){r.apReached=true;r.ap=c.result;}
        if(pc==421){r.cacheReached=true;if(c.readMask&2)r.cacheInput=c.args[1];r.cacheReturn=c.result;}
    }
}
inline void Step(Frame& f,W frame,W code,unsigned pc){
    if(!f.root){
        W fn{};
        if(pc||!mem::Read(frame+8,fn)||fn!=f.fn)return;
        if(Register(frame,49)!=f.definition){f.obs.rootRefusal="definition argument differs";return;}
        if(Register(frame,50)!=f.obs.actors[0].actor||Register(frame,51)!=f.obs.actors[1].actor){
            f.obs.rootRefusal="root actor arguments differ";return;}
        if(!Program(fn,code,578,0xc61b6c352731d750ULL,0x2d24595a9e4aa7e3ULL)){
            f.obs.rootRefusal="root program fingerprint differs";
            if(!f.generic)return;
            W actual{};unsigned words{};
            if(!mem::Read(fn,actual)||actual!=code||!mem::Read(fn+52,words)||!words||words>65536)return;
            f.root=frame;f.code=code;}
        else {f.root=frame;f.code=code;f.obs.rootMatched=true;f.obs.rootRefusal=nullptr;}
    }
    if(!f.obs.rootMatched){
        if(frame!=f.root||code!=f.code||f.obs.line)return;
        f.obs.lastRootPc=pc;
        std::array<unsigned char,4> op{};
        if(!mem::Read(code+pc*8ull,op))return;
        const unsigned opcode=op[0]&127u;
        if((opcode==46||opcode==47)&&op[2]<65){
            f.obs.branchPc=pc;f.obs.branchOpcode=opcode;f.obs.branchRegister=op[2];f.obs.branchValue=Register(frame,op[2]);
        }
        if(opcode==29&&op[2]<65&&op[3]<65){ // stock register equality
            f.obs.comparisonPc=pc;f.obs.comparisonOpcode=opcode;
            f.obs.leftOperand=Register(frame,op[2]);f.obs.rightOperand=Register(frame,op[3]);
        }
        return;
    }
    if(frame==f.root&&code==f.code){
        if(f.callIndex<std::size(Calls)&&pc==Calls[f.callIndex].pc+1){
            f.obs.calls[f.callIndex].result=Register(frame,f.returnSlot);
            if(pc==560){LARGE_INTEGER tick{};QueryPerformanceCounter(&tick);f.obs.factReadQpc=tick.QuadPart;}
        }
        f.callIndex=UINT32_MAX;f.obs.lastRootPc=pc;
        f.struggleFrame=0;f.eventCall=false;f.awaitStruggle=false;
        const auto site=std::lower_bound(std::begin(Calls),std::end(Calls),pc,[](const CallSite& c,unsigned n){return c.pc<n;});
        if(site!=std::end(Calls)&&site->pc==pc){
            unsigned word{};
            if(mem::Read(code+8ull*pc,word)){
                const unsigned count=word>>24;
                if(count<=6){
                    f.callIndex=unsigned(site-Calls);f.returnSlot=(word>>8)&255;
                    auto& call=f.obs.calls[f.callIndex];call.reached=true;call.count=count;
                    for(unsigned i=0;i<count;++i)if(const auto v=Register(frame,49+i)){call.args[i]=*v;call.readMask|=1u<<i;}
                }
            }
        }
        f.expectLine=0;f.awaitChild=false;f.child=0;
        const auto fail=std::find(DebugCalls.begin(),DebugCalls.end(),pc);
        if(fail!=DebugCalls.end())f.expectLine=Lines[fail-DebugCalls.begin()];
        switch(pc){
        case 361:{
            auto& e=f.obs.struggle;e.asked=true;e.actor=Register(frame,49);e.mask=Register(frame,50);
            f.awaitStruggle=!f.obs.bindRefusal&&e.VictimArgument(f.obs.actors[0].boundActor)&&e.generation!=0;
            break;
        }
        case 278:f.obs.distance=Register(frame,16);break;
        case 290:f.obs.rangeMax=Register(frame,18);break;
        case 294:f.obs.rangeMin=Register(frame,18);break;
        case 308:f.obs.rangeMin=Register(frame,50);break;
        case 314:f.obs.rangeMax=Register(frame,50);break;
        case 380:f.obs.referenceMode=Register(frame,16);break;
        case 387:case 401:case 430:case 461:f.reference.Sample(pc);break;
        case 412:
            f.reference.type=f.obs.attackType;f.reference.required=f.obs.requiredAttackType;
            f.reference.comparison=Register(frame,16);break;
        case 417:
            if(f.reference.seed.sample)f.reference.apFrame=rescue_reference::FrameAt(Register(frame,f.returnSlot).value_or(0));
            break;
        case 421:
            if(f.reference.seed.sample)f.reference.cacheFrame=rescue_reference::FrameAt(Register(frame,50).value_or(0));
            break;
        case 411:case 440:f.obs.attackType=Register(frame,16);f.obs.requiredAttackType=Register(frame,17);break;
        case 473:f.obs.referenceResult=Register(frame,16);break;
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
    W parent{};
    if(f.awaitStruggle&&pc==0&&mem::Read(frame+16,parent)&&parent==f.root){
        f.awaitStruggle=false;W fn{};auto& e=f.obs.struggle;
        if(mem::Read(frame+8,fn)&&Register(frame,49)==e.actor&&Register(frame,50)==e.mask&&
           Program(fn,code,92,0xa2ea42c05ae8b492ULL)){
            f.struggleFrame=frame;f.struggleCode=code;e.bound=true;
        }
    }
    if(f.struggleFrame&&frame==f.struggleFrame&&code==f.struggleCode){
        auto& e=f.obs.struggle;
        if(f.eventCall&&pc==f.eventReturnPc)e.returned=Register(frame,2);
        f.eventCall=false;
        if(pc==15||pc==32||pc==49||pc==66||pc==86){
            ++e.queries;
            if(e.queries==1&&Register(frame,49)==e.actor){
                e.event=Register(frame,50);e.filter=Register(frame,51);f.eventReturnPc=pc+1;
                f.eventCall=e.event.has_value()&&e.filter.has_value();
            }
        }
        return;
    }
    if(f.awaitChild&&pc==0&&(!f.generic||(mem::Read(frame+16,parent)&&parent==f.root))){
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
    auto* f=Current();if(!f||!f->root||f->obs.line||count!=3||!args)return;
    if(f->generic&&!f->obs.rootMatched){
        std::array<W,3> operands{};
        if(!mem::Read(reinterpret_cast<W>(args),operands)||!operands[1]||!operands[2]||operands[2]>UINT32_MAX)return;
        std::array<char,192> path{};
        for(unsigned i=0;i<path.size();++i){
            if(!mem::Read(operands[1]+i,path[i]))return;
            if(!path[i]){
                if(!i)return;
                f->obs.source=path;f->obs.failureArgs=operands;f->obs.line=static_cast<unsigned>(operands[2]);return;
            }
            if(path[i]<' '||path[i]>'~')return;
        }
        return;
    }
    if(!f->expectLine)return;
    W source{},line{};std::array<char,sizeof Source> text{};
    if(mem::Read(reinterpret_cast<W>(args+2),line)&&line==f->expectLine&&mem::Read(reinterpret_cast<W>(args+1),source)&&
       source&&mem::Read(source,text)&&std::memcmp(text.data(),Source,sizeof Source)==0){
        std::copy(std::begin(text),std::end(text),f->obs.source.begin());
        mem::Read(reinterpret_cast<W>(args),f->obs.failureArgs);f->obs.line=f->expectLine;
    }
}
}
