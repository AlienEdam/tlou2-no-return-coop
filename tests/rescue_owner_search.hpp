#pragma once
#include <thread>
#include "../src/player_dodge_native.hpp"
#include "../src/grapple_rescue_input.hpp"
#include "rescue_clip_residency.hpp"
#include <fstream>
#ifdef NR_RESCUE_ARCHIVE_COMPARISON
#include "archived_rescue_selectors.hpp"
#endif

namespace rescue_owner_search_tests {
namespace g=standalone::grapple_rescue;
namespace guard=g::search;
namespace pd=standalone::player_dodge;
namespace f=r21_enemy_evaluation_fixture;
namespace owner=standalone::r24_melee_owner;
using g::Id;
using Handle=g::mem::Handle;
using f::Store;

constexpr Id HelperId=2390881404679526655ULL,VictimId=5008278420455340480ULL;
constexpr Id EnemyId=14514635994184636453ULL,Spawner=5454861603677196160ULL;
enum class Case {PhysicalAlias,PhysicalChanged,EmptyHelper,Fit,Decline,EmptyEnemy,StaleHelper,BadInput,Corrected,Ready,NoRefresh,OtherCursor,
                 LateEmpty,Repeated,NullResult,ResolverClears,ResolverReturnsOld,RetiredHelper,RetiredInResolver,WrongResolver,MissingRow,ChangedEntry,RestoredFit,RetiredAfterFirstUse,GetterPlayer,GetterCharacter,GetterNet};
struct Observed {
    Case test{};
    Id helperRow{},enemyRow{},helperBody{},enemyBody{},helperId{},enemyId{};
    Handle helper{};
    unsigned preparations{},finds{},safeUses{},nullUses{},fits{};
    bool guarded{};
    unsigned normalReturns{},missingRows{},resolverCalls{};
    unsigned secondUses{},laterUses{},laterStockNulls{};
};
inline thread_local Observed* observing{};
inline guard::Resolve retailResolve{};
struct CounterSet {
    Id prepare=g::ownerStockPreparations.load(),repeat=g::ownerRepeatedPreparations.load(),loss=g::ownerPreparedHelperEmpties.load(),
       use=g::ownerHelperUseChecks.load(),empty=g::ownerEmptyHelperAtUse.load(),refused=g::ownerHelperUseRefusals.load(),
       getters=g::ownerHelperGetterCalls.load(),nullGetters=g::ownerNullHelperGetterResults.load(),
       stock=g::helperStockAtUse.load(),restored=g::helperRestoredAtUse.load(),early=g::helperStockEarlyOuts.load(),
       secondStock=g::helperSecondUseStock.load(),secondRestored=g::helperSecondUseRestored.load(),
       secondUnverified=g::helperSecondUseUnverified.load(),laterStock=g::helperLaterUseStock.load(),
       laterRestored=g::helperLaterUseRestored.load(),laterUnverified=g::helperLaterUseUnverified.load();
    CounterSet Since(const CounterSet& a) const{
        return {prepare-a.prepare,repeat-a.repeat,loss-a.loss,use-a.use,empty-a.empty,refused-a.refused,getters-a.getters,nullGetters-a.nullGetters,
                stock-a.stock,restored-a.restored,early-a.early,secondStock-a.secondStock,secondRestored-a.secondRestored,
                secondUnverified-a.secondUnverified,laterStock-a.laterStock,laterRestored-a.laterRestored,laterUnverified-a.laterUnverified};
    }
};
struct Result {
    Observed calls;
    CounterSet counters;
    g::SearchWitness witness;
    bool selected{};
};
inline Id __fastcall Getter(Id){return observing->test==Case::GetterCharacter?0:observing->helperBody;}
inline Id __fastcall Resolve(Id row){
    ++observing->resolverCalls;
    if(observing->test==Case::ResolverClears)Store(row+0x140,Handle{});
    const Id actor=retailResolve(row);
    if(observing->test==Case::ResolverReturnsOld){
        Check(actor==observing->helperBody,"resolver captured the bound helper before its row cleared");
        Store(row+0x140,Handle{});
    }
    if(observing->test==Case::RetiredInResolver)Store(observing->helperBody+0x94,observing->helper.generation+1);
    if(observing->test==Case::WrongResolver)return observing->enemyBody;
    return observing->test==Case::NullResult?0:actor;
}
inline void* __fastcall Copy(void* to,const void* from){
    Handle h{};
    Check(g::mem::Read(reinterpret_cast<Id>(from)+0x140,h),"fixture snapshot source");
    Store(reinterpret_cast<Id>(to)+0x140,h);
    return to;
}
inline void __fastcall Prepare(void* list,std::uint32_t mode){
    auto& o=*observing;
    Check(reinterpret_cast<Id>(list)==(std::min)(o.helperRow,o.enemyRow)&&mode==0xffffffffu,"stock received the original list and mode");
    ++o.preparations;
    if(o.test>=Case::GetterPlayer){
        const unsigned kind=static_cast<unsigned>(o.test)-static_cast<unsigned>(Case::GetterPlayer);
        std::array<Id,12> participant{};
        participant[0]=g::mem::game+guard::typeTables[kind];
        const std::array<guard::Resolve,3> getters{&guard::ParticipantGetter<0>,&guard::ParticipantGetter<1>,&guard::ParticipantGetter<2>};
        participant[8]=o.enemyId;
        const auto foreign=getters[kind](reinterpret_cast<Id>(participant.data()));
        participant[8]=o.helperId;
        Check(getters[kind](reinterpret_cast<Id>(participant.data()))==foreign,"typed getter result forwarded");
    }
    Handle copied{};
    Check(g::mem::Read(o.helperRow+0x140,copied),"fixture helper input");
    if(o.test==Case::EmptyHelper||o.test==Case::RestoredFit||(o.test==Case::Repeated&&o.preparations==2))copied={};
    if(o.test==Case::PhysicalChanged)++copied.generation;
    if(o.test==Case::StaleHelper)++copied.generation;
    if(o.test==Case::Corrected)copied=o.helper;
    alignas(16) std::array<std::byte,0x150> source{};
    Store(reinterpret_cast<Id>(source.data())+0x140,copied);
    standalone::r25_defender_snapshot::Copy(reinterpret_cast<void*>(o.helperRow),source.data());
    if(o.test==Case::EmptyEnemy)Store(o.enemyRow+0x140,Handle{});
    Store(o.helperRow+0x1266,std::uint8_t{1});Store(o.enemyRow+0x1266,std::uint8_t{1});
}
inline Id* __fastcall FitPass(Id* out,Id,unsigned,const Id*){*out=1;return out;}
inline std::uint8_t __fastcall Find(void* params,void* output){
    auto& o=*observing;
    ++o.finds;
    auto* list=static_cast<std::byte*>(params)+0x40;
    if(o.test!=Case::NoRefresh)owner::PrepareRows(list,0xffffffffu);
    if(o.test==Case::Repeated)owner::PrepareRows(list,0xffffffffu);
    if(o.test==Case::LateEmpty)Store(o.helperRow+0x140,Handle{});
    if(o.test==Case::RetiredHelper)Store(o.helperBody+0x94,o.helper.generation+1);
    if(o.test==Case::MissingRow)Store(o.helperRow+0x1260,std::uint8_t{2});
    if(o.test==Case::ChangedEntry)Store(reinterpret_cast<Id>(params)+0x4a40,Id{});
    const Id listId=reinterpret_cast<Id>(list);
    if(o.guarded&&!guard::CheckedHelperRow(listId)){
        ++o.missingRows;
        Check(!g::CandidateInSearch(output),"a canceled search cannot submit a later candidate");
        ++o.normalReturns;
        // Exercise the outer fail-closed return even if a generic candidate is reported.
        return o.test==Case::MissingRow?1:0;
    }
    const Id helper=o.guarded?guard::HelperAtUse(guard::RowForHelperUse(listId)):retailResolve(o.helperRow);
    // The baseline stops on the observed null return. The WER supplies the historical outcome.
    if(!helper){++o.nullUses;++o.normalReturns;return 0;}
    Check(helper==o.helperBody&&retailResolve(o.enemyRow)==o.enemyBody,"selection body agrees with the independent resolver");
    ++o.safeUses;
    if(o.guarded){
        // Retail order after the first use (bytes +0xe41c37..+0xe41c64): no call, only reads of
        // helper+0x40, a global and one bit, then the second row lookup and resolve, whose result
        // stock passes unchecked to the bound-world reader at +0xe41ce5 (null there was the r339
        // PC1 crash). The expected actor is the fixture's own body, not a guard output.
        if(o.test==Case::RetiredAfterFirstUse)Store(o.helperBody+0x94,o.helper.generation+1);
        const Id second=guard::HelperAtSecondUse(guard::RowForHelperUse(listId));
        if(second!=o.helperBody){++o.nullUses;++o.normalReturns;return 0;}
        ++o.secondUses;
        // The later pair (+0xe428da/+0xe428eb) runs after further native calls; stock null-checks
        // both the row and the resolved actor there.
        const Id laterRow=guard::RowForHelperUse(listId);
        const Id later=laterRow?guard::HelperAtLaterUse(laterRow):0;
        if(later==o.helperBody)++o.laterUses;else if(!later)++o.laterStockNulls;
        else Check(false,"later use never hands out a different actor");
    }
    const bool fit=o.test==Case::PhysicalAlias||o.test==Case::Fit||o.test==Case::Corrected||o.test==Case::RestoredFit;
    if(fit){
        const Id def=*static_cast<const Id*>(output);
        const auto workerHelper=o.test==Case::PhysicalAlias?
            standalone::guest_combat::Identify(retailResolve(o.helperRow)).id:o.helperId;
        Check(workerHelper==o.helperId,"prepared worker row identifies the signed helper");
        std::array<Id,16> args{def,workerHelper,o.enemyId};
        Id answer{};
        g::EvaluateFit(&answer,0x18368,16,args.data());
        Check(answer==1,"controlled fit returned its answer");++o.fits;
    }
    ++o.normalReturns;SetLastError(746);
    return fit?1:0;
}
inline Result Search(const g::Attempt& press,g::Family family,Case test,std::array<Id,3> ids,std::array<unsigned,3> gens,
                     owner::FindFn adapter=&pd::FindPlayerMove,bool guarded=true,
                     void (*configure)(g::Selection&,const g::Cast&)=nullptr){
    f::Body helper{ids[0],gens[0]},victim{ids[1],gens[1]},enemy{ids[2],gens[2]};
    const auto table=g::mem::game+0x41227b0;
    const std::array savedSeats{g::mem::Seat(0),g::mem::Seat(1)};
    const bool physical=test==Case::PhysicalAlias||test==Case::PhysicalChanged;
    Store(table,physical?helper.Seat():victim.Seat());Store(table+sizeof(Handle),physical?victim.Seat():helper.Seat());
    g::Cast cast;
    cast.body={helper.address,victim.address,enemy.address};
    for(unsigned i=0;i<3;++i)cast.actor[i]=standalone::guest_combat::Identify(cast.body[i]);
    const auto& move=press.grab.Stock(family);
    alignas(16) std::array<std::byte,0x4b00> block{};
    const auto params=reinterpret_cast<Id>(block.data())+0x40,list=params+0x40;
    const bool reversed=test==Case::Fit;
    Observed o{test,list+(reversed?0x1270:0),list+(reversed?0:0x1270),helper.address,enemy.address,ids[0],ids[2],helper.Target()};
    o.guarded=guarded;
    Store(list+0x49c0,2u);Store(list+0x49d0,std::uint8_t(test!=Case::NoRefresh));
    Store(params+0x4a40,move.entry);Store(params+0x4a58,0xffffffffu);
    Store(o.helperRow+0x1260,std::uint8_t{1});Store(o.enemyRow+0x1260,std::uint8_t{2});
    Store(o.helperRow+0x140,physical||test==Case::BadInput||test==Case::Corrected?victim.Target():helper.Target());
    Store(o.enemyRow+0x140,enemy.Target());
    if(test==Case::Ready){Store(o.helperRow+0x1266,std::uint8_t{1});Store(o.enemyRow+0x1266,std::uint8_t{1});}
    const std::array<Id,8> args{ids[0],ids[2],move.entry,helper.address+0x100,1,0,0,0};auto other=args;
    Store(params-0x38,standalone::melee_arguments::Cursor{test==Case::OtherCursor?other.data():args.data(),8,8});
    g::Selection s{};
    s.attempt=press;s.family=family;s.actors=cast.Ids();s.args=args.data();s.fiber=GetCurrentFiber();
    for(unsigned i=0;i<3;++i)s.handles[i]=cast.actor[i].handle;
    s.physicalHelperInput=physical;
    s.binding=&cast;s.current=[](const void* p){const auto& c=*static_cast<const g::Cast*>(p);return c.Bound(c.body[1]==g::mem::Player(0));};
    Check(g::selecting.Prepare(),"owner selection fiber storage");
    if(configure)configure(s,cast);
    observing=&o;
    const CounterSet before;
    std::array<Id,20> definition{};std::array<Id,5> track{};Id predicate=0x18368;
    std::array<Id,2> predicates{1,reinterpret_cast<Id>(&predicate)};
    definition[0]=move.entry;definition[1]=g::Symbol("buddy-melee-struggle-saves");
    definition[0x68/8]=reinterpret_cast<Id>(track.data());definition[0x80/8]=reinterpret_cast<Id>(predicates.data());
    track[4]=move.intro;
    struct Output {Id definition;std::array<Handle,4> roles;};
    Output out{reinterpret_cast<Id>(definition.data()),{helper.Target(),enemy.Target(),{}, {}}};
    bool found=false;DWORD error{};
    g::WithSelection(s,[&]{
        found=adapter(reinterpret_cast<void*>(params),&out)!=0;
        error=GetLastError();
    });
    observing=nullptr;
    Store(table,savedSeats[0]);Store(table+sizeof(Handle),savedSeats[1]);
    if(o.safeUses)Check(error==746,"stock last error preserved");
    Check(found==(s.selected==&out),"selected the original output or declined");
    return {o,CounterSet{}.Since(before),s.witness,found};
}
inline void CheckFiberHandoff(){
    struct Handoff {void* resume{};g::Selection selection{};bool first{},second{},cleared{};} h;
    Check(g::selecting.Prepare(),"rescue fiber storage available");
    const bool converted=!IsThreadAFiber();
    h.resume=converted?ConvertThreadToFiber(nullptr):GetCurrentFiber();
    Check(h.resume!=nullptr,"caller fiber available");
    auto* child=CreateFiber(0,[](void* raw){
        auto& state=*static_cast<Handoff*>(raw);
        g::WithSelection(state.selection,[&]{
            state.first=g::ThisSelection()==&state.selection;
            SwitchToFiber(state.resume);
            state.second=g::ThisSelection()==&state.selection;
        });
        state.cleared=g::ThisSelection()==nullptr;
        SwitchToFiber(state.resume);
    },&h);
    Check(child!=nullptr,"rescue test fiber created");
    SwitchToFiber(child);
    const bool isolated=g::ThisSelection()==nullptr;
    std::thread worker([&]{
        h.resume=ConvertThreadToFiber(nullptr);
        if(h.resume){SwitchToFiber(child);ConvertFiberToThread();}
    });
    worker.join();DeleteFiber(child);
    if(converted)ConvertFiberToThread();
    Check(isolated&&h.first&&h.second&&h.cleared,"selection follows the caller across workers and clears on exit");
    std::puts("PASS r463 signed rescue selection follows its fiber across workers");
}
inline void CheckRegistration(){
    CheckFiberHandoff();
    const auto& pins=standalone::retail::rescue_search::UsePins;
    for(std::size_t bad=0;bad<pins.size();++bad){
        std::vector<Id> registered,removed;
        auto create=[&](std::size_t i){registered.push_back(pins[i].rva);return i!=bad;};
        auto remove=[&](const auto& p){removed.push_back(p.rva);};
        const auto mismatch=guard::RegisterUses([&](const auto& p){return p.rva!=pins[bad].rva;},create,remove);
        Check(mismatch.site==pins[bad].name&&std::string_view(mismatch.failure)=="byte pin mismatch"&&
              registered.empty()&&removed.empty(),"pin mismatch refused before the first registration");
        const auto refused=guard::RegisterUses([](const auto&){return true;},create,remove);
        Check(refused.site==pins[bad].name&&std::string_view(refused.failure)=="call registration failed"&&
              registered.size()==bad+1&&removed.size()==bad,"registration failure named its site");
        for(std::size_t i=0;i<bad;++i)
            Check(removed[i]==pins[bad-1-i].rva,"rolled back only this attempt's completed registrations");
    }
    std::size_t count{};
    const auto ready=guard::RegisterUses([](const auto&){return true;},
        [&](std::size_t i){return i==count++;},[](const auto&){Check(false,"unexpected successful guard rollback");});
    Check(!ready.failure&&count==pins.size(),"complete use set registered once");
    std::puts("PASS r340 rescue guard preflights every registered use and rolls back each partial failure");
}

inline void CheckEmptyContinuation(){
    alignas(16) std::array<std::byte,0x4b00> block{};
    const Id params=reinterpret_cast<Id>(block.data()),list=params+0x40;
    const Id defender=list+guard::parts::snapshot::RowStride;
    f::Body target{EnemyId,187844};
    Store(params,Id{1});Store(params+0x4a00,2u);Store(params+0x4a58,UINT32_MAX);
    Store(list+0x1260,std::uint8_t{1});Store(defender+0x1260,std::uint8_t{2});
    Store(list+0x1266,std::uint8_t{1});Store(defender+0x1266,std::uint8_t{1});
    Store(defender+0x140,target.Target());
    Store(list+0x140,Handle{0,0,0x7fbbeeee});
    const auto before=g::emptyPairedContinuationAttackers.load();
    Check(guard::stockAttackerRow(list)==list && !retailResolve(list),"stock finds the prepared row with no attacker");
    Check(!guard::CheckedHelperRow(list),"empty paired continuation takes the nullable row branch");
    Store(params+0x4a40,Id{1});
    const auto missing=g::missingSearchAttackers.load();
    Check(!guard::CheckedHelperRow(list),"a named move without its attacker takes the nullable row branch");
    Store(params+0x4a40,Id{});Store(params,Id{});
    Check(!guard::CheckedHelperRow(list),"a search without a parent takes the nullable row branch");
    auto retired=target.Target();++retired.generation;
    Store(list+0x140,retired);
    Check(!retailResolve(list) && !guard::CheckedHelperRow(list) && guard::AttackerGone(list),"an attacker that no longer exists counts as missing");
    Store(params,Id{1});Store(params+0x4a40,Id{1});Store(list+0x140,target.Target());
    Check(guard::CheckedHelperRow(list)==list && retailResolve(list)==target.address && !guard::AttackerGone(list),"live attacker stays available");
    std::uint8_t flags{};
    Check(g::mem::Read(target.address+0x0c,flags),"fixture lifecycle flags");
    Store(target.address+0x0c,static_cast<std::uint8_t>(flags|1));
    Check(retailResolve(list)==target.address && !g::mem::Resolve(target.Target()) && guard::CheckedHelperRow(list)==list && !guard::AttackerGone(list),
          "an attacker that is being removed stays, as in stock");
    Store(target.address+0x0c,flags);
    Check(g::emptyPairedContinuationAttackers.load()==before+1 && g::missingSearchAttackers.load()==missing+3,"each missing attacker counted once");
    std::puts("PASS r390 empty prepared attacker takes the stock missing-row branch in a paired continuation");
}
// A script starts a named move with the partner copy as attacker, and stock
// preparation empties that attacker (crash at +0xe41c37 in v0.9.1).
struct ScriptCase {
    Id list{};Handle after{};
    unsigned prepares{},finds{};
    std::uint8_t answer{};
    bool emptied{};
};
inline ScriptCase* script{};
inline void __fastcall ScriptPrepare(void* list,std::uint32_t mode){
    Check(reinterpret_cast<Id>(list)==script->list&&mode==9,"stock prepares the script's own list and mode");
    ++script->prepares;Store(script->list+0x140,script->after);Store(script->list+0x1266,std::uint8_t{1});
}
inline std::uint8_t __fastcall ScriptFind(void* params,void*){
    ++script->finds;
    Check(reinterpret_cast<Id>(params)+0x40==script->list,"stock search receives the script's parameters");
    if(script->emptied)Store(script->list+0x140,Handle{});
    return script->answer;
}
inline void CheckScriptStart(){
    f::Body partner{HelperId,33373},enemy{EnemyId,42539};
    const auto lost=[&](Handle attacker,Handle after,bool prepared,bool isPartner,unsigned prepares){
        alignas(16) std::array<std::byte,0x4b00> block{};
        const Id params=reinterpret_cast<Id>(block.data()),list=params+0x40;
        ScriptCase c{list,after};script=&c;
        Store(params+0x4a00,1u);Store(params+0x4a58,9u);Store(params+0x4a40,Id{1});
        Store(list+0x1260,std::uint8_t{1});Store(list+0x1266,static_cast<std::uint8_t>(prepared));Store(list+0x140,attacker);
        const bool result=guard::parts::PreparationLosesPartner(params,guard::stockAttackerRow,
            [&](Id actor){return isPartner&&actor==partner.address;},&ScriptPrepare);
        Check(c.prepares==prepares,"only an unprepared partner attacker is prepared early");
        script=nullptr;return result;
    };
    Check(lost(partner.Target(),{},false,true,1),"an emptied partner attacker is reported");
    auto retired=partner.Target();++retired.generation;
    Check(lost(partner.Target(),retired,false,true,1),"a retired partner attacker is reported");
    Check(!lost(partner.Target(),partner.Target(),false,true,1),"a kept partner attacker continues");
    Check(!lost(partner.Target(),{},true,true,0),"a prepared row is left to stock");
    Check(!lost(enemy.Target(),{},false,true,0)&&!lost(partner.Target(),{},false,false,0),"other attackers are left to stock");

    alignas(16) std::array<std::byte,0x4b00> block{};
    const Id params=reinterpret_cast<Id>(block.data()),list=params+0x40;
    Store(params+0x4a00,1u);Store(params+0x4a58,9u);Store(params+0x4a40,Id{1});Store(list+0x1260,std::uint8_t{1});
    Store(list+0x1266,std::uint8_t{1});Store(list+0x140,enemy.Target());
    ScriptCase c{list};script=&c;
    const auto dropped=g::attackerlessMovesDropped.load();
    const auto start=[&](std::uint8_t answer){c.answer=answer;return guard::GuardSearch(block.data(),nullptr,&ScriptFind);};
    Check(!start(0)&&start(1)==1&&c.finds==2&&g::attackerlessMovesDropped.load()==dropped,"stock's answer is kept with a live attacker");
    c.emptied=true;
    Check(!start(1)&&c.finds==3&&g::attackerlessMovesDropped.load()==dropped+1,"a move chosen after the attacker left is dropped");
    c.emptied=false;
    // The player's crash file: one finished row without an actor, a dodge, no running action.
    Store(params+0x4a40,g::Symbol("player-evades"));Store(params+0x4a58,UINT32_MAX);Store(list+0x140,Handle{});
    const auto declined=g::emptySearchesDeclined.load();
    Check(!start(1)&&c.finds==3&&g::emptySearchesDeclined.load()==declined+1,"a dodge without its character never enters the search");
    Store(list+0x140,enemy.Target());
    Check(start(1)==1&&c.finds==4,"the same dodge with its character runs");
    Store(list+0x140,Handle{});Store(params,Id{1});Store(params+0x4a40,Id{});
    Check(start(1)==1&&c.finds==5&&g::emptySearchesDeclined.load()==declined+1,"a follow-up of a running action keeps its own handling");
    script=nullptr;
    std::puts("PASS r834 a script move without its attacker is declined instead of read");
}
inline void Controls(const g::Attempt& tap,g::Family family,const std::array<unsigned,3>& gens){
    for(auto test:{Case::Fit,Case::Decline,Case::EmptyEnemy,Case::StaleHelper,Case::BadInput,Case::Corrected,
                   Case::Ready,Case::NoRefresh,Case::OtherCursor,Case::LateEmpty,Case::Repeated,Case::NullResult,Case::ResolverClears,
                   Case::ResolverReturnsOld,Case::RetiredHelper,Case::RetiredInResolver,Case::WrongResolver,Case::MissingRow,
                   Case::ChangedEntry,Case::RestoredFit,Case::RetiredAfterFirstUse,Case::GetterPlayer,Case::GetterCharacter,Case::GetterNet}){
        const auto r=Search(tap,family,test,{HelperId,VictimId,EnemyId},gens);
        const bool early=test==Case::EmptyEnemy||test==Case::RetiredHelper||test==Case::RetiredInResolver||
                         test==Case::MissingRow||test==Case::ChangedEntry;
        const bool restore=test==Case::StaleHelper||test==Case::BadInput||test==Case::LateEmpty||test==Case::Repeated||
                           test==Case::NullResult||test==Case::ResolverClears||test==Case::ResolverReturnsOld||
                           test==Case::WrongResolver||test==Case::RestoredFit;
        const bool fit=test==Case::Fit||test==Case::Corrected||test==Case::RestoredFit;
        Check(r.calls.finds==1&&r.calls.preparations==(test==Case::NoRefresh?0u:test==Case::Repeated||test==Case::OtherCursor?2u:1u),
              "stock schedules preparation, plus one early pass for a partner script that is no rescue");
        Check(r.calls.normalReturns==1&&r.calls.missingRows==unsigned(early)&&r.calls.safeUses==unsigned(!early)&&
              !r.calls.nullUses&&r.counters.early==unsigned(early)&&r.counters.refused==unsigned(early),"all three paths return normally");
        Check(r.counters.use==unsigned(test!=Case::OtherCursor)&&r.counters.repeat==unsigned(test==Case::Repeated)&&
              r.counters.restored==unsigned(restore)&&r.counters.stock==unsigned(!early&&!restore&&test!=Case::OtherCursor),
              "verified, stock and missing-row routes are mutually exclusive");
        Check(r.selected==fit&&r.calls.fits==unsigned(fit),"restoration preserves the original fit decision");
        if(early)Check(r.witness.preparationRefusal&&std::string_view(r.witness.helperUsePath)=="stock no-match","named no-match");
        if(restore)Check(!r.witness.preparationRefusal&&r.witness.helperRestored&&r.witness.helperUseReason&&
                         std::string_view(r.witness.helperUsePath)=="verified helper","restored only a verified live helper");
        if(test==Case::RetiredInResolver)Check(r.calls.resolverCalls==1&&!r.calls.safeUses,"generation rechecked after the resolver");
        if(test==Case::RetiredHelper)Check(!r.calls.resolverCalls&&!r.calls.safeUses,"no stale actor read for a retired helper");
        if(test==Case::Corrected)Check(!r.witness.before[0].matches&&(*r.witness.atUse)[0].matches,"input mismatch may be repaired by stock");
        if(test==Case::LateEmpty)Check(r.counters.loss==0&&r.counters.empty==1&&std::string_view(r.witness.changeStep)=="after stock preparation","late loss at use");
        if(test==Case::ResolverClears||test==Case::ResolverReturnsOld)
            Check(r.counters.loss==0&&r.counters.empty==1&&(*r.witness.atUse)[0].emptyHandle&&
                  std::string_view(r.witness.changeStep)=="stock helper resolver"&&r.calls.resolverCalls==1,"verify both return shapes once");
        if(test==Case::Repeated)Check(r.counters.loss==1&&r.counters.empty==1&&r.witness.changedPass==2,"loss on a second preparation");
        {
            const bool checked=!early&&test!=Case::OtherCursor,retired=test==Case::RetiredAfterFirstUse;
            const auto& d=r.counters;
            Check(r.calls.secondUses==unsigned(!early)&&d.secondRestored==unsigned(checked&&restore)&&
                  d.secondStock==unsigned(checked&&!restore)&&d.secondUnverified==unsigned(retired),
                  "second use reuses the verified helper and never returns null");
            Check(r.calls.laterUses==unsigned(!early&&!retired)&&r.calls.laterStockNulls==unsigned(retired)&&
                  d.laterRestored==unsigned(checked&&restore)&&d.laterStock==unsigned(checked&&!restore&&!retired)&&
                  d.laterUnverified==unsigned(retired),"later use reuses only a still-verified helper, else stock");
        }
        if(test>=Case::GetterPlayer){
            const unsigned k=static_cast<unsigned>(test)-static_cast<unsigned>(Case::GetterPlayer);
            Check(r.counters.getters==1&&r.counters.nullGetters==unsigned(k==1)&&r.witness.helperGetter==guard::typeNames[k]&&
                  r.witness.getterReturnedHelper==(k!=1),"only the bound helper getter contributes its native return");
        }
    }
}

#ifdef NR_RESCUE_ARCHIVE_COMPARISON
struct ArchivedPress {
    unsigned release{},serial{},coveredBy{};
    g::Grab grab{};
    std::string gate;
    std::array<Id,3> physicalActors{},actors{};
    std::array<unsigned,3> physicalGenerations{},generations{};
    std::array<g::Pose,2> poses{};
    std::vector<Id> entries;
};
inline ArchivedPress ReadPress(const std::string& line){
    std::istringstream in(line);
    ArchivedPress row;
    unsigned wall{},count{};
    auto& g=row.grab;
    in>>row.release>>row.serial>>g.token>>g.victimHost>>wall>>g.target.spawner>>g.target.occurrence>>g.target.host>>g.target.guest
      >>row.gate>>row.coveredBy;
    for(auto& n:row.physicalActors)in>>n;
    for(auto& n:row.physicalGenerations)in>>n;
    g.variant=wall?standalone::grapple_rescue::Variant::Wall:standalone::grapple_rescue::Variant::Open;
    for(auto& n:row.actors)in>>n;
    for(auto& n:row.generations)in>>n;
    for(auto& pose:row.poses){
        for(unsigned i=0;i<3;++i)in>>pose.position[i];
        pose.position[3]=1;
        for(auto& n:pose.rotation)in>>n;
    }
    in>>count;
    Check(count<=3,"bounded recorded stock family count");
    for(unsigned i=0;i<count;++i){Id entry{};in>>entry;row.entries.push_back(entry);}
    Check(bool(in)&&row.serial&&bool(g),"complete archived rescue row");
    return row;
}
// Keep the physical poll's native queue/controller while binding this recording's
// three actor identities and both seat aliases. Owner search builds the other PC's cast.
class PhysicalCast {
    g::Cast previous_;
    std::array<Handle,2> seats_{g::mem::Seat(0),g::mem::Seat(1)};
    const Id table_=g::mem::game+0x41227b0;
public:
    g::Cast cast;
    PhysicalCast(const g::Cast& previous,const ArchivedPress& row):previous_(previous),cast(previous){
        for(unsigned i=0;i<cast.body.size();++i){
            Store(cast.body[i]+0xc0,row.physicalActors[i]);
            Store(cast.body[i]+0x94,row.physicalGenerations[i]);
            cast.actor[i]=standalone::guest_combat::Identify(cast.body[i]);
            if(i<seats_.size()){
                auto seat=seats_[i];seat.generation=row.physicalGenerations[i];
                Store(table_+i*sizeof(Handle),seat);
            }
        }
        Check(cast.Bound(false)&&cast.Ids()==row.physicalActors&&cast.Gens()==row.physicalGenerations,"recorded physical cast bound");
    }
    ~PhysicalCast(){
        for(unsigned i=0;i<cast.body.size();++i){
            Store(cast.body[i]+0xc0,previous_.actor[i].id);
            Store(cast.body[i]+0x94,previous_.actor[i].handle.generation);
        }
        Store(table_,seats_[0]);Store(table_+sizeof(Handle),seats_[1]);
    }
};
inline const char* Occupancy(const g::Cast& cast,const ArchivedPress& row){
    if(row.gate!="other"&&row.gate!="occupied")return nullptr;
    alignas(16) std::array<std::byte,0x1160> action{};
    const auto at=reinterpret_cast<Id>(action.data());
    Store(at+0x1108,cast.actor[0].handle);
    Store(at+0x1108+sizeof(Handle),cast.actor[2].handle);
    const Id move=row.gate=="other"?standalone::r97_melee::FreePlayerSwings.front():row.grab.Stock().sync;
    return g::HelperActionRefusal(cast,standalone::victim_roots::Action{at,move});
}
template<class Poll>
void Archive(Id scope,const g::Cast& cast,Poll poll,unsigned& insertions){
    wchar_t path[MAX_PATH]{};
    Check(GetEnvironmentVariableW(L"NR_RESCUE_ARCHIVE_PRESSES",path,MAX_PATH)>0,"archived rescue input path");
    std::ifstream input(path);
    Check(input.good(),"open archived rescue inputs");
    std::string line;
    unsigned total{};
    while(std::getline(input,line)){
        const auto row=ReadPress(line);++total;
        const PhysicalCast physical(cast,row);
        for(unsigned which=0;which<3;++which){
            const std::array<owner::FindFn,3> adapters{&archived_rescue_base::FindPlayerMove,&archived_rescue_previous::FindPlayerMove,&pd::FindPlayerMove};
            g::ResetInput(scope);g::inputEnabled=true;g::nextPress=row.serial-1;
            g::Candidate offer{scope,GetTickCount64(),row.grab,physical.cast};
            offer.reach=g::MeasureReach(row.poses[0],row.poses[1],&offer.admittedByApproach);
            offer.helperRefusal=Occupancy(physical.cast,row);
            g::offered.store(std::make_shared<const g::Candidate>(offer));
            if(row.coveredBy){
                g::nextPress=row.coveredBy-1;poll(false);poll(true);
                Check(g::choice.deferred&&g::choice.current.press==row.coveredBy,"preceding physical reservation");
                g::nextPress=row.serial-1;
            }
            const auto before=insertions;
            poll(false);poll(true);
            unsigned finds{},safe{},unsafe{},refused{},stock{},restores{},early{},returns{};
            std::string outcome;
            if(row.coveredBy){
                Check(g::choice.current.press==row.coveredBy&&insertions==before,"covered tap joins the original command");
                outcome="covered";
            }else if(!g::choice.deferred){
                Check(insertions==before+1&&offer.Refusal(),"ordinary input passed once");
                outcome=offer.Refusal();
            }else{
                Check(g::choice.current.press==row.serial&&insertions==before,"reserved the recorded physical serial");
                const auto tap=g::choice.current;
                g::OwnerChoice ownerChoice;
                const auto result=ownerChoice.Decide(tap,row.grab,row.gate!="expired",false,[&]{
                    for(const Id entry:row.entries){
                        g::Family family=g::Family::Knife;
                        for(auto candidate:{g::Family::Knife,g::Family::Blade,g::Family::Fists})
                            if(row.grab.Stock(candidate).entry==entry)family=candidate;
                        Check(row.grab.Stock(family).entry==entry,"recorded owner entry belongs to this grab");
                        const auto r=Search(tap,family,row.gate=="crash"?Case::EmptyHelper:Case::Decline,
                                            row.actors,row.generations,adapters[which],which==2);
                        finds+=r.calls.finds;safe+=r.calls.safeUses;unsafe+=r.calls.nullUses;
                        refused+=r.witness.preparationRefusal!=nullptr;
                        stock+=static_cast<unsigned>(r.counters.stock);restores+=static_cast<unsigned>(r.counters.restored);
                        early+=static_cast<unsigned>(r.counters.early);returns+=r.calls.normalReturns;
                        if(which==2&&row.gate=="crash"&&r.counters.restored)outcome="verified helper; fit unrecorded";
                        if(unsafe||refused){outcome=unsafe?"null at historical use":r.witness.preparationRefusal;break;}
                    }
                    return false;
                });
                if(outcome.empty())outcome=row.gate=="expired"?"expired":row.entries.empty()?"reserved; fit unrecorded":"stock declined";
                if((!unsafe&&!row.entries.empty())||row.gate=="expired"){
                    Check(g::choice.Reply(tap,result),"return recorded refusal to helper");poll(false);poll(false);
                    Check(insertions==before+1,"restore one physical command");
                }
            }
            if(row.gate=="crash"){
                Check(which==0?(unsafe==1&&finds==1):which==1?(refused==1&&!finds):(!refused&&finds==1&&safe==1&&!unsafe&&restores==1&&!early&&returns==1),
                      "recorded crash distinguishes the three selector revisions");
            }else{
                Check(!unsafe&&!refused&&safe==row.entries.size(),"all historically attempted entries remain eligible");
                if(row.gate=="facing")Check((outcome=="reserved; fit unrecorded")==offer.admittedByApproach,"measured rear approach");
            }
            if(which==2)std::cout<<"RESCUE-ROUTE\t"<<row.release<<'\t'<<row.serial<<'\t'<<stock<<'\t'<<restores<<'\t'<<early<<'\t'<<returns<<'\n';
            std::cout<<"RESCUE-PRESS\t"<<row.release<<'\t'<<row.serial<<'\t'<<which<<'\t'<<outcome<<'\t'
                     <<finds<<'\t'<<safe<<'\t'<<unsafe<<'\t'<<refused<<'\t'<<(insertions-before)<<'\n';
        }
    }
    Check(total==42,"all physical presses across the three archives");
    std::puts("PASS archived rescue comparison joins 42 physical presses to the r327, previous r328 and revised selectors");
}
#endif

template<class Poll>
void Replay(Id scope,const g::Cast& helperCast,Poll poll,unsigned& insertions){
    wchar_t path[MAX_PATH]{};
    if(!GetEnvironmentVariableW(L"NR_R225_RETAIL",path,MAX_PATH))return;
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    Check(file!=INVALID_HANDLE_VALUE,"archived retail resolver image");
    HANDLE map=CreateFileMappingW(file,nullptr,PAGE_READONLY|SEC_IMAGE,0,0,nullptr);
    Check(map!=nullptr,"archived retail resolver mapping");
    auto view=MapViewOfFile(map,FILE_MAP_READ,0,0,0);Check(view!=nullptr,"retail image view");
    namespace pin=standalone::retail::rescue_search;
    const auto base=reinterpret_cast<Id>(view);
    // Validate the existing call target against the same pinned offline fixture.
    std::uint8_t opcode{};std::int32_t disp{};
    Check(g::mem::Read(base+pin::HelperUseCall,opcode)&&opcode==0xe8&&g::mem::Read(base+pin::HelperUseCall+1,disp)&&
          pin::HelperUseCall+5+disp==pin::ResolveRow,"final actor resolver in the supported image");
    retailResolve=reinterpret_cast<guard::Resolve>(base+pin::ResolveRow);
    namespace snapshot=standalone::r25_defender_snapshot;
    const auto oldPrepare=std::exchange(owner::originalPrepare,&Prepare);
    const auto oldObserver=std::exchange(owner::observePreparation,&guard::Preparation);
    const auto oldCopy=std::exchange(snapshot::originalCopy,&Copy);
    const auto oldBefore=std::exchange(snapshot::observeCopyInput,&guard::BeforeCopy);
    const auto oldAfter=std::exchange(snapshot::observeCopy,&pd::Copied);
    CheckRegistration();
    const auto oldLookup=std::exchange(guard::stockAttackerRow,reinterpret_cast<guard::Resolve>(base+pin::AttackerRow));
    const auto oldResolve=std::exchange(guard::stockResolve,&Resolve);
    CheckEmptyContinuation();
    CheckScriptStart();
    const auto oldGetters=guard::stockGetters;guard::stockGetters.fill(&Getter);
    const auto oldMask=std::exchange(guard::getterMask,7u);
    const auto oldFind=std::exchange(pd::originalPlayerFind,&Find);
    const auto oldEvaluate=std::exchange(g::evaluate,&FitPass);
    const auto previousSerial=g::nextPress;
    nr_enemy::Signer auth{ej::Digest{}};
    const auto sign=[&](g::Bytes b){return auth.Mac(b);};
    const auto verify=[&](g::Bytes b,g::Bytes tag){auto mac=auth.Mac(b);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
    for(bool host:{false,true})for(bool joel:{false,true})for(auto variant:{g::Variant::Open,g::Variant::Wall}){
        g::ResetInput(scope);g::inputEnabled=true;g::nextPress=0;
        for(unsigned lane=0;lane<4;++lane)g::channel.Clear(scope,lane);
        const auto family=joel?g::Family::Fists:g::Family::Knife;
        constexpr Id ellieLook=0x1b8811323cbfdd13ULL,joelLook=0x75dbb2fe9cc07dfeULL;
        rescue_clip_residency_tests::Registry helping,grabbed;
        rescue_clip_residency_tests::Warm(helping,joel?joelLook:ellieLook);
        rescue_clip_residency_tests::Warm(grabbed,joel?ellieLook:joelLook);
        const g::Grab grab{{Spawner,EnemyId,EnemyId,0},1,variant,host};
        const bool wall=variant==g::Variant::Wall;
        const auto entry=g::Symbol(joel?(wall?"buddy-m-fists-struggle-save-wall-inf":"buddy-m-fists-struggle-save-open-inf"):
                                      (wall?"buddy-f-knife-struggle-save-wall-inf-wall":"buddy-f-knife-struggle-save-open-inf"));
        Check(grab.Stock(family).entry==entry,"character-specific family and open/wall definition");
        const std::array<unsigned,3> gens=host?std::array{33373u,29256u,42539u}:std::array{47104u,42220u,54864u};
        g::Candidate offer{scope,GetTickCount64(),grab,helperCast};
        auto& h=offer.placement[0].world;auto& e=offer.placement[2].world;
        h.position={-415.203f,14.702f,-166.984f,1};h.rotation={0,-.427956f,0,.9038f};
        e.position={-415.995f,14.702f,-166.382f,1};e.rotation={0,-.131331f,0,.991339f};
        offer.reach=g::MeasureReach(h,e);offer.decision=g::ClipDecision{g::FamilyBit(family)};
        g::offered.store(std::make_shared<const g::Candidate>(offer));
        const auto before=insertions;poll(false);poll(true);
        const auto tap=g::choice.current;
        Check(tap.grab==grab&&tap.press==1&&g::choice.deferred&&insertions==before,"press reserved before the ordinary queue");
        const auto now=GetTickCount64();
        nr_enemy::Link ownerLink{11,22,2,1,now,true,host,true},helper=ownerLink;helper.host=!host;
        g::Channel remote;
        g::channel.SendFrames(helper,scope,now,sign,[&](g::Bytes packet){remote.Receive(packet,ownerLink,scope,now,verify,true,true);});
        const auto received=remote.Latest(scope,1);
        Check(received.id==tap&&received.step==g::Step::Request&&received.decision==offer.decision,"signed owner receives the same character family");
        g::OwnerChoice decision;
        const auto result=decision.Decide(tap,grab,true,false,[&]{
            const auto r=Search(tap,family,Case::EmptyHelper,{HelperId,VictimId,EnemyId},gens);
            const auto& w=r.witness;
            Check(!r.selected&&r.calls.finds==1&&r.calls.safeUses==1&&!r.calls.nullUses&&r.calls.preparations==1&&r.calls.normalReturns==1,"verified helper reached stock once; clean return");
            Check(r.counters.prepare==1&&!r.counters.repeat&&r.counters.loss==1&&r.counters.use==1&&r.counters.empty==1&&
                  !r.counters.refused&&!r.counters.getters&&!r.counters.nullGetters&&r.counters.restored==1&&!r.counters.stock&&!r.counters.early,"isolated crash press status deltas");
            // r339 PC1 crash (status.6612): restored at the first use, then null at the second.
            Check(r.calls.secondUses==1&&r.counters.secondRestored==1&&!r.counters.secondStock&&!r.counters.secondUnverified&&
                  r.calls.laterUses==1&&r.counters.laterRestored==1&&!r.counters.laterUnverified,"r339 crash press: second and later uses get the verified helper");
            Check(w.before[0].matches&&w.before[0].generation==gens[0]&&w.before[1].matches&&w.before[1].generation==gens[2]&&
                  w.prepared&&(*w.prepared)[0].prepared&&(*w.prepared)[0].emptyHandle&&(*w.prepared)[1].matches&&w.atUse&&(*w.atUse)[0].emptyHandle&&
                  w.helperCopy&&w.helperCopy->handleRead&&w.helperCopy->emptyHandle&&w.helperCopy->before.matches&&w.helperCopy->after.emptyHandle&&
                  std::string_view(w.changeStep)=="stock snapshot copy"&&!w.preparationRefusal&&w.helperRestored&&std::string_view(w.helperUseReason)=="empty helper row",
                  "before/copy/after/final readback and independently restored helper");
            if(!host&&joel&&!wall){
                auto event=std::make_unique<g::Journal>();
                event->Note("offline owner search",scope,tap,entry,{}, {},nullptr,w.preparationRefusal,&w);
                std::cout<<"RESCUE-STATUS "<<event->Json()<<'\n';
                const auto& d=r.counters;
                std::cout<<"RESCUE-DELTA "<<d.prepare<<' '<<d.repeat<<' '<<d.loss<<' '<<d.use<<' '<<d.empty
                         <<' '<<d.refused<<' '<<d.getters<<' '<<d.nullGetters<<' '<<d.stock<<' '<<d.restored<<' '<<d.early<<'\n';
            }
            return r.selected;
        });
        Check(result==g::Step::Ordinary&&decision.Decide(tap,grab,true,false,[]{Check(false,"duplicate owner search");return true;})==result,
              "one disposition for a reserved press");
        remote.Publish(scope,now,tap,result,{},false,g::Family::Knife,g::ClipDecision{0,g::Refusal::StockFit});
        g::Channel receiver;
        remote.SendFrames(ownerLink,scope,now,sign,[&](g::Bytes packet){receiver.Receive(packet,helper,scope,now,verify,true,true);});
        const auto reply=receiver.Reply(scope,tap);
        Check(reply.decision&&reply.decision->refusal==g::Refusal::StockFit&&g::choice.Reply(reply.id,reply.step),"controlled stock fit refusal reaches the physical helper");
        poll(false);poll(false);
        Check(insertions==before+1&&!g::choice.deferred,"one restored command on the physical helper");
        for(auto test:{Case::PhysicalAlias,Case::PhysicalChanged}){
            const auto physical=Search(tap,family,test,{VictimId,HelperId,EnemyId},gens);
            Check(physical.witness.correctedHelperInput&&physical.selected==(test==Case::PhysicalAlias)&&
                  physical.calls.fits==unsigned(test==Case::PhysicalAlias),"stock preparation receives the physical helper and refuses a stale copy");
        }
        Controls(tap,family,gens);
        std::cout<<"RESCUE-MATRIX "<<(host?"host":"guest")<<' '<<(joel?"Joel":"Ellie")<<' '<<(wall?"wall":"open")
                 <<" stock=1 unsafe=0 restored=1 validFit=1 verifiedHelper=1 noMatchWhenRetired=1 restoredFit=1\n";
    }
#ifdef NR_RESCUE_ARCHIVE_COMPARISON
    Archive(scope,helperCast,poll,insertions);
#endif
    g::nextPress=previousSerial;g::evaluate=oldEvaluate;pd::originalPlayerFind=oldFind;
    owner::originalPrepare=oldPrepare;owner::observePreparation=oldObserver;
    snapshot::originalCopy=oldCopy;snapshot::observeCopyInput=oldBefore;snapshot::observeCopy=oldAfter;
    guard::stockAttackerRow=oldLookup;guard::stockResolve=oldResolve;guard::stockGetters=oldGetters;guard::getterMask=oldMask;
    retailResolve=nullptr;UnmapViewOfFile(view);CloseHandle(map);CloseHandle(file);
    std::puts("PASS r328 owner rescue restores the verified helper or takes the stock no-match path on either seat");
    std::puts("PASS r340 rescue second and later helper uses reuse the verified helper instead of the emptied row");
    std::puts("PASS rescue helper use guards late and repeated preparation across both seats, characters and grab variants");
    std::puts("PASS final rescue helper row is checked after both null and nonzero resolver returns");
    std::puts("PASS rescue stock helper, verified replacement and missing-row early-out all return normally");
}
}
