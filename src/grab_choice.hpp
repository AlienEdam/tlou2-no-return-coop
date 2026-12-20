#pragma once
#include "stun_finder_trace.hpp"
#include "stun_inputs.hpp"
#include "shield_state.hpp"
#include "tw_player_inputs.hpp"
#include "tw_player_state.hpp"
#include "ordinary_transition.hpp"
#include "enemy_motion_journal.hpp"

namespace standalone::grab_choice {
using Id=std::uint64_t;
namespace mem=native_join::native;
using Actor=guest_combat::Actor;
inline bool Solo(){
    return !enemies::worldActive&&!native_join::shared.actorAllowed&&!native_join::practiceProfile;
}
struct Life {
    hits::Target target{};unsigned generation{};
    int general{-1},knee{-1},aware{-1};Id awarenessTick{};
    bool operator==(const Life&)const=default;
};
struct Offer {
    Id scope{},frame{},tick{},controller{},label{},labelId{};
    Actor candidate{},shown{};
    unsigned options{};
    bool hadHandle{},labels{};
    stun_finder::Pass pass{};
    Life found{},presented{};Id labelTick{},sequence{};
    static int Rejected(const stun_finder::Comparison& c){return c.reached?int(c.observed>c.limit):-1;}
    bool Same(const Offer& b)const{
        return scope==b.scope&&controller==b.controller&&candidate==b.candidate&&shown==b.shown&&
            options==b.options&&hadHandle==b.hadHandle&&labels==b.labels&&label==b.label&&labelId==b.labelId&&
            pass.early==b.pass.early&&pass.lookup==b.pass.lookup&&pass.queryActor==b.pass.queryActor&&
            pass.range.actor==b.pass.range.actor&&pass.facing.actor==b.pass.facing.actor&&
            Rejected(pass.range)==Rejected(b.pass.range)&&Rejected(pass.facing)==Rejected(b.pass.facing)&&
            pass.nativeWindow==b.pass.nativeWindow&&pass.stockFact==b.pass.stockFact;
    }
};
// An absent label or a missing start does not tell us the input handler refused.
struct Entry {
    Id scope{},tick{},frame{};hits::Scope room{};bool host{},press{};
    Id seen{};Offer offer{},later{};Life selected{},wounded{};Id serial{},age{};bool shooterHost{};int remaining{-1};
    Id move{},moveAt{},moveTarget{},firstHold{},heldId{};unsigned moveGeneration{},heldGeneration{};
    Id playerId{},playerGeneration{},moveActionGeneration{},release{},lastLinked{},family{},unknownReads{};
    r20_off_guard::StealthRead stealth{};carry::Attempt construction{};
    bool solo{};
};
struct Knee {Id scope{},frame{},id{};unsigned generation{};bool yes{};};
inline std::atomic<Knee> knee;
inline void StockKnee(Id id,bool yes){
    nr_enemy::View v{};
    if(!enemies::book.TryLocal(id,v)||v.key.id!=id||v.slot>=enemy_motion::humanSamples.size())return;
    const auto h=enemy_motion::humanSamples[v.slot].load();
    if(h.id==id&&h.scope==enemies::scopeVersion.load())knee.store({h.scope,ordinary_transition::Frame(),id,h.generation,yes});
}
inline Life Read(Actor a,Id scope,Id frame,bool host){
    if(!a.id)return {};
    const auto body=mem::Resolve(a.handle);nr_enemy::View v{};
    const auto infected=guest_combat::InfectedHealthTarget(mem::game,body);
    if(!a.Matches(body)||(!infected&&!shield_trace::Human(body))||!enemies::book.TryLocal(a.id,v)||
       !v.paired||v.key.id!=a.id||!v.peerId||v.slot>=enemy_motion::humanSamples.size())return {};
    Life l{{v.key.spawner,v.key.occurrence,host?v.peerId:a.id,host?a.id:v.peerId},a.handle.generation};
    if(infected)return a.Matches(body)&&scope==enemies::scopeVersion.load()?l:Life{};
    stun_finder::Copy copy{};stun_finder::SampleWoundTarget(copy,body,nullptr);l.general=copy.nativeStun;
    const auto k=knee.load();
    if(frame&&k.scope==scope&&k.frame==frame&&k.id==a.id&&k.generation==l.generation)l.knee=k.yes;
    const auto h=enemy_motion::humanSamples[v.slot].load();
    if(h.scope==scope&&h.id==a.id&&h.generation==l.generation&&h.tick&&!(h.flags&enemy_motion::Incomplete)){
        l.aware=(h.flags&enemy_motion::Aware)!=0;l.awarenessTick=h.tick;
    }
    return a.Matches(body)&&scope==enemies::scopeVersion.load()?l:Life{};
}
class Journal {
    std::mutex guard_;
    std::array<Entry,512> rows_{};
    Id sequence_{},total_{},watch_{},inputScope_{},owner_{},lastAction_{};
    bool down_{},pending_{};Offer latest_{},saved_{};
    std::atomic<Id> lost_{};
    void Save(const Entry& r){rows_[total_++%rows_.size()]=r;if(r.press)watch_=total_;}
    void Flush(){
        if(!pending_)return;
        pending_=false;
        if(watch_&&total_-watch_<rows_.size()){
            auto& p=rows_[(watch_-1)%rows_.size()];
            Attach(p,latest_);
        }
        if(latest_.Same(saved_))return;
        bool busy{};const auto link=enemies::channel.TryContext(latest_.tick,&busy);
        if((!Solo()&&(busy||!link.Fresh(latest_.tick)))||enemies::scopeVersion.load()!=latest_.scope){++lost_;return;}
        Entry e{latest_.scope,latest_.tick,latest_.frame,guest_combat::Scope(link),link.host,false,0,latest_};
        e.solo=Solo();e.selected=latest_.found;
        Save(e);saved_=latest_;
    }
public:
    // The input snapshot never acquires a later finder answer, even on the same clock tick.
    static void Attach(Entry& p,const Offer& o){
        if(p.scope!=o.scope||p.frame!=o.frame||p.later.frame)return;
        const bool lateLabel=o.sequence==p.offer.sequence&&o.labels&&!p.offer.labels&&o.labelTick>=p.tick;
        if(!lateLabel&&(o.tick<p.tick||o.sequence<=p.seen))return;
        p.later=o;
    }
    void Find(Offer o,bool host){
        o.found=Read(o.candidate,o.scope,o.frame,host);
        std::unique_lock lock(guard_,std::try_to_lock);if(!lock){++lost_;return;}
        Flush();o.sequence=++sequence_;latest_=o;pending_=true;
    }
    void Label(Id scope,Id frame,Id controller,Actor shown,Id label,Id grabLabel,bool host){
        const Id at=GetTickCount64();
        const auto sample=Read(shown,scope,frame,host);
        std::unique_lock lock(guard_,std::try_to_lock);if(!lock){++lost_;return;}
        if(!pending_||latest_.scope!=scope||latest_.controller!=controller||latest_.frame!=frame)return;
        latest_.labelTick=at;latest_.presented=sample;
        latest_.shown=shown;latest_.labels=true;latest_.label=label;latest_.labelId=grabLabel;
        Flush();
    }
    static bool Recent(const Offer& o,Id scope,Id frame,Id now,Id controller){
        return scope&&o.scope==scope&&controller&&controller==o.controller&&o.frame&&frame>=o.frame&&
            frame-o.frame<=1&&now>=o.tick&&now-o.tick<=100;
    }
    static void Follow(Entry& e,Id now,Id move,Actor other,const shield_trace::Held& h,bool human){
        if(now<e.tick||now-e.tick>2500||e.firstHold)return;
        if(!e.move&&move&&other.id){e.move=move;e.moveAt=now;e.moveTarget=other.id;e.moveGeneration=other.handle.generation;}
        if(human&&h.state==shield_trace::Yes){e.firstHold=now;e.heldId=h.id;e.heldGeneration=h.victim.generation;}
    }
    static void ObserveLink(Entry& e,Id now,const shield_trace::Held& h){
        if(!e.firstHold||e.release)return;
        if(h.state==shield_trace::Unknown){++e.unknownReads;return;}
        if(h.state==shield_trace::No||h.id!=e.heldId||h.victim.generation!=e.heldGeneration)e.release=now;
        else{e.lastLinked=now;e.family=h.family;}
    }
    void Poll(void* vm,Id now){
        namespace input=tw_player_inputs::detail;
        const Id scope=enemies::scopeVersion.load(),frame=ordinary_transition::Frame(),player=mem::Player(0);
        if(!scope||!frame||!player||!input::image||!vm||!r15_context::OwnsIdleFrame()||!input::IsLocalContext(player))return;
        static constexpr Id grab=encounter_start::Sid("melee-grab");
        Id active{},controller{};const auto seat=mem::Seat(0);
        if(!input::Invoke(input::Command,vm,&grab,active)||active>1||!input::IsLocalContext(player)||
           !mem::Read(player+0x3108,controller)||mem::Seat(0)!=seat||mem::Resolve(seat)!=player)return;
        now=GetTickCount64();
        const stun_inputs::GrabSample sample{scope,now,frame,controller,seat.generation,active};
        std::unique_lock lock(guard_,std::try_to_lock);if(!lock){++lost_;return;}
        if(latest_.frame<frame)Flush();
        if(inputScope_!=scope||owner_!=seat.generation){inputScope_=scope;owner_=seat.generation;watch_=lastAction_=0;down_=false;}
        const bool press=active&&!down_;down_=active!=0;
        if(!press&&!watch_)return;
        if(press){
            bool busy{};const auto link=enemies::channel.TryContext(now,&busy);
            watch_=0;
            if((!Solo()&&(busy||!link.Fresh(now)))||scope!=enemies::scopeVersion.load()){++lost_;return;}
            Entry e{scope,now,frame,guest_combat::Scope(link),link.host,true};
            e.seen=sequence_;e.solo=Solo();e.playerId=guest_combat::Identify(player).id;e.playerGeneration=seat.generation;
            if(Recent(latest_,scope,frame,now,controller))e.offer=latest_;
            e.selected=Read(e.offer.shown.id?e.offer.shown:e.offer.candidate,scope,frame,e.host);
            const auto picked=e.offer.shown.id?e.offer.shown:e.offer.candidate;
            const auto stealth=r20_off_guard::stealthReads[picked.id%r20_off_guard::stealthReads.size()].load();
            if(picked.id&&stealth.actor==picked.id&&stealth.generation==picked.handle.generation&&
               stealth.player==seat.generation&&now>=stealth.tick&&now-stealth.tick<=100)e.stealth=stealth;
            const auto shot=clicker_reaction::ledger.LastShot(e.room,now,e.host);
            if(shot){
                e.wounded=Read({{shot->slot,shot->local.generation,0},e.host?shot->key.target.hostId:shot->key.target.guestId},scope,frame,e.host);
                if(e.wounded.target==shot->key.target){
                    e.serial=shot->key.serial;e.age=now-shot->at;e.shooterHost=shot->key.hostOrigin;
                    const auto& w=shot->Receiver()?shot->peer:shot->local;
                    const auto start=shot->Receiver()?shot->peerAt:w.firstTick;
                    const double travel=shot->Receiver()?tw_state::frames.oneWayMs.load():0.;
                    if(w.endTick)e.remaining=0;
                    else if(w.window.Valid()&&start&&now>=start&&travel>=0&&travel<clicker_reaction::NativeWindow::limit)
                        e.remaining=int(w.window.Aged(now-start+Id(std::ceil(travel))).milliseconds);
                }else e.wounded={};
            }
            Save(e);
        }
        auto& e=rows_[(watch_-1)%rows_.size()];
        if(total_-watch_>=rows_.size()||now<e.tick||(!e.firstHold&&now-e.tick>2500)||e.solo!=Solo()){watch_=0;return;}
        const auto action=carry::attempt.load();
        if(!e.construction.tick&&action.scope==e.scope&&action.player==e.playerId&&action.generation==e.playerGeneration&&
           action.tick>=e.tick&&action.tick<=now&&action.tick-e.tick<=2500)e.construction=action;
        const auto a=tw_player_paired::detail::Observe(mem::game,player,true);
        Id move{};Actor other{};std::array<mem::Handle,2> roles{};
        if(a.action.live&&a.action.generation!=lastAction_&&mem::Read(a.action.live+0x1108,roles)&&roles[0].generation==seat.generation&&mem::Resolve(roles[0])==player){
            other=guest_combat::Identify(mem::Resolve(roles[1]));
            if(other.handle.generation==roles[1].generation&&other.Matches(mem::Resolve(roles[1])))move=human_state::native::CachedName(a.action.live).value_or(0);
        }
        // Holder validates the controller and both links twice without the shield recorder.
        const auto held=shield_trace::Holder(player);
        const bool living=held.state==shield_trace::Yes&&(held.family==1||held.family==2)&&held.zero!=shield_trace::Yes;
        if(mem::Seat(0)!=seat||mem::Player(0)!=player||scope!=enemies::scopeVersion.load())return;
        if(!e.move&&move&&!e.firstHold)e.moveActionGeneration=a.action.generation;
        Follow(e,now,move,other,held,living);
        ObserveLink(e,now,held);
        if(move)lastAction_=a.action.generation;
        if(e.release)watch_=0;
    }
    std::string Json(){
        auto copy=std::make_unique<decltype(rows_)>();Id n{};
        {std::lock_guard lock(guard_);*copy=rows_;n=total_;}
        std::ostringstream o;o<<"{\"total\":"<<n<<",\"dropped\":"<<lost_.load()<<",\"rows\":[";
        const auto life=[&](const Life& a){
            if(!a.target){o<<"null";return;}
            o<<"{\"spawner\":"<<a.target.spawner<<",\"occurrence\":"<<a.target.occurrence<<",\"hostId\":"<<a.target.hostId
             <<",\"guestId\":"<<a.target.guestId<<",\"generation\":"<<a.generation<<",\"general\":"<<a.general
             <<",\"knee\":"<<a.knee<<",\"aware\":"<<a.aware<<",\"awarenessTick\":"<<a.awarenessTick<<'}';
        };
        const auto offer=[&](const Offer& f){
            o<<"\"finderTick\":"<<f.tick<<",\"finderFrame\":"<<f.frame<<",\"candidate\":"<<f.candidate.id
             <<",\"generation\":"<<f.candidate.handle.generation<<",\"handle\":"<<f.hadHandle<<",\"options\":"<<f.options
             <<",\"presentedTarget\":"<<f.shown.id<<",\"presentedGeneration\":"<<f.shown.handle.generation
             <<",\"grabLabel\":"<<f.label<<",\"grabOffered\":"<<(f.labels?int(f.label==f.labelId):-1)
             <<",\"finderState\":";life(f.found);
            o<<",\"labelTick\":"<<f.labelTick<<",\"labelState\":";life(f.presented);
            if(f.frame)stun_finder::WritePass(o,f.pass);
        };
        const Id start=n>copy->size()?n-copy->size():0;
        for(Id i=start;i<n;++i){
            const auto& e=(*copy)[i%copy->size()];const auto& f=e.offer;
            if(i!=start)o<<',';
            o<<"{\"tick\":"<<e.tick<<",\"frame\":"<<e.frame<<",\"scope\":"<<e.scope<<",\"host\":"<<e.host
             <<",\"hostBoot\":"<<e.room.hostBoot<<",\"guestBoot\":"<<e.room.guestBoot<<",\"run\":"<<e.room.run
             <<",\"encounter\":"<<e.room.encounter<<",\"press\":"<<e.press;
            o<<",\"solo\":"<<e.solo<<",";
            offer(f);
            o<<",\"selected\":";life(e.selected);
            if(e.press){
                if(e.later.frame){o<<",\"laterFinder\":{";offer(e.later);o<<'}';}
                o<<",\"finderEmpty\":"<<(f.frame?int(!f.hadHandle):-1)<<",\"handlerAccepted\":null";
                o<<",\"commandActive\":true,\"playerId\":"<<e.playerId<<",\"playerGeneration\":"<<e.playerGeneration
                 <<",\"moveActionGeneration\":"<<e.moveActionGeneration<<",\"lastLinked\":"<<e.lastLinked
                 <<",\"releaseObserved\":"<<e.release<<",\"family\":"<<e.family<<",\"unknownReads\":"<<e.unknownReads
                 <<",\"stealthTick\":"<<e.stealth.tick<<",\"stockStealth\":"<<(e.stealth.tick?int(e.stealth.stock):-1)
                 <<",\"stealthVeto\":"<<(e.stealth.tick?int(e.stealth.veto):-1);
                if(const auto& c=e.construction;c.tick)
                    o<<",\"constructorTick\":"<<c.tick<<",\"constructorMove\":"<<c.move<<",\"constructorTarget\":"<<c.target
                     <<",\"constructorTargetGen\":"<<c.targetGen<<",\"constructorAccepted\":"<<c.accepted<<",\"constructorGeneration\":"<<c.resultGen;
                o<<",\"lastShot\":";life(e.wounded);
                if(e.serial)o<<",\"serial\":"<<e.serial<<",\"shotByHost\":"<<e.shooterHost<<",\"localAgeMs\":"<<e.age<<",\"remainingEstimateMs\":"<<e.remaining;
                o<<",\"move\":"<<e.move<<",\"moveTick\":"<<e.moveAt<<",\"moveTarget\":"<<e.moveTarget<<",\"moveGeneration\":"<<e.moveGeneration
                 <<",\"firstHold\":"<<e.firstHold<<",\"heldId\":"<<e.heldId<<",\"heldGeneration\":"<<e.heldGeneration;
            }
            o<<'}';
        }
        return o.str()+"]}";
    }
};
inline Journal journal;
}
