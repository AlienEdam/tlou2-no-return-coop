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
struct Context {Script& root;Script& character;Script& weapon;unsigned fail;bool foreign{},nested{},restrictedWeapons{};unsigned calls{},failures{};};
inline thread_local Context* current{};
inline W floatBits(float n){return std::bit_cast<std::uint32_t>(n);}
inline W* __fastcall Debug(W* out,W,const W*,void*){++current->failures;*out=0;return out;}
inline W Execute(Context& c,const Script& script,const Args& args){
    struct VmFrame {W pc{},lambda{},reserved{};std::array<W,65> r{};} frame;
    frame.lambda=script.Id();auto& r=frame.r;std::copy(args.begin(),args.end(),r.begin()+49);
    const bool root=&script==&c.root;
    std::array<W,3> gameplayDefinition{};const W def=reinterpret_cast<W>(gameplayDefinition.data());
    const auto sym=[](const char* s){return g::Symbol(s);};
    for(unsigned budget=0;budget<1800;++budget){
        const unsigned pc=static_cast<unsigned>(frame.pc);
        if(root&&pc>=251)return c.failures?0:1;
        if(pc>=static_cast<unsigned>(script.header[6]>>32))throw std::runtime_error("rescue script escaped fixture");
        // A separate dependency fixture supplies a restrictive weapon mask so both stock getters actually run.
        if(root&&c.restrictedWeapons&&(pc==209||pc==235))r[50]=256;
        if(auto* f=rc::Current())rc::Step(*f,reinterpret_cast<W>(&frame),script.header[0],pc);
        const W word=script.code[pc];const unsigned op=word&255,d=(word>>8)&255,a=(word>>16)&255,b=(word>>24)&255;
        ++frame.pc;
        switch(op){
        case 0:return r[a];
        case 12:r[d]=a+256*b;break;
        case 15:case 79:{
            if(r[a]<def||r[a]>def+16)throw std::runtime_error("weapon definition field outside fixture");
            W value{};std::memcpy(&value,reinterpret_cast<const void*>(r[a]),op==15?8:4);r[d]=value;break;
        }
        case 21:case 63:case 64:case 74:r[d]=script.pool[a];break;
        case 65:r[d]=reinterpret_cast<W>(script.bytes.data()+script.pool[a]);break;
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
            }else if(name==sym("character-is-dead?"))r[d]=c.fail==1324;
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
inline void Run(){
    auto rootBlob=Read(L"NR_RESCUE_STOCK"),childBlob=Read(L"NR_R352_RESCUE_CHECKS");if(rootBlob.empty()||childBlob.empty())return;
    Script root(rootBlob,0x18418),character(childBlob,0x28980),weapon(childBlob,0x433e8);
    if(!sc::ratings.Prepare()||!rc::frames.Prepare())throw std::runtime_error("rescue fixture fiber storage");
    const auto savedEval=g::evaluate;const auto savedDebug=g::stockDebugFailure;const bool previous=sc::rescue;
    g::evaluate=&Evaluate;g::stockDebugFailure=&Debug;
    constexpr W move=7565657972273211280ULL;
    std::array<W,20> def{};std::array<W,2> list{};W item=root.Id();list={1,reinterpret_cast<W>(&item)};
    def[0]=move;def[16]=reinterpret_cast<W>(list.data());
    // The caller owns the ticket. Evaluation, stock failure notification and operand reads take place on a fresh worker.
    for(unsigned trial=0;trial<14;++trial){
        const unsigned fail=trial<9?rc::Lines[trial]:trial==9?0:trial==13?1346:1343;
        sc::rescue=trial!=11;const bool wrongActor=trial==12;
        const auto key=sc::Begin(0x40000+trial,{900+trial,77,move,2,{701,707,702},{41,57,42}},{});
        bool passed=false;std::exception_ptr fault;
        std::thread worker([&]{try{
            Context context{root,character,weapon,fail,trial==10,true,trial==13};current=&context;
            Args argv{};argv[0]=reinterpret_cast<W>(def.data());argv[1]=701;argv[2]=fail==1323?0:702;argv[13]=fail==1322?0:0x81;
            auto& common=rescue_capture_controls::common;
            auto rating=sc::Rating{key,move,reinterpret_cast<W>(common.data()),0,0,0,true};sc::ratings.Set(&rating);
            if(wrongActor)std::swap(common[0x1f8/8],common[0x200/8]);
            W result{};const auto returned=g::EvaluateFit(&result,item,16,argv.data());
            if(wrongActor)std::swap(common[0x1f8/8],common[0x200/8]);
            passed=returned==&result&&result==static_cast<W>(!fail)&&context.calls==1&&context.failures==(fail?1u:0u)&&!rc::Current();
            sc::ratings.Set(nullptr);current=nullptr;
        }catch(...){fault=std::current_exception();}});worker.join();if(fault)std::rethrow_exception(fault);
        bool observed=false;sc::Note(key,[&](auto& s){
            observed=s.failedCondition.has_value();
            if(observed){
                const auto& o=*s.failedCondition;
                if(!o.worker||o.line!=fail||o.attackData!=(fail==1322?0:0x81)||o.actors[0].boundActor!=701||o.actors[1].boundActor!=702||
                   (trial<3&&o.approach)||(trial>=3&&o.approach!=floatBits(fail==1326?67.f:32.f))||
                   (trial<4&&o.facing)||(trial>=4&&o.facing!=floatBits(fail==1334?108.f:74.f))||
                   (trial>=5&&(o.actors[0].characterWeapon!=3311||o.actors[0].characterMask!=1))||
                   (trial>=6&&(o.actors[1].characterWeapon!=4422||!o.actors[1].typeReads))||
                   (trial>=7&&o.actors[0].weaponMask!=(trial==13?256:1))||(trial>=8&&o.actors[1].weaponMask!=(trial==13?256:1)))passed=false;
                if(trial>=5&&o.actors[0].typeReads)passed=false;
                if(trial>=6){
                    W reads{},yes{};for(unsigned j=0;j<std::size(rc::Types);++j){
                        const auto next=rc::Types[j].next;
                        if(next==410||next==415||next==420||next==425)reads|=W{1}<<j;
                        if(next==425)yes|=W{1}<<j;
                    }
                    if(o.actors[1].typeReads!=reads||o.actors[1].typeTrue!=yes)passed=false;
                }
                if(trial==13){if(o.actors[0].weapon!=g::Symbol("brick")||o.actors[1].weapon!=4422||
                    o.actors[0].weaponProcess!=911||o.actors[1].weaponProcess!=922)passed=false;}
                else if(o.actors[0].weapon||o.actors[1].weapon)passed=false;
            }
        });sc::End(key,true,false,0);
        if(!passed||observed!=(trial<9||trial==13))throw std::runtime_error("rescue worker condition fixture "+std::to_string(trial));
    }
    sc::rescue=previous;g::evaluate=savedEval;g::stockDebugFailure=savedDebug;
    std::cout<<"PASS r352 nine worker rescue conditions report their actual script line and operands\n";
}
}
