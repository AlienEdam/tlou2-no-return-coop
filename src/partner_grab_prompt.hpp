#pragma once
#include "grab.hpp"
#include "player_hit_feedback_native.hpp"
#include "melee_camera.hpp"
#include "melee_blend_guard.hpp"
#include "tw_player_dodge_root.hpp"
#include "struggle_release.hpp"

namespace standalone::partner_grab_prompt {
namespace mem=native_join::native;
namespace vr=victim_roots;
using vr::Id;
using Pin=encounter_start_pin::Target;
inline constexpr std::array Pins{
    Pin{"standing struggle event eligibility",0xef8fe0,0x40,0xf10a55bb35423e41ULL},
    Pin{"stock tick gates each event before dispatch",0xee10d9,0x38,0x11b78af35df10cd7ULL},
    Pin{"definition event array count and stride",0xef907c,0x40,0xfe43a444bc111946ULL},
    Pin{"mash begins on the action defender",0xee15dc,0x50,0x13e89ed0a8bbc167ULL},
    Pin{"mash registration accepts named input",0xee1652,0x5d,0x8706a232056f3080ULL},
    Pin{"script eligibility reads action participants",0xef9809,0x43,0xfafa5e9678e53ad1ULL},
    Pin{"stock mash transition reads callback result",0xef994a,0x2c,0x1fefbcc7bc9c6b6bULL},
    Pin{"removal supplies both actor names and instance",0xed923a,0xa1,0x7b0ab98eda4ab27bULL},
    Pin{"removal obtains the authored callback",0xed91f4,0x21,0x77131de5c49ea32fULL},
    Pin{"removed struggle resets the current player",0xca4de0,0x50,0xe0e198f147f25d2dULL},
    Pin{"stock networking active predicate",0x9ba9f0,0x12,0xb5f9a8e303f77307ULL}
};
inline constexpr Id InfectedModule=0x5335a774901ffd43ULL,GrabType=r28_grab::GrabType,Mash=0x60393826c2169478ULL;
struct Layout {Id move;unsigned count,begin,hud,escape;};
inline constexpr std::array Layouts{
    Layout{0x5338de5a78a316a6ULL,85,5,20,63}, // standing
    Layout{0x76883cbce76ce9dbULL,73,2,17,59}, // wall
    Layout{0x8925be554133dbf7ULL,62,2,17,48}  // low cover
};
enum class Event {Other,Hud,Sound,Input,Escape};
inline Event Which(const Layout& l,unsigned i,std::uint8_t kind){
    if(kind==0x3c&&i==l.hud)return Event::Hud;
    if(kind==0x3c&&i+2==l.hud)return Event::Sound;
    if(kind==0x6d&&(i==l.escape||i==l.escape+1))return Event::Escape;
    if((kind==0x5f&&i==l.begin)||(kind==0x60&&(i==l.begin+1||i==l.begin+3))||
       (kind==0x61&&(i==l.begin+2||i==l.begin+4))||(kind==0x62&&i==l.begin+7))return Event::Input;
    return Event::Other;
}
struct Grab {
    const Layout* layout{};
    std::uintptr_t action{},definition{},rows{};
    unsigned generation{};
};
inline bool ReadGrab(std::uintptr_t action,Grab& grab,Id* observedName=nullptr){
    std::uintptr_t def{},list{},info{},hud{},constants{};Id name{},module{},type{},command{},hudMove{},hudCommand{};
    if(!action||!mem::Read(action+0xe90,def)||!def||!mem::Read(def,name))return false;
    if(observedName)*observedName=name;
    const auto it=std::find_if(Layouts.begin(),Layouts.end(),[&](const Layout& l){return l.move==name;});
    if(it==Layouts.end())return false;
    const auto current=vr::AcceptedAction(action,name);
    if(!current.generation||tw_player_dodge_root::CurrentDefinition(current)!=def||
       !mem::Read(def+8,module)||module!=InfectedModule||!mem::Read(def+0x10,type)||type!=GrabType||
       !mem::Read(def+0x188,info)||!info||!mem::Read(info,command)||command!=Mash||
       !mem::Read(def+0xb0,list)||!list)return false;
    std::uint32_t count{};std::uintptr_t rows{};
    if(!mem::Read(list,count)||count!=it->count||!mem::Read(list+8,rows)||!rows||
       rows>UINTPTR_MAX-count*0x38||!mem::Read(rows+it->hud*0x38,hud)||!hud||
       !mem::Read(hud+8,constants)||!constants||!mem::Read(constants+5*8,hudMove)||hudMove!=name||
       !mem::Read(constants+6*8,hudCommand)||hudCommand!=Mash)return false;
    grab={&*it,action,def,rows,current.generation};
    return true;
}
struct Victim {std::uintptr_t physical{},partner{};Id attackerId{},defenderId{};};
inline bool CopiedVictim(const Grab& g,Victim& v){
    std::array<mem::Handle,4> roles{},again{};
    if(!mem::Read(g.action+0x1108,roles)||!vr::NoActor(roles[2])||!vr::NoActor(roles[3]))return false;
    const auto physical=mem::Player(0),partner=mem::Resolve(roles[1]),attacker=mem::Resolve(roles[0]);
    if(!physical||!attacker||attacker==physical||attacker==partner||!r26_melee_camera::IsRemoteRequester(partner))return false;
    const auto enemy=guest_combat::Identify(attacker),victim=guest_combat::Identify(partner);
    unsigned generation{};std::uintptr_t currentDef{};
    if(!enemy.id||!victim.id||enemy.id==victim.id||!enemy.Matches(attacker)||!victim.Matches(partner)||
       !mem::Read(g.action+0x94,generation)||generation!=g.generation||
       !mem::Read(g.action+0xe90,currentDef)||currentDef!=g.definition||!mem::Read(g.action+0x1108,again)||
       roles!=again||mem::Resolve(roles[0])!=attacker||mem::Resolve(roles[1])!=partner||
       mem::Player(0)!=physical||mem::Player(1)!=partner)return false;
    v={physical,partner,enemy.id,victim.id};return true;
}
// Every struggle that shows the mash icon passes the same command to the icon
// call, whatever the enemy or move is. The listed layouts cover runners only.
inline bool MashIcon(std::uintptr_t entry){
    std::uintptr_t call{},constants{};
    if(!entry||!mem::Read(entry,call)||!call||!mem::Read(call+8,constants)||!constants)return false;
    Id command{};
    return mem::Read(constants+6*8,command)&&command==Mash;
}
// The icon is the partner's when their copy is the held one and this PC's
// player takes no part in the action.
inline bool PartnerMashIcon(std::uintptr_t action,std::uintptr_t entry){
    if(!action||!MashIcon(entry))return false;
    Grab g{};g.action=action;Victim v{};Id name{};
    if(!mem::Read(action+0xe90,g.definition)||!g.definition||!mem::Read(g.definition,name)||!name)return false;
    const auto current=vr::AcceptedAction(action,name);
    if(!current.generation||tw_player_dodge_root::CurrentDefinition(current)!=g.definition)return false;
    g.generation=current.generation;return CopiedVictim(g,v);
}
using Eligible=bool(__fastcall*)(std::uintptr_t,int,std::uintptr_t,float);
inline Eligible stockEligible{};
inline std::atomic<Id> hiddenHud{},hiddenOtherHud{},hiddenSound{},ignoredInput{},ignoredEscape{},protectedReset{};
inline bool EligibilityImplementation(std::uintptr_t action,int index,std::uintptr_t entry,float frame){
    const auto error=GetLastError();
    const auto stock=[&]{SetLastError(error);return stockEligible(action,index,entry,frame);};
    if(!entry||!player_feedback::Active())return stock();
    std::uint8_t kind{};
    if(!mem::Read(entry+0x10,kind)||(kind!=0x3c&&kind!=0x6d&&(kind<0x5f||kind>0x62)))return stock();
    Grab g{};
    if(!ReadGrab(action,g)){
        if(kind!=0x3c||!PartnerMashIcon(action,entry))return stock();
        ++hiddenOtherHud;SetLastError(error);return false;
    }
    if(entry<g.rows||entry>=g.rows+g.layout->count*0x38||(entry-g.rows)%0x38)return stock();
    const auto event=Which(*g.layout,static_cast<unsigned>((entry-g.rows)/0x38),kind);
    Victim victim{};
    if(event==Event::Other||!CopiedVictim(g,victim))return stock();
    if(event==Event::Escape){
        // These two rows select the engine's network-player result when its network is active.
        std::uint8_t nativeNetwork{};
        if(!mem::Read(mem::game+0x4082fbb,nativeNetwork)||nativeNetwork)return stock();
        ++ignoredEscape;
    }else if(event==Event::Hud)++hiddenHud;
    else if(event==Event::Sound)++hiddenSound;
    else ++ignoredInput;
    SetLastError(error);return false;
}
inline bool __fastcall Eligibility(std::uintptr_t action,int index,std::uintptr_t entry,float frame){
    namespace mt=::standalone::melee_trace;
    mt::Call edge(mt::Eligible,action,static_cast<mt::U>(index),entry,mt::Bits(frame),_ReturnAddress(),-1);
    const auto result=deadly_bite::Eligible(action,entry,reinterpret_cast<Id>(_ReturnAddress()),
        [&]{return EligibilityImplementation(action,index,entry,frame);});
    if(reinterpret_cast<Id>(_ReturnAddress())==mem::game+0xee10f0)
        grapple_rescue::successors::Eligible(action,entry,result);
    return edge.Result(result);
}

// The first instruction call in the character-removed script resets the current player's
// mash. Keep the rest of its actor-specific cleanup and the partner's own native reset.
using Script=Id*(__fastcall*)(Id*,std::uintptr_t,unsigned,const Id*);
using CurrentPlayer=std::uintptr_t(__fastcall*)();
inline Script stockRemoval{};inline CurrentPlayer stockCurrent{};
// Record only the shipped save setter and character-removal programs. They
// share code across move definitions, so retain the actual action identity.
struct SaveCallback {
    Id began{},ended{},action{},move{},removed{},helper{},infected{};
    unsigned generation{};bool setter{};
};
inline std::mutex saveLock;
inline std::array<SaveCallback,16> saveCallbacks{};
inline Id saveCount{};
inline std::atomic<unsigned> missedSaveEdges{};
struct SaveCursor {
    Id first{},accepted{};
    unsigned missed{};
    bool captured{};
};
inline SaveCursor BeforeSave(){
    std::unique_lock lock(saveLock,std::try_to_lock);
    return lock?SaveCursor{saveCount,0,missedSaveEdges.load(),true}:SaveCursor{};
}
inline bool EntryCallbackActive(const SaveCursor& cursor,const std::array<SaveCallback,16>& rows,
        Id count,unsigned missed,Id move,Id helper,Id infected,unsigned currentGeneration=0){
    if(!cursor.captured||!cursor.accepted||!move||!helper||!infected||missed!=cursor.missed||
       count<cursor.first||count-cursor.first>rows.size())return false;
    unsigned generation{};
    for(Id i=cursor.first;i<count;++i){
        const auto& row=rows[i%rows.size()];
        const bool sameRoles=row.move==move&&row.helper==helper&&row.infected==infected;
        if(row.setter&&row.action==cursor.accepted){
            if(generation||!sameRoles||!row.ended||!row.generation)return false;
            generation=row.generation;
        }else if(generation&&(row.action==cursor.accepted||
                 (sameRoles&&(row.setter||row.generation==generation)))){
            // Removal may report a relocated instance of the same generated action.
            return false;
        }
    }
    return generation&&(!currentGeneration||generation==currentGeneration);
}
inline bool EntryCallbackActive(const SaveCursor& cursor,Id move,Id helper,Id infected,unsigned currentGeneration){
    std::unique_lock lock(saveLock,std::try_to_lock);
    return lock&&EntryCallbackActive(cursor,saveCallbacks,saveCount,missedSaveEdges.load(),move,helper,infected,currentGeneration);
}
// The controller snapshot can lapse while stock still owns the generated intro.
inline bool CommittedIntroActive(const SaveCursor& cursor,const grapple_rescue::Attempt& attempt,
        const grapple_rescue::Cast& cast,grapple_rescue::Family family,bool localVictim,Id scope,Id now){
    const auto committed=grapple_rescue::nativeSync.load();
    if(!committed||!committed->entryGeneration||committed->scope!=scope||now>committed->through||
       committed->id!=attempt||committed->family!=family||committed->cast!=cast||!cast.Bound(localVictim))return false;
    return EntryCallbackActive(cursor,committed->Entry(),cast.actor[0].id,
        cast.actor[2].id,committed->entryGeneration)&&grapple_rescue::nativeSync.load()==committed;
}
inline bool FinishedSave(const SaveCursor& cursor,const std::array<SaveCallback,16>& rows,Id count,
                         unsigned missed,Id move,Id helper,Id infected){
    if(!cursor.captured||!cursor.accepted||missed!=cursor.missed||count<cursor.first||count-cursor.first>rows.size())return false;
    unsigned generation{};
    for(Id i=cursor.first;i<count;++i){
        const auto& r=rows[i%rows.size()];
        if(r.move!=move||r.helper!=helper||r.infected!=infected||!r.ended||!r.generation)continue;
        if(r.setter){
            if(generation)return false;
            if(r.action==cursor.accepted)generation=r.generation;
        }else if(generation==r.generation&&r.removed==helper)return true;
    }
    return false;
}
inline bool FinishedSave(const SaveCursor& cursor,Id move,Id helper,Id infected){
    std::unique_lock guard(saveLock,std::try_to_lock);
    return guard&&FinishedSave(cursor,saveCallbacks,saveCount,missedSaveEdges.load(),move,helper,infected);
}
inline Id* TraceSaveCallback(Id* out,Id function,unsigned count,const Id* args,Script stock){
    const bool setter=count==12;
    SaveCallback row{};Id sequence{};
    {
        melee_trace::ErrorState preserve;
        assault_director::script::Lambda fn{};
        const unsigned words=setter?21:38,pool=setter?3:5;
        std::array<unsigned char,8*(38+5)> program{};
        if((setter||count==7)&&args&&mem::Read(function,fn)&&fn.count==words&&fn.kind==assault_director::Sid("function")&&
           fn.marker==0xdeadbeef1337f00dULL&&fn.size==12+4*(words+pool)&&fn.symbols==fn.code+8*words&&
           mem::ReadBytes(fn.code,program.data(),8ull*(words+pool))){
            Id hash=14695981039346656037ULL;
            for(unsigned i=0;i<8*(words+pool);++i)hash=(hash^program[i])*1099511628211ULL;
            if(hash==(setter?0xdd0e9e89aee9d211ULL:0x0dea4a352ad14a41ULL)){
                row.setter=setter;
                std::array<Id,12> a{};
                if(mem::ReadBytes(reinterpret_cast<Id>(args),a.data(),count*sizeof(Id))){
                    row.action=a[setter?10:6];
                    if(!setter){row.removed=a[0];row.helper=a[1];row.infected=a[2];}
                    Id def{};
                    if(row.action&&mem::Read(row.action+0xe90,def)&&def)mem::Read(def,row.move);
                    if(row.action)mem::Read(row.action+0x94,row.generation);
                    std::array<mem::Handle,2> roles{};
                    if(setter&&row.action&&mem::Read(row.action+0x1108,roles)){
                        if(const auto h=mem::Resolve(roles[0]))mem::Read(h+0xc0,row.helper);
                        if(const auto e=mem::Resolve(roles[1]))mem::Read(e+0xc0,row.infected);
                    }
                }
                namespace successor=grapple_rescue::successors;
                const auto serial=successor::records.Stock(enemies::scopeVersion.load(),row.action,row.generation,row.move,row.helper,row.infected);
                if(!setter&&row.helper&&row.removed==row.helper)successor::records.End(serial,GetTickCount64());
                std::unique_lock lock(saveLock,std::try_to_lock);
                if(lock){
                    row.began=melee_trace::Now();sequence=++saveCount;saveCallbacks[(sequence-1)%saveCallbacks.size()]=row;
                }else ++missedSaveEdges;
            }
        }
    }
    if(!setter&&row.action)history_log::Keep(history_log::Bite,"removal callback",
        "sequence programTag actionTag allocation move removed attacker victim victimRemoved",
        {sequence,obs::Tag(function),obs::Tag(row.action),row.generation,row.move,row.removed,row.helper,row.infected,
         row.removed&&row.removed==row.infected});
    const auto retry=grapple_rescue::successors::RemovingRow(row.action,row.helper,row.removed);
    auto* result=stock(out,function,count,args);
    if(!setter&&row.generation)
        grapple_rescue::successors::CloseIntro(enemies::scopeVersion.load(),row.move,row.generation,row.helper,row.infected,row.removed,retry);
    if(sequence){
        melee_trace::ErrorState preserve;const Id end=melee_trace::Now();
        std::unique_lock lock(saveLock,std::try_to_lock);
        if(!lock)++missedSaveEdges;
        else if(saveCount-sequence<saveCallbacks.size())saveCallbacks[(sequence-1)%saveCallbacks.size()].ended=end;
    }
    return result;
}
inline Id* __fastcall SaveEvent(Id* out,Id function,unsigned count,const Id* args){
    auto* result=TraceSaveCallback(out,function,count,args,stockRemoval);
    if(count==12&&out&&result==out){
        melee_trace::ErrorState preserve;
        const auto before=*out;
        grapple_rescue::BindVictimSymbol(*out,function,args,enemies::scopeVersion.load());
        namespace successor=grapple_rescue::successors;
        if(const auto* d=successor::victimDispatch.Any()?successor::victimDispatch.Current():nullptr;
           d&&d->source.program==function){
            std::array<Id,2> source{};
            if(args&&mem::ReadBytes(reinterpret_cast<Id>(args+10),source.data(),sizeof(source))&&
               source[0]==d->action&&source[1]==d->row){
                if(before==grapple_rescue::Symbol("player")&&d->owner&&d->source.move&&*out==d->owner->cast.actor[1].id)
                    d->savedName=*out;
                successor::records.Update(d->event,[&](successor::Row& r){
                    r.actorNameBefore=before;r.actorNameAfter=*out;
                });
            }
        }
    }
    return result;
}
struct Removal {Grab grab{};Victim victim{};mutable bool awaitingReset{true};};
inline r21_enemy_evaluation::FiberValues<Removal> removal;
struct Call {Id* out;std::uintptr_t fn;unsigned count;const Id* args;Id* result;};
inline void __fastcall Invoke(void* raw){
    auto& c=*static_cast<Call*>(raw);c.result=TraceSaveCallback(c.out,c.fn,c.count,c.args,stockRemoval);
}
// The enemy leaves the struggle first because it died, not because the player got free.
inline bool KilledHolder(Id action,Id move,const Id* args){
    std::array<mem::Handle,2> roles{};
    if(!struggle_release::Struggle(move)||args[0]!=args[1]||!mem::Read(action+0x1108,roles))return false;
    const auto physical=mem::Player(0);
    if(!physical||mem::Resolve(roles[1])!=physical||guest_combat::Identify(physical).id!=args[2])return false;
    const auto body=mem::Resolve(roles[0]);
    const auto enemy=guest_combat::Identify(body);
    if(!body||enemy.id!=args[1])return false;
    std::uintptr_t component{};float hp{};
    return guest_combat::ReadHealth(mem::game,enemy,body,0,component,hp,nullptr,true)&&hp<=0;
}
inline Id* RemovedImplementation(Id* out,std::uintptr_t fn,unsigned count,const Id* args){
    const auto error=GetLastError();Removal scope{};const Removal* active=nullptr;
    Id allocation{},move{};
    if(args&&count==7&&player_feedback::Active()&&ReadGrab(allocation=args[6],scope.grab,&move)){
        std::uintptr_t expected{};
        if(mem::Read(scope.grab.definition+0x98,expected)&&fn&&fn==expected&&CopiedVictim(scope.grab,scope.victim)&&
           args[1]==scope.victim.attackerId&&args[2]==scope.victim.defenderId&&
           (args[0]==args[1]||args[0]==args[2]))active=&scope;
    }
    if(active)melee_trace::Mark(melee_trace::Remove);
    if(move&&KilledHolder(allocation,move,args)){
        const auto now=GetTickCount64();
        struggle_release::guard.Arm(mem::Player(0),now);
        history_log::Keep(history_log::Bite,"holder killed in struggle","move attacker now",{move,args[1],now});
    }
    const auto serial=history_log::Next();
    history_log::Keep(history_log::Bite,"removal enter","serial actionTag move programTag count",
        {serial,obs::Tag(allocation),move,obs::Tag(fn),count});
    Call call{out,fn,count,args,nullptr};SetLastError(error);removal.Within(active,&Invoke,&call);
    history_log::Keep(history_log::Bite,"removal return","serial actionTag move resultBuffer",
        {serial,obs::Tag(allocation),move,call.result==out});
    return call.result;
}
inline Id* __fastcall Removed(Id* out,std::uintptr_t fn,unsigned count,const Id* args){
    namespace mt=::standalone::melee_trace;
    history_log::Batch removalBatch;
    mt::Call edge(mt::Removal,mt::Word(out),fn,count,mt::Word(args),_ReturnAddress(),mt::Active(mt::Removal)?((args&&count==7?mt::Subject(args[6]):-1)):-1);
    if(grab_record::journal.mask.load()&&args&&count==7){
        mt::ErrorState keep;std::array<Id,7> a{};
        if(mem::Read(mt::Word(args),a)&&a[0]&&(a[0]==a[1]||a[0]==a[2])){
            history_log::Keep(history_log::Bite,"removal arguments","actionTag removed attacker victim role programTag",
                {obs::Tag(a[6]),a[0],a[1],a[2],a[0]==a[2],obs::Tag(fn)});
            grab_record::Controller(a[6],0,"stock participant removal",a[3],0,a[0]);
        }
    }
    const auto result=RemovedImplementation(out,fn,count,args);
    return edge.Result(result);
}
inline std::uintptr_t ResetPlayerImplementation(){
    const auto player=stockCurrent();const auto error=GetLastError();
    const auto* scope=removal.Any()?removal.Current():nullptr;
    bool skip=false;
    if(scope&&scope->awaitingReset){
        scope->awaitingReset=false;
        Victim now{};
        skip=player&&player==scope->victim.physical&&CopiedVictim(scope->grab,now)&&
             now.physical==player&&now.partner==scope->victim.partner&&now.attackerId==scope->victim.attackerId;
    }
    if(skip)++protectedReset;
    SetLastError(error);return skip?0:player;
}
inline std::uintptr_t __fastcall ResetPlayer(){
    namespace mt=::standalone::melee_trace;
    mt::Call edge(mt::ResetPlayer,0,0,0,0,_ReturnAddress(),-1);
    const auto result=ResetPlayerImplementation();
    return edge.Result(result);
}
inline bool Prepare(std::uintptr_t base){
    for(const auto& pin:Pins)if(!enemies::Matches(base,pin))return false;
    for(const auto& pin:melee_strike_guard::Pins)if(!enemies::Matches(base,pin))return false;
    if(!deadly_bite::Prepare(base)||!retail::melee_blend::Verify(base)||!removal.Prepare())return false;
    const auto at=[base](auto rva){return reinterpret_cast<void*>(base+rva);};
    stockRemoval=reinterpret_cast<Script>(at(0x1355de0));stockCurrent=reinterpret_cast<CurrentPlayer>(at(0xdabea0));
    namespace event=retail::rescue_save_event;
    if(!pin_match::Matches(base,event::Arguments)||!pin_match::Matches(base,event::VictimLookup)||
       !grapple_rescue::successors::Prepare(base))return false;
    melee_strike_guard::stockScript=stockRemoval;
    melee_blend_guard::stockScript=stockRemoval;
    return MH_CreateCallHook(at(event::Call),at(event::Interpreter),reinterpret_cast<void*>(&SaveEvent))==MH_OK&&
           MH_CreateCallHook(at(retail::melee_blend::Call),at(retail::melee_blend::Script),reinterpret_cast<void*>(&melee_blend_guard::Blend))==MH_OK&&
           MH_CreateCallHook(at(0xef9965),at(0x1355de0),reinterpret_cast<void*>(&melee_strike_guard::Eligible))==MH_OK&&
           MH_CreateHook(at(Pins[0].rva),reinterpret_cast<void*>(&Eligibility),reinterpret_cast<void**>(&stockEligible))==MH_OK&&
           MH_CreateCallHook(at(0xed92d6),at(0x1355de0),reinterpret_cast<void*>(&Removed))==MH_OK&&
           MH_CreateCallHook(at(0xca4de9),at(0xdabea0),reinterpret_cast<void*>(&ResetPlayer))==MH_OK;
}
inline std::string Stats(){
    std::ostringstream out;out<<"{\"holderKilledReleases\":"<<struggle_release::guard.armed.load()<<",\"releasePressesIgnored\":"<<struggle_release::guard.ignored.load()
        <<",\"otherHudSkipped\":"<<hiddenOtherHud<<",\"hudSkipped\":"<<hiddenHud<<",\"mashCueSkipped\":"<<hiddenSound
        <<",\"inputEventsSkipped\":"<<ignoredInput<<",\"localEscapeChecksSkipped\":"<<ignoredEscape
        <<",\"physicalResetsPrevented\":"<<protectedReset<<",\"missedSaveCallbackEdges\":"<<missedSaveEdges.load()<<",\"saveFactCallbacks\":[";
    std::array<SaveCallback,16> rows;Id count{};
    {std::lock_guard lock(saveLock);rows=saveCallbacks;count=saveCount;}
    const auto first=count>rows.size()?count-rows.size():0;
    for(Id i=first;i<count;++i){
        const auto& r=rows[i%rows.size()];if(i!=first)out<<',';
        out<<"{\"callback\":\""<<(r.setter?"set":"character removed")<<"\",\"beginQpc\":"<<r.began
           <<",\"endQpc\":"<<r.ended<<",\"instance\":"<<r.action<<",\"generation\":"<<r.generation
           <<",\"move\":"<<r.move<<",\"removed\":"<<r.removed<<",\"helper\":"<<r.helper<<",\"infected\":"<<r.infected<<'}';
    }
    out<<"]}";return out.str();
}
}
