#pragma once
#include "hit_types.hpp"
#include <array>
#include <atomic>
#include <mutex>
#include <sstream>
#include <string_view>

namespace standalone::engaged {
using Id=std::uint64_t;
using Target=hits::Target;
enum class Stage { Attack, Melee, Finisher, Pair, Hold, LethalFinisher, End, Escape, Dodge };
enum class Closed { End, Escape, Dodge, Timeout, Death, LethalFinisher, Replaced, Scope, Count };
enum class Input { Melee, Finisher };
inline std::atomic<bool> enabled{true};
struct Window {
    Target target{};
    Id through{};
    bool ownerHost{},hold{},terminal{},priority{};
    bool operator==(const Window&)const=default;
};
inline constexpr unsigned Capacity=16;
using Windows=std::array<Window,Capacity>;
// Record the predicate at the decision, on the clock of the observer.
struct GateSample {
    Id scope{},local{},tick{},through{},wire{};
    const char* path{};
    const char* reason{};
    int owner{-1},attacker{-1};
    Id move{};
    int blocked{-1};
    float before{-1},after{-1};int onHost{-1};
};
class GateJournal {
    std::mutex mutex_;
    std::array<GateSample,256> rows_{};
    Id total_{};
    std::atomic<Id> busy_{};
public:
    void Note(GateSample row){
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(!lock){++busy_;return;}
        rows_[total_++%rows_.size()]=row;
    }
    std::string Json(){
        decltype(rows_) rows;
        Id total{};
        {std::lock_guard lock(mutex_);rows=rows_;total=total_;}
        std::ostringstream s;
        s<<"{\"total\":"<<total<<",\"busy\":"<<busy_.load()<<",\"rows\":[";
        const Id first=total>rows.size()?total-rows.size():0;
        for(Id i=first;i<total;++i){
            const auto& r=rows[i%rows.size()];
            s<<(i==first?"":",")<<"{\"scope\":"<<r.scope<<",\"local\":"<<r.local<<",\"tick\":"<<r.tick
             <<",\"through\":"<<r.through<<",\"wire\":"<<r.wire<<",\"path\":\""<<r.path<<"\",\"reason\":\""
             <<r.reason<<"\",\"ownerHost\":"<<r.owner<<",\"attackerHost\":"<<r.attacker;
            if(r.move)s<<",\"move\":"<<r.move;
            if(r.blocked>=0)s<<",\"blocked\":"<<r.blocked;
            if(r.onHost>=0)s<<",\"onHost\":"<<r.onHost;
            if(r.before>=0)s<<",\"beforeHp\":"<<r.before;
            if(r.after>=0)s<<",\"afterHp\":"<<r.after;
            s<<'}';
        }
        s<<"]}";return s.str();
    }
};
inline GateJournal gateJournal;
inline std::atomic<bool> traceGates{true};
struct Counts {
    std::array<std::atomic<Id>,6> opened{};
    std::array<std::atomic<Id>,static_cast<unsigned>(Closed::Count)> closed{};
    std::atomic<Id> suppressed[2][2]{},lethal{};
    std::string Json()const{
        std::ostringstream s;s<<"{\"enabled\":"<<(enabled?"true":"false")<<",\"opened\":{";
        constexpr const char* opens[]{"attack","melee","finisher","pair","hold","lethalFinisher"};
        constexpr const char* ends[]{"stage","escape","dodge","timeout","death","lethalFinisher","replaced","scope"};
        for(unsigned i=0;i<opened.size();++i)s<<(i?",":"")<<'"'<<opens[i]<<"\":"<<opened[i].load();
        s<<"},\"closed\":{";
        for(unsigned i=0;i<closed.size();++i)s<<(i?",":"")<<'"'<<ends[i]<<"\":"<<closed[i].load();
        s<<"},\"suppressedMeleeHost\":"<<suppressed[0][1]<<",\"suppressedMeleeGuest\":"<<suppressed[0][0]
         <<",\"suppressedFinisherHost\":"<<suppressed[1][1]<<",\"suppressedFinisherGuest\":"<<suppressed[1][0]
         <<",\"lethalPasses\":"<<lethal<<",\"gateSamples\":"<<gateJournal.Json()<<"}";return s.str();
    }
};
inline Counts counts;
inline bool Suppress(const Window& w,bool attackerHost,Input input,bool lethal,Counts& trace=counts){
    if((!enabled&&!w.priority)||!w.target||w.ownerHost==attackerHost)return false;
    if(lethal&&(input!=Input::Finisher||w.hold)){++trace.lethal;return false;}
    ++trace.suppressed[static_cast<unsigned>(input)][attackerHost];return true;
}
// The host resolves competing starts in arrival order. Each authenticated source
// retains its own episode, so one stream's END cannot release another's pair.
class Ledger {
    struct Source {Id episode{},through{};bool hold{},terminal{},paired{};};
    struct Row {Target target{};bool ownerHost{};std::array<Source,8> sources{};};
    std::array<Row,Capacity> rows_{};
    void Close(Row& row,Closed why){++counts.closed[static_cast<unsigned>(why)];row={};}
    static Window View(const Row& row){
        Window w{row.target,0,row.ownerHost};
        for(const auto& s:row.sources){w.through=(std::max)(w.through,s.through);w.hold|=s.hold;w.terminal|=s.terminal;}return w;
    }
public:
    static constexpr Id Timeout=2000;
    void Clear(){for(auto& r:rows_)if(r.target)Close(r,Closed::Scope);}
    void Expire(Id now){
        for(auto& r:rows_)if(r.target){
            for(auto& s:r.sources)if(s.through&&now>=s.through)s={};
            if(!View(r).through)Close(r,Closed::Timeout);
        }
    }
    void Death(Target target){for(auto& r:rows_)if(r.target==target)Close(r,Closed::Death);}
    void Edge(Target target,bool ownerHost,unsigned lane,Id episode,Stage stage,Id at,Id now){
        if(!target||!episode||lane>=8||at>now||now-at>=Timeout)return;
        Expire(now);
        Row* row=nullptr;Row* empty=nullptr;
        for(auto& r:rows_){if(r.target==target)row=&r;if(!r.target&&!empty)empty=&r;}
        if(stage==Stage::End||stage==Stage::Escape||stage==Stage::Dodge){
            if(!row||row->ownerHost!=ownerHost)return;
            auto& s=row->sources[lane];
            if(stage==Stage::End){
                if(s.episode!=episode)return;
                s={};if(!View(*row).through)Close(*row,Closed::End);
            }else if(stage==Stage::Dodge||!s.episode||s.episode==episode||View(*row).hold){
                Close(*row,stage==Stage::Escape?Closed::Escape:Closed::Dodge);
            }
            return;
        }
        if(row&&row->ownerHost!=ownerHost){
            if(View(*row).hold||(stage!=Stage::Hold&&stage!=Stage::LethalFinisher))return;
            if(stage==Stage::LethalFinisher)
                for(const auto& prior:row->sources)if(prior.paired)return;
            Close(*row,stage==Stage::Hold?Closed::Replaced:Closed::LethalFinisher);
        }
        if(!row)row=empty;
        if(!row)return;
        if(!row->target){row->target=target;row->ownerHost=ownerHost;++counts.opened[static_cast<unsigned>(stage)];}
        row->sources[lane]={episode,at+Timeout,stage==Stage::Hold,stage==Stage::LethalFinisher,
            stage==Stage::Pair||stage==Stage::Finisher||stage==Stage::LethalFinisher};
    }
    Windows Snapshot()const{
        Windows result{};for(unsigned i=0;i<Capacity;++i)result[i]=View(rows_[i]);return result;
    }
};
// Only network/script callbacks write. Readers on stock animation workers use
// bounded atomic reads and pass through on a concurrent replacement.
class State {
    struct Entry {std::atomic<Id> host{},guest{},spawner{},ordinal{},through{},flags{};};
    std::array<Entry,Capacity> visible_{};
    std::atomic<Id> stamp_{};
    std::mutex lock_;
    Ledger ledger_;
    Id scope_{},lastWire_{};
    bool host_{};
    Windows last_{};
    // A lost snapshot is not an END. Keep only the last live owner, without
    // extending the reaction window or granting damage protection from a hint.
    std::array<Entry,Capacity> previous_{};
    struct HostAction {
        std::atomic<Id> spawner{},ordinal{},host{},guest{},episode{},wire{},until{},at{};
    };
    HostAction action_;
    static void Store(Entry& e,const Window& w){
        e.through=0;
        e.host=w.target.hostId;e.guest=w.target.guestId;e.spawner=w.target.spawner;e.ordinal=w.target.occurrence;
        e.flags=unsigned(w.ownerHost)|(unsigned(w.hold)<<1)|(unsigned(w.terminal)<<2);
        e.through=w.through;
    }
    void Remember(const Window& w){
        if(!w.target)return;
        auto* slot=&previous_[0];
        for(auto& e:previous_){
            if(e.host==w.target.hostId&&e.guest==w.target.guestId){slot=&e;break;}
            if(e.through<slot->through)slot=&e;
        }
        Store(*slot,w);
    }
    void Publish(const Windows& rows,bool release=false){
        if(rows==last_)return;
        ++stamp_;
        if(release)for(const auto& old:last_)if(old.target){
            bool present=false;
            for(const auto& row:rows)if(row.target==old.target)present=true;
            if(!present)for(auto& e:previous_)if(e.host==old.target.hostId&&e.guest==old.target.guestId)e.through=0;
        }
        for(const auto& w:rows)Remember(w);
        for(unsigned i=0;i<Capacity;++i){
            Store(visible_[i],rows[i]);
        }
        ++stamp_;last_=rows;
    }
public:
    std::atomic<Id> activeScope{},hostScope{};
    void Route(Id scope,bool host){
        if(activeScope.load()==scope&&(!scope||bool(hostScope.load())==host))return;
        std::lock_guard g(lock_);activeScope=0;hostScope=0;ledger_.Clear();Publish({});scope_=scope;host_=host;lastWire_=0;
        for(auto& e:previous_)e.through=0;
        action_.until=0;action_.wire=0;action_.episode=0;
        hostScope=host?scope:0;activeScope=scope;
    }
    void Edge(Id scope,Target t,bool owner,unsigned lane,Id episode,Stage stage,Id at,Id now){
        if(!scope||hostScope.load()!=scope||!enabled)return;
        std::lock_guard g(lock_);if(scope!=scope_||!host_)return;
        ledger_.Edge(t,owner,lane,episode,stage,at,now);
        Publish(ledger_.Snapshot(),stage==Stage::End||stage==Stage::Escape||stage==Stage::Dodge);
    }
    // Only authenticated player stages can confirm a crossing before a
    // roster poll. An old END must not release a successor on the same enemy.
    static constexpr Id PairGap=500;
    void HostStage(Id scope,Target target,Id episode,Id wire,bool ended,bool paired,Id at,Id now){
        if(!scope||!target||!episode||!wire||at>now||now-at>=PairGap)return;
        std::lock_guard g(lock_);
        if(scope_!=scope||host_||wire<=action_.wire)return;
        action_.wire=wire;
        if(ended){
            if(action_.episode!=episode||action_.host!=target.hostId||action_.guest!=target.guestId||
               action_.spawner!=target.spawner||action_.ordinal!=target.occurrence)return;
            action_.at=at;action_.until=0;
            for(auto& e:previous_)if(e.host==target.hostId&&e.guest==target.guestId&&(e.flags&1))e.through=0;
        }else if(paired){
            action_.until=0;
            action_.host=target.hostId;action_.guest=target.guestId;action_.spawner=target.spawner;
            action_.ordinal=target.occurrence;action_.episode=episode;action_.at=at;
            action_.until=at+PairGap;
        }
    }
    Id HostEnd(Id scope,Target target)const{
        if(!scope||activeScope!=scope||!enabled||!target||action_.until||action_.host!=target.hostId||
           action_.guest!=target.guestId||action_.ordinal!=target.occurrence||action_.spawner!=target.spawner)return 0;
        const Id end=action_.at.load();
        return !action_.until&&action_.episode&&activeScope==scope?end:0;
    }
    Id HostContact(Id scope,Target target,Id now)const{
        const Id until=action_.until.load();
        if(!scope||activeScope!=scope||!enabled||!target||now>=until||action_.host!=target.hostId||
           action_.guest!=target.guestId||action_.ordinal!=target.occurrence||action_.spawner!=target.spawner)return 0;
        const Id at=action_.at.load();
        return action_.until==until&&activeScope==scope?at:0;
    }
    Window LastOwner(Id scope,bool host,Id local,Id now)const{
        if(!scope||!local||activeScope!=scope||!enabled)return {};
        for(const auto& e:previous_)if((host?e.host:e.guest)==local){
            const Id through=e.through.load();
            if(!through||now>=through+250)return {};
            const auto flags=e.flags.load();
            Window w{{e.spawner.load(),static_cast<std::uint16_t>(e.ordinal.load()),e.guest.load(),e.host.load()},
                     through+250,bool(flags&1),bool(flags&2),bool(flags&4)};
            if(e.through==through&&activeScope==scope)return w;
        }
        return {};
    }
    Window Find(Id scope,bool host,Id local,Id now,GateSample* trace=nullptr)const{
        if(!scope||!local||activeScope.load()!=scope||!enabled)return {};
        if(trace)trace->reason="no published window";
        const auto stamp=stamp_.load();
        if(stamp&1){if(trace)trace->reason="window changing";return {};}
        for(const auto& e:visible_)if((host?e.host:e.guest).load()==local){
            const auto flags=e.flags.load();
            Window w{{e.spawner.load(),static_cast<std::uint16_t>(e.ordinal.load()),e.guest.load(),e.host.load()},
                     e.through.load(),bool(flags&1),bool(flags&2),bool(flags&4)};
            if(stamp!=stamp_.load()||activeScope.load()!=scope){if(trace)trace->reason="window changing";return {};}
            if(trace){trace->owner=int(w.ownerHost);trace->through=w.through;trace->reason="window expired";}
            if(w.through>now)return w;
            break;
        }
        if(trace&&stamp!=stamp_.load())trace->reason="window changing";
        return {};
    }
    Windows Snapshot(Id scope,Id now){
        std::lock_guard g(lock_);if(scope!=scope_||!host_)return {};
        ledger_.Expire(now);const auto rows=ledger_.Snapshot();Publish(rows);return rows;
    }
    void Death(Id scope,Target t){
        std::lock_guard g(lock_);if(scope==scope_&&host_){ledger_.Death(t);Publish(ledger_.Snapshot());}
    }
    void Receive(Id scope,Id seq,const Windows& rows){
        std::lock_guard g(lock_);if(scope!=scope_||host_||seq<=lastWire_)return;
        lastWire_=seq;Publish(rows);
    }
};
inline State state;

// Called on the script thread. A pending stage can be retried with a different window.
inline void NoteSignedDecision(const GateSample& sample){
    static GateSample previous{};
    if(previous.scope==sample.scope&&previous.wire==sample.wire&&previous.move==sample.move&&
       previous.local==sample.local&&previous.owner==sample.owner&&previous.attacker==sample.attacker&&
       previous.blocked==sample.blocked&&previous.reason&&std::string_view(previous.reason)==sample.reason)return;
    gateJournal.Note(sample);
    previous=sample;
}
inline bool SignedStageBlocked(Id scope,bool host,Id local,Id now,Id wire,Id move,Target target,Input input,
                       bool eligible,bool lethal){
    const bool trace=traceGates.load(std::memory_order_relaxed)&&state.activeScope==scope&&enabled;
    if(!eligible&&!trace)return false;
    GateSample sample{scope,local,now,0,wire,"signed player stage","scope or identity"};
    const auto window=state.Find(scope,host,local,now,trace?&sample:nullptr);
    const bool matched=window.target&&window.target==target;
    const bool blocked=eligible&&matched&&Suppress(window,!host,input,lethal);
    if(trace){
        sample.move=move;sample.attacker=int(!host);sample.blocked=int(blocked);
        if(!eligible)sample.reason="no signed melee lineage";
        else if(window.target&&!matched)sample.reason="different signed target";
        else if(matched){
            if(blocked)sample.reason="suppressed";
            else if(window.ownerHost!=host)sample.reason="engagement owner";
            else if(lethal)sample.reason="lethal";
            else sample.reason="passed";
        }
        NoteSignedDecision(sample);
    }
    return blocked;
}
// Both observers service player stages and bystander tickets on the script
// thread. Only a matching signed player wire can suppress a bystander flinch.
struct PresentedStage {Id scope{},wire{};Target target{};};
inline std::array<PresentedStage,64> refusedStages{};
inline void RefusedStage(Id scope,Id wire,Target target){
    if(scope&&wire&&target)refusedStages[wire%refusedStages.size()]={scope,wire,target};
}
inline bool WasRefused(Id scope,Id wire,Target target){
    const auto& r=refusedStages[wire%refusedStages.size()];
    return scope&&wire&&r.scope==scope&&r.wire==wire&&r.target==target;
}
inline bool (*reactionGate)(Id,Id){};
inline bool (*selectionGate)(Id){};
}

