#pragma once
#include "lib/join-run/native_memory.hpp"
#include "retail_pins.hpp"
#include "enemy_evaluation_fiber.hpp"
#include "search_capture.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <array>
#include <atomic>
#include <iomanip>
#include <mutex>
#include <sstream>

namespace standalone::clicker_strike_search {
using Id=std::uint64_t;
namespace mem=native_join::native;
constexpr Id Intro=0x2c0a2ff8720949a9ULL, Sync=0xd42f654caf597defULL, Chest=0x41a9f013d67e521cULL;
struct Press {
    Id scope{},hostBoot{},guestBoot{},spawner{},hostId{},guestId{},tick{};
    unsigned run{},encounter{},occurrence{};
    mem::Handle player{},enemy{};
    bool host{};
    Id LocalEnemy() const {return host?hostId:guestId;}
};
struct FitReading {
    unsigned examined{},accepted{},stunReads{};
    int lastStun{-1};
    Id failedLine{};
    std::array<char,144> file{},expression{};
};
struct Search {
    Press press{};
    Id serial{},params{},at{},selected{},ended{},parentMove{},requestedMove{};
    unsigned searchMode{};
    bool interrupted{},found{},gathered{},groupsRead{},boundAtStart{},boundAtReturn{},snapshotPair{};
    std::array<bool,2> listed{};
    std::array<FitReading,2> fit{};
};
// Read once at startup. Ordinary play creates none of the three trace detours.
inline bool enabled{};
inline std::mutex lock;
inline Press lastPress;
inline std::atomic<Id> through{};
inline std::array<Search,32> rows{};
inline Id serial{},lost{},pressCount{};
inline std::atomic<unsigned> inFlight{};
inline void Arm(const Press& press){
    if(!enabled)return;
    std::lock_guard guard(lock);
    lastPress=press;++pressCount;
    through.store(press.tick+1200);
}
inline bool Bound(const Press& p){
    const auto player=mem::Resolve(p.player),enemy=mem::Resolve(p.enemy);
    Id controller{};mem::Handle target{};
    return player&&enemy&&player!=enemy&&player==mem::Player(0)&&enemy!=mem::Player(1)&&
        mem::Read(player+0x3108,controller)&&controller&&mem::Read(controller+0x1530,target)&&
        target.generation==p.enemy.generation&&mem::Resolve(target)==enemy;
}
inline bool SameRole(const mem::Handle& live,const mem::Handle& saved){
    return saved.slot&&live.slot==saved.slot&&live.generation==saved.generation&&mem::Resolve(live);
}
inline bool SnapshotPair(Id params,const Press& press){
    unsigned count{};
    if(!params||!mem::Read(params+0x4a00,count)||count!=2)return false;
    bool player=false,enemy=false;
    for(unsigned i=0;i<count;++i){
        const auto row=params+0x40+i*0x1270;
        mem::Handle handle{};std::uint8_t role{};
        if(!mem::Read(row+0x140,handle)||!mem::Read(row+0x1260,role))return false;
        player|=role==1&&SameRole(handle,press.player);
        enemy|=role==2&&SameRole(handle,press.enemy);
    }
    return player&&enemy;
}
inline Id Begin(Id params,Id scope){
    auto until=through.load(std::memory_order_relaxed);
    if(!until)return 0;
    const auto now=GetTickCount64();
    if(now>until){through.compare_exchange_strong(until,0);return 0;}
    Press press;
    {std::lock_guard guard(lock);press=lastPress;}
    Id parent{},def{},name{};std::array<mem::Handle,2> roles{};
    if(press.scope!=scope||now<press.tick||!mem::Resolve(press.enemy)||
       !mem::Resolve(press.player)||mem::Resolve(press.player)!=mem::Player(0)||!mem::Read(params,parent))return 0;
    const bool snapshots=SnapshotPair(params,press);
    const bool intro=parent&&mem::Read(parent+0xe90,def)&&def&&mem::Read(def,name)&&name==Intro&&
        mem::Read(parent+0x1108,roles)&&SameRole(roles[0],press.player)&&
        (!roles[1].slot||SameRole(roles[1],press.enemy));
    const bool bound=Bound(press);
    if(!snapshots&&!(intro&&(roles[1].slot||bound)))return 0;
    std::lock_guard guard(lock);
    if(lastPress.scope!=scope||lastPress.tick!=press.tick||lastPress.enemy!=press.enemy)return 0;
    for(const auto& attempt:rows)if(attempt.params==params)return 0;
    auto& row=rows[serial%rows.size()];
    if(row.params){++lost;return 0;}
    row={};row.press=press;row.params=params;row.serial=++serial;row.at=now;++inFlight;
    row.parentMove=name;row.boundAtStart=bound;row.snapshotPair=snapshots;
    mem::Read(params+0x4a40,row.requestedMove);mem::Read(params+0x4a58,row.searchMode);
    return row.serial;
}
inline Search* ByParams(Id params){
    for(auto& row:rows)if(row.params==params&&params)return &row;
    return nullptr;
}
inline bool Current(const Search& row,Id scope){
    const auto now=GetTickCount64();const auto& p=row.press;
    return p.scope==scope&&p.tick==lastPress.tick&&p.scope==lastPress.scope&&now>=p.tick&&now-p.tick<=1200&&
        SameRole(p.player,lastPress.player)&&SameRole(p.enemy,lastPress.enemy)&&
        mem::Resolve(p.player)==mem::Player(0)&&mem::Resolve(p.enemy)!=mem::Player(1);
}
inline void End(Id token,bool found,Id output,Id scope,bool interrupted=false){
    if(!token)return;
    std::lock_guard guard(lock);
    auto& row=rows[(token-1)%rows.size()];
    if(row.serial!=token||!row.params)return;
    const bool current=!interrupted&&Current(row,scope);
    Id definition{};
    if(current&&found&&output&&mem::Read(output,definition)&&definition)mem::Read(definition,row.selected);
    row.interrupted=interrupted;row.found=found;row.ended=GetTickCount64();row.params=0;
    row.boundAtReturn=current&&Bound(row.press);--inFlight;
}
using FindFn=unsigned char(__fastcall*)(void*,void*);
inline FindFn stockFind{};
inline Id (*currentScope)(){};
inline unsigned char __fastcall FindClicker(void* params,void* output){
    if(!through.load(std::memory_order_relaxed)||!currentScope)return stockFind(params,output);
    const auto before=GetLastError();
    const auto token=Begin(reinterpret_cast<Id>(params),currentScope());
    SetLastError(before);
    if(!token)return stockFind(params,output);
    unsigned char result{};
    bool returned=false;
    __try{
        result=stockFind(params,output);
        returned=true;
    }__finally{
        const auto error=GetLastError();
        End(token,returned&&result,reinterpret_cast<Id>(output),returned?currentScope():0,!returned);
        SetLastError(error);
    }
    return result;
}
struct CaptureFind {void* params{};void* out{};unsigned char result{};bool returned{};};
inline void TraceFindCall(void* ptr){
    auto& f=*static_cast<CaptureFind*>(ptr);
    f.result=FindClicker(f.params,f.out);f.returned=true;
}
inline unsigned char __fastcall Find(void* params,void* output){
    namespace sc=search_capture;
    if(!sc::Enabled())return FindClicker(params,output);
    const auto before=GetLastError();const auto p=reinterpret_cast<Id>(params);
    const auto press=sc::rescue&&sc::identify?sc::identify(p):sc::Press{};
    const auto key=sc::Begin(p,press,freeze::context);
    CaptureFind f{params,output};
    SetLastError(before);
    __try{sc::finds.Within(key?&key:nullptr,&TraceFindCall,&f);}
    __finally{const auto after=GetLastError();sc::End(key,f.returned,f.result!=0,reinterpret_cast<Id>(output));SetLastError(after);}
    return f.result;
}
// Every melee search of the game enters here, whoever asks for it.
using AttackerGate=unsigned char(*)(void* params,void* output,FindFn next);
inline AttackerGate attackerGate{};
inline unsigned char __fastcall EnterFind(void* params,void* output){
    return attackerGate?attackerGate(params,output,&Find):Find(params,output);
}
// The gather returns groups of move IDs. A short read is distinct from an empty list.
using GatherFn=void(__fastcall*)(Id,Id,Id,Id,Id);
inline GatherFn stockGather{};
inline void __fastcall Gather(Id params,Id list,Id owner,Id positions,Id state){
    stockGather(params,list,owner,positions,state);
    if(search_capture::rescue&&params==owner){
        const auto last=GetLastError();search_capture::Gather(params,list);SetLastError(last);
    }
    if(!inFlight.load(std::memory_order_relaxed)||params!=owner)return;
    const auto error=GetLastError();
    {
        std::lock_guard guard(lock);
        if(auto* row=ByParams(params);row&&currentScope&&Current(*row,currentScope())){
            row->gathered=true;
            int groups{},total{},read{};
            bool ok=list&&mem::Read(list+0x300,groups)&&mem::Read(list+0x304,total)&&
                groups>=0&&groups<=64&&total>=0&&total<=512;
            std::array<bool,2> listed{};
            for(int i=0;ok&&i<groups;++i){
                int n{};Id values{};
                ok=mem::Read(list+0x200+4*i,n)&&n>=0&&n<=total-read&&mem::Read(list+8*i,values)&&(!n||values);
                for(int j=0;ok&&j<n;++j){
                    Id move{};ok=mem::Read(values+8*j,move);
                    if(ok){listed[0]|=move==Sync;listed[1]|=move==Chest;++read;}
                }
            }
            row->groupsRead=ok&&read==total;row->listed=listed;
        }
    }
    SetLastError(error);
}
struct FitCall { Id token{},enemy{},scope{},pressTick{};unsigned role{};mutable FitReading observation{}; };
inline r21_enemy_evaluation::FiberValues<FitCall> activeFits;
inline void CopyText(Id at,std::array<char,144>& out){
    if(!at)return;
    for(std::size_t i=0;i+1<out.size();++i){
        char c{};
        if(!mem::Read(at+i,c)||!c)break;
        out[i]=c>=' '&&c<='~'?c:'?';
    }
}
// Called only inside the original VM dispatch. Record what this candidate's own script read or reported.
inline void RecordVmResult(Id object,const Id* args,unsigned count,const Id* out,bool ok){
    const auto* f=activeFits.Current();
    if(!f||!args||!object||!currentScope||currentScope()!=f->scope||GetTickCount64()-f->pressTick>1200)return;
    Id native{};if(!mem::Read(object+8,native))return;
    if(native==mem::game+0x640210&&ok&&count&&out){
        Id actor{},answer{};
        if(mem::Read(reinterpret_cast<Id>(args),actor)&&actor==f->enemy&&mem::Read(reinterpret_cast<Id>(out),answer)&&answer<=1){
            ++f->observation.stunReads;f->observation.lastStun=static_cast<int>(answer);
        }
    }else if(native==mem::game+0xe68170&&count==3&&!f->observation.failedLine){
        std::array<Id,3> failure{};
        if(mem::Read(reinterpret_cast<Id>(args),failure)&&failure[2]){
            f->observation.failedLine=failure[2];
            CopyText(failure[0],f->observation.expression);CopyText(failure[1],f->observation.file);
        }
    }
}
inline void VmResult(Id object,const Id* args,unsigned count,const Id* out,bool ok){
    if(!enabled||!activeFits.Any())return;
    const auto error=GetLastError();
    RecordVmResult(object,args,count,out,ok);
    SetLastError(error);
}
using FitFn=unsigned char(__fastcall*)(Id,Id,unsigned char,Id,Id,Id,Id,Id,unsigned char,unsigned,unsigned char);
inline FitFn stockFit{};
inline unsigned char __fastcall FitClicker(Id definition,Id scratch,unsigned char mode,Id params,Id a,Id b,Id c,Id d,
                                    unsigned char e,unsigned index,unsigned char flags){
    if(!inFlight.load(std::memory_order_relaxed))
        return stockFit(definition,scratch,mode,params,a,b,c,d,e,index,flags);
    const auto priorError=GetLastError();
    FitCall sample{};
    Id move{};
    if(definition&&mem::Read(definition,move)&&(move==Sync||move==Chest)){
        std::lock_guard guard(lock);
        if(auto* row=ByParams(params);row&&currentScope&&Current(*row,currentScope())){
            sample.token=row->serial;sample.enemy=row->press.LocalEnemy();sample.scope=row->press.scope;sample.pressTick=row->press.tick;sample.role=move==Chest;
        }
    }
    unsigned char result{};
    auto call=[&]{result=stockFit(definition,scratch,mode,params,a,b,c,d,e,index,flags);};
    SetLastError(priorError);
    activeFits.Within(sample.token?&sample:nullptr,[](void* p){(*static_cast<decltype(call)*>(p))();},&call);
    const auto error=GetLastError();
    if(sample.token){
        std::lock_guard guard(lock);
        auto* row=ByParams(params);
        if(row&&row->serial==sample.token&&currentScope&&Current(*row,currentScope())){
            auto& v=row->fit[sample.role];++v.examined;v.accepted+=result!=0;
            v.stunReads+=sample.observation.stunReads;
            if(sample.observation.stunReads)v.lastStun=sample.observation.lastStun;
            if(sample.observation.failedLine&&!v.failedLine){
                v.failedLine=sample.observation.failedLine;v.file=sample.observation.file;v.expression=sample.observation.expression;
            }
        }
    }
    SetLastError(error);
    return result;
}
inline unsigned char FitObserved(bool worker,Id definition,Id scratch,unsigned char mode,Id params,Id a,Id b,Id c,Id d,
                                    unsigned char e,unsigned index,unsigned char flags){
    namespace sc=search_capture;
    if(!sc::Enabled())return FitClicker(definition,scratch,mode,params,a,b,c,d,e,index,flags);
    const auto last=GetLastError();
    sc::Rating rating{sc::Lookup(params)};
    rating.worker=worker;
    rating.common=a;
    rescue_condition::Observation observation{};
    if(rating.key&&definition)mem::Read(definition,rating.move);
    sc::Note(rating.key,[&](auto& search){
        if(sc::rescue&&search.press.press){
            rating.candidate=&observation;observation.ordinal=++search.rated;
            observation.move=rating.move;observation.worker=worker;observation.fiber=reinterpret_cast<Id>(GetCurrentFiber());
            Id helper{};if(a&&mem::Read(a+0x1f8,helper))observation.commonHelper=helper;
        }
        rating.wire=search.parent.wire;rating.episode=search.parent.episode;rating.phase=search.parent.phase;
        if(search.press.press)if(auto* leaf=search.Entry(rating.move))++(rating.worker?leaf->worker:leaf->serial);
    });
    unsigned char result{};
    auto run=[&]{result=FitClicker(definition,scratch,mode,params,a,b,c,d,e,index,flags);};
    SetLastError(last);sc::ratings.Within(rating.key?&rating:nullptr,[](void* p){(*static_cast<decltype(run)*>(p))();},&run);
    const auto after=GetLastError();
    sc::Note(rating.key,[&](auto& search){
        if(rating.candidate){
            observation.ratingResult=result;
            search.Save(observation);
        }
        if(search.press.press)if(auto* leaf=search.Entry(rating.move))++(result?leaf->accepted:leaf->declined);
    });
    SetLastError(after);return result;
}
inline unsigned char __fastcall Fit(Id definition,Id scratch,unsigned char mode,Id params,Id a,Id b,Id c,Id d,
                                    unsigned char e,unsigned index,unsigned char flags){
    return FitObserved(reinterpret_cast<Id>(_ReturnAddress())==mem::game+0xe409fe,definition,scratch,mode,params,a,b,c,d,e,index,flags);
}
inline bool Prepare(Id base,Id (*scope)()){
    namespace pins=retail::clicker_search;
    if(!enabled&&!search_capture::Enabled())
        return pin_match::Matches(base,pins::Pins[0])&&
               MH_CreateHook(reinterpret_cast<void*>(base+pins::Search),reinterpret_cast<void*>(&EnterFind),
                             reinterpret_cast<void**>(&stockFind))==MH_OK;
    if(search_capture::Enabled()&&(!search_capture::ratings.Prepare()||!search_capture::finds.Prepare()))return false;
    for(const auto& pin:pins::Pins)if(!pin_match::Matches(base,pin))return false;
    if(!activeFits.Prepare()||!scope)return false;
    currentScope=scope;
    return MH_CreateHook(reinterpret_cast<void*>(base+pins::Search),reinterpret_cast<void*>(&EnterFind),
                         reinterpret_cast<void**>(&stockFind))==MH_OK&&
           MH_CreateHook(reinterpret_cast<void*>(base+pins::Gather),reinterpret_cast<void*>(&Gather),
                         reinterpret_cast<void**>(&stockGather))==MH_OK&&
           MH_CreateHook(reinterpret_cast<void*>(base+pins::Fit),reinterpret_cast<void*>(&Fit),
                         reinterpret_cast<void**>(&stockFit))==MH_OK;
}
inline std::string Json(){
    decltype(rows) snapshot;Id end{},dropped{},pressed{};
    {std::lock_guard guard(lock);snapshot=rows;end=serial;dropped=lost;pressed=pressCount;}
    std::ostringstream out;out<<"{\"enabled\":"<<(enabled?"true":"false")<<",\"total\":"<<end<<",\"overwritten\":"<<(end>rows.size()?end-rows.size():0)
       <<",\"armedInputs\":"<<pressed<<",\"busyDrops\":"<<dropped<<",\"continuations\":[";
    const Id first=end>rows.size()?end-rows.size():0;
    for(Id i=first;i<end;++i){
        const auto& r=snapshot[i%rows.size()];const auto& p=r.press;if(i!=first)out<<',';
        out<<"{\"hostBoot\":"<<p.hostBoot<<",\"guestBoot\":"<<p.guestBoot<<",\"run\":"<<p.run<<",\"encounter\":"<<p.encounter
           <<",\"spawner\":"<<p.spawner<<",\"occurrence\":"<<p.occurrence<<",\"hostId\":"<<p.hostId<<",\"guestId\":"<<p.guestId
           <<",\"generation\":"<<p.enemy.generation<<",\"press\":"<<p.tick<<",\"search\":"<<r.serial<<",\"tick\":"<<r.at
           <<",\"requestedMove\":"<<r.requestedMove<<",\"searchMode\":"<<r.searchMode<<",\"parentMove\":"<<r.parentMove<<",\"physicalAndTargetInSnapshots\":"<<r.snapshotPair
           <<",\"bindingConfirmedAtSearch\":"<<r.boundAtStart<<",\"returnTick\":"<<r.ended<<",\"bindingConfirmedAtReturn\":"<<r.boundAtReturn<<",\"gathered\":"<<r.gathered
           <<",\"completeCandidateList\":"<<r.groupsRead<<",\"interrupted\":"<<r.interrupted<<",\"stockFound\":"<<r.found<<",\"selected\":"<<r.selected<<",\"candidates\":[";
        for(unsigned j=0;j<2;++j){
            const auto& v=r.fit[j];if(j)out<<',';
            out<<"{\"move\":"<<(j?Chest:Sync)<<",\"listed\":";
            if(r.groupsRead)out<<r.listed[j];else out<<"null";
            out<<",\"fitCalls\":"<<v.examined<<",\"fitAccepted\":"<<v.accepted<<",\"nativeStunReads\":"<<v.stunReads
               <<",\"lastNativeStun\":"<<v.lastStun<<",\"failedLine\":"<<v.failedLine<<",\"source\":"<<std::quoted(v.file.data())
               <<",\"expression\":"<<std::quoted(v.expression.data())<<'}';
        }
        out<<"]}";
    }
    return out.str()+"]}";
}
}
