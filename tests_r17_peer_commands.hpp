#pragma once
#include "src/r17_victim_phase.hpp"
#include "src/r97_players.hpp"
#include "src/r97_command_wire.hpp"
#include "src/world-sync/native-enemy-candidate-v15/wire.hpp"

namespace r17_peer_native {
standalone::r97_commands::Actor Start(bool host,std::uint64_t scope,std::uint64_t spawner);
bool Publish(float frame,const standalone::r97_commands::Phase& phase,standalone::r97_commands::Record& packet);
bool Draw(const standalone::r97_commands::Record& packet,float frame);
}
namespace r17_peer_fixture {
namespace c=standalone::r97_commands;
namespace w=standalone::command_wire;
namespace m=standalone::r97_melee;
namespace rt=standalone::r97_roots;
enum class Scenario {Haymaker,Stomp,ChangedPlayer,Expired};
inline Scenario Select(std::string_view name){
    if(name=="haymaker")return Scenario::Haymaker;
    if(name=="stomp")return Scenario::Stomp;
    if(name=="changed")return Scenario::ChangedPlayer;
    if(name=="expired")return Scenario::Expired;
    throw std::runtime_error("unknown animation ordering scenario");
}
class Commands {
    static constexpr std::uint64_t scope=7,spawner=0x723137;
    static constexpr std::uint64_t haymaker=0x99d38b85ddd14d84ULL,stomp=0x84d44b34b17c778cULL;
    bool host_,active_{},ended_{},reordered_{},late_{},acceptedAnnouncement_{},hidden_{},invalidated_{},frozen_{},continued_{},noReopen_{};
    Scenario scenario_;
    std::string label_;
    nr_enemy::Link link_{};
    std::optional<nr_enemy::Signer> signer_;
    c::Actor actor_{};
    c::Participant participant_{};
    m::Messages moves_;
    m::PhaseWindow window_;
    std::vector<std::uint8_t> announcement_;
    std::uint64_t episode_{},began_{},heartbeat_{},sentAt_{},bufferAt_{},endedAt_{},initialHash_{},offeredHash_{},victimHash_{},releaseHash_{};
    unsigned drawCount_{};
    c::Record first_,older_,victim_,resumed_,pending_;
    bool Positive()const{return scenario_==Scenario::Haymaker||scenario_==Scenario::Stomp;}
    std::uint64_t Name()const{return scenario_==Scenario::Haymaker||scenario_==Scenario::Expired?haymaker:stomp;}
    float VictimFrame()const{return Name()==haymaker?9.f:12.f;}
    m::Move Move()const{
        m::Move value{};value.spawner=spawner;value.ordinal=2;value.hostId=31415;value.guestId=27182;
        value.name=Name();value.episode=episode_;return value;
    }
    m::VisualPhase Local()const{
        return {scope,episode_,Name(),spawner,31415,27182,participant_.id,actor_.actor,participant_.actor,
                actor_.generation,participant_.generation,2,host_};
    }
    c::Phase Current(std::uint64_t now)const{
        m::VisualPhase value{};
        if(!window_.Read(host_,scope,now,value))return {};
        return {{value.scope,value.spawner,value.ordinal,value.episode},value.name,value.hostId,value.guestId,
                value.enemyActor,value.enemyGeneration,value.host,{value.playerId,value.playerActor,value.playerGeneration}};
    }
    bool Verify(std::span<const std::uint8_t> bytes,std::span<const std::uint8_t> mac)const{
        const auto expected=signer_->Mac(bytes);return std::equal(expected.begin(),expected.end(),mac.begin(),mac.end());
    }
    void Bind(std::uint64_t now,const c::Phase& phase){
        c::SetActors(std::span(&actor_,1),host_,scope,now,participant_);c::Refresh(scope,now,phase);
    }
    bool CountIs(const char* field,unsigned count)const{
        const auto status=c::Status();
        const auto expected=std::string("\"")+field+"\":"+std::to_string(count);
        return status.find(expected+",")!=std::string::npos||status.find(expected+"}")!=std::string::npos;
    }
    void HostMoves(std::uint64_t now){
        if(bufferAt_&&!acceptedAnnouncement_&&!announcement_.empty()){
            if(scenario_==Scenario::ChangedPlayer&&!invalidated_){
                ++participant_.generation;Bind(now,{});invalidated_=CountIs("earlyVictimPurged",1);
            }
            if(scenario_==Scenario::Expired&&now-bufferAt_>=c::EarlyMs+8&&!invalidated_){
                Bind(now,{});invalidated_=CountIs("earlyVictimExpired",1);
            }
            if(Positive()||invalidated_){
                auto verify=[&](auto bytes,auto mac){return Verify(bytes,mac);};
                moves_.Receive(announcement_,link_,scope,now,verify);announcement_.clear();acceptedAnnouncement_=true;
            }
        }
        m::Move move{};std::uint64_t seen{};
        while(moves_.Take(scope,now,move,&seen)){
            if(!m::SameAction(Move(),move)||move.npcAttacks||move.partnerTarget)continue;
            if(move.ended){
                if(move.episode==episode_){window_.End(scope,episode_);c::RejectEpisode(scope,episode_);ended_=true;endedAt_=now;}
                continue;
            }
            if(ended_)continue;
            episode_=move.episode;window_.Observe(Local(),seen);
        }
    }
    void GuestMoves(std::uint64_t now){
        if(!initialHash_||ended_)return;
        if(!episode_){episode_=moves_.Publish(scope,now,Move());began_=heartbeat_=now;}
        if(episode_&&now-began_>=650&&moves_.wireAcknowledged.load()){
            auto end=Move();end.ended=true;
            if(moves_.Publish(scope,now,end)){ended_=true;window_.End(scope,episode_);}
        }else if(episode_){
            if(now-heartbeat_>=100){moves_.Publish(scope,now,Move());heartbeat_=now;}
            window_.Observe(Local(),now);
        }
    }
public:
    Commands(bool guest,std::string_view label):host_(!guest),scenario_(Select(label)),label_(label){}
    void Pair(const encounter_join::Digest& key){signer_.emplace(key);}
    void Step(const encounter_join::Session& session,bool loaded,std::uint64_t now){
        link_={host_?session.Boot():session.PeerBoot(),host_?session.PeerBoot():session.Boot(),session.CurrentSeq(),1,now,
               session.Following()&&session.PeerPresent(now),host_,loaded};
        if(!signer_||!link_.Fresh(now))return;
        if(!active_){
            actor_=r17_peer_native::Start(host_,scope,spawner);
            participant_={host_?811u:812u,actor_.actor+0x40,10};active_=true;
        }
        if(host_)HostMoves(now);else GuestMoves(now);
        const auto phase=Current(now);Bind(now,phase);
        if(host_&&phase.key.episode&&!frozen_&&!continued_){
            c::Record ordinary;
            const bool published=r17_peer_native::Publish(2.f,phase,ordinary);
            if(Positive()){
                if(published)throw std::runtime_error("ordinary host list escaped a signed victim window");
                frozen_=true;
            }else continued_=published&&!ordinary.episode;
        }
        if(pending_.sequence){
            const float expected=host_?VictimFrame():(ended_?18.f:2.f);
            if(r17_peer_native::Draw(pending_,expected)){
                const auto hash=c::Fingerprint(pending_.payload);
                if(host_){victimHash_=hash;++drawCount_;}
                else if(ended_)releaseHash_=hash;
                else initialHash_=hash;
                c::Refresh(scope,now,phase);pending_={};
            }
        }
    }
    template<class Tx> void Send(std::uint64_t now,Tx& tx){
        if(!active_||!link_.Fresh(now))return;
        auto sign=[&](auto bytes){return signer_->Mac(bytes);};
        moves_.Send(link_,scope,now,sign,tx);
        if(sentAt_&&now-sentAt_<24)return;
        sentAt_=now;const auto phase=Current(now);
        auto emit=[&](const c::Record& r){if(!w::Emit(r,link_,sign,tx))return false;c::Sent(r);return true;};
        if(host_&&!phase.key.episode){
            // A never-admitted move has no completed field from P1. Sample a fresh ordinary job after
            // P2's 500 ms post-release clock guard, just as continuously produced host lists do.
            if(ended_&&!Positive()&&now-endedAt_<650)return;
            auto& frame=ended_?resumed_:first_;
            if(!frame.sequence&&!r17_peer_native::Publish(ended_?18.f:2.f,{},frame))return;
            nr_enemy::Packet root{nr_enemy::Kind::Observation,true,link_.hostBoot,link_.joinBoot,now,link_.run,link_.encounter,{}};
            auto& s=root.sample;s.hostBoot=link_.hostBoot;s.joinBoot=link_.joinBoot;s.run=link_.run;s.encounter=link_.encounter;
            s.sequence=frame.sequence;s.capturedUs=frame.captureUs;s.spawner=spawner;s.look=19;s.occurrence=2;s.poseReady=true;s.pose.rotation={0,0,0,1};
            tx(signer_->Sign(root));if(emit(frame))(ended_?releaseHash_:initialHash_)=c::Fingerprint(frame.payload);
        }else if(!host_&&phase.key.episode){
            if(!older_.sequence&&!r17_peer_native::Publish(3.f,phase,older_))return;
            if(!victim_.sequence&&!r17_peer_native::Publish(VictimFrame(),phase,victim_))return;
            if(emit(victim_))offeredHash_=c::Fingerprint(victim_.payload);
            if(moves_.wireAcknowledged.load())emit(older_);
        }else if(!host_&&ended_&&victim_.sequence)w::Emit(victim_,link_,sign,tx);
    }
    bool Receive(std::span<const std::uint8_t> wire,const sockaddr_in& from,const encounter_join::Address& peer,std::uint64_t now){
        if(!active_||!peer.Same(from)||!link_.Fresh(now))return false;
        auto verify=[&](auto bytes,auto mac){return Verify(bytes,mac);};
        if(m::Messages::Marker(wire)){
            if(host_&&!acceptedAnnouncement_&&wire.size()>72){
                // The transport fixture delays delivery of this independent signed message;
                // authentication and parsing still use the production move receiver.
                if(announcement_.empty())announcement_.assign(wire.begin(),wire.end());
                return true;
            }
            return moves_.Receive(wire,link_,scope,now,verify);
        }
        if(w::Marker(wire)){
            return w::Read(wire,link_,now,verify,[&](const c::Record& r){
                if(r.spawner!=spawner||r.ordinal!=2)return false;
                const auto phase=Current(now);const auto arrival=c::ReceiveAuthenticated(scope,r,phase,now);
                if(host_&&r.episode){
                    if(r.name!=Name()||r.hostId!=31415||r.guestId!=27182)return false;
                    const auto hash=c::Fingerprint(r.payload);
                    if(arrival==c::Arrival::Buffered){
                        if(bufferAt_||acceptedAnnouncement_)throw std::runtime_error("retired animation re-entered the pending window");
                        bufferAt_=now;offeredHash_=hash;victim_=r;
                        auto key=actor_.key;key.episode=r.episode;rt::Draw draw{};
                        hidden_=!c::Drawn(key,actor_.actor,actor_.id,actor_.generation,now,draw)&&!r17_peer_native::Draw(r,VictimFrame());
                        if(Positive())pending_=r;
                    }else if(arrival==c::Arrival::Stored){
                        throw std::runtime_error("a repeated or retired animation was directly admitted");
                    }else if(ended_&&hash==offeredHash_){
                        auto key=actor_.key;key.episode=r.episode;rt::Draw draw{};
                        late_=!c::Drawn(key,actor_.actor,actor_.id,actor_.generation,now,draw)&&!r17_peer_native::Draw(r,VictimFrame());
                    }else if(acceptedAnnouncement_&&r.sequence<victim_.sequence)reordered_=true;
                    if(!Positive()&&acceptedAnnouncement_&&invalidated_&&arrival==c::Arrival::Refused&&hash==offeredHash_)
                        noReopen_=!r17_peer_native::Draw(r,VictimFrame());
                }else if(arrival==c::Arrival::Stored)pending_=r;
                return true;
            });
        }
        nr_enemy::Packet p{};
        if(wire.size()!=nr_enemy::WireBytes||!signer_->Read(wire,p)||p.kind!=nr_enemy::Kind::Observation||p.sample.spawner!=spawner)return false;
        if(!host_&&p.host&&p.sample.occurrence==2&&p.sample.poseReady&&nr_enemy::Fits(p.sample,link_)){
            const auto& s=p.sample;rt::Pose pose{{s.pose.position[0],s.pose.position[1],s.pose.position[2],1},s.pose.rotation};
            rt::Push(actor_.key,static_cast<std::uint32_t>(s.sequence),s.capturedUs,pose,now,standalone::r97_players::Micros());
        }
        return true;
    }
    bool Complete()const{
        if(!initialHash_||!offeredHash_||!releaseHash_||!ended_)return false;
        if(!host_)return true;
        if(!hidden_||!late_||!reordered_||!CountIs("earlyVictimBuffered",1))return false;
        if(Positive())return frozen_&&drawCount_==1&&victimHash_==offeredHash_&&CountIs("earlyVictimCommitted",1)&&CountIs("reverseVictimStored",1);
        return invalidated_&&continued_&&noReopen_&&!drawCount_&&CountIs("earlyVictimCommitted",0)&&CountIs("reverseVictimStored",0);
    }
    std::string Evidence()const{
        return "commandScenario="+label_+" commandMove="+std::to_string(Name())+" commandInitial="+std::to_string(initialHash_)+
            " commandOffered="+std::to_string(offeredHash_)+" commandVictim="+std::to_string(victimHash_)+
            " commandResumed="+std::to_string(releaseHash_)+" commandOrdered="+std::to_string(reordered_)+
            " commandLate="+std::to_string(late_)+" commandBuffered="+std::to_string(bufferAt_!=0)+
            " commandHidden="+std::to_string(hidden_)+" commandDraws="+std::to_string(drawCount_)+
            " commandFrozen="+std::to_string(frozen_)+" commandInvalidated="+std::to_string(invalidated_)+
            " commandNoReopen="+std::to_string(noReopen_);
    }
};
}
