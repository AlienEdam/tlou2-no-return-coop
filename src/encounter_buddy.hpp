#pragma once
#include "assault_director_script.hpp"
#include "encounter_card.hpp"

namespace standalone::encounter_buddy {
namespace vm=assault_director::script;
namespace mem=native_join::native;
using encounter_start::Sid;
using Id=std::uint64_t;

inline constexpr Id Ready=Sid("ready-for-buddy"), Buddy=Sid("ss-buddy-manager"), Defense=Sid("ss-prep-defense-manager");
inline constexpr Id Holdout=Sid("t2r-defense");
inline constexpr Id EncounterNodes[]{Sid("t2r-assault"),Sid("t2r-survival"),Sid("t2r-siege"),Holdout,Sid("t2r-bosses")};
inline constexpr unsigned NoBuddyArgument=0x4e42;

using Edit=vm::spawn_action::Edit;
struct Action {
    unsigned header, code, count, words;
    Id hash;
    unsigned slots[2];
    Edit edits[8];
};
// The two zone functions have two state bindings each. The exported helpers
// also have a global definition which the VM resolves by name.
inline constexpr Action HoldoutActions[]{
    // Record the assigned buddy
    {0xac48, 0xe028, 10, 14, 0xc426098dca9a79d5ULL, {0xaa48}, {{0, 0x15, 0x0}}},
    // Wait for the assigned actor
    {0xc560, 0x14378, 15, 20, 0x54743ffee4996425ULL, {0xaa58}, {{0, 0x15, 0x0}}},
    // Raise ally script priority
    {0xc2a0, 0x13fa0, 10, 14, 0x9219d8b35bdb4495ULL, {0xaa68}, {{0, 0x15, 0x0}}},
    // Move ally to the defense marker
    {0xc718, 0x14620, 29, 35, 0x8dba5a120c863799ULL, {0xaa78}, {{0, 0x15, 0x0}}},
    // Save the ally zone
    {0xacf8, 0xe438, 16, 21, 0xcccdc4c6ecdd2311ULL, {0xaa88}, {{0, 0x15, 0x0}}},
    // Set ally demeanor
    {0xb2d0, 0xf4c8, 14, 18, 0x57dd656c2d770304ULL, {0xaa98}, {{0, 0x15, 0x0}}},
    // Start ally damage timer
    {0xbbc0, 0x129b0, 11, 15, 0xef44e82ec4ff6779ULL, {0xaaa8}, {{0, 0x15, 0x0}}},
    // Start ally warning timer
    {0xc668, 0x14520, 11, 15, 0xe8febe61cb9cb3aULL, {0xaab8}, {{0, 0x15, 0x0}}},
    // Set ally zone (two states)
    {0xc878, 0x14c18, 17, 22, 0x2c8a77d0aecfead4ULL, {0xa6d8, 0xab58}, {{0, 0x15, 0x0}}},
    // Lock ally zone (two states)
    {0xc8d0, 0x14cc8, 10, 14, 0xb95ca993a0975fd7ULL, {0xa6e8, 0xab68}, {{0, 0x15, 0x0}}},
    // Stock creates the hidden defense HUD at wave-active action 0 and fades it in at 4.
    // Use actions 2 and 3 to hide the two ally-only children on this widget instance.
    {0xded0, 0x16d70, 13, 18, 0xbb028cd7c23e67e8ULL, {0xa460}, {
        {1,0x10115,vm::Ins(vm::Symbol,1,1)}, {2,0x20215,vm::Ins(vm::U16,2)},
        {3,0x3034a,vm::Ins(vm::Move,49,1)}, {4,0x4044a,vm::Ins(vm::Move,50,2)},
        {5,0x33143,vm::Ins(vm::FastCall,0,0,2)}, {6,0x43243,vm::Ins(vm::Ret)},
        {13,Sid("hud-defense-set-buddy-healthbar-title"),Sid("gui2-set-widget-visible")},
        {14,Sid("player-select-find-name-cipher"),Sid("canvas.hudRoot.hud-defense1.group.name-group")}}},
    // Hide the bar container, including its background and fill.
    {0xd2c8, 0x160c8, 7, 9, 0xc8a5b7e48b64f54aULL, {0xa470}, {
        {1,0x10140,vm::Ins(vm::Symbol,1,1)}, {5,0x200001b,vm::Ins(vm::FastCall,0,0,2)},
        {7,Sid("hud-defense-set-buddy-healthbar-percent"),Sid("gui2-set-widget-visible")},
        {8,0x3f800000,Sid("canvas.hudRoot.hud-defense1.group.health-bar-group")}}},
    // Show ally-zone reminder
    {0xbc18, 0x12a28, 7, 9, 0xc63cb541a0961aa8ULL, {0xa8d0}, {{0, 0x15, 0x0}}},
    // Highlight the ally
    {0xb0c0, 0xf0d0, 53, 66, 0x570b6d893cd34de3ULL, {0xa980}, {{0, 0x15, 0x0}}},
    // Announce ally health
    {0x67d0, 0x6820, 409, 434, 0xb564b7d772856c33ULL, {0x458}, {{0, 0x15, 0x0}}},
    // Keep the difficulty-adjusted active cap
    {0x5cf8, 0x5d48, 186, 214, 0xd529943d41dfa8bULL, {0x428}, {{0, 0xc, 0xa42d}}},
    // Keep stock wave readiness, budget, delay and recount
    {0xba08, 0x10cb0, 556, 613, vm::spawn_action::defenseTrack.route.hash, {0xa4f0},
        {vm::spawn_action::buddyTrack[0],vm::spawn_action::buddyTrack[1],vm::spawn_action::buddyTrack[2],vm::spawn_action::buddyTrack[3]}},
    // Handle an attack on the ally
    {0xad50, 0xe4e0, 251, 285, 0xad9d9fd0c5210d44ULL, {0xa588}, {{0, 0x15, 0x0}}},
    // Handle a melee hit on the ally
    {0xbc70, 0x12a70, 359, 397, 0x77755dbc3d1d2626ULL, {0xa948}, {{0, 0x15, 0x0}}},
    // Handle lethal ally damage
    {0xb850, 0xfaa8, 463, 513, 0x923f1d60f67f286fULL, {0xa958}, {{0, 0x15, 0x0}}},
    // Highlight ally on zone exit
    {0xbb10, 0x123f0, 145, 162, 0xe79d5053af7fd4eaULL, {0xa910}, {{0, 0x40, 0x0}}},
    // Clear ally highlight on zone return
    {0xccf0, 0x15320, 143, 159, 0x5b73e8220d6f9f60ULL, {0xa660}, {{0, 0x40, 0x0}}},
    // Disable perception on failed ally
    {0xcfb0, 0x15aa0, 10, 14, 0x73deb71736bb8d36ULL, {0xa538}, {{0, 0x15, 0x0}}},
    // Hold the failed ally
    {0xb958, 0x10b00, 12, 17, 0x9c6c1b56b283b20aULL, {0xa548}, {{0, 0x15, 0x0}}},
    // A missing ally cannot earn the >=70% ally-health trophy.
    {0xdb08, 0x16800, 24, 31, 0x14b9188d610a4638ULL, {0xa9a8}, {{0, 0x15, 0}}},
    // Skip only the stalker's ally-zone assignment. Keep the late-wave overwhelm event.
    {0x498, 0x4e8, 124, 140, 0x3fb4a2816f1da678ULL, {0x38}, {{64, 0x50315, vm::Ins(vm::Branch,82)}}},
};

inline bool Module(Id schema,Id name,unsigned offset,unsigned size,unsigned entries,Id& base){
    if(schema<0x10000+offset)return false;
    base=schema-offset;
    std::array<std::uint32_t,6> header{};
    Id owner{},exports{},tag{};
    if(!mem::Read(base,header)||header[0]!=0x44433030||header[1]!=1||header[2]!=size||header[5]!=entries||
       !mem::Read(base+24,exports)||exports!=base+40||!mem::Read(schema,owner)||owner!=name||
       !mem::Read(schema-8,tag)||tag!=Sid("state-script"))return false;
    for(unsigned i=0;i<entries;++i){
        std::array<Id,3> row{};
        if(!mem::Read(exports+24*i,row))return false;
        if(row[0]==name)return row[1]==tag&&row[2]==schema;
    }
    return false;
}

inline bool StockFunction(Id base,unsigned header,unsigned code,unsigned count,unsigned words){
    vm::Lambda fn{};
    Id tag{};
    return mem::Read(base+header-8,tag)&&tag==Sid("script-lambda")&&mem::Read(base+header,fn)&&
        fn.code==base+code&&fn.symbols==fn.code+8*count&&fn.kind==Sid("function")&&
        fn.marker==0xdeadbeef1337f00dULL&&fn.count==count&&fn.size==12+4*words;
}

struct ReceiverSite { Id event, field; unsigned header, code, slot; };
inline constexpr ReceiverSite ReadySite{Ready,Ready,0x2c08,0x3ff8,0x2758};
inline constexpr ReceiverSite ZoneExit{Sid("rogue-defense-player-left-defense-zone"),Sid("show-buddy-marker?"),0x2b00,0x3ae0,0x26c0};

// The private argument applies only to this delivery, including on another fiber.
inline void EmitReady(vm::scaling_vm::Code& c){
    using namespace vm;
    c.Call(Sid("event-arg-count"),0,{});
    c.Op(U16,1,1);c.Op(Equal,0,0,1);
    const auto unmarked=c.JumpTo(IfNot,0);
    c.Op(U16,1);c.Call(Sid("event-arg-int32"),0,{1});
    c.Op(U16,1,NoBuddyArgument&255,NoBuddyArgument>>8);c.Op(Equal,0,0,1);
    const auto foreign=c.JumpTo(IfNot,0);
    c.Op(U16,1);c.SetField("set-symbol","current-buddy",1);
    c.SetField("set-boolean","show-buddy-marker?",1);
    c.Op(U16,1,1);c.SetField("set-boolean","ready-for-buddy",1);
    c.Sym(1,Sid("no-buddy"));c.Op(U16,2,1);c.Call(Sid("go"),0,{1,2});c.Op(Ret);
    c.Here(unmarked);c.Here(foreign);
    c.Op(U16,1,1);c.SetField("set-boolean","ready-for-buddy",1);c.Op(Ret,46);
}

inline void EmitZoneExit(vm::scaling_vm::Code& c){
    // The retail HUD tick attaches a widget to current-buddy when this flag is true.
    c.Field("get-symbol","current-buddy",0);
    c.Op(vm::U16,1);c.Op(vm::Equal,0,0,1);c.Op(48,0,0);
    c.SetField("set-boolean","show-buddy-marker?",0);c.Op(vm::Ret,46);
}

template<const ReceiverSite& site> const vm::Program& ReceiverProgram(const vm::Lambda& original){
    using namespace vm;
    static const auto program=[&]{
        auto p=std::make_unique<Program>();
        auto& ops=p->body;
        std::vector<Id> symbols;
        scaling_vm::Code c{ops,symbols};
        if constexpr(site.event==Ready)EmitReady(c);else EmitZoneExit(c);
        p->fn=original;p->fn.count=c.Pc();
        ops.insert(ops.end(),symbols.begin(),symbols.end());
        p->fn.code=reinterpret_cast<Id>(ops.data());p->fn.symbols=p->fn.code+8*p->fn.count;
        p->fn.size=12+4*ops.size();
        return p;
    }();
    return *program;
}

template<const ReceiverSite& site> bool LocateReceiver(Id schema,Id base,vm::Slot& slot){
    if(!StockFunction(base,site.header,site.code,9,12))return false;
    constexpr Id stock[]{vm::Ins(vm::Lookup),vm::Ins(vm::Symbol,1,1),vm::Ins(vm::U16,2,1),
        vm::Ins(vm::Symbol,3,2),vm::Ins(vm::Move,49,1),vm::Ins(vm::Move,50,2),vm::Ins(vm::Move,51,3),
        vm::Ins(vm::FastCall,0,0,3),vm::Ins(vm::Ret),Sid("set-boolean"),site.field,Sid("self")};
    std::array<Id,std::size(stock)> words{};
    vm::Lambda fn{};
    if(!mem::Read(base+site.code,words)||!std::equal(words.begin(),words.end(),stock)||!mem::Read(base+site.header,fn))return false;
    const vm::scaling_vm::Route route{"ss-buddy-manager","--script--","main",0,2,site.event,0,vm::scaling_vm::Edit::Reset};
    if(!vm::scaling_vm::LocateRule(schema,route,slot)||slot.address!=base+site.slot)return false;
    const auto& program=ReceiverProgram<site>(fn);
    if(program.fn.extra!=fn.extra||program.fn.name!=fn.name||program.fn.reserved!=fn.reserved)return false;
    slot.replacement=reinterpret_cast<Id>(&program.fn);
    return slot.original==slot.replacement||slot.original==base+site.header;
}

inline bool PrepareReady(Id schema){
    Id base{},states{};
    std::uint16_t count{};
    std::array<Id,3> terminal{};
    if(!Module(schema,Buddy,0x8a0,20672,10,base)||!mem::Read(schema+40,states)||states!=base+0x1cd0||
       !mem::Read(schema+48,count)||count!=8||!mem::Read(states+7*24,terminal)||
       terminal[0]!=Sid("no-buddy")||terminal[1]!=0)return false;
    vm::Slot ready{},zone{};
    if(!LocateReceiver<ReadySite>(schema,base,ready)||!LocateReceiver<ZoneExit>(schema,base,zone))return false;
    const bool placeZone=zone.original!=zone.replacement;
    if(placeZone&&!vm::Exchange(zone,false))return false;
    if(ready.original==ready.replacement||vm::Exchange(ready,false))return true;
    if(placeZone)vm::Exchange(zone,true);
    return false;
}

struct Changes {
    static constexpr auto DefenseCount=[] {
        size_t n=0;
        for(const auto& action:HoldoutActions)for(const auto& edit:action.edits)if(edit.stock)++n;
        return n;
    }();
    std::array<vm::Slot,DefenseCount+2> slots{}; // Also allow both receivers on return to solo.
    unsigned count{};
};

inline bool PlanAction(Id base,const Action& action,bool enable,Changes& changes){
    if(!StockFunction(base,action.header,action.code,action.count,action.words))return false;
    for(auto slot:action.slots)if(slot){
        Id fn{};
        if(!mem::Read(base+slot,fn))return false;
        if(fn!=base+action.header){
            if(slot!=0xa4f0)return false;
            const auto desired=vm::spawn_action::TrackVariant(fn,enable);
            if(!desired)return false;
            if(fn!=desired)changes.slots[changes.count++]={base+slot,fn,desired};
            return true;
        }
    }
    std::array<Id,613> body{};
    if(action.words>body.size()||!mem::ReadBytes(base+action.code,body.data(),8*action.words))return false;
    for(const auto& edit:action.edits)if(edit.stock){
        const auto word=body[edit.pc];
        if(word!=edit.stock&&word!=edit.replacement)return false;
        const auto want=enable?edit.replacement:edit.stock;
        if(word!=want){
            if(changes.count>=std::size(changes.slots))return false;
            changes.slots[changes.count++]={base+action.code+8*edit.pc,word,want};
        }
        body[edit.pc]=edit.stock;
    }
    // Normalize relocated literal strings for comparison with the disk image.
    for(unsigned i=action.count;i<action.words;++i)if(body[i]>=base&&body[i]-base<95516)body[i]-=base;
    return vm::Fingerprint(std::span(body).first(action.words))==action.hash;
}

// Accept only our registered replacements in their original Defense slots.
inline bool HoldoutSpawn(Id base,Id slot,Id bound){
    if(slot==base+0xa4f0){
        vm::Lambda track{};std::array<Id,613> words{};bool suppressed{};
        return StockFunction(base,0xba08,0x10cb0,556,613)&&mem::Read(base+0xba08,track)&&mem::Read(track.code,words)&&
            vm::spawn_action::NormalizeTrack(words,suppressed)&&
            vm::spawn_action::OwnsReplacement(Defense,bound,track,vm::spawn_action::defenseTrack.route.hash);
    }
    if(slot==base+0xa7a8){
        vm::Lambda success{};std::array<Id,19> words{};
        return StockFunction(base,0xafb8,0xefe8,16,19)&&mem::Read(base+0xafb8,success)&&mem::Read(success.code,words)&&
            vm::spawn_action::OwnsReplacement(Defense,bound,success,vm::Fingerprint(words));
    }
    if(slot==base+0xab18){
        vm::Lambda start{};
        std::array<Id,9> words{};
        return StockFunction(base,0xbd20,0x13710,7,9)&&mem::Read(base+0xbd20,start)&&mem::Read(start.code,words)&&
            vm::spawn_action::OwnsReplacement(Defense,bound,start,vm::Fingerprint(words));
    }
    if(slot!=base+0xa320 || !StockFunction(base,0xc6c0,0x14598,12,17))return false;
    vm::Lambda stock{};
    std::array<Id,17> words{};
    return mem::Read(base+0xc6c0,stock) && mem::Read(stock.code,words) &&
        vm::spawn_action::OwnsReplacement(Defense,bound,stock,vm::Fingerprint(words));
}

// Check that the retail state graph still reaches the verified action slots.
// Relocation changes pointers, so hash relative action and predicate addresses.
inline bool HoldoutLayout(Id base,Id schema){
    constexpr unsigned size=95516;
    auto inside=[&](Id ptr,Id bytes){return ptr>=base&&bytes<=size&&ptr-base<=size-bytes;};
    Id states{};
    std::uint16_t count{};
    if(!mem::Read(schema+40,states)||!mem::Read(schema+48,count)||count!=9||!inside(states,24*count))return false;
    std::vector<Id> graph{count};
    graph.reserve(601);
    for(unsigned i=0;i<count;++i){
        std::array<Id,3> state{};
        if(!mem::Read(states+24*i,state)||state[1]>20||!inside(state[2],80*state[1]))return false;
        graph.insert(graph.end(),{state[0],state[1]});
        for(unsigned j=0;j<state[1];++j){
            const auto block=state[2]+80*j;
            unsigned kind{};Id event{},predicate{},tracks{};std::uint16_t n{};
            if(!mem::Read(block,kind)||!mem::Read(block+8,event)||!mem::Read(block+16,predicate)||
               (predicate&&!inside(predicate,8))||!mem::Read(block+34,n)||!mem::Read(block+40,tracks)||
               n>32||!inside(tracks,24*n))return false;
            graph.insert(graph.end(),{kind,event,predicate?predicate-base:0,n});
            for(unsigned k=0;k<n;++k){
                const auto track=tracks+24*k;
                Id name{},actions{};std::uint16_t length{};
                if(!mem::Read(track,name)||!mem::Read(track+10,length)||!mem::Read(track+16,actions)||
                   length>64||!inside(actions,16*length))return false;
                graph.insert(graph.end(),{name,length});
                if(graph.size()+2*length>601)return false;
                for(unsigned a=0;a<length;++a){
                    const auto slot=actions+16*a;Id fn{};
                    if(!mem::Read(slot,fn))return false;
                    if(!inside(fn,sizeof(vm::Lambda))){
                        if(!HoldoutSpawn(base,slot,fn))return false;
                        fn=base+(slot==base+0xab18?0xbd20:slot==base+0xa4f0?0xba08:slot==base+0xa7a8?0xafb8:0xc6c0);
                    }
                    graph.insert(graph.end(),{slot-base,fn-base});
                }
            }
        }
    }
    return graph.size()==601&&vm::Fingerprint(graph)==0x2e0479ef7fd6f1e5ULL;
}

template<class Lookup> bool PlanHoldout(Lookup lookup,bool enable,Changes& changes){
    Id base{};
    const auto schema=lookup(Defense);
    if(!Module(schema,Defense,0x7868,95516,47,base)||!HoldoutLayout(base,schema))return false;
    for(const auto& action:HoldoutActions){
        // Export names and tags precede the binding in this DC00 directory.
        if(action.slots[0]<40+47*24){
            std::array<Id,2> binding{};
            if(!mem::Read(base+action.slots[0]-16,binding)||binding[1]!=Sid("script-lambda")||
               lookup(binding[0])!=base+action.header)return false;
        }
        if(!PlanAction(base,action,enable,changes))return false;
    }
    return true;
}

template<class Lookup,class Exchange> bool ConfigureHoldout(Lookup lookup,Exchange exchange,bool enable,bool* pending){
    Changes changes;
    if(!PlanHoldout(lookup,enable,changes))return false;
    for(unsigned i=0;i<changes.count;++i){
        if(exchange(changes.slots[i],false))continue;
        while(i){
            if(!exchange(changes.slots[--i],true)&&pending&&enable)*pending=true;
        }
        return false;
    }
    // A lookup, a refused plan and a complete rollback add no cleanup.
    if(pending&&(!enable||changes.count))*pending=enable;
    return true;
}

template<class Lookup,class Exchange> bool Select(Id node,Lookup lookup,Exchange exchange,bool* pending=nullptr){
    if(std::find(std::begin(EncounterNodes),std::end(EncounterNodes),node)==std::end(EncounterNodes))return false;
    const bool ready=PrepareReady(lookup(Buddy));
    if(node!=Holdout)return ready;
    // Verify every Holdout dependency before authorizing the buddy's empty state.
    // Re-select stock on a subsequent Holdout with a foreign buddy manager.
    return ConfigureHoldout(lookup,exchange,ready,pending)&&ready;
}

struct ReadyCounts {std::atomic<unsigned> marked{},stock{};};
inline ReadyCounts readyCounts[std::size(EncounterNodes)+1]{};
inline void RecordReady(Id node,bool marked){
    const auto mode=std::find(std::begin(EncounterNodes),std::end(EncounterNodes),node)-std::begin(EncounterNodes);
    auto& counts=readyCounts[mode];
    (marked?counts.marked:counts.stock).fetch_add(1,std::memory_order_relaxed);
}
template<class Out> void WriteStatus(Out& out){
    constexpr const char* names[]{"assault","hunted","capture","holdout","boss","unknown"};
    static_assert(std::size(names)==std::size(readyCounts));
    out<<'{';
    for(unsigned i=0;i<std::size(names);++i){
        if(i)out<<',';
        out<<'"'<<names[i]<<"\":{\"marked\":"<<readyCounts[i].marked.load()
           <<",\"stock\":"<<readyCounts[i].stock.load()<<'}';
    }
    out<<'}';
}

using Definition=Id(__fastcall*)(Id,void*);
inline Definition definition{};
inline bool PlanReceivers(Id schema,Changes& changes){
    Id base{};
    vm::Slot ready{},zone{};
    if(!Module(schema,Buddy,0x8a0,20672,10,base)||
       !LocateReceiver<ReadySite>(schema,base,ready)||!LocateReceiver<ZoneExit>(schema,base,zone))return false;
    if(ready.original==ready.replacement)
        changes.slots[changes.count++]={ready.address,ready.original,base+ReadySite.header};
    if(zone.original==zone.replacement)
        changes.slots[changes.count++]={zone.address,zone.original,base+ZoneExit.header};
    return true;
}

// The card lock serializes our edits. Keep every write permission until the
// whole plan is finished. Reacquiring it per word could fail halfway through
// an action, including while trying to undo that action.
template<class Protect> bool Restore(const Changes& changes,Protect protect){
    std::array<DWORD,Changes::DefenseCount+2> previous{};
    unsigned held{};
    for(;held<changes.count;++held){
        const auto address=changes.slots[held].address;
        if((address&7)||!protect(reinterpret_cast<void*>(address),sizeof(Id),PAGE_READWRITE,&previous[held]))break;
    }
    bool complete=held==changes.count;
    for(unsigned i=0;complete&&i<held;++i){
        const auto& slot=changes.slots[i];
        Id word{};
        complete=mem::Read(slot.address,word)&&word==slot.original;
    }
    if(complete)for(unsigned i=0;i<held;++i){
        const auto& slot=changes.slots[i];
        InterlockedExchangePointer(reinterpret_cast<void* volatile*>(slot.address),reinterpret_cast<void*>(slot.replacement));
    }
    // Several words may share a page. Unwind in reverse even on refusal.
    while(held){
        --held;
        DWORD ignored{};
        VirtualProtect(reinterpret_cast<void*>(changes.slots[held].address),sizeof(Id),previous[held],&ignored);
    }
    return complete;
}

template<class Lookup,class Exchange,class Protect=decltype(&VirtualProtect)>
bool ForCard(Card& current,Id node,Lookup lookup,Exchange exchange,Protect protect=VirtualProtect){
    if(!current.suppress){
        if(!current.receivers&&!current.defense)return false;
        try{
            Changes changes;
            if((!current.receivers||PlanReceivers(lookup(Buddy),changes))&&
               (!current.defense||PlanHoldout(lookup,false,changes))&&Restore(changes,protect)){
                current.receivers=current.defense=false;
                return false;
            }
        }catch(const std::bad_alloc&){}
        current.suppress=true;
    }
    if(!node)return false;
    // The receivers can be installed even if the defense plan is refused.
    auto find=[&](Id id){
        const auto address=lookup(id);
        if(address&&id==Buddy)current.receivers=true;
        return address;
    };
    try{return Select(node,find,exchange,&current.defense);}
    catch(const std::bad_alloc&){return false;}
}

template<class Room> bool MarkReady(Room room){
    std::lock_guard lock(card.mutex);
    if(!card.suppress&&!card.receivers&&!card.defense)return false;
    const auto node=room();
    const bool marked=definition&&ForCard(card,node,[](Id id){return definition(id,nullptr);},vm::Exchange);
    RecordReady(node,marked);
    return marked;
}

template<class Send> auto ForwardReady(const Id* args,bool suppress,Send send){
    if(!suppress)return send(1,args);
    const encounter_start::Box marker{NoBuddyArgument,0,encounter_start::IntTag,0};
    const Id marked[]{Ready,reinterpret_cast<Id>(&marker)};
    return send(2,marked);
}
}
