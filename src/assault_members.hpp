#pragma once
#include "assault_director.hpp"

namespace standalone::assault_members {
using namespace wave_spawns;
using Roster=encounter_join::EnemyBook;
using Set=assault_director::Members;

struct Times {Id constructor{},registered{},firstPeer{},paired{},death{};};
struct Original {
    LocalBody vm{}; // The address actually returned to the VM remains available after relocation.
    unsigned wave{},hint{},slot{};
    Id spawner{},victimTick{},recycled{},claimSent{};
    Times times{};
    Point claimPoint{};
    bool hasPoint{},settled{},hostOrdered{},firstBodyRepair{};
};
struct Slot {
    Birth birth{};
    unsigned wave{};
    bool ordinary{},terminal{},constructing{};
    Id firstBirth{},peerId{},sent{},nativeMiss{},missingSince{},repairAttempt{};
    Times peer{};
};
struct Pick {unsigned slot{};Choice choice{};bool exhausted{},nativeCall{};};

// Boot-scoped, signed audit. Only script identities and the sender's own monotonic ticks cross PCs.
using Words=std::array<Id,17>;
constexpr Id Magic=0x314d574e; // NWM1
inline bool Marker(std::span<const std::uint8_t> bytes){
    return bytes.size()>=4&&!std::memcmp(bytes.data(),"NWM1",4);
}
class Registry {
    mutable std::mutex lock_;
    Scope scope_{};bool host_{};
    std::array<Slot,Capacity> slots_{};
    std::array<Original,Capacity> originals_{};
    unsigned count_{},auditCursor_{},probeCursor_{},activeVmCalls_{};
    Id sampled_{},probeAt_{},repairPoll_{};
    unsigned repairCursor_{};
    bool dirty_{};
    std::string retained_;
    Original* Owner(unsigned slot){
        for(unsigned i=0;i<count_;++i)if(originals_[i].slot==slot)return &originals_[i];
        return nullptr;
    }
    bool Vacant(const assault_director::Wave& w,unsigned n){
        const auto& s=slots_[n-1];
        if(w.scope!=scope_||host_||!w.sealed||w.phase!=assault_director::Phase::Active||
           !w.members.Has(n)||!w.outstanding.Has(n)||s.birth.slot!=n||s.wave!=w.ordinal||
           activeVmCalls_||s.constructing||s.ordinary||s.terminal||s.repairAttempt||Owner(n))return false;
        // An unclassified VM return could still claim this member when its birth arrives.
        for(unsigned i=0;i<count_;++i){
            const auto& o=originals_[i];
            if(o.wave==w.ordinal&&!o.slot&&(o.hint==n||o.spawner==s.birth.spawner))return false;
        }
        return true;
    }
    bool Belongs(const Original& o,const Slot& s,unsigned n,bool exact)const{
        if(o.slot||!s.birth.slot||s.ordinary||s.wave!=o.wave||o.spawner!=s.birth.spawner)return false;
        return exact?o.vm.id==s.birth.hostId:o.hint==n;
    }
    void Match(){
        // A stock request can run while director capability offers are still in flight.
        // The signed birth, claimed slot, template and exact original ID already identify that return.
        for(unsigned i=0;i<count_;++i){const auto& o=originals_[i];
            if(o.slot||!o.hint||o.hint>Capacity||!o.vm.id)continue;
            auto& s=slots_[o.hint-1];
            if(!s.wave&&s.birth.slot&&s.birth.spawner==o.spawner&&s.birth.hostId==o.vm.id)s.wave=o.wave;
        }
        // First match the actual constructor's script ID. Otherwise use its slot in the same signed wave.
        for(bool exact:{true,false})for(unsigned n=1;n<=Capacity;++n){
            const auto& s=slots_[n-1];if(!s.birth.slot||!s.wave||s.ordinary||Owner(n))continue;
            for(unsigned i=0;i<count_;++i)if(Belongs(originals_[i],s,n,exact)){
                originals_[i].slot=n;dirty_=true;break;
            }
        }
    }
    static void PrintTimes(std::ostringstream& out,const Times& t){
        out<<"{\"constructorTick\":"<<t.constructor<<",\"combatRegisteredTick\":"<<t.registered
           <<",\"firstPeerSightingTick\":"<<t.firstPeer<<",\"pairingTick\":"<<t.paired<<",\"deathTick\":"<<t.death<<"}";
    }
    bool HasEvidence()const{
        if(count_)return true;
        for(const auto& slot:slots_)if(slot.nativeMiss||slot.repairAttempt)return true;
        return false;
    }
    std::string JsonLocked()const{
        std::ostringstream out;out<<"{\"hostBoot\":"<<scope_.host<<",\"guestBoot\":"<<scope_.guest
            <<",\"run\":"<<scope_.run<<",\"encounter\":"<<scope_.encounter<<",\"localRole\":\""<<(host_?"host":"guest")<<"\",\"members\":[";
        for(unsigned i=0;i<count_;++i){const auto& o=originals_[i];const Slot empty{};
            const auto& s=o.slot?slots_[o.slot-1]:empty;
            if(i)out<<',';
            out<<"{\"wave\":"<<o.wave<<",\"slot\":"<<o.slot<<",\"claimSlot\":"<<o.hint<<",\"spawner\":"<<o.spawner
               <<",\"occurrence\":"<<s.birth.occurrence<<",\"hostId\":"<<s.birth.hostId<<",\"vmId\":"<<o.vm.id
               <<",\"vmActor\":"<<o.vm.actor<<",\"nativeHandle\":"<<o.vm.handle<<",\"generation\":"<<o.vm.generation
               <<",\"firstBodyRepair\":"<<(o.firstBodyRepair?"true":"false")<<",\"repairAttemptTick\":"<<s.repairAttempt
               <<",\"ordinaryBirth\":"<<(s.ordinary?"true":"false")<<",\"peerVmId\":"<<s.peerId
               <<",\"birthReceivedTick\":"<<s.firstBirth<<",\"npcDiedTick\":"<<o.victimTick<<",\"verifiedRecycleTick\":"<<o.recycled
               <<",\"terminalEvent\":\""<<(o.times.death&&o.hostOrdered?"host wave-end settlement":o.victimTick?"npc-died":o.times.death?"native death":"pending")<<"\",\"hostTicks\":";
            PrintTimes(out,host_?o.times:s.peer);out<<",\"guestTicks\":";PrintTimes(out,host_?s.peer:o.times);out<<"}";
        }
        out<<"],\"firstBodyAttempts\":[";bool first=true;
        for(const auto& s:slots_)if(s.nativeMiss||s.repairAttempt){
            if(!first)out<<',';
            first=false;
            out<<"{\"wave\":"<<s.wave<<",\"slot\":"<<s.birth.slot<<",\"hostId\":"<<s.birth.hostId
               <<",\"nativeNullTick\":"<<s.nativeMiss<<",\"missingSince\":"<<s.missingSince
               <<",\"attemptTick\":"<<s.repairAttempt<<"}";
        }
        out<<"]}";return out.str();
    }
public:
    void Link(Scope scope,bool host){
        std::lock_guard g(lock_);if(scope_==scope&&host_==host)return;
        if(HasEvidence())retained_=JsonLocked();
        scope_=scope;host_=host;slots_={};originals_={};count_=auditCursor_=probeCursor_=activeVmCalls_=0;
        dirty_=false;sampled_=probeAt_=repairPoll_=0;repairCursor_=0;
    }
    void Wave(const assault_director::Wave& w){
        std::lock_guard g(lock_);if(!w.scope||w.scope!=scope_||!w.ordinal)return;
        bool changed=false;
        for(unsigned n=1;n<=w.members.Last();++n)if(w.members.Has(n)&&!slots_[n-1].wave){
            slots_[n-1].wave=w.ordinal;changed=true;
        }
        if(changed)Match();
    }
    void Born(Scope scope,const Birth& birth,bool terminal,Id now){
        std::lock_guard g(lock_);if(!scope||scope!=scope_||!birth.slot||birth.slot>Capacity)return;
        auto& s=slots_[birth.slot-1];if(s.birth.slot&&s.birth!=birth)return;
        if(!s.birth.slot){s.birth=birth;s.firstBirth=host_?0:now;Match();}
        s.terminal|=terminal;
    }
    unsigned TestRecipeCount(const assault_director::Wave& w,Id recipe)const{
        std::lock_guard g(lock_);unsigned count{};
        if(!recipe||host_||scope_!=w.scope||w.ordinal!=1||!w.sealed||w.phase!=assault_director::Phase::Active)return 0;
        for(unsigned n=1;n<=w.outstanding.Last();++n){
            const auto& slot=slots_[n-1];
            if(w.outstanding.Has(n)&&slot.wave==1&&slot.birth.slot==n&&!slot.terminal&&slot.birth.spawner==recipe)++count;
        }
        return count;
    }
    Pick Next(Scope scope,unsigned wave,const std::optional<assault_director::Wave>& state,bool enterNative=false,Id requiredRecipe=0,
              const wave_trace::Row* gate=nullptr){
        std::lock_guard g(lock_);if(!scope||scope_!=scope||host_||!wave)return {};
        if(state&&state->phase>=assault_director::Phase::Recovery)return {0,{},true};
        for(unsigned n=1;n<=Capacity;++n){
            auto& s=slots_[n-1];
            if(requiredRecipe&&(!state||!state->sealed||state->scope!=scope||state->ordinal!=wave||
                state->phase!=assault_director::Phase::Active||!state->outstanding.Has(n)||s.birth.spawner!=requiredRecipe))continue;
            if(s.wave!=wave||s.ordinary)continue;
            if(s.terminal||s.nativeMiss||s.repairAttempt||s.constructing){
                if(gate&&s.birth.slot&&!Owner(n)){
                    auto r=wave_trace::Birth(wave_trace::Event::Skipped,scope,s.birth,gate->tick);
                    r.ordinal=wave;r.scope=gate->scope;r.frame=gate->frame;r.requested=gate->requested;r.terminal=s.terminal;
                    r.reason=s.terminal?"host closed":s.nativeMiss?"native null":s.repairAttempt?"repair reserved":"constructing";
                    wave_trace::journal.Note(r,true);
                }
                continue;
            }
            if(Owner(n))continue;
            bool promised=false;
            for(unsigned i=0;i<count_;++i)if(originals_[i].wave==wave&&!originals_[i].slot&&originals_[i].hint==n)promised=true;
            if(!promised){
                if(enterNative){s.constructing=true;++activeVmCalls_;}
                return {n,{s.birth,{},s.terminal},false,enterNative};
            }
        }
        const bool exhausted=state&&state->sealed;
        if(enterNative&&!exhausted)++activeVmCalls_;
        return {0,{},exhausted,enterNative&&!exhausted};
    }
    void EndNative(Scope scope,unsigned wave,const Pick& pick){
        if(!pick.nativeCall)return;
        std::lock_guard g(lock_);if(scope!=scope_||!activeVmCalls_)return;
        if(pick.slot&&slots_[pick.slot-1].wave==wave)slots_[pick.slot-1].constructing=false;
        --activeVmCalls_;
    }
    void NativeMiss(Scope scope,unsigned wave,unsigned n,Id now){
        std::lock_guard g(lock_);if(scope!=scope_||host_||!n||n>Capacity)return;
        auto& s=slots_[n-1];
        if(s.wave==wave&&!Owner(n)&&!s.nativeMiss)s.nativeMiss=now;
    }
    Birth FirstBodyCandidate(const assault_director::Wave& w,const Roster& book,Id now){
        std::lock_guard g(lock_);
        if(w.scope!=scope_||host_||now<repairPoll_||count_==Capacity)return {};
        repairPoll_=now+40;
        const unsigned last=w.members.Last();
        for(unsigned i=0;i<last;++i){
            const unsigned n=1+repairCursor_++%last;
            if(!Vacant(w,n))continue;
            auto& s=slots_[n-1];const auto& b=s.birth;
            const auto key=book.OrderedKey(scope_.run,scope_.encounter,b.spawner,b.occurrence);
            const auto live=book.HostWave(key,now,false);
            if(!live||live->id!=b.hostId){s.missingSince=0;continue;}
            if(!s.missingSince)s.missingSince=now;
            const auto since=(std::max)(s.nativeMiss,s.missingSince);
            if(now>=since&&now-since>=RepairGraceMs)return b;
        }
        return {};
    }
    bool BeginFirstBody(const assault_director::Wave& w,const Birth& b,const Roster& book,Id now){
        std::lock_guard g(lock_);
        if(!b.slot||b.slot>Capacity||!Vacant(w,b.slot)||count_==Capacity)return false;
        auto& s=slots_[b.slot-1];const auto since=(std::max)(s.nativeMiss,s.missingSince);
        if(s.birth!=b||!s.missingSince||now<since||now-since<RepairGraceMs)return false;
        const auto live=book.HostWave(book.OrderedKey(scope_.run,scope_.encounter,b.spawner,b.occurrence),now,false);
        if(!live||live->id!=b.hostId)return false;
        s.repairAttempt=now;return true;
    }
    bool Returned(Scope scope,unsigned wave,unsigned slot,Id spawner,LocalBody vm,Id now,const Point* point=nullptr,bool ordinary=false,bool firstBody=false){
        std::lock_guard g(lock_);if(!scope||scope!=scope_||!wave||wave>Capacity||slot>Capacity||!vm.actor||!spawner||!now)return false;
        for(unsigned i=0;i<count_;++i){auto& old=originals_[i];
            if(old.recycled)continue;
            const bool sameHandle=vm.handle&&old.vm.handle==vm.handle;
            if(old.times.death&&sameHandle&&old.vm.generation&&vm.generation&&old.vm.generation!=vm.generation){
                old.recycled=now;continue;
            }
            if((vm.id&&old.vm.id==vm.id)||old.vm.actor==vm.actor||sameHandle)return false;
        }
        if(count_==Capacity||(slot&&(Owner(slot)||(slots_[slot-1].wave&&slots_[slot-1].wave!=wave))))return false;
        if(slot&&slots_[slot-1].repairAttempt&&!firstBody)return false;
        if(firstBody&&(!slot||!slots_[slot-1].repairAttempt||slots_[slot-1].birth.spawner!=spawner))return false;
        unsigned hint=slot;
        if(!hint){hint=1;for(unsigned i=0;i<count_;++i)hint=(std::max)(hint,originals_[i].hint+1);}
        auto& o=originals_[count_++];o.vm=vm;o.wave=wave;o.spawner=spawner;o.times.constructor=now;
        o.hint=hint;o.firstBodyRepair=firstBody;if(point&&ValidPoint(*point)){o.claimPoint=*point;o.hasPoint=true;}
        if(slot){auto& s=slots_[slot-1];s.wave=wave;if(host_)s.ordinary=ordinary;o.slot=slot;}
        dirty_=true;Match();return true;
    }
    bool Claim(Scope scope,Id now,Message& msg,unsigned claimLimit=LegacyClaimSlots){
        std::lock_guard g(lock_);if(!scope||scope!=scope_||host_)return false;
        for(unsigned i=0;i<count_;++i){auto& o=originals_[i];
            if(o.slot||o.victimTick||!o.hasPoint||o.hint>(std::min)(claimLimit,Capacity)||slots_[o.hint-1].birth.slot||
               now<o.times.constructor||now-o.times.constructor>=PendingMs||(o.claimSent&&now-o.claimSent<300))continue;
            const auto n=static_cast<std::uint16_t>(o.hint);
            msg={scope,{o.spawner,0,0,n,0,o.claimPoint,true},n,false,true,true};o.claimSent=now;return true;
        }
        return false;
    }
    bool ProtectsFromSettlement(Scope scope,const LocalBody& body,const Roster& book,Id now)const{
        Birth birth{};bool tracked=false;
        {
            std::lock_guard g(lock_);if(!scope||scope!=scope_)return false;
            for(unsigned i=0;i<count_;++i){const auto& o=originals_[i];
                if(o.vm.id!=body.id||o.vm.handle!=body.handle||o.vm.generation!=body.generation)continue;
                tracked=true;if(o.recycled||o.times.death)return false;
                if(o.slot){const auto& s=slots_[o.slot-1];if(s.terminal)return false;birth=s.birth;}
                break;
            }
        }
        if(!birth.slot){
            const auto row=book.Local(body.id);
            if(!row.key||!row.paired||!row.peerAlive)return false;
            if(!tracked)return true;
            birth.spawner=row.key.spawner;birth.occurrence=row.key.occurrence;birth.hostId=row.peerId;
        }
        const auto key=book.OrderedKey(scope.run,scope.encounter,birth.spawner,birth.occurrence);
        const auto peer=book.HostWave(key,now,false);
        return peer&&peer->id==birth.hostId;
    }
    void SettlementOrder(Scope scope,const LocalBody& body,Roster& book,bool submit){
        std::lock_guard g(lock_);if(!scope||scope!=scope_||host_)return;
        for(unsigned i=0;i<count_;++i){auto& o=originals_[i];
            if(o.vm.id!=body.id||o.vm.handle!=body.handle||o.vm.generation!=body.generation||o.times.death||o.recycled)continue;
            o.hostOrdered=submit;
            if(o.slot){const auto& b=slots_[o.slot-1].birth;
                book.DirectorSettlement(book.OrderedKey(scope.run,scope.encounter,b.spawner,b.occurrence),body.id,submit);}
            return;
        }
    }
    std::array<bool,Capacity> OrdinarySlots(Scope scope)const{
        std::lock_guard g(lock_);std::array<bool,Capacity> flags{};
        if(scope&&scope==scope_)for(unsigned i=0;i<Capacity;++i)flags[i]=slots_[i].ordinary;
        return flags;
    }
    void Death(Scope scope,unsigned wave,Id victim,Id now){
        std::lock_guard g(lock_);if(!scope||scope!=scope_||!victim||!wave||!now)return;
        for(unsigned i=0;i<count_;++i){auto& o=originals_[i];
            if(o.wave==wave&&o.vm.id==victim&&!o.victimTick){o.victimTick=now;if(!o.times.death)o.times.death=now;dirty_=true;return;}
        }
    }
    void Service(Scope scope,Roster& book,Id now,wave_spawns::Ledger* births=nullptr,Id (*frame)()=nullptr){
        std::lock_guard g(lock_);
        if(!scope||scope!=scope_||!count_||(!dirty_&&sampled_&&now-sampled_<125))return;
        dirty_=false;sampled_=now;
        for(unsigned i=0;i<count_;++i){auto& o=originals_[i];if(!o.slot)continue;
            const auto& s=slots_[o.slot-1];const auto& b=s.birth;
            if(!b.slot||b.spawner!=o.spawner||s.wave!=o.wave)continue;
            const auto key=book.OrderedKey(scope.run,scope.encounter,b.spawner,b.occurrence);
            if(!key.run)continue;
            if(!host_&&!o.times.registered){
                if(!o.vm.id||!o.vm.handle||!o.vm.generation||!book.RecordSpawn(key,b.location,o.vm.id,encounter_join::WaveSpawnRecipe,
                   o.firstBodyRepair,now,true,b.hostId,false,0,true))continue;
                if(births)births->RegisteredOriginal(scope,b,o.vm,o.firstBodyRepair,{frame?frame():0,now});
                if(o.hostOrdered)book.DirectorSettlement(key,o.vm.id,true);
            }
            const auto times=book.DirectorTimes(key,o.vm.id);
            if(!o.times.registered)o.times.registered=times.registered;
            if(!o.times.firstPeer)o.times.firstPeer=times.peerSeen;
            if(times.paired)o.times.paired=times.paired;
            if(!o.times.death)o.times.death=times.dead;
            if(!host_&&o.times.death&&!o.settled)
                o.settled=book.DirectorGuestDeath(key,scope.host,scope.guest,b.hostId,o.vm.id,o.victimTick?o.victimTick:o.times.death,now);
        }
    }
    std::optional<Original> Probe(Scope scope,Id now){
        std::lock_guard g(lock_);if(!scope||scope_!=scope||!count_||now<probeAt_)return {};
        probeAt_=now+40;
        for(unsigned i=0;i<count_;++i){const auto& o=originals_[probeCursor_++%count_];
            if(!o.recycled&&(!o.vm.id||!o.vm.handle||!o.vm.generation||o.times.death))return o;
        }
        return {};
    }
    bool Observed(Scope scope,const Original& saved,LocalBody observed,Id now){
        std::lock_guard g(lock_);if(!scope||scope_!=scope||!observed||!observed.handle||!observed.generation)return false;
        for(unsigned i=0;i<count_;++i){auto& o=originals_[i];
            if(o.recycled||o.vm!=saved.vm||o.wave!=saved.wave||o.times.constructor!=saved.times.constructor)continue;
            if(o.vm.handle&&o.vm.generation){
                if(!o.vm.id&&o.vm.handle==observed.handle&&o.vm.generation==observed.generation){o.vm.id=observed.id;dirty_=true;Match();return true;}
                if(o.times.death&&observed.handle==o.vm.handle&&observed.generation!=o.vm.generation)o.recycled=now;
            }else if(o.vm.actor==observed.actor&&o.vm.id==observed.id&&(!o.vm.handle||o.vm.handle==observed.handle)&&
                     (!o.vm.generation||o.vm.generation==observed.generation)){
                o.vm.handle=observed.handle;o.vm.generation=observed.generation;dirty_=true;return true;
            }
            return false;
        }
        return false;
    }
    template<class Sign,class Send> bool SendAudit(Scope scope,Id now,Sign sign,Send send){
        Words words{};
        {
            std::lock_guard g(lock_);if(!scope||scope!=scope_||!count_)return false;
            for(unsigned i=0;i<count_;++i){const auto& o=originals_[auditCursor_++%count_];if(!o.slot)continue;
                auto& s=slots_[o.slot-1];if(!o.vm.id||!s.birth.slot||(s.sent&&now-s.sent<500))continue;
                s.sent=now;const auto& t=o.times;
                words={Magic,scope.host,scope.guest,scope.run,scope.encounter,o.wave,o.slot,(host_?1u:0u)|(s.ordinary?2u:0u),
                       s.birth.spawner,s.birth.occurrence,s.birth.hostId,o.vm.id,t.constructor,t.registered,t.firstPeer,t.paired,t.death};break;
            }
        }
        if(!words[0])return false;
        const std::span<const std::uint8_t> data{reinterpret_cast<const std::uint8_t*>(words.data()),sizeof(words)};
        const auto mac=sign(data);std::array<std::uint8_t,sizeof(words)+32> packet{};
        std::copy(data.begin(),data.end(),packet.begin());std::copy(mac.begin(),mac.end(),packet.begin()+data.size());
        return send(std::span<const std::uint8_t>(packet));
    }
    template<class Verify> bool ReceiveAudit(Scope scope,std::span<const std::uint8_t> bytes,bool capable,Verify verify){
        if(!capable||!scope||bytes.size()!=sizeof(Words)+32||!Marker(bytes)||!verify(bytes.first(sizeof(Words)),bytes.last(32)))return false;
        Words w{};std::memcpy(w.data(),bytes.data(),sizeof(w));
        std::lock_guard g(lock_);
        if(scope!=scope_||w[0]!=Magic||w[1]!=scope.host||w[2]!=scope.guest||w[3]!=scope.run||w[4]!=scope.encounter||
           !w[5]||w[5]>Capacity||!w[6]||w[6]>Capacity||w[7]>3||bool(w[7]&1)==host_||!w[11]||!w[12])return false;
        auto& s=slots_[static_cast<unsigned>(w[6])-1];
        if(!s.birth.slot||w[8]!=s.birth.spawner||w[9]!=s.birth.occurrence||w[10]!=s.birth.hostId||
           (!host_&&w[11]!=s.birth.hostId)||(s.wave&&s.wave!=w[5])||(s.peerId&&s.peerId!=w[11]))return false;
        if((host_||s.peerId)&&s.ordinary!=bool(w[7]&2))return false;
        const Times input{w[12],w[13],w[14],w[15],w[16]};
        auto next=s.peer;
        const auto merge=[](Id& before,Id value){if(value&&before&&value!=before)return false;if(value)before=value;return true;};
        if(!merge(next.constructor,input.constructor)||!merge(next.registered,input.registered)||!merge(next.firstPeer,input.firstPeer)||
           !merge(next.paired,input.paired)||!merge(next.death,input.death))return false;
        const bool classified=!s.wave;
        s.peerId=w[11];s.peer=next;
        if(!host_){s.wave=static_cast<unsigned>(w[5]);s.ordinary=(w[7]&2)!=0;if(classified)Match();}
        return true;
    }
    std::string Json()const{
        std::lock_guard g(lock_);return !HasEvidence()&&!retained_.empty()?retained_:JsonLocked();
    }
};
}
