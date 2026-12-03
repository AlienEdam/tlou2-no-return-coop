#pragma once
#include "src/r20_awareness_state.hpp"
#include "src/r20_off_guard_core.hpp"
#include "src/r97_commands.hpp"

// Uses the same paired socket/signing key as the hideout fixture. Only the final
// selection report is fixture traffic; discovery, source challenges, signed
// engagement, stale-frame rejection and selector evaluation use shipped code.
namespace r20_peer_melee {
namespace a=standalone::r20_awareness;
namespace g=standalone::r20_off_guard;
using Id=std::uint64_t;
class Fixture {
    static constexpr Id Scope=11,ReportMagic=0x54303253;
    static constexpr unsigned Slot=2;
    static constexpr a::Target Target{0x723230,31415,27182,2};
    static constexpr g::Identity Enemy{0x32000,0x32100,27182,9},Player{0x33000,0x33100,812,10},Partner{0x34000,0x34100,811,11};
    const bool host_;
    const unsigned sightSeat_;
    a::Authority authority_;
    g::Candidates candidates_;
    nr_enemy::Link link_{};
    std::optional<nr_enemy::Signer> signer_;
    struct SignedAnswer {Id hash{};std::vector<std::uint8_t> bytes;};
    std::array<SignedAnswer,12> answers_{};
    unsigned answerIndex_{};
    std::vector<std::uint8_t> oldAnswer_,guestPositive_;
    Id packetHash_{},began_{},lastReport_{},positiveRevision_{},clearRevision_{};
    unsigned reported_{},receivedReport_{},requestsSeen_{};
    bool veto_{},stockFalse_{},occupied_{},clear_{},cacheReleased_{},stale_{};
    a::Binding Binding()const{
        if(host_)return {Target,19,{Target.hostId,0x22100,4},{101,0x23100,6},{102,0x24100,8}};
        return {Target,27,{Target.guestId,Enemy.handle,Enemy.generation},{Player.id,Player.handle,Player.generation},
                          {Partner.id,Partner.handle,Partner.generation}};
    }
    bool Verify(std::span<const std::uint8_t> bytes,std::span<const std::uint8_t> mac)const{
        const auto wanted=signer_->Mac(bytes);return std::equal(wanted.begin(),wanted.end(),mac.begin(),mac.end());
    }
    g::Decision Query(Id now,bool stock)const{
        return candidates_.Evaluate(Enemy.body,Player.body,Scope,now,stock,[&](unsigned i,const g::Candidate& c){
            return i==Slot&&c.proofRevision==authority_.Revision(i)&&c.npc==Enemy&&c.player==Player&&c.partner==Partner;
        },[](unsigned,const g::Candidate&,g::Outcome,Id){});
    }
    void Publish(const a::State& state,Id now,bool occupied){
        g::Candidate c{};c.npc=Enemy;c.player=Player;c.partner=Partner;c.scope=Scope;c.sampled=now;c.expires=state.expiresAt;
        c.proofRevision=state.revision;c.healthComponent=0x32200;c.health=c.maximum=70.f;
        c.flags=g::Signed|g::Readable|(state.engaged?g::Exposed:0u)|(occupied?g::Occupied:0u);
        candidates_.Publish(Slot,c);
    }
    void Apply(const a::State& state,Id now){
        if(state.engaged){
            if(reported_||guestPositive_.empty())return;
            Publish(state,now,false);
            const auto ordinary=Query(now,true),unchanged=Query(now,false);
            veto_=ordinary.matched&&ordinary.outcome==g::Veto;
            stockFalse_=unchanged.matched&&unchanged.outcome==g::StockFalse;
            Publish(state,now,true);const auto busy=Query(now,true);
            occupied_=busy.matched&&busy.outcome==g::StockBusy;
            Publish(state,now,false);
            Check(veto_&&stockFalse_&&occupied_,"signed exposure vetoes an off-guard offer and preserves a stock-negative or occupied action");
            positiveRevision_=state.revision;reported_=1;lastReport_=0;
        }else if(reported_==1){
            // Evaluate the last positive row before the script republishes after the signed clear.
            cacheReleased_=!Query(now,true).matched;
            Publish(state,now,false);const auto opening=Query(now,true);
            clear_=opening.matched&&opening.outcome==g::StockUnaware;
            Check(state.revision>positiveRevision_&&cacheReleased_&&clear_,"clear immediately releases the old row and preserves a legitimate opening");
            clearRevision_=state.revision;reported_=2;lastReport_=0;
        }else if(reported_>=2)Publish(state,now,false);
    }
    bool Report(std::span<const std::uint8_t> wire){
        if(wire.size()!=4+8+8+4+4+1+8+8+32||std::memcmp(wire.data(),"S20T",4)!=0)return false;
        const auto payload=wire.first(wire.size()-32);
        if(!host_||!Verify(payload,wire.last(32)))return true;
        nr_enemy::pose::In r{payload};
        if(r.Get(4)!=ReportMagic||r.Get(8)!=link_.hostBoot||r.Get(8)!=link_.joinBoot||r.Get(4)!=link_.run||r.Get(4)!=link_.encounter)return true;
        const auto stage=r.Get(1),revision=r.Get(8),hash=r.Get(8);
        if(!revision||!hash||!r.ok||r.at!=payload.size()||stage!=receivedReport_+1)return true;
        if(stage==1){
            const auto answer=std::find_if(answers_.begin(),answers_.end(),[&](const auto& sent){return sent.hash==hash;});
            Check(answer!=answers_.end()&&requestsSeen_>=2,"guest reports a selector veto only after binding and challenging a host");
            oldAnswer_=answer->bytes;packetHash_=hash;positiveRevision_=revision;
        }else if(stage==2){
            Check(hash==packetHash_&&revision>positiveRevision_,"explicit clear carries a newer guest proof revision");clearRevision_=revision;
        }else if(stage==3){
            Check(hash==packetHash_&&revision==clearRevision_,"replaying the stale answer cannot advance the approved clear");
        }else return true;
        ++receivedReport_;return true;
    }
public:
    Fixture(bool guest,unsigned sightSeat):host_(!guest),sightSeat_(sightSeat){
        Check(sightSeat_==1||sightSeat_==2,"host sight selects one of the two real peer seats");
    }
    void Pair(const encounter_join::Digest& key){signer_.emplace(key);}
    void Step(const encounter_join::Session& session,bool loaded,Id now){
        link_={host_?session.Boot():session.PeerBoot(),host_?session.PeerBoot():session.Boot(),session.CurrentSeq(),1,now,
               session.Following()&&session.PeerPresent(now),host_,loaded};
        if(!signer_||!link_.Fresh(now))return;
        if(!began_){began_=now;candidates_.Begin(Scope);}
        if(!Complete()&&now-began_>6500)throw std::runtime_error("paired selector scenario timed out "+Evidence());
        authority_.Begin(link_,Scope,now,true);
        if(host_){
            const std::array<Id,2> players{101,102};
            // In Theater the runner independently sees P1. Aquarium reproduces
            // the saved P2 case: shared awareness previously assisted sight of the selected P2.
            const bool sight=receivedReport_==0;
            const unsigned seen=sight?sightSeat_:0u,relayed=sight?(3u^seen):0u;
            const bool engaged=a::Engaged(sight?3u:0u,relayed,seen==2?2u:0u,seen,players[sightSeat_-1],players);
            Check(engaged==sight,"host sight or clear classified from the selected player's observed masks");
            authority_.ObserveHost(link_,Scope,Slot,Binding(),now,engaged);
        }else{
            const auto state=authority_.Guest(link_,Scope,Slot,Binding(),now);
            if(state)Apply(*state,now);
        }
    }
    template<class Tx> void Send(Id now,Tx& tx){
        if(!began_||!link_.Fresh(now))return;
        auto sign=[&](auto b){return signer_->Mac(b);};
        auto send=[&](std::span<const std::uint8_t> b){
            if(host_&&!receivedReport_){
                auto& sent=answers_[answerIndex_++%answers_.size()];
                sent.hash=standalone::r97_commands::Fingerprint(b);sent.bytes.assign(b.begin(),b.end());
            }
            return tx(b);
        };
        authority_.Send(link_,Scope,now,sign,send);
        if(lastReport_&&now-lastReport_<40)return;
        if(host_){
            if(receivedReport_==2){tx(std::span<const std::uint8_t>(oldAnswer_));lastReport_=now;}
        }else if(reported_){
            nr_enemy::pose::Out w;w.Put(ReportMagic,4);w.Put(link_.hostBoot,8);w.Put(link_.joinBoot,8);
            w.Put(link_.run,4);w.Put(link_.encounter,4);w.Put(reported_,1);w.Put(reported_==1?positiveRevision_:clearRevision_,8);w.Put(packetHash_,8);
            const auto mac=sign(std::span<const std::uint8_t>(w.bytes));w.bytes.insert(w.bytes.end(),mac.begin(),mac.end());
            tx(std::span<const std::uint8_t>(w.bytes));lastReport_=now;
        }
    }
    bool Receive(std::span<const std::uint8_t> wire,const sockaddr_in& from,const encounter_join::Address& peer,Id now){
        if(!began_||!peer.Same(from)||!link_.Fresh(now))return false;
        if(Report(wire))return true;
        if(!a::Authority::Marker(wire))return false;
        auto verify=[&](auto bytes,auto mac){return Verify(bytes,mac);};
        const auto before=authority_.Stats();
        authority_.Receive(wire,link_,Scope,now,verify);
        const auto after=authority_.Stats();
        if(host_){
            if(wire.size()>32&&Verify(wire.first(wire.size()-32),wire.last(32))&&after.rejected==before.rejected)++requestsSeen_;
        }else{
            if(after.positive>before.positive&&guestPositive_.empty()){
                guestPositive_.assign(wire.begin(),wire.end());packetHash_=standalone::r97_commands::Fingerprint(wire);
            }
            if(reported_==2&&guestPositive_.size()==wire.size()&&std::equal(wire.begin(),wire.end(),guestPositive_.begin())){
                const auto state=authority_.Guest(link_,Scope,Slot,Binding(),now);
                const auto opening=Query(now,true);
                stale_=after.rejected>before.rejected&&state&&!state->engaged&&state->revision==clearRevision_&&
                       opening.matched&&opening.outcome==g::StockUnaware;
                Check(stale_,"a late authenticated exposed packet cannot reopen the retired selector row");
                reported_=3;lastReport_=0;
            }
        }
        return true;
    }
    bool Complete()const{return host_?receivedReport_==3:reported_==3;}
    std::string Evidence(){
        const auto stats=authority_.Stats();std::ostringstream out;
        out<<"selectorPhase="<<(host_?receivedReport_:reported_)<<" selectorPositive="<<positiveRevision_<<" selectorClear="<<clearRevision_
           <<" selectorSightSeat="<<sightSeat_<<" selectorPacket="<<packetHash_<<" selectorChallenges="<<(host_?requestsSeen_:stats.requests)<<" selectorSnapshots="<<stats.snapshots
           <<" selectorVeto="<<veto_<<" selectorFalse="<<stockFalse_<<" selectorOccupied="<<occupied_
           <<" selectorOpening="<<clear_<<" selectorOldCache="<<cacheReleased_<<" selectorLate="<<stale_;
        return out.str();
    }
};
} // namespace r20_peer_melee
