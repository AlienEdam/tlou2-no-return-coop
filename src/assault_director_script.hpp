#pragma once
#include "assault_director.hpp"
#include "hunted_adapter.hpp"
#include "coop_pause.hpp"
#include "encounter_scaling.hpp"
#include "encounter_spawn.hpp"
#include "spawn_choices.hpp"
#include "lib/join-run/native_memory.hpp"
#include <memory>

// Retail DC action slots point to lambdas. Use a separate, immutable lambda for each gate.
// The two spawn actions share their stock lambda, so editing that lambda in place is incorrect.
namespace standalone::assault_director::script {
namespace mem=native_join::native;
constexpr Id Manager=Sid("ss-assault-manager");
struct Route {Site site;Id state,event;unsigned index;Id stock;};
constexpr std::array Routes{
    Route{Site::First,Sid("assault-preparation"),0,10,0x8d7272badfad5b4cULL},
    Route{Site::Next,Sid("assault-recovery-phase"),0,16,0x8d7272badfad5b4cULL},
    Route{Site::Poll,Sid("assault-wave-active"),0,7,0x6c01d78f0eb115fdULL},
    Route{Site::Died,Sid("assault-wave-active"),Sid("npc-died"),2,0xc5e9834d41bfd10aULL},
    Route{Site::RecoverySuccess,Sid("assault-recovery-phase"),0,1,0x34dc347bddcf30feULL},
    Route{Site::EventSuccess,Sid("--all--"),Sid("all-waves-completed"),0,0x33fecc621d5dc957ULL},
    Route{Site::InRecovery,Sid("assault-recovery-phase"),0,0,0x2a707e8fbcdba6e5ULL},
    Route{Site::InSuccess,Sid("assault-complete-success"),0,0,0x119725ca064f273bULL}
};
enum Op : unsigned { Ret=0, U16=12, Lookup=21, FastCall=28, Equal=29, Branch=45, If=46, IfNot=47,
                      AddImm=59, Move=67, Symbol=74 };
constexpr Id Ins(unsigned op,unsigned d=0,unsigned a=0,unsigned b=0){
    return op|(Id{d}<<8)|(Id{a}<<16)|(Id{b}<<24);
}
inline unsigned OpOf(Id x){return static_cast<unsigned>(x&255);}
inline unsigned Dest(Id x){return static_cast<unsigned>(((x>>8)&255)|((x>>16)&0xff00));}
inline Id To(Id x,unsigned target){return (x&~Id{0xff00ff00})|((target&255u)<<8)|((target&0xff00u)<<16);}
inline bool Jump(Id x){return OpOf(x)>=Branch&&OpOf(x)<=IfNot;}

struct Lambda {Id code{},symbols{},kind{},size{},name{},marker{};unsigned reserved{},count{};std::array<Id,3> extra{};};
static_assert(sizeof(Lambda)==80);
struct Program {
    Id tag{Sid("script-lambda")};
    Lambda fn{};Site site{};Id fingerprint{};
    std::vector<Id> body;
};
static_assert(offsetof(Program,fn)==8);
inline Id Fingerprint(std::span<const Id> words){
    Id hash=0xcbf29ce484222325ULL;
    for(auto word:words)for(unsigned n=0;n<8;++n)hash=(hash^((word>>(8*n))&255))*0x100000001b3ULL;
    return hash;
}
inline bool Extend(const Route& route,Lambda fn,std::span<const Id> original,std::span<const Id> pool,Program& result){
    if(original.size()!=fn.count||original.empty()||pool.size()>245)return false;
    auto& body=result.body;
    body.assign(original.begin(),original.end());body.insert(body.end(),pool.begin(),pool.end());
    const auto hash=Fingerprint(body);
    if(hash!=route.stock)return false;
    std::vector<Id> symbols(pool.begin(),pool.end()),guard;
    auto symbol=[&](Id key){const auto i=std::find(symbols.begin(),symbols.end(),key);
        if(i!=symbols.end())return static_cast<unsigned>(i-symbols.begin());
        symbols.push_back(key);return static_cast<unsigned>(symbols.size()-1);};
    auto instruction=[&](unsigned op,unsigned d=0,unsigned a=0,unsigned b=0){guard.push_back(Ins(op,d,a,b));};
    const bool exit=route.site==Site::Poll||route.site==Site::Died;
    const bool success=route.site==Site::RecoverySuccess||route.site==Site::EventSuccess;
    const bool observe=route.site==Site::InRecovery||route.site==Site::InSuccess;
    unsigned at=0,skip=0;
    if(exit||success){
        const Id native=exit?Sid("set-boolean"):Sid("go");
        const Id argument=exit?Sid("assault-wave-active?"):Sid("assault-complete-success");
        unsigned matches{};
        for(unsigned i=1;i+1<fn.count;++i){
            if(OpOf(original[i-1])!=IfNot||original[i]!=Ins(Lookup,0,symbol(native))||
               original[i+1]!=Ins(Symbol,1,symbol(argument)))continue;
            at=i;skip=Dest(original[i-1]);++matches;
        }
        if(matches!=1||skip>=fn.count)return false;
    }
    if(route.site==Site::First)instruction(U16,48,1);
    else{
        instruction(Lookup,48,symbol(Sid("get-int32")));instruction(Symbol,49,symbol(Sid("current-wave-num")));
        instruction(Symbol,50,symbol(Sid("self")));instruction(FastCall,48,48,2);
        if(route.site==Site::Next)instruction(AddImm,48,48,1);
    }
    instruction(Lookup,45,symbol(Sid("send-event")));instruction(Symbol,49,symbol(ScopeCommand));
    instruction(Move,50,48);instruction(FastCall,45,45,2);
    const unsigned retry=static_cast<unsigned>(guard.size());
    instruction(Lookup,47,symbol(Sid("send-event")));
    instruction(Symbol,49,symbol(Commands[static_cast<unsigned>(route.site)]));instruction(Move,50,48);
    instruction(Move,51,45);instruction(FastCall,47,47,3);
    unsigned held=0,proceed=0,rechecked=0;
    if(!observe){
        if(exit){instruction(U16,46,1);instruction(Equal,47,47,46);held=static_cast<unsigned>(guard.size());instruction(IfNot,0,47);}
        else{
            // A suspended request keeps its original ordinal. Only the manager track yields.
            instruction(U16,46,2);instruction(Equal,46,47,46);instruction(IfNot,0,46);
            guard.back()=To(guard.back(),at+static_cast<unsigned>(guard.size())+2);instruction(U16,0);instruction(Ret);
            proceed=static_cast<unsigned>(guard.size());instruction(If,0,47);
            instruction(Lookup,47,symbol(Sid("wait-one-frame")));instruction(FastCall,47,47,0);
            if(success){
                // The stock failed-run flag or remaining-wave count can change while the track sleeps.
                // Re-run its original predicate before consuming a host success grant.
                for(unsigned i=0;i<at;++i){
                    if(Jump(original[i])){
                        if(i+1!=at||OpOf(original[i])!=IfNot)return false;
                        rechecked=static_cast<unsigned>(guard.size());
                    }
                    guard.push_back(original[i]);
                }
                if(!rechecked)return false;
            }
            instruction(Branch);guard.back()=To(guard.back(),at+retry);
        }
    }
    const auto extra=static_cast<unsigned>(guard.size());
    if(exit)guard[held]=To(guard[held],skip+extra);
    if(rechecked)guard[rechecked]=To(guard[rechecked],skip+extra);
    if(!observe&&!exit)guard[proceed]=To(guard[proceed],at+extra);
    body.clear();body.reserve(original.size()+extra+symbols.size());
    for(unsigned pc=0;pc<fn.count;++pc){
        if(pc==at)body.insert(body.end(),guard.begin(),guard.end());
        Id op=original[pc];
        if(Jump(op)){const auto target=Dest(op);if(target>=fn.count)return false;op=To(op,target>at?target+extra:target);}
        body.push_back(op);
    }
    const auto count=static_cast<unsigned>(body.size());body.insert(body.end(),symbols.begin(),symbols.end());
    fn.code=reinterpret_cast<Id>(body.data());fn.symbols=fn.code+8ULL*count;fn.count=count;fn.size=12+4*body.size();
    result.fn=fn;result.site=route.site;result.fingerprint=hash;return true;
}

struct Slot {Id address{},original{},replacement{};};
using Slots=std::array<Slot,Routes.size()>;
inline bool Locate(Id schema,Slots& out){
    Id owner{},states{};std::uint16_t count{};
    if(!mem::Read(schema,owner)||owner!=Manager||!mem::Read(schema+40,states)||!states||
       !mem::Read(schema+48,count)||!count||count>64)return false;
    for(unsigned i=0;i<count;++i){
        std::array<Id,3> state{};if(!mem::Read(states+i*24,state)||state[1]>128)return false;
        for(unsigned j=0;j<state[1];++j){
            auto block=state[2]+80*j;unsigned kind{};Id event{},tracks{};std::uint16_t n{};
            if(!mem::Read(block,kind)||!mem::Read(block+8,event)||!mem::Read(block+34,n)||
               n>64||!mem::Read(block+40,tracks))return false;
            for(const auto& route:Routes){
                if(state[0]!=route.state||kind!=(route.event?2u:0u)||event!=route.event)continue;
                for(unsigned k=0;k<n;++k){auto track=tracks+24*k;Id name{},actions{};std::uint16_t length{};
                    if(!mem::Read(track,name)||!mem::Read(track+10,length)||!mem::Read(track+16,actions))return false;
                    if(name!=Sid("main")||length<=route.index)continue;
                    auto& slot=out[static_cast<unsigned>(route.site)];
                    if(slot.address||!actions)return false;
                    slot.address=actions+16*route.index;
                    if((slot.address&7)||!mem::Read(slot.address,slot.original)||!slot.original)return false;
                }
            }
        }
    }
    return std::all_of(out.begin(),out.end(),[](auto& s){return s.address!=0;});
}
inline bool Exchange(const Slot& slot,bool restore){
    DWORD old{};auto* address=reinterpret_cast<void* volatile*>(slot.address);
    if(!VirtualProtect(reinterpret_cast<void*>(slot.address),sizeof(Id),PAGE_READWRITE,&old))return false;
    auto* expected=reinterpret_cast<void*>(restore?slot.replacement:slot.original);
    const bool ok=InterlockedCompareExchangePointer(address,reinterpret_cast<void*>(restore?slot.original:slot.replacement),expected)==expected;
    DWORD ignored{};VirtualProtect(reinterpret_cast<void*>(slot.address),sizeof(Id),old,&ignored);return ok;
}
class Overlay {
    std::mutex mutex_;
    std::vector<std::unique_ptr<Program>> programs_;
    Id schema_{};Slots slots_{};
public:
    std::atomic<unsigned> activated{},refused{};
    bool Ensure(Id schema){
        std::lock_guard g(mutex_);
        if(schema==schema_&&slots_[0].address){
            Id first{};if(mem::Read(slots_[0].address,first)&&first==slots_[0].replacement)return true;}
        Slots slots{};
        if(!Locate(schema,slots)){++refused;return false;}
        for(unsigned i=0;i<slots.size();++i){
            auto& s=slots[i];const auto& route=Routes[i];Lambda fn{};
            if(!mem::Read(s.original,fn)||fn.kind!=Sid("function")||fn.marker!=0xdeadbeef1337f00dULL||
               !fn.count||fn.count>2048||fn.size<12+4ULL*fn.count||fn.size>12+4ULL*(fn.count+245)||
               fn.size%4||fn.symbols!=fn.code+8ULL*fn.count){++refused;return false;}
            const auto words=(fn.size-12)/4;
            std::vector<Id> code(static_cast<std::size_t>(words));
            if(!mem::ReadBytes(fn.code,code.data(),code.size()*8)){++refused;return false;}
            // The retail action pools contain only scalar constants.
            auto program=std::make_unique<Program>();
            if(!Extend(route,fn,std::span(code).first(fn.count),std::span(code).subspan(fn.count),*program)){++refused;return false;}
            auto found=std::find_if(programs_.begin(),programs_.end(),[&](const auto& p){
                return p->site==route.site&&p->fingerprint==program->fingerprint&&p->fn.extra==fn.extra;});
            if(found!=programs_.end())s.replacement=reinterpret_cast<Id>(&(*found)->fn);
            else {s.replacement=reinterpret_cast<Id>(&program->fn);programs_.push_back(std::move(program));}
        }
        unsigned placed=0;for(;placed<slots.size();++placed)if(!Exchange(slots[placed],false))break;
        if(placed!=slots.size()){while(placed)Exchange(slots[--placed],true);++refused;return false;}
        slots_=slots;schema_=schema;++activated;return true;
    }
};
#include "encounter_scaling_vm.inl"
#include "wave_roster_script.inl"
#include "encounter_scaling_scripts.inl"
#include "spawn_choice_script.inl"
#include "encounter_spawn_script.inl"
inline Overlay overlay;
using Resolve=Id(__fastcall*)(Id);
inline Resolve originalResolve{};
inline Id __fastcall ResolveManager(Id reference){
    const Id schema=originalResolve(reference);const auto saved=GetLastError();
    Id name{};
    if(schema&&mem::Read(reference+16,name)&&name==Manager){
        try{managerReady.store(overlay.Ensure(schema),std::memory_order_release);}
        catch(...){managerReady=false;++overlay.refused;}
    }
    if(schema&&name==Sid("ss-wave-manager")){
        bool ready=false;
        try{ready=EnsureRoster(schema);}catch(...){}
        wave_test::ready.store(ready);
        if(ready)encounter_scaling::blockedManagers.fetch_and(~encounter_scaling::RosterRule);
        else encounter_scaling::blockedManagers.fetch_or(encounter_scaling::RosterRule);
        selection_trace::Resolve(schema);
    }
    if(schema&&name){
        scaling_vm::EnsureRules(schema,name);
        spawn_action::Resolve(schema,name);
    }
    SetLastError(saved);return schema;
}
}
