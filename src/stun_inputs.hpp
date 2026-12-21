#pragma once
#include "combat_notes.hpp"
#include "stun_finder_trace.hpp"

namespace standalone::stun_inputs {
using interactions::U;
using guest_combat::Actor;
using stun_finder::Pass;
struct Search {
    U scope{},tick{},frame{},controller{};
    Actor target{};
    unsigned options{};
    bool handle{};
    Pass pass{};
    Actor shown{};
    int grab{-1},strike{-1},nativeOrFact{-1};
};
enum class Button {Grab,Strike,Context};
struct Input {
    hits::Scope room{};
    U scope{},tick{},frame{},controller{};
    bool host{};
    Button button{};
    Search search{},later{};
    U cached{};
    unsigned generation{};
};
struct Stream {
    Search latest{};
    U lastPress[3]{};
};
inline interactions::Cell<Stream> stream;
inline interactions::History<Input,256> inputs;
inline std::atomic<U> contention{};
inline bool Recent(const Input& p,const Search& s){
    return s.scope==p.scope&&s.controller&&s.controller==p.controller&&s.frame&&p.frame>=s.frame&&p.frame-s.frame<=1&&
        p.tick>=s.tick&&p.tick-s.tick<=100;
}
inline void Later(Stream& s){
    for(auto serial:s.lastPress)if(serial){
        if(!inputs.cells[serial%inputs.cells.size()].Visit([&](auto& cell){
            if(cell.order!=serial)return;
            auto& p=cell.row;
            if(s.latest.scope!=p.scope||s.latest.controller!=p.controller||s.latest.frame!=p.frame)return;
            if(!p.later.frame||p.later.tick==s.latest.tick)p.later=s.latest;
        }))++contention;
    }
}
inline void Found(const Search& result){
    if(interactions::enabled&&!stream.Visit([&](Stream& s){s.latest=result;Later(s);}))++contention;
}
inline void Labels(U scope,U frame,U controller,Actor shown,bool grab,bool strike,bool timed){
    if(interactions::enabled&&!stream.Visit([&](Stream& s){
        auto& r=s.latest;
        if(r.scope!=scope||r.frame!=frame||r.controller!=controller)return;
        r.shown=shown;r.grab=grab;r.strike=strike;r.nativeOrFact=timed;Later(s);
    }))++contention;
}
inline void Press(Input p){
    if(stun_observation::Searching(p.tick))
        obs::Note(obs::Stock,"press","scope host tick frame controllerTag button cached generation",
            {p.scope,p.host,p.tick,p.frame,obs::Tag(p.controller),p.button,p.cached,p.generation});
    if(!interactions::enabled)return;
    if(!stream.Visit([&](Stream& s){
        if(Recent(p,s.latest))p.search=s.latest;
        s.lastPress[static_cast<unsigned>(p.button)]=inputs.Put(p);
    })){++contention;inputs.Put(p);}
}
// The VM samples the physical grab command once per script frame. Wait for
// the old journal's guard to leave scope, even on an early return or miss.
struct GrabSample {
    U scope,tick,frame,controller,owner,active;
    ~GrabSample(){
        if(!interactions::enabled)return;
        static U priorScope{},priorOwner{};static bool down{};
        const bool rising=active&&(!down||scope!=priorScope||priorOwner!=owner);
        down=active!=0;priorScope=scope;priorOwner=owner;
        if(!rising||!enemies::worldActive)return;
        melee_trace::ErrorState preserve;
        bool busy{};
        const auto link=enemies::channel.TryContext(tick,&busy);
        const bool known=!busy&&scope==enemies::scopeVersion.load();
        Press({known?guest_combat::Scope(link):hits::Scope{},scope,tick,frame,controller,
               known?link.host:guest_combat::activeHost.load(),Button::Grab});
    }
};
inline const char* Reason(const Search& s,Button button){
    if(!s.frame)return "search not observed";
    const auto& f=s.pass;
    if(f.early!=stun_finder::EarlyExit::None)return stun_finder::EarlyNames[static_cast<unsigned>(f.early)];
    if(!s.handle){
        if(f.range.reached&&f.range.observed>f.range.limit)return "outside stock range";
        if(f.facing.reached&&f.facing.observed>f.facing.limit)return "facing comparison lost";
        return "empty result, cause unknown";
    }
    if(!s.target.id)return "unresolved result";
    if(s.shown.id&&s.shown!=s.target)return "presenter chose another target";
    const auto offered=button==Button::Grab?s.grab:s.strike;
    if(offered==1)return "offered";
    if(button!=Button::Grab&&!(s.options&0x10))return "no strike option";
    if(!offered)return "label absent";
    return "label not observed";
}
inline void WriteSearch(std::ostream& out,const Search& s,Button b){
    out<<"{\"tick\":"<<s.tick<<",\"frame\":"<<s.frame<<",\"result\":"<<s.target.id
       <<",\"generation\":"<<s.target.handle.generation<<",\"handle\":"<<s.handle<<",\"options\":"<<s.options
       <<",\"shown\":"<<s.shown.id<<",\"shownGeneration\":"<<s.shown.handle.generation
       <<",\"grab\":"<<s.grab<<",\"strike\":"<<s.strike<<",\"nativeOrFact\":"<<s.nativeOrFact
       <<",\"reason\":\""<<Reason(s,b)<<'"';
    if(s.frame)stun_finder::WritePass(out,s.pass);
    out<<'}';
}
// Join only on the formatter's copy of the wound ledger. Keep a missed
// search distinct from a proven identity match, including after a timer
// cleared. Peer onset ticks belong to the other machine.
inline const char* Match(const Input& p,const clicker_reaction::Row& r){
    if(!p.room||p.room!=r.key.scope||r.host!=p.host||!r.key.serial||!r.local.generation)return nullptr;
    const auto& w=r.Receiver()?r.peer:r.local;
    const auto start=r.Receiver()?r.peerAt:w.firstTick;
    if(!start||start>p.tick||p.tick-start>15000||(!w.thrownImpact&&w.nativeStun!=2&&!w.knee))return nullptr;
    const auto id=p.host?r.key.target.hostId:r.key.target.guestId;
    const auto exact=[&](const Actor& a){return a.id==id&&a.handle.generation==r.local.generation;};
    const auto& f=p.search;
    if(exact(f.target))return "finder";
    if(exact(f.shown))return "presenter";
    if(exact(f.pass.range.actor)||exact(f.pass.facing.actor)||exact(f.pass.queryActor))return "tested";
    if(p.cached==id&&p.generation==r.local.generation)return "cached";
    if(exact(p.later.target))return "later finder";
    return "other recent stun";
}
template<class Rows> inline void Json(std::ostream& out,const Rows& wounds){
    out<<"{\"contention\":"<<contention.load()<<",\"presses\":";
    inputs.Write(out,[&](auto& o,const Input& p){
        o<<"{\"host\":"<<p.host<<",\"scope\":"<<p.scope<<",\"tick\":"<<p.tick<<",\"frame\":"<<p.frame
         <<",\"hostBoot\":"<<p.room.hostBoot<<",\"guestBoot\":"<<p.room.guestBoot
         <<",\"run\":"<<p.room.run<<",\"encounter\":"<<p.room.encounter
         <<",\"button\":\""<<(p.button==Button::Grab?"grab":p.button==Button::Strike?"strike":"contextual strike")
         <<"\",\"cached\":"<<p.cached<<",\"generation\":"<<p.generation<<",\"search\":";
        WriteSearch(o,p.search,p.button);
        if(p.later.frame){o<<",\"laterSameFrame\":";WriteSearch(o,p.later,p.button);}
        o<<",\"stuns\":[";unsigned n{};
        for(const auto& r:wounds)if(const char* match=Match(p,r)){
            const auto& w=r.Receiver()?r.peer:r.local;
            if(n++)o<<',';
            o<<"{\"serial\":"<<r.key.serial<<",\"hostOrigin\":"<<r.key.hostOrigin<<",\"spawner\":"<<r.key.target.spawner
             <<",\"occurrence\":"<<r.key.target.occurrence<<",\"hostId\":"<<r.key.target.hostId
             <<",\"guestId\":"<<r.key.target.guestId<<",\"generation\":"<<r.local.generation
             <<",\"match\":\""<<match<<"\",\"localStart\":"<<(r.Receiver()?r.peerAt:w.firstTick)
             <<",\"localEnd\":"<<(r.Receiver()?r.peerEndAt:w.endTick)<<",\"windowMs\":"<<w.window.milliseconds
             <<",\"ownerStun\":"<<w.nativeStun<<",\"nativeRequest\":"<<r.playback.stunReceipt.tick
             <<",\"firstActive\":"<<r.playback.stunReceipt.firstActive<<",\"firstClear\":"<<r.playback.stunReceipt.firstClearAfterActive
             <<",\"clip\":"<<w.symbol<<'}';
        }
        o<<"]}";
    },1024*1024);
    out<<'}';
}
}
