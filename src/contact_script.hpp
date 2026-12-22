#pragma once
#include "contact_geometry.hpp"
#include "stock_feedback.hpp"
#include "perception_script.hpp"
#include "melee.hpp"

namespace standalone::r17_contact {
namespace sense=r17_perception;
using Actor=guest_combat::Actor;
using Copy=guest_combat::Copy;
using Map=enemy_animation::Map;
inline constexpr sense::Pin Flinch{"npc-flinch",0x637b10,40,0x08fa5d6bc058e24eULL};
inline std::atomic<Id> offers{},flinchesSeen{},stockReactions{},flinchUnobserved{},pairedHolds{};
enum Trace : unsigned { FlinchCalled=2,ReactionObserved=4,AlreadyReacting=8,PairedProtected=16,HandCrossed=32,OpeningQueued=64,ReactionExpired=128 };
inline void Record(Trace phase,Key key,Id move,Id source,Id elapsed=0){
    if(runner_trace::Runner(key.id))runner_trace::Push(runner_trace::Kind::ContactReaction,phase,key.id,move,source,
        {static_cast<float>(elapsed),static_cast<float>(key.generation),static_cast<float>(key.occurrence)});
}
inline bool Paired(const Map& map,bool host,Id now){
    r97_melee::VisualPhase phase{};
    bool ordinary=false;
    if(r97_melee::ActiveVisualPhase(host,map.scope,now,phase)&&phase.enemyActor==map.actor&&phase.enemyGeneration==map.generation&&
       phase.spawner==map.spawner&&phase.ordinal==map.occurrence&&(host?phase.hostId:phase.guestId)==map.id){
        ordinary=hits::OpeningMove(phase.name);
        if(!ordinary)return true;
    }
    const auto current=paired_melee::channel.Current();
    if(!host&&current.version==map.scope&&paired_melee::Protects(current,map,now)){
        if(!hits::OpeningMove(current.pair.move))return true;
        ordinary=true;
    }
    return !ordinary&&r97_melee::Owns(map.scope,map.id,now);
}
inline bool SameRoute(const nr_enemy::Link& old,Id version,Id now){
    const auto current=enemies::CurrentLink();
    return version&&enemies::scopeVersion.load()==version&&enemies::worldActive.load()&&native_join::shared.actorAllowed&&
        current.host==old.host&&current.Same(old)&&current.Fresh(now);
}
inline bool LiveRow(const nr_enemy::View& row,const nr_enemy::Link& link){
    return row.key&&row.key.run==link.run&&row.key.encounter==link.encounter&&row.alive&&row.peerAlive&&row.paired&&
        !row.killed&&!row.friendly&&row.peerId;
}
struct Candidate {
    Copy copy{};Actor local{};Map map{};Key key{};
};
inline bool CurrentGuest(const Candidate& c,const nr_enemy::Link& link,Id now){
    if(!c.key||link.host||guest_combat::captive::Protected(c.copy)||!SameRoute(link,c.map.scope,now)||native_join::native::Seat(0)!=c.local.handle||
       !c.local.Matches(native_join::native::Player(0))||!c.copy.actor.Matches(c.map.actor)||!enemy_animation::GuestControls(c.map))return false;
    const auto scope=guest_combat::Scope(link);
    const auto row=enemies::book.TrialView(c.map.spawner,c.map.occurrence);
    return row.AdmitsBody(c.copy.actor.id,c.copy.actor.handle.slot,c.copy.actor.handle.generation)&&
        LiveRow(row,link)&&row.key==c.copy.key&&row.peerId==c.copy.hostId&&row.peerId==c.map.peerId&&
        c.key==guest_combat::ContactKey(scope,c.copy);
}
struct Offer {Candidate candidate{};sense::Ray sight{};Id at{},swingUntil{};};
inline SRWLOCK offerLock=SRWLOCK_INIT;
inline Offer sharedOffer{};
inline std::atomic<bool> searchRequested{};
inline void Publish(const Offer& offer){
    AcquireSRWLockExclusive(&offerLock);sharedOffer=offer;ReleaseSRWLockExclusive(&offerLock);
}
// Also used by the game's two melee-target getters. No VM calls or waits for a trace occur in those hooks.
inline Id OpeningCandidate(bool activeSwing,Id now){
    if(!TryAcquireSRWLockShared(&offerLock))return 0;
    const auto offer=sharedOffer;ReleaseSRWLockShared(&offerLock);
    const auto& c=offer.candidate;
    if(!Recent(offer.at,now,150)||(activeSwing&&(!offer.swingUntil||now>offer.swingUntil)))return 0;
    const auto link=enemies::CurrentLink();
    if(!CurrentGuest(c,link,now)||Paired(c.map,false,now))return 0;
    Vec from{},to{};float yaw{},enemyYaw{};
    if(!sense::Root(native_join::native::Player(0),from,yaw)||!sense::Root(c.map.actor,to,enemyYaw)||
       !nr_runner::FacingReach(nr_runner::Sub(to,from),yaw)||
       !sense::ClearRay(offer.sight,c.key,c.copy.actor.id,c.copy.actor.handle.generation,from,to,now,350,.36f))return 0;
    return c.copy.actor.id;
}
class GuestOpening {
    Candidate target_{};
    sense::Ray ray_{},answer_{};
    nr_runner::Stroke stroke_{};
    Actor owner_{};
    Id version_{},sampled_{},searched_{},offered_{};

    Candidate Nearest(enemies::Game& game,const nr_enemy::Link& link,Id version,Id now,const Actor& local,Vec from,float yaw){
        Candidate best{};float distance=2.1f*2.1f;
        const auto size=(std::min)(enemy_animation::count.load(),static_cast<unsigned>(enemy_animation::Slots));
        for(unsigned i=0;i<size;++i){
            Map map{};Vec to{};float enemyYaw{};
            if(!enemy_animation::GetMap(i,map)||map.scope!=version||!map.peerId||map.id==local.id||
               !sense::Root(map.actor,to,enemyYaw))continue;
            const auto delta=nr_runner::Sub(to,from);const float squared=nr_runner::Norm2(delta);
            if(squared>=distance||!nr_runner::FacingReach(delta,yaw))continue;
            const auto npc=guest_combat::Identify(map.actor);
            if(!npc.id||npc.id!=map.id||npc.handle.generation!=map.generation)continue;
            const auto scope=guest_combat::Scope(link);
            const auto copy=guest_combat::copies.FindCopy(scope,npc);
            Candidate candidate{copy,local,map,guest_combat::ContactKey(scope,copy)};
            if(!CurrentGuest(candidate,link,now)||Paired(map,false,now)||
               !sense::Available(game,npc.id,melee_query::Read(game,npc.id)))continue;
            best=candidate;distance=squared;
        }
        return best;
    }
public:
    void Reset(){
        if(version_){*this={};Publish({});}
    }
    void Frame(enemies::Game& game,const nr_enemy::Link& link,Id version,Id now){
        if(!enemy_animation::count.load()||enemy_animation::host.load()){Reset();return;}
        if(!sense::CanUseProcessManager(enemies::base))return;
        const auto body=native_join::native::Player(0);
        const auto local=guest_combat::Identify(body);
        if(!local.id||native_join::native::Seat(0)!=local.handle||body==native_join::native::Player(1)){Reset();return;}
        if(local!=owner_||version_!=version){Reset();owner_=local;version_=version;}
        if(ray_.pending){
            sense::PollRay(game,enemies::base,ray_,now);
            if(!ray_.pending&&ray_.answered==now){
                answer_=ray_;
                if(!answer_.clear){offered_=0;Publish({});}
            }
        }
        if(game.Faulted()||(sampled_&&now>=sampled_&&now-sampled_<15))return;
        sampled_=now;
        Vec from{},to{};float yaw{},enemyYaw{};
        if(!sense::Root(body,from,yaw)){Reset();return;}
        Id move{};
        if(!sense::Query(game,melee_query::ActionName,{local.id},move)){Reset();return;}
        const bool opener=hits::OpeningMove(move);
        if(opener){
            const bool begins=stroke_.move!=move||stroke_.source!=local.id||stroke_.sourceGeneration!=local.handle.generation||now<stroke_.last;
            stroke_.Begin(move,local.id,local.handle.generation,now);
            if(begins){++nr_runner::openingSwings;nr_runner::claims.NewSwing(local.id,local.handle.generation,now);}
        }else stroke_={};
        if(searchRequested.exchange(false)||!searched_||now<searched_||now-searched_>=24||(target_.key&&guest_combat::captive::Protected(target_.copy))){
            searched_=now;
            const auto next=Nearest(game,link,version,now,local,from,yaw);
            if(next.key!=target_.key||next.map!=target_.map||next.copy.actor!=target_.copy.actor){
                if(offered_)Publish({});
                ray_={};answer_={};offered_=0;stroke_.have=false;stroke_.touchAt=0;
                if(next.key&&opener)++nr_runner::openers;
            }
            target_=next;
        }
        const auto& c=target_;
        if(!c.key||!CurrentGuest(c,link,now)||Paired(c.map,false,now)||!sense::Root(c.map.actor,to,enemyYaw)||
           !nr_runner::FacingReach(nr_runner::Sub(to,from),yaw)){
            if(offered_)Publish({});
            if(!c.key||!c.copy.actor.Matches(c.map.actor)){ray_={};answer_={};}
            offered_=0;stroke_.have=false;stroke_.touchAt=0;return;
        }
        const bool visible=sense::ClearRay(answer_,c.key,c.copy.actor.id,c.copy.actor.handle.generation,from,to,now,350,.36f);
        if(visible){
            if(!offered_)++offers;
            offered_=now;Publish({c,answer_,now,opener?now+85:0});
        }else if(offered_){offered_=0;Publish({});}
        if(!ray_.pending&&(!ray_.posted||now<ray_.posted||now-ray_.posted>=24))
            sense::KickRay(game,enemies::base,ray_,c.key,local.id,c.copy.actor.id,c.copy.actor.handle.generation,from,to,now);
        if(!opener||!Recent(stroke_.start,now,510))return;
        Id impact{};nr_runner::Frame frame{};frame.self=from;frame.target=to;frame.yaw=yaw;
        const auto read=[&](Id actor,Id joint,Vec& out){return sense::Joint(game,actor,joint,out);};
        if(!sense::Query(game,sense::ImpactJoint,{local.id},impact)||!ReadJoints(frame,local.id,c.copy.actor.id,move,impact,read)){
            stroke_.have=false;stroke_.touchAt=0;return;
        }
        if(stroke_.Observe(c.key,now,frame)){
            ++nr_runner::crossings;stroke_.touchAt=now;
            Record(HandCrossed,c.key,move,local.id,now-stroke_.start);
        }
        if(!MeasuredOpening(stroke_,c.key,answer_.key,offered_,now)||!visible)return;
        if(!CurrentGuest(c,link,game.Tick())||Paired(c.map,false,now)||!sense::Available(game,c.copy.actor.id,melee_query::Read(game,c.copy.actor.id)))return;
        if(guest_combat::copies.QueueContact(guest_combat::Scope(link),c.copy,12.f,now,guest_combat::channel,move,local,true,stroke_.start)){
            ++nr_runner::assistSent;Record(OpeningQueued,c.key,move,local.id,now-stroke_.start);
        }
    }
};
struct HostTarget {nr_enemy::View row{};Actor actor{};Map map{};};
inline HostTarget ResolveHost(enemies::Game& game,const nr_enemy::Link& link,Id version,Key key,Id now){
    if(!link.host||!key||key.occurrence>UINT16_MAX||key.host!=link.hostBoot||key.peer!=link.joinBoot||
       key.run!=link.run||key.encounter!=link.encounter||!SameRoute(link,version,now))return {};
    const auto row=enemies::book.TrialView(key.spawner,static_cast<std::uint16_t>(key.occurrence));
    if(!LiveRow(row,link)||row.key.book!=key.book||row.key.id!=key.id)return {};
    const auto binding=enemies::Resolve(game.context,row.key);
    const auto actor=guest_combat::Identify(binding.actor);
    if(!binding||binding.id!=key.id||binding.generation!=key.generation||actor.id!=key.id||
       actor.handle.generation!=key.generation||!actor.Matches(binding.actor))return {};
    return {row,actor,enemy_animation::Mapping(binding,row.key,version,row.peerId)};
}
inline bool StillHost(const HostTarget& target,const nr_enemy::Link& link,Id now){
    const auto& map=target.map;
    const auto row=enemies::book.TrialView(map.spawner,map.occurrence);
    return link.host&&SameRoute(link,map.scope,now)&&LiveRow(row,link)&&row.key==target.row.key&&row.peerId==map.peerId&&
        row.AdmitsBody(map.id,target.actor.handle.slot,map.generation)&&target.actor.id==map.id&&
        target.actor.handle.generation==map.generation&&target.actor.Matches(map.actor);
}
// A natural stock reaction can precede this script callback. Never interrupt it
// to invoke the fallback, and report registered reactions separately from calls.
inline bool Reaction(const melee_query::Reading& read,Id npc){
    return read.valid&&read.move&&sense::HitReaction(read.move)&&!nr_enemy::interaction::frames::SyncMove(read.move)&&
        (!read.defender||read.defender==npc)&&read.attacker!=npc;
}
class HostFeedback {
    struct Watch {Key key{};HostTarget target{};Id at{},sampled{},before{};};
    std::array<Watch,encounter_join::MaxEnemies> watched_{};
    bool watching_{};
    static bool Waiting(){
        auto& feedback=nr_runner::feedback;
        std::lock_guard guard(feedback.mutex);
        return std::any_of(feedback.pending.begin(),feedback.pending.end(),[](const auto& item){return bool(item.key);});
    }
    void ReadReactions(enemies::Game& game,const nr_enemy::Link& link,Id now){
        if(!watching_)return;
        watching_=false;
        for(auto& watch:watched_){
            if(!watch.key)continue;
            if(!Recent(watch.at,now,350)||!StillHost(watch.target,link,now)){
                if(now>=watch.at&&now-watch.at>350){
                    ++flinchUnobserved;Record(ReactionExpired,watch.key,watch.before,0,now-watch.at);
                }
                watch={};continue;
            }
            if(now>watch.at&&(!watch.sampled||now-watch.sampled>=24)){
                watch.sampled=now;
                const auto seen=melee_query::Read(game,watch.key.id);
                if(seen.move!=watch.before&&Reaction(seen,watch.key.id)&&StillHost(watch.target,link,game.Tick())){
                    ++flinchesSeen;Record(ReactionObserved,watch.key,seen.move,seen.attacker,now-watch.at);
                    watch={};continue;
                }
            }
            watching_=true;
        }
    }
    void React(enemies::Game& game,const nr_enemy::Link& link,Key key,const HostTarget& target,Id now,Id stockSerial=0){
        const auto read=melee_query::Read(game,key.id);
        if(!read.valid)return;
        if(Reaction(read,key.id)){
            ++stockReactions;Record(AlreadyReacting,key,read.move,read.attacker);return;
        }
        if(Paired(target.map,true,now)||!sense::Available(game,key.id,read)||(read.move&&read.defender==key.id)){
            ++pairedHolds;Record(PairedProtected,key,read.move,read.attacker);return;
        }
        std::uintptr_t component{};float hp{};Id result{};
        if(!guest_combat::ReadHealth(enemies::base,target.actor,target.map.actor,0,component,hp)||hp<=0||
           !StillHost(target,link,game.Tick())||Paired(target.map,true,now))return;
        struct AudioTarget {
            std::uintptr_t prior;Id serial;
            ~AudioTarget(){r15_audio::SetStockFlinchSerial(serial);r15_audio::SetContactVictim(prior);}
        };
        {
            const AudioTarget audio{r15_audio::SetContactVictim(target.map.actor),r15_audio::SetStockFlinchSerial(stockSerial)};
            if(!sense::Query(game,Flinch,{key.id},result))return;
        }
        ++nr_runner::nativeFeedback;Record(FlinchCalled,key,read.move,0);
        if(target.row.slot<watched_.size()){
            watched_[target.row.slot]={key,target,now,0,read.move};watching_=true;
        }
    }
    void Unknown(enemies::Game& game,const nr_enemy::Link& link,Id version,Id now){
        namespace stock=r18_stock_feedback;
        const auto hit=stock::queue.Next(now);if(!hit.key)return;
        const auto target=ResolveHost(game,link,version,hit.key,now);
        const auto seat=native_join::native::Seat(1);
        const auto body=native_join::native::Resolve(seat);
        const auto peer=guest_combat::Identify(body);
        const auto sourceCurrent=[&]{
            return peer.id==hit.source&&peer.handle==seat&&seat.generation==hit.generation&&peer.Matches(body)&&
                animation::OwnedEncounterPartner(seat,body,link.run);
        };
        bool live=target.actor.id&&sourceCurrent();
        bool protectedNow=false,reacting=false;
        melee_query::Reading victim{};
        if(live){
            const auto owner=melee_query::Read(game,peer.id);
            victim=melee_query::Read(game,hit.key.id);
            Id ownerFinishing{},victimFinishing{};
            live=owner.valid&&victim.valid&&sense::Query(game,sense::InFinisher,{peer.id},ownerFinishing)&&
                sense::Query(game,sense::InFinisher,{hit.key.id},victimFinishing)&&StillHost(target,link,game.Tick())&&sourceCurrent();
            protectedNow=Paired(target.map,true,now)||ownerFinishing||victimFinishing||
                r97_melee::PairedAction(owner.move)||r97_melee::PairedAction(victim.move);
            reacting=Reaction(victim,hit.key.id);
        }
        const auto decision=stock::Classify(hit,now,live,protectedNow,reacting);
        if(decision==stock::Decision::Protected)Record(PairedProtected,hit.key,0,hit.source);
        if(decision==stock::Decision::AlreadyReacting){
            ++stockReactions;Record(AlreadyReacting,hit.key,victim.move,victim.attacker);
        }
        if(stock::queue.Observe(hit,now,decision)&&sourceCurrent()&&StillHost(target,link,game.Tick()))
            React(game,link,hit.key,target,now,hit.serial);
    }
public:
    void Reset(){
        if(watching_){watched_={};watching_=false;}
        r18_stock_feedback::queue.Clear();
    }
    void Frame(enemies::Game& game,const nr_enemy::Link& link,Id version,Id now){
        if((!watching_&&!r18_stock_feedback::queue.Has()&&!Waiting())||!sense::CanUseProcessManager(enemies::base))return;
        ReadReactions(game,link,now);
        if(game.Faulted())return;
        const auto key=nr_runner::feedback.Take(now);
        if(key){
            const auto target=ResolveHost(game,link,version,key,now);
            if(target.actor.id)React(game,link,key,target,now);
        }
        if(!game.Faulted()&&r18_stock_feedback::queue.Has())Unknown(game,link,version,now);
    }
};
inline GuestOpening guest;
inline HostFeedback host;
inline void Script(void* context,Id now,bool held){
    const auto link=enemies::CurrentLink();const auto version=enemies::scopeVersion.load();
    if(held||!context||!version||!enemies::worldActive.load()||!native_join::shared.actorAllowed||!link.Fresh(now)){
        guest.Reset();host.Reset();return;
    }
    enemies::Game game{context};
    if(link.host){guest.Reset();host.Frame(game,link,version,now);}
    else {host.Reset();guest.Frame(game,link,version,now);}
}
inline std::string Status(){
    std::ostringstream out;
    out<<"{\"openingSwings\":"<<nr_runner::openingSwings<<",\"visibleOpeningOffers\":"<<offers
       <<",\"handCrossings\":"<<nr_runner::crossings<<",\"measuredOpenersSent\":"<<nr_runner::assistSent
       <<",\"stockFlinchCalls\":"<<nr_runner::nativeFeedback<<",\"subsequentReactionsObserved\":"<<flinchesSeen
       <<",\"alreadyInReaction\":"<<stockReactions<<",\"protectedActions\":"<<pairedHolds
       <<",\"flinchesWithoutActionReadback\":"<<flinchUnobserved<<",\"unnamedStockDebits\":"<<r18_stock_feedback::queue.posted
       <<",\"unnamedProtected\":"<<r18_stock_feedback::queue.protectedHits<<",\"unnamedLost\":"<<r18_stock_feedback::queue.lost
       <<",\"unnamedAlreadyReacting\":"<<r18_stock_feedback::queue.alreadyReacting
       <<",\"unnamedReady\":"<<r18_stock_feedback::queue.ready<<",\"unnamedOverflow\":"<<r18_stock_feedback::queue.overflow<<"}";
    return out.str();
}
}
