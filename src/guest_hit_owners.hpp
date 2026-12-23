#pragma once
#include "hit_wire.hpp"
#include "off_guard_core.hpp"
#include "finishing_moves.hpp"
#include <atomic>
#include "lib/join-run/native_memory.hpp"
#include "lib/enemy/types.hpp"

namespace standalone::guest_combat {
namespace native=native_join::native;
inline bool InfectedHealthTarget(std::uintptr_t image,std::uintptr_t body){
    std::uintptr_t table{};
    return image&&body&&native::Read(body,table)&&table==image+r20_off_guard::InfectedTable;
}
inline bool NativeFinisherMarker(hits::Cause measured,float amount){
    return measured==hits::Cause::MeasuredMelee&&amount>=15000.f&&amount<=20000.f;
}
struct Actor {
    native::Handle handle{};
    std::uint64_t id{};
    bool operator==(const Actor&)const=default;
    enum class BindingCheck {Bound,NoBody,NoEntity,Handle,UnreadableSlot,Slot,UnreadableEntity,Entity,FinalHandle};
    BindingCheck CheckBinding(std::uintptr_t who,native::Resolution* observation=nullptr)const {
        std::uintptr_t entry{};std::uint64_t current{};
        if(!who)return BindingCheck::NoBody;
        if(!id)return BindingCheck::NoEntity;
        if((observation?native::ResolveObserved(handle,*observation):native::Resolve(handle))!=who)return BindingCheck::Handle;
        if(!native::Read(who+0x80,entry))return BindingCheck::UnreadableSlot;
        if(entry!=handle.slot)return BindingCheck::Slot;
        if(!native::Read(who+0xc0,current))return BindingCheck::UnreadableEntity;
        if(current!=id)return BindingCheck::Entity;
        return native::Resolve(handle)==who?BindingCheck::Bound:BindingCheck::FinalHandle;
    }
    bool Matches(std::uintptr_t who)const {return CheckBinding(who)==BindingCheck::Bound;}
    bool StillSameOrRetired()const{
        std::uintptr_t occupant{};
        return native::Read(handle.slot+8,occupant)&&(!occupant||Matches(occupant));
    }
};
inline Actor Identify(std::uintptr_t who){
    Actor a;
    if(!who||(who&7)||!native::Read(who+0x80,a.handle.slot)||!native::Read(who+0x94,a.handle.generation)||
        !native::Read(who+0xc0,a.id)||!a.Matches(who))return {};
    return a;
}
// The handle follows a relocation. Check both directions so a reused address,
// a different handle with the same generation, or a stale ID cannot pass.
inline bool EnrolledBody(const nr_enemy::View& v,std::uintptr_t actor,std::uint64_t id,std::uint32_t generation){
    if(!v.enrolledHandle)return true;
    const auto body=Identify(actor);
    return body.id==id&&body.handle.generation==generation&&v.AdmitsBody(id,body.handle.slot,generation);
}
inline constexpr std::uintptr_t HealthVtable=0x2fc1050;
// Both endpoints use r97's integer and fractional current HP and its three native maximum-health terms.
inline bool ReadHealth(std::uintptr_t base,const Actor& victim,std::uintptr_t address,std::uintptr_t expectedComponent,
                       std::uintptr_t& component,float& value,float* capacity=nullptr,bool selection=false){
    component=0;value=0;std::uintptr_t storage{},again{};
    std::array<std::uint8_t,0x58> bytes{};
    if(!victim.Matches(address)||!native::Read(address+0x610,storage)||!storage||(storage&7)||(expectedComponent&&storage!=expectedComponent)||
       !native::Read(storage,bytes))return false;
    const auto field=[&]<class T>(std::size_t at){T out{};std::memcpy(&out,bytes.data()+at,sizeof(out));return out;};
    const auto hp=field.template operator()<int>(0x40);
    const float fraction=field.template operator()<float>(0x44);
    const auto maximum=std::int64_t(field.template operator()<int>(0x4c))+field.template operator()<int>(0x50)+
                       field.template operator()<int>(0x54);
    if(field.template operator()<std::uintptr_t>(0)!=base+HealthVtable||field.template operator()<float>(0x3c)!=0.f||
       (!selection&&hp<0)||maximum<=0||maximum>1000000||!std::isfinite(fraction)||fraction<0||fraction>=1||
       !native::Read(address+0x610,again)||again!=storage||!victim.Matches(address))return false;
    component=storage;value=static_cast<float>((std::min)(std::int64_t(hp),maximum))+fraction;
    if(selection&&value<0)value=0;
    if(capacity)*capacity=static_cast<float>(maximum);return true;
}
inline std::uintptr_t VerifiedDeathBody(std::uintptr_t base,std::uint64_t id,const hits::Stamp& stamp){
    if(!stamp||!id)return 0;
    const Actor expected{{stamp.entry,stamp.generation,0},id};
    const auto body=native::Resolve(expected.handle);
    std::uintptr_t component{};float hp{};
    return ReadHealth(base,expected,body,stamp.component,component,hp)&&component==stamp.component?body:0;
}
struct Copy {
    nr_enemy::Key key{};Actor actor{};std::uint64_t hostId{};std::uintptr_t component{};bool eligible{};
    hits::Target Target()const{return {key.spawner,key.occurrence,actor.id,hostId};}
};
inline hits::BulletOrigin BulletOwner(const Copy& target,const Actor& source){
    return {{source.handle.slot,source.handle.generation,source.id},
            {target.key.book,target.actor.handle.generation,target.actor.handle.slot,target.component}};
}
inline nr_runner::Key ContactKey(hits::Scope scope,const Copy& c){
    return {scope.hostBoot,scope.guestBoot,c.actor.id,c.key.spawner,scope.run,scope.encounter,c.key.book,c.actor.handle.generation,c.key.occurrence};
}
struct Fight {
    hits::Scope scope{};std::uint64_t move{};Actor local{},victim{};nr_enemy::Key key{};std::uint64_t hostId{},at{};bool offensive{};
    std::uint64_t episode{};std::uintptr_t component{};
    explicit operator bool()const{return move&&local.id&&victim.id&&hostId&&key&&scope;}
};
inline constexpr hits::Time ActionFreshMs=200;
inline bool MultiHitFinish(std::uint64_t move){return move==nr_runner::Sid("operation-ground-and-pound-finisher-sync");}

// A network lapse cannot turn a certified copy back into an independently
// damageable NPC. Only the native handle generation and encounter own the entry.
class ProtectedCopies {
    std::array<Copy,encounter_join::MaxEnemies> copies_{};
    hits::Scope scope_{};
    std::mutex mutex_;
    using MeleeFilter=bool(*)(const Copy&);
    MeleeFilter filter_{};
    bool Protected(const Copy& c)const{return filter_&&filter_(c);}
    using SeatReader=native::Handle(*)();
    using RosterReader=nr_enemy::View(*)(const nr_enemy::Key&);
    std::atomic<SeatReader> readSeat_{};
    std::atomic<RosterReader> readRoster_{};
    bool CurrentOwner(const Actor& local)const{
        const auto reader=readSeat_.load(std::memory_order_acquire);
        return local.Matches(native::Resolve(reader?reader():local.handle));
    }
    bool CurrentTarget(const Copy& c)const{
        const auto reader=readRoster_.load(std::memory_order_acquire);
        if(!reader)return true;
        const auto row=reader(c.key);
        return row.key==c.key&&row.AdmitsBody(c.actor.id,c.actor.handle.slot,c.actor.handle.generation)&&
            row.paired&&row.peerAlive&&row.alive&&!row.friendly&&row.peerId==c.hostId;
    }
    Fight fight_{};
    std::uint64_t nextEpisode_{};
    struct EarlyFinish {Copy copy{};Actor owner{};float amount{};std::uint64_t at{};bool practice{},sent{},directNative{};};
    struct FinishClaim {Actor owner{},victim{};std::uintptr_t component{};std::uint64_t episode{};};
    std::array<FinishClaim,encounter_join::MaxEnemies> practiceClaims_{};
    std::array<EarlyFinish,8> early_{};
    static constexpr std::uint64_t FinishLeadMs=120;
    struct Terminal {nr_enemy::Key key{};Actor victim{};std::uint64_t hostId{},episode{};bool nativeDebitIssued{};};
    std::array<Terminal,encounter_join::MaxEnemies> finishes_{};
    // A finishing contact can retire its native body before the callback returns.
    // Keep the original actor and timestamp until the independent NPC death readback.
    struct PendingHealthOnly {Copy copy{};unsigned slot{};hits::Time at{};float amount{};bool measured{};};
    std::array<PendingHealthOnly,32> pendingHealth_{};
    unsigned pendingHealthCount_{};
    struct Projectile {Actor local{};std::uintptr_t body{};std::uint64_t id{},at{},reactionItem{};std::uint32_t generation{};};
    std::array<Projectile,24> projectiles_{};
    unsigned nextProjectile_{};
    static bool LiveCopy(const Copy& c,const Copy& expected){
        if(!c.eligible||!c.hostId||c.hostId!=expected.hostId||c.key!=expected.key||c.actor!=expected.actor||
           !c.component||c.component!=expected.component)return false;
        std::uintptr_t component{};const auto body=native::Resolve(c.actor.handle);
        return c.actor.Matches(body)&&native::Read(body+0x610,component)&&component==c.component;
    }
    EarlyFinish* Early(const Copy& c,const Actor& owner,bool practice,std::uint64_t now){
        for(auto& item:early_)if(item.at&&now>=item.at&&now-item.at<=FinishLeadMs&&item.copy.key==c.key&&
            item.copy.actor==c.actor&&item.copy.hostId==c.hostId&&item.copy.component==c.component&&
            item.owner==owner&&item.practice==practice)return &item;
        return nullptr;
    }
    EarlyFinish* EmptyEarly(std::uint64_t now){
        for(auto& item:early_)if(!item.at||now<item.at||now-item.at>FinishLeadMs)return &item;
        return nullptr;
    }
public:
    ProtectedCopies()=default;
    explicit ProtectedCopies(MeleeFilter filter):filter_(filter){}
    void SetReaders(SeatReader seat,RosterReader roster){readRoster_.store(roster);readSeat_.store(seat);}
    void Select(hits::Scope next){
        std::lock_guard lock(mutex_);
        if(next!=scope_){scope_=next;copies_={};finishes_={};pendingHealth_={};pendingHealthCount_=0;fight_={};early_={};practiceClaims_={};projectiles_={};nextProjectile_=0;}
    }
    void Remember(hits::Scope scope,const nr_enemy::View& view,const Actor& actor){
        if(!scope||!view.key||!view.paired||view.friendly||!view.alive||!actor.handle.slot||!actor.handle.generation||
           actor.id!=view.key.id||!view.AdmitsBody(actor.id,actor.handle.slot,actor.handle.generation)||
           view.key.run!=scope.run||view.key.encounter!=scope.encounter||view.slot>=copies_.size())return;
        std::uintptr_t component{};
        const auto who=native::Resolve(actor.handle);
        if(!actor.Matches(who))return;
        native::Read(who+0x610,component);
        std::lock_guard lock(mutex_);
        if(scope!=scope_)return;
        auto& old=copies_[view.slot];
        // A recycled allocation can retain the game ID. Only a new roster key
        // may bind the next native generation to this encounter spawn.
        if(old.key==view.key&&old.actor!=actor)return;
        old={view.key,actor,view.peerAlive?view.peerId:0,component,true};
    }
    void Observe(hits::Scope scope,const nr_enemy::View& view){
        std::lock_guard lock(mutex_);
        if(scope!=scope_||view.slot>=copies_.size())return;
        auto& prior=copies_[view.slot];
        if(prior.key!=view.key)prior={};
        else if(!view.alive||view.friendly){prior.eligible=false;prior.hostId=0;}
        else if(view.paired){prior.eligible=true;prior.hostId=view.peerAlive?view.peerId:0;}
        else prior.hostId=0;
    }
    Copy FindCopy(hits::Scope scope,const Actor& actor){
        std::lock_guard lock(mutex_);
        if(actor.id&&scope&&scope==scope_)for(const auto& c:copies_)if(c.eligible&&c.actor==actor)return c;
        return {};
    }
    nr_enemy::Key Find(hits::Scope scope,const Actor& actor){return FindCopy(scope,actor).key;}
    std::uint64_t QueueMeasured(hits::Scope scope,const Copy& copy,const Actor& player,hits::Cause cause,hits::HealthChange change,
                       std::uint64_t now,hits::Channel& channel,hits::FinisherStage stage={},hits::Blow physical={}){
        if(!change.Valid()||!CurrentOwner(player)||!CurrentTarget(copy))return false;
        std::lock_guard lock(mutex_);
        if(!scope||scope_!=scope)return false;
        for(const auto& bound:copies_)if(LiveCopy(bound,copy)){
            if((cause==hits::Cause::MeasuredMelee||cause==hits::Cause::SwitchbladeFinishHealth)&&Protected(copy))return 0;
            return channel.QueueMeasured(scope,copy.Target(),cause,change,now,stage,physical);
        }
        return false;
    }
    std::uint64_t QueueMeasuredImpact(hits::Scope scope,const Copy& copy,const Actor& player,float raw,
                                      const hits::BulletImpact& impact,hits::HealthChange change,hits::Time now,hits::Channel& channel){
        if(!scope||!change.Valid()||!CurrentOwner(player)||!CurrentTarget(copy))return 0;
        std::lock_guard lock(mutex_);
        if(scope!=scope_)return 0;
        for(const auto& bound:copies_)if(LiveCopy(bound,copy))return channel.QueueMeasuredImpact(scope,copy.Target(),raw,impact,change,now);
        return 0;
    }
    bool ReportHealthOnly(hits::Scope scope,const Copy& copy,const Actor& player,float amount,bool measured,
                          hits::Time now,hits::Channel& channel){
        if(!now||!scope||!copy.hostId||!hits::HealthOnlyMeleeAmount(amount)||!CurrentOwner(player))return false;
        const auto reader=readRoster_.load(std::memory_order_acquire);
        if(reader){
            const auto row=reader(copy.key);
            if(!row.AdmitsBody(copy.actor.id,copy.actor.handle.slot,copy.actor.handle.generation)||
               row.key!=copy.key||!row.paired||row.friendly||row.peerId!=copy.hostId||
               (!row.peerAlive&&!row.guestDeathReported)||(measured&&!row.alive&&!row.guestDeathReported))return false;
        }
        std::lock_guard lock(mutex_);
        if(scope!=scope_)return false;
        for(unsigned i=0;i<copies_.size();++i){
            const auto& bound=copies_[i];
            if(bound.key!=copy.key||bound.actor!=copy.actor||bound.component!=copy.component||
               (bound.hostId&&bound.hostId!=copy.hostId))continue;
            if(Protected(copy))return false;
            if(measured&&channel.QueueHealthOnly(scope,copy.Target(),amount,now,now))return true;
            for(auto& pending:pendingHealth_){
                if(pending.at&&now>=pending.at&&now-pending.at<hits::LifeMs)continue;
                if(!pending.at)++pendingHealthCount_;
                pending={copy,i,now,amount,measured};return true;
            }
            break;
        }
        return false;
    }
    void FlushHealthOnly(hits::Scope scope,const nr_enemy::View& view,hits::Time now,hits::Channel& channel){
        std::lock_guard lock(mutex_);
        if(!pendingHealthCount_||scope!=scope_)return;
        for(auto& pending:pendingHealth_){
            if(!pending.at)continue;
            bool discard=now<pending.at||now-pending.at>=hits::LifeMs;
            if(!discard&&pending.slot==view.slot){
                const auto& bound=copies_[pending.slot];
                discard=!view.AdmitsBody(bound.actor.id,bound.actor.handle.slot,bound.actor.handle.generation)||
                    view.key!=pending.copy.key||view.friendly||!view.paired||view.peerId!=pending.copy.hostId||
                    bound.actor!=pending.copy.actor||bound.component!=pending.copy.component||!bound.actor.StillSameOrRetired()||Protected(pending.copy);
                if(!discard&&(pending.measured||(view.killed&&view.guestDeathReported)))
                    discard=channel.QueueHealthOnly(scope,pending.copy.Target(),pending.amount,pending.at,now);
            }
            if(discard){pending={};--pendingHealthCount_;}
        }
    }
    Copy ForComponent(hits::Scope scope,std::uintptr_t component){
        std::lock_guard lock(mutex_);
        if(!component||!scope||scope!=scope_)return {};
        // The retail finishing call is rare. Recover a replacement between two script ticks
        // by checking the live actor, rather than granting its old component the new lease.
        for(unsigned pass=0;pass<2;++pass)for(auto& c:copies_)if(c.eligible&&((c.component==component)==(pass==0))){
            const auto body=native::Resolve(c.actor.handle);std::uintptr_t current{};
            if(c.actor.Matches(body)&&native::Read(body+0x610,current)){
                c.component=current;if(current==component)return c;
            }
        }
        return {};
    }
    void RefreshComponent(hits::Scope scope,const nr_enemy::View& view,const Actor& actor){
        const auto body=native::Resolve(actor.handle);std::uintptr_t current{};
        if(!actor.Matches(body)||!native::Read(body+0x610,current))return;
        std::lock_guard lock(mutex_);
        if(scope!=scope_||view.slot>=copies_.size())return;
        auto& c=copies_[view.slot];
        if(c.key==view.key&&c.actor==actor)c.component=current;
    }
    Actor At(hits::Scope scope,const nr_enemy::View& view){
        std::lock_guard lock(mutex_);
        if(scope!=scope_||view.slot>=copies_.size()||view.key!=copies_[view.slot].key)return {};
        const auto& cached=copies_[view.slot].actor;
        return cached.Matches(native::Resolve(cached.handle))?cached:Actor{};
    }
    void ForgetFight(){std::lock_guard lock(mutex_);fight_={};early_={};}
    template<class ReadAction> auto DefenderFinish(hits::Scope scope,const Actor& player,std::uint64_t now,ReadAction&& read){
        using Reading=decltype(read(std::uint64_t{}));
        std::array<Copy,8> waiting{};unsigned count{};
        {
            std::lock_guard lock(mutex_);
            if(scope!=scope_||!scope||!player.id)return Reading{};
            for(const auto& hit:early_)if(hit.at&&!hit.practice&&hit.owner==player&&now>=hit.at&&now-hit.at<=FinishLeadMs)
                waiting[count++]=hit.copy;
        }
        for(unsigned i=0;i<count;++i){
            const auto& c=waiting[i];
            if(!CurrentOwner(player)||!CurrentTarget(c)||!LiveCopy(FindCopy(scope,c.actor),c)||Protected(c))continue;
            const auto action=read(c.actor.id);
            if(action.valid&&TerminalMove(action.move)&&action.attacker==player.id&&action.defender==c.actor.id)return action;
        }
        return Reading{};
    }
    bool RecordFight(hits::Scope scope,const nr_enemy::View& view,const Actor& local,std::uint64_t move,
                     std::uint64_t attacker,std::uint64_t defender,std::uint64_t now,Fight* opened=nullptr){
        std::lock_guard lock(mutex_);
        if(scope!=scope_)return false;
        const auto previous=fight_;fight_={};
        if(previous&&!move)early_={};
        if(!scope||!move||!view.key||!view.paired||!view.alive||!view.peerAlive||view.friendly||!view.peerId||
           !local.id||local.id==view.key.id||view.slot>=copies_.size())return false;
        const bool offensive=attacker==local.id&&defender==view.key.id;
        if(!offensive&&(defender!=local.id||attacker!=view.key.id))return false;
        const auto& c=copies_[view.slot];
        if(!c.eligible||c.key!=view.key||c.hostId!=view.peerId||c.actor.id!=view.key.id)return false;
        const bool same=previous&&previous.move==move&&previous.local==local&&previous.victim==c.actor&&previous.key==c.key&&
            previous.hostId==c.hostId&&previous.offensive==offensive&&previous.component==c.component;
        fight_={scope,move,local,c.actor,c.key,c.hostId,now,offensive,same?previous.episode:++nextEpisode_,c.component};
        if(opened&&!same)*opened=fight_;
        for(auto& item:early_)if(item.at&&(!offensive||item.owner!=local||item.copy.key!=c.key||item.copy.actor!=c.actor||
            item.copy.hostId!=c.hostId||item.copy.component!=c.component||(!TerminalMove(move)&&!MultiHitFinish(move)&&!item.directNative)))item={};
        return offensive;
    }
    Fight CurrentFight(hits::Scope scope,native::Handle seat,std::uint64_t now,bool bothDirections=false){
        Fight result;
        {
            std::lock_guard lock(mutex_);
            if(scope_!=scope||fight_.scope!=scope||!fight_||(!bothDirections&&!fight_.offensive)||now<fight_.at||
               now-fight_.at>ActionFreshMs)return {};
            result=fight_;
        }
        const auto copy=FindCopy(scope,result.victim);
        return copy.key==result.key&&copy.hostId==result.hostId&&copy.component==result.component&&CurrentOwner(result.local)&&CurrentTarget(copy)&&result.local.Matches(native::Resolve(seat))&&
            result.victim.Matches(native::Resolve(result.victim.handle))?result:Fight{};
    }
    bool QueueTerminal(hits::Scope scope,const Copy& target,const Fight& fight,std::uint64_t now,hits::Channel& channel,bool* nativeDebit=nullptr){
        if(nativeDebit)*nativeDebit=false;
        if(!CurrentOwner(fight.local)||!CurrentTarget(target))return false;
        std::lock_guard lock(mutex_);
        if(!scope||scope!=scope_||!fight_||!fight_.offensive||!fight.offensive||fight_.scope!=fight.scope||fight_.key!=fight.key||fight_.local!=fight.local||
           fight_.victim!=fight.victim||fight_.move!=fight.move||fight_.hostId!=fight.hostId||fight_.episode!=fight.episode||
           !fight.local.Matches(native::Resolve(fight.local.handle))||now<fight_.at||now-fight_.at>ActionFreshMs)
            return false;
        for(unsigned i=0;i<copies_.size();++i){
            const auto& c=copies_[i];
            if(!LiveCopy(c,target))continue;
            auto& previous=finishes_[i];
            if(previous.key==c.key&&previous.victim==c.actor&&previous.hostId==c.hostId&&previous.episode==fight.episode){
                if(nativeDebit&&!previous.nativeDebitIssued){previous.nativeDebitIssued=true;*nativeDebit=true;}
                return false;
            }
            if(Protected(c)||!channel.QueueFinisher(scope,c.Target(),now,fight.move))return false;
            previous={c.key,c.actor,c.hostId,fight.episode,nativeDebit!=nullptr};
            if(nativeDebit)*nativeDebit=true;
            return true;
        }
        return false;
    }
    std::uint64_t QueueBullet(hits::Scope scope,const Copy& target,const Actor& source,float amount,
                              const hits::BulletImpact& bullet,std::uint64_t now,hits::Channel& channel){
        if(!CurrentOwner(source)||!CurrentTarget(target))return 0;
        std::lock_guard lock(mutex_);
        if(scope!=scope_||!scope||!target.hostId)return 0;
        for(const auto& c:copies_)if(LiveCopy(c,target)&&source.Matches(native::Resolve(source.handle)))
            return channel.QueueBullet(scope,c.Target(),amount,now,bullet,bullet.world?BulletOwner(c,source):hits::BulletOrigin{});
        return 0;
    }
    bool QueueWeaponMelee(hits::Scope scope,const Copy& target,const Actor& source,float amount,
                          const hits::MeleeImpact& impact,std::uint64_t now,hits::Channel& channel){
        if(!CurrentOwner(source)||!CurrentTarget(target))return false;
        std::lock_guard lock(mutex_);
        if(!scope||scope!=scope_||!target.hostId)return false;
        for(const auto& c:copies_)if(LiveCopy(c,target)&&source.Matches(native::Resolve(source.handle))){
            if(Protected(c))return false;
            const auto send=[&]{return !Protected(c)&&channel.QueueWeaponMelee(scope,c.Target(),amount,now,impact)!=0;};
            // The contact sampler can already have claimed this particular opening swing.
            const bool matched=fight_&&fight_.offensive&&fight_.local==source&&fight_.key==c.key&&fight_.victim==c.actor&&
                now>=fight_.at&&now-fight_.at<=ActionFreshMs;
            if(!matched||hits::OpeningMove(fight_.move))
                return nr_runner::claims.Native(ContactKey(scope,c),source.id,source.handle.generation,now,send);
            return send();
        }
        return false;
    }
    bool QueueContact(hits::Scope scope,const Copy& target,float amount,std::uint64_t now,hits::Channel& channel,
                      std::uint64_t move=0,Actor source={},bool stockMelee=false,std::uint64_t swingStart=0){
        if((source.id&&!CurrentOwner(source))||!CurrentTarget(target))return false;
        std::lock_guard lock(mutex_);
        if(scope!=scope_||!scope||!target.hostId)return false;
        for(const auto& c:copies_){
            if(!LiveCopy(c,target)||(source.id&&!source.Matches(native::Resolve(source.handle))))continue;
            const bool melee=swingStart||move||stockMelee;
            if(melee&&Protected(c))return false;
            if(swingStart){
                return source.id&&hits::OpeningMove(move)&&nr_runner::claims.Assist(ContactKey(scope,c),source.id,source.handle.generation,
                    swingStart,now,[&]{return !Protected(c)&&channel.QueueOpening(scope,c.Target(),now,move);});
            }
            auto send=[&]{return (!melee||!Protected(c))&&channel.Queue(scope,c.Target(),amount,now,move,stockMelee);};
            if(source.id&&(stockMelee||hits::OpeningMove(move))&&(!move||hits::OpeningMove(move)))
                return nr_runner::claims.Native(ContactKey(scope,c),source.id,source.handle.generation,now,send);
            return send();
        }
        return false;
    }
    // Direct stock dispatch, detached health callback and the following action poll can
    // describe the same killing stroke. All publish through the same locked receipt.
    bool QueuePractice(hits::Scope scope,const Copy& target,const Actor& local,float amount,std::uint64_t now,
                       hits::Channel& channel,bool direct,const Fight* expected=nullptr){
        if(!CurrentOwner(local)||!CurrentTarget(target)||!std::isfinite(amount)||amount<=0.f||amount>hits::MaxAmount)return false;
        std::lock_guard lock(mutex_);
        if(scope!=scope_||!scope)return false;
        for(unsigned i=0;i<copies_.size();++i){
            const auto& c=copies_[i];
            if(!LiveCopy(c,target)||!local.Matches(native::Resolve(local.handle)))continue;
            const bool fresh=fight_&&fight_.scope==scope&&now>=fight_.at&&now-fight_.at<=ActionFreshMs;
            if(expected&&(!fresh||expected->episode!=fight_.episode))return false;
            if(fresh&&(!fight_.offensive||fight_.local!=local||fight_.victim!=c.actor||fight_.key!=c.key||
               fight_.hostId!=c.hostId||fight_.component!=c.component))return false;
            auto* early=Early(c,local,true,now);
            if(fresh&&MultiHitFinish(fight_.move))
                return channel.Queue(scope,c.Target(),amount,now,fight_.move);
            if(fresh&&TerminalMove(fight_.move)){
                auto& claim=practiceClaims_[i];
                if(claim.episode==fight_.episode&&claim.owner==local&&claim.victim==c.actor&&claim.component==c.component)return false;
                if(early&&early->sent){claim={local,c.actor,c.component,fight_.episode};*early={};return false;}
                if(!channel.Queue(scope,c.Target(),amount,now,fight_.move))return false;
                claim={local,c.actor,c.component,fight_.episode};if(early)*early={};return true;
            }
            if(!direct)return false;
            // A verified direct event may arrive before its move is sampled. Report its
            // measured debit now. Its receipt suppresses the later detached representation.
            if(fresh)return channel.Queue(scope,c.Target(),amount,now,fight_.move,true);
            if(!early){
                early=EmptyEarly(now);
                if(!early)return false;
                *early={};
            }
            if(early->sent||!channel.Queue(scope,c.Target(),amount,now,0,true))return false;
            *early={c,local,amount,now,true,true};return true;
        }
        return false;
    }
    bool HoldFinish(hits::Scope scope,const Copy& target,native::Handle owner,float amount,bool practice,std::uint64_t now,bool directNative=false){
        const auto local=Identify(native::Resolve(owner));
        if(!CurrentOwner(local)||!CurrentTarget(target))return false;
        std::lock_guard lock(mutex_);
        if(scope!=scope_||!scope||!local.Matches(native::Resolve(owner))||!std::isfinite(amount)||amount<=0.f)return false;
        if(fight_&&now>=fight_.at&&now-fight_.at<=ActionFreshMs)return false;
        for(const auto& c:copies_)if(LiveCopy(c,target)){
            if(!practice&&Protected(c))return false;
            if(auto* pending=Early(c,local,practice,now)){
                pending->directNative|=directNative;return true;
            }
            if(auto* item=EmptyEarly(now)){*item={c,local,amount,now,practice,false,directNative};return true;}
            break;
        }
        return false;
    }
    bool ResolveFinish(hits::Scope scope,const Fight& fight,std::uintptr_t image,std::uint64_t now,hits::Channel& channel,bool* nativeDebit=nullptr){
        if(nativeDebit)*nativeDebit=false;
        EarlyFinish hit{};
        {
            std::lock_guard lock(mutex_);
            if(scope!=scope_||!fight.offensive||fight.scope!=scope||!fight.move||
               !fight_||fight_.episode!=fight.episode||!fight_.offensive||now<fight_.at||now-fight_.at>ActionFreshMs)return false;
            for(const auto& item:early_){
                if(!item.at||(!item.directNative&&!TerminalMove(fight.move))||now<item.at||now-item.at>FinishLeadMs||item.owner!=fight.local||
                   item.copy.key!=fight.key||item.copy.actor!=fight.victim||item.copy.hostId!=fight.hostId||
                   item.copy.component!=fight.component)continue;
                hit=item;break;
            }
        }
        if(!hit.at||!CurrentOwner(fight.local)||!CurrentTarget(hit.copy))return false;
        float hp{};std::uintptr_t component{};
        if(!ReadHealth(image,fight.victim,native::Resolve(fight.victim.handle),hit.copy.component,component,hp)||hp<=0)return false;
        if(hit.practice){
            const float amount=(std::min)(hit.amount,(std::max)(0.f,hp-1.f));
            return QueuePractice(scope,hit.copy,fight.local,amount,now,channel,false,&fight);
        }
        const bool sent=hit.amount>=hp&&QueueTerminal(scope,hit.copy,fight,now,channel,nativeDebit);
        if(sent||(nativeDebit&&*nativeDebit)){
            std::lock_guard lock(mutex_);
            if(auto item=Early(hit.copy,hit.owner,false,now);item&&item->at==hit.at)*item={};
        }
        return sent;
    }
    bool RememberProjectile(hits::Scope scope,const Actor& local,std::uintptr_t body,std::uint64_t now,std::uint64_t reactionItem=0){
        std::uint8_t flags{};std::uint64_t id{};std::uint32_t generation{},again{};
        if(!body||!native::Read(body+0x0c,flags)||(flags&1)||!native::Read(body+0x94,generation)||!generation||
           !native::Read(body+0xc0,id)||!id||!native::Read(body+0x94,again)||again!=generation||
           !local.Matches(native::Resolve(local.handle)))return false;
        std::lock_guard lock(mutex_);
        if(scope_!=scope||!scope)return false;
        for(auto& p:projectiles_)if(p.body==body){p={local,body,id,now,reactionItem,generation};return true;}
        projectiles_[nextProjectile_++%projectiles_.size()]={local,body,id,now,reactionItem,generation};
        return true;
    }
    void ForgetProjectile(hits::Scope scope,std::uintptr_t body){
        if(!scope||!body)return;
        std::lock_guard lock(mutex_);
        if(scope==scope_)for(auto& p:projectiles_)if(p.body==body)p={};
    }
    bool OwnsProjectile(hits::Scope scope,const Actor& local,native::Handle source,std::uint64_t now,std::uint64_t reactionItem=0){
        const auto body=native::Resolve(source);std::uint64_t id{};
        if(!body||!native::Read(body+0xc0,id)||!id||native::Resolve(source)!=body)return false;
        std::lock_guard lock(mutex_);
        if(scope==scope_&&scope)for(const auto& p:projectiles_)
            if(p.body==body&&p.id==id&&p.generation==source.generation&&p.local==local&&p.reactionItem==reactionItem&&now>=p.at&&now-p.at<=30000)return true;
        return false;
    }
};
}
