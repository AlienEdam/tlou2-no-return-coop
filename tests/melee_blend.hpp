#pragma once
#include "../src/melee_blend_guard.hpp"
#include <filesystem>
#include <fstream>

namespace melee_blend_tests {
namespace guard=standalone::melee_blend_guard;
namespace vm=guard::vm;
using Id=guard::Id;
using Args=std::array<Id,7>;
inline const Args* inputs{};
inline Id previous{},designer{},followOn{},stockAddress{},stockReturn{};
inline unsigned calls{};
inline unsigned definitionReads{},roleReads{};
inline Id* __fastcall Interpret(Id* out,std::uintptr_t address,unsigned count,const Id* args){
    ++calls;
    Check(count==7&&inputs->data()==args,"the blend VM receives the original argument array");
    if(stockAddress){Check(address==stockAddress,"unrelated blend reaches its original lambda");return &stockReturn;}
    const auto& fn=*reinterpret_cast<const vm::Lambda*>(address);
    const auto* code=reinterpret_cast<const Id*>(fn.code);
    const auto* pool=reinterpret_cast<const Id*>(fn.symbols);
    std::array<Id,64> r{};std::copy(inputs->begin(),inputs->end(),r.begin()+49);
    for(unsigned pc=0;pc<fn.count;){
        const auto ins=code[pc++];const unsigned op=ins&255,d=(ins>>8)&255,a=(ins>>16)&255,b=(ins>>24)&255;
        switch(op){
        case vm::Move:r[d]=r[a];break;
        case 48:r[d]=!r[a];break;
        case vm::IfNot:if(!r[a])pc=vm::Dest(ins);break;
        case vm::Branch:pc=vm::Dest(ins);break;
        case vm::U16:r[d]=a+256*b;break;
        case 1:r[d]=r[a]+r[b];break;
        case 15:Check(previous&&r[a]==previous+(fn.count==26?0x68:0x128),"only a real previous definition supplies the nested record");
            ++definitionReads;r[d]=designer;break;
        case vm::AddImm:r[d]=r[a]+b;break;
        case 81:Check(designer&&r[a]==designer+(fn.count==26?0x20:0x88),"only a present nested record supplies its symbol");
            ++roleReads;r[d]=followOn;break;
        case vm::Symbol:case 64:r[d]=pool[a];break;
        case vm::Equal:r[d]=r[a]==r[b];break;
        case vm::Ret:*out=r[a];return &stockReturn;
        default:Check(false,"unexpected opcode in blend replay");
        }
    }
    throw std::runtime_error("unterminated blend replay");
}
inline void ExerciseRoleClip(guard::Program& src){
    src.fn.code=reinterpret_cast<Id>(src.words.data());src.fn.symbols=src.fn.code+26*sizeof(Id);
    const auto original=src.words;
    const auto fn=reinterpret_cast<Id>(&src.fn);
    const auto saved=guard::stockScript;guard::stockScript=&Interpret;
    Args args{1,0,2,3,4,5,6};inputs=&args;
    for(unsigned seat=0;seat<2;++seat){
        std::swap(args[2],args[3]);
        for(unsigned state=0;state<4;++state){
            previous=args[1]=state?0x8000:0;
            designer=state>=2?0xa000:0;
            followOn=state==2?src.words[26]:src.words[26]^1;
            calls=definitionReads=roleReads=0;
            Id out{};
            Check(guard::Blend(&out,fn,7,args.data())==&stockReturn&&calls==1,"one contextual VM call with the original return pointer");
            const unsigned fallback=src.fn.size==124?27:28;
            const unsigned expectedDefinitions=state==0?0u:1u,expectedRoles=state>=2?1u:0u;
            Check(out==src.words[state==2?27:fallback]&&definitionReads==expectedDefinitions&&roleReads==expectedRoles,
                  "missing previous attacker role takes the authored nonmatch without a clip read");
            Check(src.words==original,"shared contextual bytecode and constants preserved");
        }
    }
    stockAddress=fn;
    for(unsigned pc=0;pc<26;++pc){
        src.words[pc]^=1;Id out{};
        Check(guard::Blend(&out,fn,7,args.data())==&stockReturn,"modified contextual body forwarded to stock");
        src.words[pc]^=1;
    }
    src.fn.size=src.fn.size==124?128:124;Id out{};
    Check(guard::Blend(&out,fn,7,args.data())==&stockReturn,"inconsistent contextual pool forwarded to stock");
    src.fn.size=src.fn.size==124?128:124;
    stockAddress=0;guard::stockScript=saved;inputs=nullptr;
}
inline void RoleClip(const std::filesystem::path& dir={}){
    for(unsigned fallback:{1u,2u}){
        guard::Program src;
        src.fn.kind=standalone::assault_director::Sid("function");src.fn.name=standalone::assault_director::Sid("melee-blend-func");
        src.fn.marker=0xdeadbeef1337f00dULL;src.fn.count=26;src.fn.size=12+4*(27+fallback);
        for(unsigned i=0;i<7;++i)src.words[i]=vm::Ins(vm::Move,i,49+i);
        const std::array comparison{
            vm::Ins(vm::U16,7),vm::Ins(48,7,7),vm::Ins(vm::IfNot,11,7),vm::Ins(vm::Move,7,1),
            vm::Ins(vm::IfNot,21,7),vm::Ins(vm::Move,7,1),vm::Ins(93,7),vm::Ins(vm::AddImm,7,7,0x68),
            vm::Ins(15,7,7),vm::Ins(93,7),vm::Ins(vm::AddImm,7,7,0x20),vm::Ins(81,7,7),
            vm::Ins(vm::Symbol,8,0),vm::Ins(vm::Equal,7,7,8),vm::Ins(vm::IfNot,24,7),vm::Ins(64,7,1),
            vm::Ins(vm::Branch,25),vm::Ins(64,7,fallback),vm::Ins(vm::Ret,7,7)};
        std::copy(comparison.begin(),comparison.end(),src.words.begin()+7);
        src.words[26]=123;src.words[27]=std::bit_cast<unsigned>(.1f);src.words[28]=std::bit_cast<unsigned>(.4f);
        ExerciseRoleClip(src);
    }
    if(!dir.empty()){
        std::ifstream list(dir/"role-clips.tsv");std::string member;unsigned header{},tested{};
        while(list>>member>>header){
            guard::Program src;
            std::ifstream asset(dir/member,std::ios::binary);asset.seekg(header);
            asset.read(reinterpret_cast<char*>(&src.fn),sizeof(src.fn));
            Check(asset&&src.fn.count==26&&(src.fn.size==124||src.fn.size==128),"archived contextual header");
            asset.seekg(src.fn.code);asset.read(reinterpret_cast<char*>(src.words.data()),(src.fn.size-12)*2);
            Check(asset.good(),"archived contextual body and constants");
            ExerciseRoleClip(src);++tested;
        }
        Check(tested==12,"all twelve archived contextual comparisons exercised");
    }
    std::puts("PASS r424 contextual melee blend follows its authored nonmatch when the previous attacker role is absent");
}
inline void Exercise(guard::Program& src,Args args){
    src.fn.code=reinterpret_cast<Id>(src.words.data());src.fn.symbols=src.fn.code+sizeof(guard::Stock);
    const auto original=src.words;const Id fn=reinterpret_cast<Id>(&src.fn);
    const auto saved=guard::stockScript;guard::stockScript=&Interpret;
    for(unsigned seat=0;seat<2;++seat){
        if(seat)std::swap(args[2],args[3]);
        for(unsigned state=0;state<4;++state){
            previous=args[1]=state?0x8000:0;designer=state>=2?0xa000:0;
            followOn=state==2?src.words[22]:src.words[22]^1;
            inputs=&args;calls=0;bool claimed{},used{};Id blend{},action{};
            for(unsigned retry=0;retry<2;++retry){
                standalone::infected_melee_frame::StartCopy(args[6],args[2],args[3],0,std::nullopt,used,[]{return true;},[&]{
                    if(!standalone::melee_strike_guard::ClaimStart(&claimed))return;
                    Check(guard::Blend(&blend,fn,7,args.data())==&stockReturn,"VM return pointer preserved");
                    action=reinterpret_cast<Id>(&stockReturn);
                });
            }
            Check(action==reinterpret_cast<Id>(&stockReturn)&&calls==1&&blend==src.words[state==2?23:24]&&src.words==original,
                  "one signed native start returns the authored blend and preserves its asset");
        }
    }
    for(unsigned pc=0;pc<guard::Stock.size();++pc){
        src.words[pc]^=1;stockAddress=fn;inputs=&args;Id out{};
        Check(guard::Blend(&out,fn,7,args.data())==&stockReturn,"altered retail body forwarded unchanged");
        stockAddress=0;src.words[pc]^=1;
    }
    guard::stockScript=saved;inputs=nullptr;
}
inline void Run(const std::filesystem::path& dir){
    guard::Program src;src.fn.kind=standalone::assault_director::Sid("function");
    src.fn.name=standalone::assault_director::Sid("melee-blend-func");src.fn.marker=0xdeadbeef1337f00dULL;
    src.fn.count=22;src.fn.size=112;std::copy(guard::Stock.begin(),guard::Stock.end(),src.words.begin());
    src.words[22]=11;src.words[23]=std::bit_cast<unsigned>(.125f);src.words[24]=std::bit_cast<unsigned>(.625f);
    Exercise(src,{1,0,2,3,4,5,6});
    if(dir.empty())return;
    std::ifstream crash(dir/"crash.tsv");Id wire{},episode{},phase{},occ{},move{};Args args{};
    crash>>wire>>episode>>phase>>occ>>move;for(auto& a:args)crash>>a;
    Check(crash&&wire==143&&episode==143&&!phase&&occ==9&&!args[1]&&args[2]&&args[3],"dump arguments and signed stage");
    std::ifstream list(dir/"blends.tsv");unsigned variants{},matches{};std::string member;Id header{};
    while(list>>member>>header){
        std::ifstream asset(dir.parent_path()/"blend"/member,std::ios::binary);asset.seekg(header);
        asset.read(reinterpret_cast<char*>(&src.fn),sizeof(src.fn));asset.seekg(src.fn.code);
        asset.read(reinterpret_cast<char*>(src.words.data()),sizeof(guard::Stock)+3*sizeof(Id));
        Check(asset&&src.fn.count==22&&src.words[23]==0&&src.words[24]==std::bit_cast<unsigned>(.3f),"stock retail blend constants");
        matches+=src.words[22]==move;Exercise(src,args);++variants;
    }
    Check(variants==16&&matches==1,"all retail blend resources and exactly one crashing move");
    std::puts("PASS r300 captured wire 143 and 16 retail blend functions preserve authored branches and one start on either seat");
}
}
