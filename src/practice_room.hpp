#pragma once
#include "pin_match.hpp"
#include "deadly_bite_hooks.hpp"
#include "supply_drop.hpp"
#include "partner_bench_capture.hpp"
#include "lib/run-join/world-import/world_target.hpp"
#include "lib/enemy/types.hpp"
#include "guest_hit_owners.hpp"
#include "runner_trace.hpp"
#include "stun_observation.hpp"
#include "clicker_strike_search.hpp"
#include "script_context.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <intrin.h>

namespace standalone::practice {
namespace mem=native_join::native;
using Id=std::uint64_t;using boundary_graph::Sid;
inline constexpr Id MapId=0xc1b4574fe7b02e1bULL,Task=0xebce53de89c1ebe5ULL,Map=Sid("t2r-capitol-hill-assault");
inline constexpr Id RoomTask=Sid("t2r-assault-t2r-capitol-hill-assault"),Runner=Sid("npc-infected-runner-1"),Schema=Sid("npc-infected-runner");
static_assert(Schema==0x378bfd638a044048ULL);
inline constexpr std::array<Id,9> GasFields{MapId,0,0,3583425208u,2,3,Task,1839294067u,Map};
inline bool Gas(const world_import::Node& n){return !n.modifierCount&&n.present==world_import::Required&&std::equal(GasFields.begin(),GasFields.end(),n.values.begin());}
inline bool GasBoard(world_import::Target& board){
    if(!world_import::Valid(board))return false;
    // r97 creates a fresh board without stock buddies. ImportBoard journals all
    // requested field edits together, including removal of a pre-existing buddy.
    for(unsigned i=0;i<board.count;++i){auto& n=board.encounters[i];n.present&=static_cast<std::uint16_t>(~(1u<<world_import::Buddy));n.values[world_import::Buddy]=0;}
    auto& first=board.encounters[0];std::copy(GasFields.begin(),GasFields.end(),first.values.begin());first.modifiers={};first.modifierCount=0;
    return Gas(first)&&world_import::Valid(board);
}
struct Npc {Id schema,options;};struct Roster {const Npc* rows;std::uint32_t count,pad;};
inline constexpr Npc runnerRow{Schema,0};inline const Roster one{&runnerRow,1,0},empty{&runnerRow,0,0};
inline const Roster* const oneSlot=&one;inline const Roster* const emptySlot=&empty;
static_assert(sizeof(Npc)==16&&offsetof(Roster,count)==8);
struct Body {guest_combat::Actor actor{};std::uintptr_t component{};Id token{};};
class Room {
    std::mutex mutex_;Body bound_{};Id serial_{};
    struct Candidate {std::uintptr_t process{};Id id{},token{};std::uint32_t generation{};};
    Candidate candidate_{};std::atomic<bool> pending_{};
public:
    std::atomic<bool> enabled{},inside{},issued{};std::atomic<Id> structure{},token{},id{},healAt{};
    std::atomic<Id> boards{},entries{},waves{},bindings{},declined{},clamps{},refills{},heldCompletions{};
    void Bind(Id value){std::lock_guard guard(mutex_);inside=false;id=0;bound_={};candidate_={};pending_=false;issued=false;healAt=0;structure=0;token=0;
        if(enabled&&value){structure=value;token=++serial_;++boards;}}
    bool Enter(Id run,Id task){std::lock_guard guard(mutex_);if(!enabled||!run||structure!=run||!token||task!=RoomTask)return false;
        if(!inside.exchange(true))++entries;return true;}
    bool Live(Id expected)const{return expected&&enabled&&inside&&token==expected;}
    Id Wave(Id expected){std::lock_guard guard(mutex_);if(!Live(expected))return 0;++waves;
        return reinterpret_cast<Id>(issued.exchange(true)?&emptySlot:&oneSlot);}
    bool HasSpawn()const{return id.load()||pending_.load();}
    void Retry(std::uintptr_t game){
        if(!pending_.load())return;Candidate c;{std::lock_guard guard(mutex_);c=candidate_;}
        if(!Live(c.token))return;const auto ref=guest_combat::Identify(c.process);
        std::uintptr_t component{},vtable{};float hp{};
        if(!ref.id||(c.id&&ref.id!=c.id)||(c.generation&&ref.handle.generation!=c.generation)||
           !mem::Read(c.process,vtable)||vtable!=game+0x2b9e658)return;
        guest_combat::ReadHealth(game,ref,c.process,0,component,hp);
        std::lock_guard guard(mutex_);if(!Live(c.token)||candidate_.process!=c.process||id.load())return;
        bound_={ref,component,c.token};id=ref.id;pending_=false;candidate_={};++bindings;
    }
    void Remember(Id spawner,Id process,Id actorId,std::uintptr_t game){
        const auto current=token.load();if(!Live(current)||!issued||spawner!=Runner||!process||HasSpawn())return;
        std::uint32_t generation{};mem::Read(process+0x94,generation);
        if(!actorId&&!generation)return;
        {std::lock_guard guard(mutex_);if(!Live(current)||!issued||HasSpawn())return;
         candidate_={process,actorId,current,generation};pending_=true;}
        Retry(game);
    }
    bool Owns(Id actorId,std::uintptr_t component=0){
        if(!actorId||!inside.load()||id.load()!=actorId)return false;Body b;{std::lock_guard guard(mutex_);b=bound_;}
        const auto actor=mem::Resolve(b.actor.handle);std::uintptr_t type{},storage{},vt{};
        if(!Live(b.token)||b.actor.id!=actorId||!b.actor.Matches(actor)||!mem::Read(actor,type)||type!=mem::game+0x2b9e658)return false;
        return (!component||(mem::Read(actor+0x610,storage)&&storage==component&&mem::Read(component,vt)&&vt==mem::game+guest_combat::HealthVtable))&&Live(b.token);
    }
    bool ReadBody(std::uintptr_t component,Body& b,float& hp,float& maxHp) {
        if(!inside.load(std::memory_order_relaxed)||!id.load(std::memory_order_relaxed))return false;
        {std::lock_guard guard(mutex_);b=bound_;}
        if(!Live(b.token))return false;
        const auto actor=mem::Resolve(b.actor.handle);std::uintptr_t checked{},type{};
        if(!mem::Read(actor,type)||type!=mem::game+0x2b9e658||!guest_combat::ReadHealth(mem::game,b.actor,actor,component,checked,hp,&maxHp)||!Live(b.token))return false;
        if(b.component!=checked){std::lock_guard guard(mutex_);if(!Live(b.token)||bound_.actor!=b.actor)return false;bound_.component=checked;b.component=checked;}
        return true;
    }
};
inline Room room;
inline void SetEnabled(bool enabled){room.enabled=enabled;room.Bind(0);}
inline bool ActiveRoom(){return room.inside.load(std::memory_order_relaxed);}
inline Id RunnerId(){return ActiveRoom()?room.id.load():0;}
inline std::string Status(){
    std::ostringstream out;out<<"{\"enabled\":"<<(room.enabled?"true":"false")<<",\"inRoom\":"<<(ActiveRoom()?"true":"false")
        <<",\"runnerId\":\""<<std::hex<<RunnerId()<<std::dec<<"\",\"boards\":"<<room.boards<<",\"entries\":"<<room.entries
        <<",\"waves\":"<<room.waves<<",\"bindings\":"<<room.bindings<<",\"declinedWaves\":"<<room.declined
        <<",\"clamps\":"<<room.clamps<<",\"refills\":"<<room.refills<<",\"heldCompletions\":"<<room.heldCompletions<<"}";
    return out.str();
}
inline bool Exact(Id id,std::uintptr_t component=0){
    if(!ActiveRoom())return false;if(!room.id.load())room.Retry(mem::game);return room.Owns(id,component);
}
inline bool RunnerComponent(std::uintptr_t component){
    if(!ActiveRoom())return false;if(!room.id.load())room.Retry(mem::game);return room.Owns(room.id.load(),component);
}
inline float SafeDamage(float amount,float hp){return hp<=1||!std::isfinite(amount)?0.f:(std::min)(amount,(std::max)(0.f,std::floor(hp)-1.f));}
inline std::mutex debitLock;inline Body debitOwner{};inline float outstanding{};
struct ClampLog;inline thread_local ClampLog* nativeDebit{};
struct ClampLog {
    Body target{};float before{},requested{},reserved{};bool clamped{};ClampLog* previous{};
    ClampLog()=default;ClampLog(const ClampLog&)=delete;ClampLog& operator=(const ClampLog&)=delete;
    void Reserve(const Body& b,float hp,float input,float allowed,float decrease){
        target=b;before=hp;requested=input;clamped=allowed!=input;reserved=decrease;
        if(decrease>0){outstanding+=decrease;previous=nativeDebit;nativeDebit=this;}
    }
    ~ClampLog(){if(!target.token)return;const auto error=GetLastError();
        if(reserved>0){nativeDebit=previous;std::lock_guard guard(debitLock);if(debitOwner.token==target.token&&debitOwner.component==target.component)
            outstanding=(std::max)(0.f,outstanding-reserved);}
        Body checked;float hp{},maximum{};
        if(clamped&&room.ReadBody(target.component,checked,hp,maximum)&&checked.token==target.token&&checked.actor==target.actor)
            runner_trace::Push(runner_trace::Kind::Health,1,target.actor.id,0,0,{before,hp,requested});
        SetLastError(error);}
};
inline float Damage(std::uintptr_t component,float amount,ClampLog* audit=nullptr){
    if(!(amount>0)||!component||!RunnerComponent(component))return amount;
    std::lock_guard guard(debitLock);Body b;float hp{},maximum{};if(!room.ReadBody(component,b,hp,maximum))return RunnerComponent(component)?0.f:amount;
    if(debitOwner.token!=b.token||debitOwner.component!=b.component){debitOwner=b;outstanding=0;}
    const auto safe=SafeDamage(amount,hp-outstanding);
    if(audit)audit->Reserve(b,hp,amount,safe,safe);
    if(safe!=amount)++room.clamps;
    if(safe>0)room.healAt=GetTickCount64()+500;return safe;
}
inline int Health(std::uintptr_t component,int desired,ClampLog* audit=nullptr){
    if(!component||!RunnerComponent(component))return desired;
    std::lock_guard guard(debitLock);Body b;float hp{},capacity{};if(!room.ReadBody(component,b,hp,capacity))return RunnerComponent(component)?(std::max)(1,desired):desired;
    if(debitOwner.token!=b.token||debitOwner.component!=component){debitOwner=b;outstanding=0;}
    float ownDebit{};
    // The stock debit can reach this same address through its own absolute setter.
    // Only other threads' committed debits still need headroom in that write.
    for(auto* own=nativeDebit;own;own=own->previous)
        if(own->target.token==b.token&&own->target.component==component)ownDebit+=own->reserved;
    const auto inFlight=(std::max)(0.f,outstanding-ownDebit);
    const auto floor=(std::min)(static_cast<int>(capacity),1+static_cast<int>(std::ceil(inFlight)));
    const auto allowed=(std::max)(floor,desired);
    const auto additional=(std::max)(0.f,hp-static_cast<float>(allowed)-ownDebit);
    if(audit)audit->Reserve(b,hp,static_cast<float>(desired),static_cast<float>(allowed),additional);
    if(allowed!=desired)++room.clamps;if(hp>allowed||allowed!=desired)room.healAt=GetTickCount64()+500;
    return allowed;
}
using Adapter=bool(__fastcall*)(void*,const Id*,std::uint32_t,Id*,void*);
using HasTls=bool(__fastcall*)(unsigned);using GetTls=void(__fastcall*)(unsigned,std::uintptr_t*);
using DispatchStock=bool(*)(void*,const Id*,unsigned,Id*,void*,Id);
inline DispatchStock dispatchStock{};
inline Adapter original{};inline HasTls hasTls{};inline GetTls getTls{};
inline bool (*matchesRoom)(void*){};inline void (*onVmFunction)(std::uintptr_t){};
inline void (*onKnee)(Id,bool){};
inline void (*onStockStun)(r22_stun::Predicate,Id,Id,bool){};
inline std::uintptr_t image{};inline unsigned imageSize{};
inline bool WaveFootprint(std::uint32_t pc,Id kind,Id marker,std::uint32_t count,Id opcode,const std::array<Id,3>& names){
    return pc==6&&kind==Sid("function")&&marker==0xdeadbeef1337f00dULL&&count==0x263&&opcode==0x200001c&&
           names==std::array<Id,3>{Sid("get-symbol"),Sid("wave-npcs-ptr"),Sid("self")};
}
inline bool WaveCall(void* object,const Id* argv,unsigned argc,Id* result,void* context){
    if(argc!=2||!argv||!result||object!=context||!matchesRoom)return false;
    std::array<Id,2> args{};if(!mem::Read(reinterpret_cast<Id>(argv),args)||args!=std::array<Id,2>{Sid("wave-npcs-ptr"),Sid("self")})return false;
    __try{
        if(!hasTls(6))return false;Id frame{},lambda{},code{},symbols{},kind{},marker{},opcode{};getTls(6,&frame);
        std::uint32_t pc{},count{};std::array<Id,3> names{};
        if(!mem::Read(frame,pc)||!mem::Read(frame+8,lambda)||!mem::Read(lambda,code)||!mem::Read(lambda+8,symbols)||
           !mem::Read(lambda+0x10,kind)||!mem::Read(lambda+0x28,marker)||!mem::Read(lambda+0x34,count)||!mem::Read(code+40,opcode)||
           !mem::Read(symbols,names)||!WaveFootprint(pc,kind,marker,count,opcode,names)){++room.declined;return false;}
    }__except(NR_FREEZE_FILTER(150, EXCEPTION_EXECUTE_HANDLER)){++room.declined;return false;}
    return matchesRoom(context);
}
inline bool StockAdapter(void* object,const Id* argv,unsigned argc,Id* result,void* context,Id caller){
    return dispatchStock?dispatchStock(object,argv,argc,result,context,caller):original(object,argv,argc,result,context);
}
inline bool StockSupply(world_resources::supply::Spawn& spawn,void* object,const Id* argv,unsigned argc,Id* result,void* context,Id caller){
    auto* previous=world_resources::supply::producing;
    world_resources::supply::producing=spawn.box?nullptr:&spawn;
    __try{return StockAdapter(object,argv,argc,result,context,caller);}
    __finally{world_resources::supply::producing=previous;}
}
inline bool Dispatch(void* object,const Id* argv,unsigned argc,Id* result,void* context,Id caller){
    const auto before=GetLastError();
    const auto token=room.token.load();const bool wave=token&&caller==0x14b741d&&WaveCall(object,argv,argc,result,context);
    auto stun=r22_stun::Predicate::None;Id runner{};
    if(ActiveRoom()&&onVmFunction){std::array<Id,2> fn{};const bool valid=mem::Read(reinterpret_cast<Id>(object),fn)&&fn[1]>=image&&fn[1]-image<imageSize;
        const auto rva=valid?fn[1]-image:0;onVmFunction(rva);
        if(onStockStun&&runner_trace::Hot()&&(stun=r22_stun::Getter(rva))!=r22_stun::Predicate::None){
            auto& counts=r22_stun::counts[r22_stun::Index(stun)];++counts.dispatched;
            if(argc==1)++counts.oneArgument;
            // Both stock getters require one argument, consume argv[0] and ignore any surplus.
            if(argc>=1&&argv&&result){
                ++counts.withFirstArgument;
                Id arg{};if(mem::Read(reinterpret_cast<Id>(argv),arg)&&arg==room.id.load()&&runner_trace::Runner(arg)){
                    runner=arg;++counts.runnerArgument;
                }
            }
        }
    }
    // This descriptor identifies the stock query regardless of its caller or VM context.
    // Save the input before stock can reuse the argument slot for its result.
    const auto* bite=deadly_bite::visits.Any()&&argc==1&&result&&object==context&&caller==0x14b741d&&
        reinterpret_cast<Id>(object)==image+retail::bite::HealthBinding?deadly_bite::HealthCall(argv,hasTls,getTls):nullptr;
    Id kneeId{},entry{};
    if(onKnee&&argc==1&&argv&&result&&mem::Read(reinterpret_cast<Id>(object)+8,entry)&&
       entry>=image&&r22_stun::Getter(entry-image)==r22_stun::Predicate::Knee)
        mem::Read(reinterpret_cast<Id>(argv),kneeId);
    Id queriedItem{};
    if(argc==1&&argv&&result&&image&&reinterpret_cast<Id>(object)==image+retail::inventory_diagnostic::PickupFullBinding&&
       inventory_trace::enabled.load(std::memory_order_relaxed))
        mem::Read(reinterpret_cast<Id>(argv),queriedItem);
    const auto benchRead=caller==0x14b741d&&object==context?
        bench::Before(reinterpret_cast<Id>(object)-image,argv,argc,hasTls,getTls):bench::Query{};
    world_resources::supply::Spawn supply;
    if(argc==3&&caller==0x14b741d&&object==context&&reinterpret_cast<Id>(object)==image+retail::inventory_diagnostic::SpawnEntityBinding)
        supply=world_resources::supply::Begin(argv,hasTls,getTls);
    SetLastError(before);
    const bool ok=supply.spawner?StockSupply(supply,object,argv,argc,result,context,caller):StockAdapter(object,argv,argc,result,context,caller);
    const auto after=GetLastError();
    if(ok&&kneeId){Id answer{};if(mem::Read(reinterpret_cast<Id>(result),answer)&&answer<=1)onKnee(kneeId,answer!=0);}
    if(ok&&bite)deadly_bite::HealthResult(*bite,result);
    if(ok&&benchRead.dictionary)bench::After(benchRead,result);
    if(supply.spawner)world_resources::supply::End(supply,ok,result);
    if(ok&&inventory_trace::Throwable(queriedItem))world_resources::supply::FullResult(queriedItem,result);
    if(clicker_strike_search::activeFits.Any())
        clicker_strike_search::VmResult(reinterpret_cast<Id>(object),argv,argc,result,ok);
    if(ok&&wave){const auto replacement=room.Wave(token);if(replacement)*result=replacement;}
    if(ok&&runner&&room.Live(token)&&room.id.load()==runner&&runner_trace::Runner(runner)){
        Id answer{};
        if(mem::Read(reinterpret_cast<Id>(result),answer)&&answer<=1){
            ++r22_stun::counts[r22_stun::Index(stun)].booleanResult;onStockStun(stun,token,runner,answer==1);
        }
    }
    SetLastError(after);return ok;
}
inline bool __fastcall Vm(void* object,const Id* argv,unsigned argc,Id* result,void* context){
    return Dispatch(object,argv,argc,result,context,reinterpret_cast<Id>(_ReturnAddress())-image);
}
struct Pin {std::uintptr_t rva;unsigned length;Id hash;};
inline constexpr std::array<Pin,10> Pins{{{0x1613510,64,0xd0dc690ea4943bc8ULL},{0x14b73e1,64,0x27102c778cce3e8ULL},
    {0x1235360,32,0x4b7cae00bf207340ULL},{0x1235bb0,32,0xc8b82fe536d47358ULL},
    {0x1d973f0,32,0x034df7e4e05ef7c9ULL},{0x1d97484,32,0x7bf4e10bb8d1e3a6ULL},
    {0x1d9782f,28,0x041f4051168ef938ULL},{0xd64751,34,0x8b6f620da5f91bcdULL},
    {0x1b73b10,32,0x35594c143e8c4767ULL},{0xd47274,10,0xfa8f675957ecab64ULL}}};
inline bool Install(std::uintptr_t base){
    // Ordinary and practice sessions share the original spawn-wait adapter.
    for(const auto& p:Pins)
        if(!pin_match::Matches(base,{"practice VM",p.rva,p.length,p.hash}))return false;
    IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
    if(!mem::Read(base,dos)||dos.e_magic!=IMAGE_DOS_SIGNATURE||dos.e_lfanew<0||!mem::Read(base+dos.e_lfanew,nt)||nt.Signature!=IMAGE_NT_SIGNATURE)return false;
    image=base;imageSize=nt.OptionalHeader.SizeOfImage;hasTls=reinterpret_cast<HasTls>(base+0x1235360);getTls=reinterpret_cast<GetTls>(base+0x1235bb0);
    r15_context::hasSlot=hasTls;r15_context::readSlot=getTls;
    return MH_CreateHook(reinterpret_cast<void*>(base+0x1613510),reinterpret_cast<void*>(&Vm),reinterpret_cast<void**>(&original))==MH_OK;
}
}
