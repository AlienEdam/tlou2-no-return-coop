#pragma once
#include "../src/grapple_rescue_selection.hpp"
#include <filesystem>
#include <fstream>

namespace rescue_condition_tests {
namespace rc=standalone::rescue_condition;
namespace sc=standalone::search_capture;
namespace g=standalone::grapple_rescue;
using W=rc::W;
using Args=std::array<W,16>;
using Blob=std::vector<char>;
inline Blob Read(const wchar_t* setting){
    wchar_t path[MAX_PATH]{};if(!GetEnvironmentVariableW(setting,path,MAX_PATH))return {};
    std::ifstream in(std::filesystem::path(path),std::ios::binary);
    if(!in)throw std::runtime_error("missing private rescue script fixture");
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
struct Script {
    std::array<W,10> header{};const Blob& bytes;const W* code;const W* pool;
    W Id()const{return reinterpret_cast<W>(header.data());}
    Script(const Blob& b,unsigned offset):bytes(b){
        std::memcpy(header.data(),b.data()+offset,sizeof(header));
        code=reinterpret_cast<const W*>(b.data()+header[0]);pool=reinterpret_cast<const W*>(b.data()+header[1]);
        header[0]=reinterpret_cast<W>(code);header[1]=reinterpret_cast<W>(pool);
    }
};
struct Context {Script& root;Script& character;Script& weapon;unsigned fail;bool foreign{},nested{},restrictedWeapons{};unsigned calls{},failures{};W stockLine{};};
inline thread_local Context* current{};
inline W floatBits(float n){return std::bit_cast<std::uint32_t>(n);}
inline W* __fastcall Debug(W* out,W count,const W* args,void*){
    if(count!=3)throw std::runtime_error("unexpected retail failure signature");
    ++current->failures;current->stockLine=args[2];*out=0;return out;
}
inline W Execute(Context& c,const Script& script,const Args& args){
    struct VmFrame {W pc{},lambda{},reserved{};std::array<W,65> r{};} frame;
    frame.lambda=script.Id();auto& r=frame.r;std::copy(args.begin(),args.end(),r.begin()+49);
    const bool root=&script==&c.root;
    std::array<W,3> gameplayDefinition{};const W def=reinterpret_cast<W>(gameplayDefinition.data());
    const auto sym=[](const char* s){return g::Symbol(s);};
    gameplayDefinition[2]=sym("melee-npc-grab-struggle-one-shot");
    const auto number=[](W v){return std::bit_cast<float>(static_cast<unsigned>(v));};
    for(unsigned budget=0;budget<1800;++budget){
        const unsigned pc=static_cast<unsigned>(frame.pc);
        if(pc>=static_cast<unsigned>(script.header[6]>>32))throw std::runtime_error("rescue script escaped fixture");
        // A separate dependency fixture supplies a restrictive weapon mask so both stock getters actually run.
        if(root&&c.restrictedWeapons&&(pc==209||pc==235))r[50]=256;
        if(auto* f=rc::Current())rc::Step(*f,reinterpret_cast<W>(&frame),script.header[0],pc);
        const W word=script.code[pc];const unsigned op=word&255,d=(word>>8)&255,a=(word>>16)&255,b=(word>>24)&255;
        ++frame.pc;
        switch(op){
        case 0:return r[a];
        case 12:r[d]=a+256*b;break;
        case 15:case 79:case 81:{
            if(r[a]<def||r[a]>def+16)throw std::runtime_error("weapon definition field outside fixture");
            W value{};std::memcpy(&value,reinterpret_cast<const void*>(r[a]),op==79?4:8);r[d]=value;break;
        }
        case 21:case 63:case 64:case 74:r[d]=script.pool[a];break;
        case 65:r[d]=reinterpret_cast<W>(script.bytes.data()+script.pool[a]);break;
        case 25:r[d]=static_cast<W>(static_cast<int>(number(r[a])));break;
        case 35:r[d]=number(r[a])>number(r[b]);break;
        case 37:r[d]=number(r[a])<number(r[b]);break;
        case 29:r[d]=r[a]==r[b];break;
        case 38:r[d]=std::bit_cast<float>(static_cast<unsigned>(r[a]))<=std::bit_cast<float>(static_cast<unsigned>(r[b]));break;
        case 45:frame.pc=d+256*b;break;
        case 46:if(r[a])frame.pc=d+256*b;break;
        case 47:if(!r[a])frame.pc=d+256*b;break;
        case 48:r[d]=!r[a];break;
        case 49:r[d]=r[a]&r[b];break;
        case 59:r[d]=r[a]+b;break;
        case 67:r[d]=r[a];break;
        case 93:if(!r[d])throw std::runtime_error("missing stock weapon definition in fixture");break;
        case 90:r[d]=r[a]!=r[b];break;
        case 27:case 28:{
            Args argv{};std::copy_n(r.begin()+49,b,argv.begin());const W name=r[a];
            if(name==sym("melee-debug-text-file-line-fail")){
                if(c.nested){
                    const auto prior=sc::ratings.Current();sc::ratings.Set(nullptr);
                    W ignored{};g::EvaluateFit(&ignored,42,0,nullptr);sc::ratings.Set(prior);
                }
                if(c.foreign)argv[1]=reinterpret_cast<W>("foreign source file with an identical line");
                W result{};g::FitFailure(&result,b,argv.data(),nullptr);r[d]=result;
            }else if(name==sym("npc-alive?"))r[d]=c.fail!=1348;
            else if(name==sym("get-object-distance"))r[d]=floatBits(c.fail==1350?2.2f:0.85f);
            else if(name==sym("character-in-struggle?"))r[d]=c.fail!=1351;
            else if(name==sym("get-object-locator"))r[d]=0x700+argv[0];
            else if(name==sym("get-current-melee-attack"))r[d]=def;
            else if(name==sym("get-player-ap-ref"))r[d]=0x831;
            else if(name==sym("set-cache-bound-frame"))r[d]=c.fail!=1353;
            else if(name==sym("has-line-of-motion-to-object?"))r[d]=c.fail!=1379;
            else if(name==sym("get-bf-from-cache"))r[d]=0x941;
            else if(name==sym("struggle-save-has-nav-clearance?"))r[d]=c.fail!=1381;
            else if(name==sym("melee-fact-get-bool"))r[d]=c.fail==1383;
            else if(name==sym("!"))r[d]=!argv[0];
            else if(name==sym("character-is-dead?"))r[d]=c.fail==1324;
            else if(name==sym("angle-in-between-vectors"))r[d]=floatBits(c.fail==1326?67.f:32.f);
            else if(name==sym("angle-in-between-locators"))r[d]=floatBits(c.fail==1334?108.f:74.f);
            else if(name==sym("melee-character-bit-check")||name==sym("melee-weapon-bit-check")){
                const bool weapon=name==sym("melee-weapon-bit-check");
                Execute(c,weapon?c.weapon:c.character,argv);
                // This fixture independently controls the four stock dependency returns, including
                // false returns that an unrestricted retail weapon mask normally short-circuits.
                const unsigned line=(weapon?1345:1342)+(argv[0]==702);
                r[d]=line!=c.fail;
            }else if(name==sym("npc-get-weapon"))r[d]=argv[0]==701?3311:4422;
            else if(name==sym("lookup-weapon-gameplay-def"))r[d]=def;
            else if(name==sym("is-player?"))r[d]=argv[0]==701;
            else if(name==sym("is-npc?"))r[d]=argv[0]==702;
            else if(name==sym("get-player-best-melee-weapon"))r[d]=sym("brick");
            else if(name==sym("get-player-best-melee-weapon-id"))r[d]=911;
            else if(name==sym("npc-get-weapon-process-id"))r[d]=922;
            else if(name==sym("npc-stalker?"))r[d]=argv[0]==702;
            else r[d]=0;
            break;
        }
        default:throw std::runtime_error("unmodeled rescue opcode "+std::to_string(op)+" at "+std::to_string(pc));
        }
    }
    throw std::runtime_error("rescue fixture exceeded its condition block");
}
inline W* __fastcall Evaluate(W* out,W fn,unsigned count,const W* args){
    auto& c=*current;
    if(fn==42){
        if(rc::Current())throw std::runtime_error("unrelated nested predicate exposed its outer worker scope");
        *out=1;return out;
    }
    if(count!=16||fn!=c.root.Id())throw std::runtime_error("unexpected fixture predicate");
    ++c.calls;Args copy{};std::copy_n(args,count,copy.begin());*out=Execute(c,c.root,copy);return out;
}
// Discover every debug call by its symbol and recover its source and line from the
// shipped program. Also check that the sole return follows the final predicate.
inline std::vector<unsigned> ScriptExits(const Script& script){
    std::vector<unsigned> lines;unsigned returns{};
    const unsigned size=static_cast<unsigned>(script.header[6]>>32);
    for(unsigned i=0;i<size;++i){
        const W word=script.code[i];const unsigned op=word&255;
        if(!op){++returns;if(i+1!=size)throw std::runtime_error("unaccounted rescue exit");}
        if(op!=21||script.pool[(word>>16)&255]!=g::Symbol("melee-debug-text-file-line-fail"))continue;
        if(i+7>=size)throw std::runtime_error("incomplete shipped debug call");
        const W source=script.code[i+2],line=script.code[i+3],call=script.code[i+7];
        const char* file=script.bytes.data()+script.pool[(source>>16)&255];
        if((source&255)!=65||std::string_view(file)!=rc::Source||(line&65535)!=0x140c||
           (call&0xffffffff)!=0x0311111c)throw std::runtime_error("unaccounted retail failure call");
        lines.push_back(unsigned((line>>16)&65535));
    }
    if(returns!=1||lines.size()!=16)throw std::runtime_error("shipped rescue program has additional exits");
    return lines;
}
inline void BindRefusals(W fn,W move){
    using namespace rescue_capture_controls;
    std::array<W,20> def{};W entry=fn;std::array<W,2> list{1,reinterpret_cast<W>(&entry)};
    def[0]=move;def[16]=reinterpret_cast<W>(list.data());
    const auto good=sc::Press{808,77,move,2,{701,707,702},{41,57,42}};
    Args argv{};argv[0]=reinterpret_cast<W>(def.data());argv[1]=701;argv[2]=702;
    const auto key=sc::Begin(0xab000,good,{});
    sc::Rating r{key,move,reinterpret_cast<W>(common.data()),0,0,0,true};
    const W* arguments=argv.data();unsigned count=16;W function=fn;
    auto expect=[&](const char* reason,const char* role=nullptr){
        rc::Frame frame{};
        if(g::BindCondition(r,function,count,arguments,frame)||!frame.obs.bindRefusal||std::string_view(frame.obs.bindRefusal)!=reason||
           std::string_view(frame.obs.bindRole?frame.obs.bindRole:"")!=(role?role:""))throw std::runtime_error(std::string("bind fixture: ")+reason);
    };
    sc::rescue=false;expect("trace disabled");sc::rescue=true;
    r.key={};expect("no search ticket");r.key=key;
    r.move=0;expect("no rating move");r.move=move;
    function=0;expect("no predicate function");function=fn;
    count=15;expect("predicate argument count differs");count=16;
    arguments=nullptr;expect("predicate arguments unavailable");arguments=argv.data();
    argv[0]=0;expect("move definition unavailable");argv[0]=reinterpret_cast<W>(def.data());
    ++def[0];expect("definition move differs from rating");def[0]=move;
    def[16]=0;expect("predicate list unavailable");def[16]=reinterpret_cast<W>(list.data());
    list[0]=2;expect("predicate list count differs");list[0]=1;
    list[1]=0;expect("predicate entry unavailable");list[1]=reinterpret_cast<W>(&entry);
    entry=0;expect("predicate entry differs from function");entry=fn;
    r.common=0;expect("rating common unavailable");r.common=reinterpret_cast<W>(common.data());
    SYSTEM_INFO info{};GetSystemInfo(&info);const auto page=info.dwPageSize;
    auto* region=static_cast<unsigned char*>(VirtualAlloc(nullptr,2ull*page,MEM_RESERVE,PAGE_NOACCESS));
    if(!region||!VirtualAlloc(region+page,page,MEM_COMMIT,PAGE_READWRITE))throw std::runtime_error("split participant fixture");
    for(unsigned i=0;i<2;++i){
        auto& body=common[0x1f8/8+i];const auto saved=body;const char* role=i?"infected":"helper";
        body=0;expect("rating participant unavailable",role);
        body=1;expect("participant identity unreadable",role);
        body=reinterpret_cast<W>(region+page)-0xb0;expect("participant handle unreadable",role);
        body=saved;const W slot=actors[i][0x80/8];actors[i][0x80/8]=0;
        expect("participant handle did not resolve to rating body",role);actors[i][0x80/8]=slot;
        sc::Note(key,[&](auto& s){++s.press.actors[i*2];});expect("ticket actor differs",role);
        sc::Note(key,[&](auto& s){s.press=good;++s.press.generations[i*2];});expect("ticket generation differs",role);
        sc::Note(key,[&](auto& s){s.press=good;});
    }
    VirtualFree(region,0,MEM_RELEASE);
    sc::Note(key,[](auto& s){s.press.press=0;});expect("missing physical press");
    sc::Note(key,[&](auto& s){s.press=good;++s.press.move;});expect("pressed move differs from rating");
    sc::End(key,true,false,0);expect("ticket unavailable or ambiguous");
}
inline void Run(){
    auto rootBlob=Read(L"NR_RESCUE_STOCK"),childBlob=Read(L"NR_R352_RESCUE_CHECKS");if(rootBlob.empty()||childBlob.empty())return;
    Script character(childBlob,0x28980),weapon(childBlob,0x433e8);
    if(!sc::ratings.Prepare()||!rc::frames.Prepare())throw std::runtime_error("rescue fixture fiber storage");
    const auto savedEval=g::evaluate;const auto savedDebug=g::stockDebugFailure;const bool previous=sc::rescue;
    g::evaluate=&Evaluate;g::stockDebugFailure=&Debug;
    constexpr W move=16868930705577167174ULL;
    for(unsigned offset:{0x18418u,0x190d0u,0x18148u,0x18060u,0x18368u,0x187e8u}){
        Script root(rootBlob,offset);const auto lines=ScriptExits(root);
        std::array<W,20> def{};W item=root.Id();std::array<W,2> list{1,reinterpret_cast<W>(&item)};
        def[0]=move;def[16]=reinterpret_cast<W>(list.data());
        for(unsigned trial=0;trial<22;++trial){
            const unsigned fail=trial<16?lines[trial]:trial==16?0:trial==21?1346:1343;
            const bool foreign=trial==17,off=trial==18,wrongActor=trial==19,unmatched=trial==20,restricted=trial==21;
            sc::rescue=!off;
            const auto key=sc::Begin(0x40000+trial,{900+trial,77,move,2,{701,707,702},{41,57,42}},{});
            bool passed=false;std::exception_ptr fault;
            std::thread worker([&]{try{
                Context context{root,character,weapon,fail,foreign,true,restricted};current=&context;
                Args argv{};argv[0]=reinterpret_cast<W>(def.data());argv[1]=701;argv[2]=fail==1323?0:702;argv[13]=fail==1322?0:0x81;
                auto& common=rescue_capture_controls::common;
                auto rating=sc::Rating{key,move,reinterpret_cast<W>(common.data()),0,0,0,true};sc::ratings.Set(&rating);
                if(wrongActor)std::swap(common[0x1f8/8],common[0x200/8]);
                if(unmatched)++root.header[2];
                const unsigned attempts=trial==15?2:1;
                for(unsigned n=0;n<attempts;++n){
                    W result{};const auto returned=g::EvaluateFit(&result,item,16,argv.data());
                    if(returned!=&result||result!=static_cast<W>(!fail))throw std::runtime_error("stock result changed");
                }
                if(unmatched)--root.header[2];
                if(wrongActor)std::swap(common[0x1f8/8],common[0x200/8]);
                passed=context.calls==attempts&&context.failures==(fail?attempts:0)&&context.stockLine==fail&&!rc::Current();
                sc::ratings.Set(nullptr);current=nullptr;
            }catch(...){fault=std::current_exception();}});worker.join();if(fault)std::rethrow_exception(fault);
            sc::Note(key,[&](const auto& search){
                if(search.failedConditions.size()!=(!fail||off?0:trial==15?2:1)){passed=false;return;}
                for(const auto& o:search.failedConditions){
                    if(!o.worker){passed=false;continue;}
                    if(wrongActor){passed=passed&&o.bindRefusal&&std::string_view(o.bindRefusal)=="ticket actor differs"&&!o.rootMatched&&!o.lastRootPc;continue;}
                    if(unmatched){passed=passed&&!o.bindRefusal&&o.rootRefusal&&!o.rootMatched&&!o.lastRootPc;continue;}
                    if(!o.rootMatched||o.bindRefusal||o.lastRootPc!=577||o.line!=(foreign?0:fail)||o.attackData!=(fail==1322?0:0x81)||
                       o.actors[0].boundActor!=701||o.actors[1].boundActor!=702){passed=false;continue;}
                    const auto result=[&](std::string_view name)->rc::Value{
                        for(unsigned i=0;i<std::size(rc::Calls);++i)if(name==rc::Calls[i].name&&o.calls[i].reached)return o.calls[i].result;
                        return {};
                    };
                    if(fail>=1343){
                        W reads{},yes{};for(unsigned j=0;j<std::size(rc::Types);++j){
                            const auto pc=rc::Types[j].next;
                            if(pc==410||pc==415||pc==420||pc==425)reads|=W{1}<<j;
                            if(pc==425)yes|=W{1}<<j;
                        }
                        if(o.actors[1].typeReads!=reads||o.actors[1].typeTrue!=yes)passed=false;
                    }
                    if((fail>=1326&&o.approach!=floatBits(fail==1326?67.f:32.f))||(fail>=1334&&o.facing!=floatBits(fail==1334?108.f:74.f))||
                       (fail>=1342&&(o.actors[0].characterWeapon!=3311||o.actors[0].typeReads))||
                       (fail>=1343&&(o.actors[1].characterWeapon!=4422||!o.actors[1].typeReads))||
                       (fail>=1342&&o.actors[0].characterMask!=1)||
                       (fail>=1345&&o.actors[0].weaponMask!=(restricted?256:1))||
                       (fail>=1346&&o.actors[1].weaponMask!=(restricted?256:1))||
                       (restricted&&(o.actors[0].weapon!=g::Symbol("brick")||o.actors[1].weapon!=4422||
                                     o.actors[0].weaponProcess!=911||o.actors[1].weaponProcess!=922))||
                       (!restricted&&(o.actors[0].weapon||o.actors[1].weapon))||
                       (fail>=1348&&result("infected alive")!=W(fail!=1348))||
                       (fail>=1350&&(o.distance!=floatBits(fail==1350?2.2f:.85f)||o.rangeMin!=floatBits(0)||o.rangeMax!=floatBits(1.6f)))||
                       (fail>=1351&&result("victim struggle")!=W(fail!=1351))||
                       (fail>=1353&&(o.referenceResult!=W(fail!=1353)||(!result("physical player reference")&&!result("infected reference locator"))))||
                       (fail>=1379&&result("line of motion")!=W(fail!=1379))||
                       (fail>=1381&&(result("cached navigation reference")!=0x941||result("navigation clearance")!=W(fail!=1381)))||
                       (fail==1383&&result("active save fact")!=1))passed=false;
                }
            });sc::End(key,true,false,0);
            if(!passed)throw std::runtime_error("rescue worker condition "+std::to_string(trial)+" script "+std::to_string(offset));
        }
    }
    sc::rescue=true;BindRefusals(91,move);
    sc::rescue=previous;g::evaluate=savedEval;g::stockDebugFailure=savedDebug;
    std::cout<<"PASS r352 nine worker rescue conditions report their actual script line and operands\n";
    std::cout<<"PASS r357 six stock rescue programs cover every failure, bind refusal, unmatched root, pass and disabled trace\n";
}
}
