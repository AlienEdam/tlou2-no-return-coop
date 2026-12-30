#pragma once
#include "shield_trace.hpp"
#include "impact_trace.hpp"
#include "finisher_presentation.hpp"
#include "host_motion_timing_api.hpp"
#include "lib/enemy/wire.hpp"
#include "enemy_animation.hpp"
#include "wave_spawns.hpp"
#include "spore_cloud.hpp"
#include "roots.hpp"
#include "rescue_alignment.hpp"
#include "command_wire.hpp"
#include "enemy_command_trace.hpp"
#include "look.hpp"
#include "melee.hpp"
#include "hostage.hpp"
#include "captive_sync.hpp"
#include "players.hpp"
#include "audio.hpp"
#include "awareness.hpp"
#include "enemy_segments.hpp"

#include "enemy_shots.hpp"
#include "guest_hit_owners.hpp"
#include "player_shot_events.hpp"
#include "breakable_glass_room.hpp"
#include "door_sync.hpp"
#include "chain_release.hpp"
#include "enemy_ping.hpp"
#include "enemy_motion_journal.hpp"
#include "enemy_wound_wire.hpp"
#include "coop_revive.hpp"
#include "coop_death_scene.hpp"
#include "assault_clock.hpp"
#include "hunted_preparation.hpp"
#include "coop_pause.hpp"
#include "assault_director.hpp"
#include "assault_members.hpp"
#include "bystander_wire.hpp"
#include "engaged_wire.hpp"
#include "stage_priority_wire.hpp"
#include "grapple_rescue_wire.hpp"
#include "grapple_rescue_trace.hpp"
namespace standalone::enemies {
inline wave_spawns::Id WaveFrame();
inline encounter_join::EnemyBook book;
inline nr_enemy::Channel channel;
inline std::atomic<bool> requestHostMotion{},humanFreeMotion{},traceHumanStance{};
namespace host_root {inline void Receive(const nr_enemy::Sample&,std::uint64_t,std::uint64_t,const infected_matcher::Intent* = nullptr);}
namespace matcher_native {inline bool ForPacket(const nr_enemy::Sample&,std::uint64_t,infected_matcher::Intent&,bool allowSelected=false);}
inline bool CurrentMotionBody(const nr_enemy::Packet& packet){
    if(!packet.host||!nr_enemy::Motion(packet.kind)||!book.HasNamedBodies())return true;
    // The shared motion cache also feeds paths outside host_root::Receive.
    // Validate after authentication, before changing any movement history.
    const auto& s=packet.sample;
    bool busy{};
    const auto v=book.TryTrialView(s.spawner,s.occurrence,&busy);
    if(busy)return false;
    if(!v.enrolledHandle)return true;
    if(!v.alive||v.friendly||v.key.run!=s.run||v.key.encounter!=s.encounter||
       (nr_enemy::Bound(packet.kind)&&(v.key.id!=s.targetId||v.peerId!=s.sourceId)))return false;
    const auto actor=native_join::native::Resolve({v.enrolledHandle,v.enrolledGeneration});
    return guest_combat::EnrolledBody(v,actor,v.key.id,v.enrolledGeneration);
}
inline bool AcceptMotionPacket(nr_enemy::Channel& wireChannel,const nr_enemy::Signer* signer,bool samePeer,
                               std::span<const std::uint8_t> bytes,nr_enemy::Packet& packet,std::uint64_t now){
    namespace m=infected_matcher;
    if(bytes.size()!=nr_enemy::WireBytes)return false;
    const auto kind=static_cast<nr_enemy::Kind>(bytes[6]);
    const bool interest=nr_enemy::MatcherRequest(kind);
    const bool trace=(interest||kind==nr_enemy::Kind::MatcherMotion)&&m::enabled.load(std::memory_order_relaxed);
    if(trace)m::Note(interest?m::Step::HostInterestReceived:m::Step::GuestMotionReceived);
    bool authenticated=false;
    if(!samePeer||!signer||!signer->Read(bytes,packet,trace?&authenticated:nullptr)){
        ++wireChannel.rejected;++wireChannel.rejectPeer;
        if(trace)m::Note(!samePeer?m::Step::WireWrongPeer:!signer?m::Step::WireNoKey:
                         authenticated?m::Step::WireBadPayload:m::Step::WireBadMac);
        if(trace)m::Note(interest?(authenticated?m::Step::HostInterestRejectedWire:m::Step::HostInterestRejectedPeer):
                                  (authenticated?m::Step::GuestMotionRejectedWire:m::Step::GuestMotionRejectedPeer));
        return false;
    }
    if(!CurrentMotionBody(packet)){
        ++wireChannel.rejected;++wireChannel.rejectSample;
        if(trace)m::Note(m::Step::GuestMotionRejectedLife);
        return false;
    }
    const bool accepted=wireChannel.Receive(packet,now);
    if(trace)m::Note(interest?(accepted?m::Step::HostInterestAccepted:m::Step::HostInterestRejectedChannel):
                              (accepted?m::Step::GuestMotionChannelAccepted:m::Step::GuestMotionRejectedChannel));
    return accepted;
}
template<class Transmit>
void SendMotionPacket(nr_enemy::Channel& wireChannel,const nr_enemy::Signer& auth,nr_enemy::Packet& p,std::uint64_t version,
                      std::uint64_t now,Transmit&& transmit){
    if(p.kind==nr_enemy::Kind::BoundMotion&&infected_matcher::enabled.load(std::memory_order_relaxed)){
        using namespace infected_matcher;
        Note(Step::HostMotionCandidates);
        if(!wireChannel.WantsMatcher(now))Note(Step::HostMotionNoInterest);
        else if(matcher_native::ForPacket(p.sample,version,p.matcher,wireChannel.WantsSelected(now)))p.kind=nr_enemy::Kind::MatcherMotion;
    }
    const bool sent=transmit(auth.Sign(p));
    if(sent){
        ++wireChannel.sent;
        wave_trace::Motion(p,nr_enemy::Bound(p.kind),true,version,now);
    }
    if(sent&&p.sample.poseReady&&rescue_alignment::Watching()){
        rescue_alignment::Row row("infected sent",2);row.sequence=p.sample.sequence;
        row.detail=p.sample.capturedUs;row.age=p.sample.age;row.Pose(p.sample.pose);
        rescue_alignment::journal.Target(version,0,p.sample.occurrence,p.sample.spawner,row);
    }
    if(p.kind==nr_enemy::Kind::MatcherMotion)infected_matcher::Note(sent?infected_matcher::Step::HostMotionSent:
                                                                        infected_matcher::Step::HostMotionSendFailed);
}
template<class Transmit>
void SendMatcherInterest(const nr_enemy::Link& scope,std::uint64_t serialNumber,const nr_enemy::Signer& auth,Transmit&& transmit,
                         nr_enemy::Kind kind=nr_enemy::Kind::MatcherInterest){
    const bool sent=transmit(auth.Sign({kind,false,scope.hostBoot,scope.joinBoot,serialNumber,scope.run,scope.encounter}));
    infected_matcher::Note(sent?infected_matcher::Step::GuestInterestSent:infected_matcher::Step::GuestInterestSendFailed);
}
inline wave_spawns::Ledger waveOrders;
inline std::array<command_delivery::Pending,enemy_animation::Slots> pendingCommands;
inline bool CommandsPending(){
    for(const auto& stream:pendingCommands)if(stream.Size())return true;
    return false;
}
inline assault_members::Registry waveMembers;
inline wave_spawns::Scope WaveScope(const nr_enemy::Link& link){
    if(!link.enabled||!link.connected||!link.run)return {};
    // A signed standalone board start has precisely one encounter, including the first VM frame.
    return {link.hostBoot,link.joinBoot,link.run,link.encounter?link.encounter:1u};
}
// A brief loss of peer observations cannot revoke a transition already made by this manager.
inline wave_spawns::Scope DirectorScope(const nr_enemy::Link& link){
    return {link.hostBoot,link.joinBoot,link.run,link.encounter?link.encounter:1u};
}
// The network worker exclusively owns the signer and packet serial.
inline std::optional<nr_enemy::Signer> authentication;
inline std::uint64_t sentAt{},serial{};
inline bool advertiseSelected{};
inline std::atomic<std::uint64_t> scopeVersion{1},hostCensusScope{};

inline nr_enemy::Link CurrentLink(){return channel.Context(GetTickCount64());}
inline void Clear(){
    hunted_prep::channel.Route({},false,false,false,hunted_prep::Reading::Left);
    coop_pause::liveUntil=0;
    stage_priority::decisions.Route(0,false);
    engaged::state.Route(0,false);
    pair_direction::channel.Connect(0,0);
    if(finisher_presentation::ownsDeath){
        const auto l=channel.Raw();
        finisher_presentation::ledger.EndScope({l.hostBoot,l.joinBoot,l.run,l.encounter},GetTickCount64());
    }
    enemy_motion::journal.SetRoom({});
    coop_revive::channel.Disconnect(GetTickCount64());
    coop_death::channel.Disconnect();
    enemy_ping::channel.Set({},GetTickCount64());
    enemy_wounds::channel.Set({},GetTickCount64());
    hit_visuals::channel.Set({},false,GetTickCount64());
    player_shots::channel.SetContext({},GetTickCount64());
    breakables::SetRoom(false,GetTickCount64());
    doors::channel.Bind({});chains::channel.Bind({});
    ++scopeVersion;infected_archetype::registry.Begin(scopeVersion.load());melee_trace::RoomState(0,false,0,0,0,0);impact::routeRun=0;impact::routeRoom=0;
    if(enemy_animation::nativeCommands){r97_commands::SetActors({},false,scopeVersion.load(),GetTickCount64());r97_commands::Refresh(scopeVersion.load(),GetTickCount64());}
    enemy_animation::active=false;
    paired_melee::channel.Reset();
    r97_players::Pair(0,0,false);
    r15_audio::Link({},GetTickCount64());
    r97_look::Link({scopeVersion.load(),0,0,0,0,false,false});
    book.Link(0,false);
    assault_director::director.Link({},false);waveMembers.Link({},false);waveOrders.Link({},false);channel.Reset();spores::authority.Set({});spores::channel.Reset(GetTickCount64());authentication.reset();sentAt=serial=0;advertiseSelected=false;
}
inline void Pair(const encounter_join::Digest& key){authentication.emplace(key);}
inline bool ScopeChanged(const nr_enemy::Link& a,const nr_enemy::Link& b){
    return !a.Same(b)||a.host!=b.host||a.enabled!=b.enabled||a.connected!=b.connected;
}
inline void Link(const encounter_join::Session& session,std::uint64_t now,bool nativeRun){
    const bool host=session.GetRole()==encounter_join::Role::Host;
    const bool paired=authentication.has_value()&&session.PeerPresent(now)&&!session.SameRole();
    const bool following=paired&&session.Following();
    const auto prior=channel.Raw();
    const auto hostBoot=host?session.Boot():session.PeerBoot(),joinBoot=host?session.PeerBoot():session.Boot();
    r97_players::Pair(hostBoot,joinBoot,paired,session.CurrentSeq());
    // A peer can restart with the same pairing code and board sequence.
    if(prior.hostBoot&&prior.joinBoot&&(prior.hostBoot!=hostBoot||prior.joinBoot!=joinBoot))book.Link(0,false);
    book.Link(session.CurrentSeq(),following);
    const nr_enemy::Link link{host?session.Boot():session.PeerBoot(),host?session.PeerBoot():session.Boot(),
        session.CurrentSeq(),book.TrialEpoch(),now,following,host,nativeRun};
    const bool current=authentication.has_value()&&!session.SameRole()&&session.Following()&&nativeRun;
    const bool reliable=current&&!native_join::practiceProfile&&session.SupportsWaveStages();
    r97_melee::playerDodges.HoldoutLink(scopeVersion.load(),prior,link,current,reliable,session.Delivering());
    if(ScopeChanged(prior,link)){
        if(finisher_presentation::ownsDeath)finisher_presentation::ledger.EndScope({prior.hostBoot,prior.joinBoot,prior.run,prior.encounter},now);
        ++scopeVersion;infected_archetype::registry.Begin(scopeVersion.load());enemy_animation::active=false;paired_melee::channel.Reset();}
    if(ScopeChanged(prior,link)){
        impact::routeRun=link.run;impact::routeRoom=link.encounter;
        melee_trace::RoomState(scopeVersion.load(),host,hostBoot,joinBoot,link.run,link.encounter);
        enemy_motion::journal.SetRoom(link.enabled&&link.connected?
            enemy_motion::Room{hostBoot,joinBoot,link.run,link.encounter}:enemy_motion::Room{});
    }
    channel.LinkState(link);
    shield_trace::published.store(scopeVersion.load());
    if(ScopeChanged(prior,link)){
        // A Hello timeout discards work, never the board decision. On the
        // first transition from epoch zero, keep early host creations.
        const bool disconnected=!link.connected||!link.enabled;
        if(disconnected||(!prior.Same(link)&&!(prior.run==link.run&&!prior.encounter&&
            prior.hostBoot==link.hostBoot&&prior.joinBoot==link.joinBoot&&link.encounter==1)))
            spores::channel.Reset(GetTickCount64(),disconnected?"disconnected":"room changed");
    }
    hostCensusScope=host&&link.enabled?scopeVersion.load():0;
    stage_priority::decisions.Route(link.Fresh(now)&&r97_melee::playerDodges.SupportsStagePriority(scopeVersion.load())?scopeVersion.load():0,host);
    fight_owner::localHost=host;
    engaged::state.Route(link.Fresh(now)&&engaged::enabled&&r97_melee::playerDodges.SupportsEngagement(scopeVersion.load())?
        scopeVersion.load():0,host);
    const auto directionScope=scopeVersion.load();
    pair_direction::channel.Connect(!native_join::practiceProfile&&engaged::enabled&&link.Fresh(now)&&
        pair_direction::peerScope==directionScope?directionScope:0,now);
    player_shots::Body physical{};
    const enemy_ping::Room encounterBodies{link,scopeVersion.load(),player_shots::channel.EncounterIncarnations(link,now,&physical),
                                          session.SupportsDirectionalMarks()};
    enemy_ping::channel.Set(encounterBodies,now);
    enemy_wounds::channel.Set(encounterBodies,now);
    hit_visuals::channel.Set(encounterBodies,r97_melee::playerDodges.SupportsHitVisuals(scopeVersion.load()),now,
        r97_melee::playerDodges.SupportsHitCandidates(scopeVersion.load()));
    coop_revive::channel.Set(encounterBodies,now,{physical.entry,physical.id,physical.generation});
    // Keep assigned slots while the same Holdout is paused. WaveScope still
    // rejects incoming work until the matching peer is present again.
    if(link.connected||(!r97_melee::playerDodges.HoldoutPaused(scopeVersion.load())&&
       !(reliable&&assault_director::director.Ordinal(DirectorScope(link)))))
        waveOrders.Link(WaveScope(link),host,paired&&session.SupportsExtendedWaveClaims(),scopeVersion.load());
    assault_director::director.Link(DirectorScope(link),host,reliable,link.connected&&link.enabled);
    waveMembers.Link(DirectorScope(link),host);
    r15_audio::Link(link,now);
    r97_look::Link({scopeVersion.load(),link.hostBoot,link.joinBoot,link.run,link.encounter,link.enabled&&link.connected,link.host});
}
inline bool ReceiveWave(const wave_spawns::Message& message,const nr_enemy::Link& link,std::uint64_t now){
    if(message.claim||!message.birth.slot||message.terminal||link.host||!link.Fresh(now)||WaveScope(link)!=message.scope)
        return waveOrders.Receive(message,now);
    const auto& birth=message.birth;
    const auto key=book.OrderedKey(link.run,link.encounter,birth.spawner,birth.occurrence);
    const auto combat=book.HostWave(key,now,false);
    return waveOrders.Receive(message,now,!combat||combat->id!=birth.hostId);
}
inline bool Receive(std::span<const std::uint8_t> bytes,const sockaddr_in& from,const encounter_join::Address& peer,std::uint64_t now,std::uint64_t arrivalUs=0){
    if(carry::Marker(bytes)||pair_direction::Marker(bytes)||hostage::Marker(bytes)||spores::Marker(bytes)||stage_priority::Marker(bytes)||engaged::Marker(bytes)||hit_visuals::Marker(bytes)||breakables::Marker(bytes)||doors::Marker(bytes)||chains::Marker(bytes)||grapple_rescue::Marker(bytes)||enemy_wounds::Marker(bytes)||coop_death::Marker(bytes)||coop_revive::Marker(bytes)||enemy_ping::Marker(bytes)||enemy_ping::VoiceBankMarker(bytes)||bystander::Marker(bytes)||assault_members::Marker(bytes)||assault_director::Marker(bytes)||player_shots::Marker(bytes)||hunted_prep::Marker(bytes)||assault_clock::Marker(bytes)||enemy_shots::Marker(bytes)||wave_spawns::Marker(bytes)||r15_audio::Marker(bytes)||r15_awareness::Channel::Marker(bytes)||r97_melee::Messages::Marker(bytes)||r97_melee::Messages::RootMarker(bytes)||r97_melee::Messages::DodgeMarker(bytes)||r97_look::Marker(bytes)||command_wire::Marker(bytes)||nr_enemy::pose::IsPoseDatagram(bytes)||paired_melee::Marker(bytes)||enemy_segments::Marker(bytes)){
        if(!peer.Same(from)||!authentication){++channel.rejectPeer;return true;}
        const auto verify=[&](auto data,auto expected){
            const auto mac=authentication->Mac(data);unsigned difference{};
            for(unsigned i=0;i<mac.size();++i)difference|=mac[i]^expected[i];
            return !difference;
        };
        const auto scope=scopeVersion.load();const auto link=channel.Context(now);
        if(carry::Marker(bytes)){
            if(!r97_melee::playerDodges.SupportsCarry(scope)||!carry::channel.Receive(bytes,link,scope,now,verify))++channel.rejectPeer;
            return true;
        }
        if(pair_direction::Marker(bytes)){
            if(!pair_direction::channel.Receive(bytes,link,scope,now,verify))++channel.rejectPeer;
            return true;
        }
        if(hostage::Marker(bytes)){
            if(!hostage::channel.Receive(bytes,link,scope,now,verify))++channel.rejectPeer;
            return true;
        }
        if(spores::Marker(bytes)){
            const auto cloudLink=channel.Raw();
            if(!spores::channel.Receive(bytes,cloudLink,now,spores::authority.Active(cloudLink),verify))++channel.rejectPeer;
            return true;
        }
        if(stage_priority::Marker(bytes)){
            if(!r97_melee::playerDodges.SupportsStagePriority(scope)||!stage_priority::Receive(bytes,link,scope,now,verify))++channel.rejectPeer;
            return true;
        }
        if(engaged::Marker(bytes)){
            if(!engaged::Receive(bytes,link,scope,now,verify))++channel.rejectPeer;
            return true;
        }
        if(grapple_rescue::Marker(bytes)){
            if(!r97_melee::playerDodges.SupportsRescue(scope)||!grapple_rescue::channel.Receive(bytes,link,scope,now,verify,
                r97_melee::playerDodges.SupportsRescueFamilies(scope),r97_melee::playerDodges.SupportsRescueReadiness(scope),&grapple_rescue::NoteRefusal,
                    playback_options::reference.load()&&r97_melee::playerDodges.SupportsEscapeRoots(scope),
                    r97_melee::playerDodges.SupportsHostRescue(scope),r97_melee::playerDodges.SupportsRescueApproach(scope),
                    r97_melee::playerDodges.SupportsHoldCheck(scope),
                    grapple_rescue::SaveMarker(bytes)&&r97_melee::playerDodges.SupportsExactSpeech(scope,true)))++channel.rejectPeer;
            return true;
        }
        if(hit_visuals::Marker(bytes)){
            if(!hit_visuals::channel.Receive(bytes,now,verify))++channel.rejectPeer;
            return true;
        }
        if(enemy_wounds::Marker(bytes)){
            if(!enemy_wounds::channel.Receive(bytes,now,verify))++channel.rejectPeer;
            return true;
        }
        if(chains::Marker(bytes)){
            if(chains::enabled && !chains::channel.Receive(bytes,now,verify))++channel.rejectPeer;
            return true;
        }
        if(doors::Marker(bytes)){
            if(doors::enabled && !doors::channel.Receive(bytes,now,verify))++channel.rejectPeer;
            return true;
        }
        if(breakables::Marker(bytes)){
            if(!breakables::channel.Receive(bytes,now,verify))++channel.rejectPeer;
            return true;
        }
        if(coop_death::Marker(bytes)){
            if(!coop_death::channel.Receive(bytes,now,verify))++channel.rejectPeer;
            return true;
        }
        if(coop_revive::Marker(bytes)){
            if(!coop_revive::channel.Receive(bytes,now,verify))++channel.rejectPeer;
            return true;
        }
        if(enemy_ping::Marker(bytes)||enemy_ping::VoiceBankMarker(bytes)){
            if(!enemy_ping::channel.Receive(bytes,now,verify))++channel.rejectPeer;
            return true;
        }
        if(bystander::Marker(bytes)){
            auto& stream=bystander::FromOwner(bystander::HostFormat(bytes[3]));
            if(!r97_melee::playerDodges.SupportsBystander(scope)||
               !stream.Receive(bytes,link,scope,now,verify,r97_melee::playerDodges.SupportsBystanderTicket(scope),
                               r97_melee::playerDodges.SupportsGrabRoots(scope),r97_melee::playerDodges.SupportsPlayerLayer(scope),
                               r97_melee::playerDodges.SupportsTerminalRoles(scope),r97_melee::playerDodges.SupportsEscapeRoots(scope),
                               bystander::HostFormat(bytes[3])==link.host?r97_melee::playerDodges.PeerWantsReference(scope):
                               playback_options::reference.load()&&r97_melee::playerDodges.SupportsEscapeRoots(scope)))++channel.rejectPeer;
            return true;
        }
        if(player_shots::Marker(bytes)){player_shots::channel.Receive(bytes,now,verify);return true;}
        if(assault_members::Marker(bytes)){
            if(!waveMembers.ReceiveAudit(WaveScope(link),bytes,link.Fresh(now)&&r97_melee::playerDodges.SupportsAssaultMembers(scope),verify))
                ++channel.rejectPeer;
            return true;
        }
        if(assault_director::Marker(bytes)){
            if(bytes[3]=='3'){
                if(!link.host||!link.Fresh(now)||!assault_director::director.ReceiveAck(bytes,WaveScope(link),verify))
                    ++channel.rejectPeer;
                return true;
            }
            assault_director::Wave accepted{};
            if(!assault_director::director.ReceivePacket(bytes,WaveScope(link),!link.host&&link.Fresh(now),
               r97_melee::playerDodges.SupportsAssaultDirector(scope),verify,&accepted,
               !r97_melee::playerDodges.SupportsAssaultMembers(scope),r97_melee::playerDodges.SupportsWaveTest(scope)))++channel.rejectPeer;
            else waveMembers.Wave(accepted);
            return true;
        }
        if(hunted_prep::Marker(bytes)){
            if(!hunted_prep::channel.Receive(bytes,link,now,verify))++channel.rejectPeer;
            return true;
        }
        if(assault_clock::Marker(bytes)){
            assault_clock::clocks.Receive(bytes,link,scope,now,verify);return true;
        }
        if(enemy_shots::Marker(bytes))return enemy_shots::channel.Receive(bytes,link,scope,now,verify,[&](const auto& target,auto proof){
            return r15_awareness::channel.authority.GuestShot(link,scope,target,proof,now);
        },r97_melee::playerDodges.SupportsNpcLaunch(scope));
        if(wave_spawns::Marker(bytes)){
            wave_spawns::Message msg;
            const bool extended=bytes.size()==sizeof(wave_spawns::TransformPayload)+32;
            // Births can precede grouped motion and the reciprocal capability advertisement.
            // The signed join session already identifies the host and the encounter.
            const auto waveLink=extended?channel.Raw():link;
            if((bytes.size()!=wave_spawns::WireSize&&!extended)||
               (extended&&(waveLink.host||!waveLink.Fresh(now)))||
               !verify(bytes.first(bytes.size()-32),bytes.last(32))||
               !wave_spawns::DecodePayload(bytes.first(bytes.size()-32),extended,msg)||(extended&&msg.scope!=WaveScope(waveLink))||
               (msg.claim&&(!waveLink.Fresh(now)||!waveLink.host))||!ReceiveWave(msg,waveLink,now))++channel.rejectPeer;
            else if(!msg.claim&&!waveLink.host){
                if(msg.birth.slot){
                    auto r=wave_trace::Birth(wave_trace::Event::Received,msg.scope,msg.birth,now);
                    r.scope=scope;r.terminal=msg.terminal;wave_trace::journal.Note(r,true);
                    // A live receipt and its later terminal update share a birth key.
                    if(msg.terminal){r.event=wave_trace::Event::Closed;wave_trace::journal.Note(r,true);}
                }
                if(msg.signature)infected_archetype::registry.Observe(scope,msg.birth.spawner,msg.signature.archetype);
                waveMembers.Born(msg.scope,msg.birth,msg.terminal,now);
                waveMembers.Service(msg.scope,book,now,&waveOrders,&WaveFrame);
            }
            return true;
        }
        if(r15_audio::Marker(bytes))return r15_audio::Receive(bytes,now,verify);
        if(r15_awareness::Channel::Marker(bytes))return r15_awareness::channel.Receive(bytes,link,scope,now,verify);
        if(r97_melee::Messages::DodgeMarker(bytes))return r97_melee::playerDodges.Receive(bytes,link,scope,now,verify);
        if(r97_melee::Messages::RootMarker(bytes))return r97_melee::victimRoots.Receive(bytes,link,scope,now,verify);
        if(r97_melee::Messages::Marker(bytes))return r97_melee::messages.Receive(bytes,link,scope,now,verify);
        if(r97_look::Marker(bytes)){
            if(bytes.size()==368&&channel.Raw().Fresh(now)&&verify(bytes.first(336),bytes.last(32)))r97_look::Receive(bytes.first(336),now);
            else ++channel.rejectPeer;
            return true;
        }
        if(command_wire::Marker(bytes))return command_wire::Read(bytes,link,now,verify,[&](const auto& r){
            if(!r.episode)enemy_command_trace::journal.Record({link.hostBoot,link.joinBoot,link.run,link.encounter,
                r.spawner,r.ordinal,enemy_command_trace::Stage::Received,enemy_animation::Micros(),r.sequence,
                r.captureUs,static_cast<unsigned>(bytes.size())});
            return r97_commands::ReceiveAuthenticated(scope,r,r97_commands::Visual(link.host,scope,now),now)!=r97_commands::Arrival::Refused;
        },[&](const auto& invalid){r97_commands::ReceiveAuthenticated(scope,invalid,{},now);});
        if(enemy_segments::Marker(bytes))return enemy_segments::Receive(bytes,link,scope,now,verify);
        if(paired_melee::Marker(bytes))return paired_melee::channel.Receive(bytes,link,scope,now,verify,[&](const paired_melee::Pair& target){
            unsigned index{};enemy_animation::Map m{};
            if(!enemy_animation::active.load()||!enemy_animation::host.load()||!enemy_animation::Find(0,target.spawner,target.ordinal,index,m)||
               m.scope!=scope||m.id!=target.hostId||m.peerId!=target.guestId)return paired_melee::NativeVictim{};
            return paired_melee::NativeVictim{m.actor,m.generation};
        });
        return enemy_animation::Receive(bytes,link,scope,now,verify);
    }
    if(bytes.size()!=nr_enemy::WireBytes||bytes[0]!='N'||bytes[1]!='E'||bytes[2]!='C'||bytes[3]!='7')return false;
    const auto version=scopeVersion.load();
    nr_enemy::Packet packet;
    if(AcceptMotionPacket(channel,authentication?&*authentication:nullptr,peer.Same(from),bytes,packet,now)&&
       nr_enemy::Motion(packet.kind)&&packet.host&&packet.sample.poseReady){
        const auto& sample=packet.sample;
        if(nr_enemy::Bound(packet.kind)&&requestHostMotion.load(std::memory_order_relaxed))
            host_root::Receive(sample,version,arrivalUs?arrivalUs:enemy_animation::Micros(),packet.kind==nr_enemy::Kind::MatcherMotion?&packet.matcher:nullptr);
        if(version!=scopeVersion.load()||!nr_enemy::Fits(sample,channel.Raw()))return true;
        wave_trace::Motion(packet,nr_enemy::Bound(packet.kind),false,version,now);
        if(rescue_alignment::Watching()){
            rescue_alignment::Row row("infected received",2);row.sequence=sample.sequence;
            row.detail=sample.capturedUs;row.age=sample.age;row.Pose(sample.pose);
            rescue_alignment::journal.Target(version,0,sample.occurrence,sample.spawner,row);
        }
        evidence::spawns.Note({version,sample.spawner,sample.occurrence,sample.sourceId,sample.targetId,0,now,
            false,{},{},{},evidence::Point::From(sample.pose.position)});
        const r97_roots::Pose root{{sample.pose.position[0],sample.pose.position[1],sample.pose.position[2],1},sample.pose.rotation};
        r97_roots::Push({version,sample.spawner,sample.occurrence},static_cast<std::uint32_t>(sample.sequence),
                        sample.capturedUs,root,now,arrivalUs?arrivalUs:enemy_animation::Micros());
        if(sample.attack.episode)r27_attack_root::history.Push(version,sample,now);
    }
    return true;
}
template<class Transmit> void Send(std::uint64_t now,Transmit&& transmit){
    if(!authentication)return;
    const auto live=channel.Context(now);const auto version=scopeVersion.load();const auto sign=[&](auto data){return authentication->Mac(data);};
    const auto cloudLink=channel.Raw();
    spores::channel.Send(cloudLink,GetTickCount64(),spores::authority.Active(cloudLink),sign,transmit);
    if(r97_melee::playerDodges.SupportsStagePriority(version))stage_priority::Send(live,version,now,sign,transmit);
    pair_direction::channel.Send(live,version,now,sign,transmit);
    engaged::Send(live,version,now,sign,transmit,[&](const hits::Target& t){
        const auto row=book.TrialView(t.spawner,t.occurrence);
        return row.key.run==live.run&&row.key.encounter==live.encounter&&row.key.id==t.hostId&&row.peerId==t.guestId&&row.killed;
    });
    player_shots::channel.Send(now,sign,transmit);
    breakables::channel.Send(now,sign,transmit);
    if(doors::enabled)doors::channel.Send(now,sign,transmit);
    if(chains::enabled)chains::channel.Send(now,sign,transmit);
    enemy_ping::channel.Send(now,sign,transmit);
    enemy_wounds::channel.Send(now,sign,transmit);
    hit_visuals::channel.Send(now,sign,transmit);
    coop_revive::channel.Send(now,sign,transmit);
    coop_death::channel.Send(now,sign,transmit);
    if(live.Fresh(now)){
        const auto scope=WaveScope(live);
        const auto claimLimit=waveOrders.ClaimLimit(scope);
        for(unsigned n=0;n<4;++n){
            wave_spawns::Message msg{};
            if(!waveMembers.Claim(scope,now,msg,claimLimit)&&!waveOrders.NextMessage(scope,now,msg))break;
            if(!msg.claim){
                const auto key=book.OrderedKey(msg.scope.run,msg.scope.encounter,msg.birth.spawner,msg.birth.occurrence);
                msg.terminal=book.WaveTerminal(key,msg.birth.hostId,false);
            }
            auto sendBirth=[&](const auto& payload){
                const auto mac=sign(payload);
                std::array<std::uint8_t,sizeof(payload)+32> packet{};
                std::copy(payload.begin(),payload.end(),packet.begin());
                std::copy(mac.begin(),mac.end(),packet.begin()+payload.size());
                transmit(std::span<const std::uint8_t>(packet));
            };
            // The encoding is fixed at publication for the lifetime of this occurrence, including retries.
            if(wave_spawns::BirthRotation(msg.birth.rotation))sendBirth(wave_spawns::EncodeTransform(msg));
            else sendBirth(wave_spawns::Encode(msg));
        }
    }
    if(channel.Raw().Fresh(now)){
        for(unsigned i=0;i<4;++i){
            r97_look::Payload data{};if(!r97_look::Next(now,data))break;
            std::array<std::uint8_t,368> packet{};std::copy(data.begin(),data.end(),packet.begin());
            const auto mac=sign(data);std::copy(mac.begin(),mac.end(),packet.begin()+data.size());r97_look::Sent(transmit(std::span<const std::uint8_t>(packet)));
        }
    }
    // Keep paired actor/phase observation. The player command stream belongs
    // to the authenticated native join channel that also carries its state.
    if(enemy_animation::nativeCommands)r97_players::Refresh(now);
    if(live.Fresh(now)&&r97_melee::playerDodges.SupportsAssaultDirector(version)){
        const auto scope=WaveScope(live);
        assault_director::director.Negotiate(scope);
        assault_director::director.SendPacket(scope,now,sign,transmit,r97_melee::playerDodges.SupportsWaveTest(version));
        waveMembers.Service(scope,book,now,&waveOrders,&WaveFrame);
        if(r97_melee::playerDodges.SupportsAssaultMembers(version))waveMembers.SendAudit(scope,now,sign,transmit);
    }
    hunted_prep::channel.SendDue(live,now,sign,transmit);
    assault_clock::clocks.SendSamples(live,version,now,sign,transmit);
    r15_audio::Send(now,sign,transmit);
    r15_awareness::channel.Send(live,version,now,sign,transmit);
    enemy_shots::channel.Send(live,version,now,sign,transmit,[&](const auto& binding){
        return r15_awareness::channel.authority.HostShot(live,version,binding,now);
    });
    const bool ordinary=!native_join::practiceProfile;
    r97_melee::victimRoots.Send(live,version,now,sign,transmit,true,true,true,true,ordinary,ordinary,ordinary,ordinary,ordinary,ordinary,ordinary,ordinary);
    if(ordinary)
        r97_melee::playerDodges.Send<r97_melee::PlayerCatalogue::IncludeEscapeRoots>(live,version,now,sign,transmit,true);
    else r97_melee::playerDodges.Send<r97_melee::PlayerCatalogue::IncludeBodyPlacement>(live,version,now,sign,transmit,true);
    const bool shields=ordinary&&live.Fresh(now)&&r97_melee::playerDodges.SupportsHostage(version);
    hostage::channel.Connect(shields?version:0,now);
    if(shields)hostage::channel.Send(live,version,now,sign,transmit);
    const bool carryReady=shields&&r97_melee::playerDodges.SupportsCarry(version);
    carry::channel.Connect(carryReady?version:0,now);
    if(carryReady)carry::channel.Send(live,version,now,sign,transmit);
    if(ordinary&&r97_melee::playerDodges.SupportsBystander(version)){
        const bool tickets=r97_melee::playerDodges.SupportsBystanderTicket(version);
        const bool grabs=r97_melee::playerDodges.SupportsGrabRoots(version);
        const bool layers=r97_melee::playerDodges.SupportsPlayerLayer(version);
        const bool terminals=r97_melee::playerDodges.SupportsTerminalRoles(version);
        const bool escapes=r97_melee::playerDodges.SupportsEscapeRoots(version);
        const bool requested=r97_melee::playerDodges.PeerWantsReference(version);
        const bool receiveReference=escapes&&playback_options::reference.load();
        bystander::channel.SendFrames(live,version,now,sign,transmit,tickets,grabs,layers,terminals,escapes,live.host?receiveReference:requested);
        if(grabs)bystander::hostGrabs.SendFrames(live,version,now,sign,transmit,tickets,true,layers,terminals,escapes,live.host?requested:receiveReference);
    }
    if(ordinary&&r97_melee::playerDodges.SupportsRescue(version))grapple_rescue::channel.SendFrames(live,version,now,sign,transmit,r97_melee::playerDodges.SupportsHoldCheck(version));
    r97_melee::messages.Send(live,version,now,sign,transmit);
    paired_melee::channel.Send(live,version,now,sign,transmit);
    enemy_animation::Send(live,version,now,sign,transmit);
    if(!enemy_animation::nativeCommands){
        enemy_segments::Send(live,version,now,sign,transmit);
    }
    if(enemy_animation::nativeCommands&&live.host&&live.Fresh(now)&&serial<=UINT64_MAX-162){
        static std::array<nr_enemy::Sample,128> samples{};
        const bool bound=channel.WantsBoundMotion(now);
        const bool humanInterest=bound&&channel.WantsHumanMotion(now);
        const auto count=channel.TakeMotion(samples,now);
        for(unsigned i=0;i<count;++i){
            const auto& s=samples[i];
            auto kind=bound&&s.sourceId&&s.targetId&&s.sourceGeneration?nr_enemy::Kind::BoundMotion:nr_enemy::Kind::Observation;
            if(humanInterest&&kind==nr_enemy::Kind::BoundMotion&&s.humanStance!=nr_enemy::HumanStance::Unknown)
                kind=nr_enemy::Kind::HumanMotion;
            if(!s.look&&!nr_enemy::Bound(kind))continue;
            nr_enemy::Packet p{kind,true,live.hostBoot,live.joinBoot,++serial,live.run,live.encounter,s};
            SendMotionPacket(channel,*authentication,p,version,now,transmit);
        }
    }
    if(enemy_animation::nativeCommands){
        r97_commands::Refresh(version,now,live.Fresh(now)?r97_commands::Visual(live.host,version,now):r97_commands::Phase{},live.host);
        if(live.Fresh(now)){
            static r97_commands::Record record;const auto us=enemy_animation::Micros();
            const auto phase=r97_commands::Visual(live.host,version,GetTickCount64());
            const enemy_death::Room room{live.hostBoot,live.joinBoot,live.run,live.encounter};
            const auto binding=[&](unsigned slot){return r97_commands::SenderBinding(slot,version,room,phase);};
            const auto take=[&](unsigned slot,auto& frame){return r97_commands::Take(slot,version,us,frame,&phase,&room);};
            const auto send=[&](unsigned i,bool ordinaryPublisher,const r97_commands::Record& frame){
                const auto result=command_wire::TryEmit(frame,live,sign,transmit);
                const bool blocked=result==command_delivery::Result::SocketFailure;
                const int error=blocked?WSAGetLastError():0;
                const bool sent=result==command_delivery::Result::Sent;
                if(!frame.episode){
                    enemy_command_trace::Stamp stamp{live.hostBoot,live.joinBoot,live.run,live.encounter,
                        frame.spawner,frame.ordinal,sent?enemy_command_trace::Stage::Sent:enemy_command_trace::Stage::SendFailed,
                        enemy_animation::Micros(),frame.sequence,frame.captureUs,static_cast<unsigned>(
                            frame.payload.size()+command_wire::Header+command_wire::MacBytes)};
                    stamp.socketAttempted=blocked;stamp.socketError=error;
                    enemy_command_trace::journal.Record(stamp);
                }
                if(sent)r97_commands::Sent(frame);
                else if(ordinaryPublisher&&blocked)r97_commands::RefreshSendTable(i);
                limb_record::Wire({version,frame.spawner,0,frame.ordinal,0,
                    sent?limb_record::Stage::Sent:limb_record::Stage::SendFailed,frame.sequence,frame.captureUs,unsigned(result),1});
                return result;
            };
            command_delivery::Service(pendingCommands,record,binding,take,send);
        }else for(auto& pending:pendingCommands)pending.Bind(0);
    }
    if((sentAt&&now>=sentAt&&now-sentAt<100)||serial>UINT64_MAX-162)return;
    const auto scope=channel.Raw();
    if(!scope.Fresh(now))return;
    sentAt=now;
    if(transmit(authentication->Sign(channel.Offer(++serial))))++channel.sent;
    if(!scope.host&&requestHostMotion.load(std::memory_order_relaxed))
        transmit(authentication->Sign({nr_enemy::Kind::RootInterest,false,scope.hostBoot,scope.joinBoot,++serial,scope.run,scope.encounter}));
    if(!scope.host&&(host_timing::humanEnabled.load(std::memory_order_relaxed)||traceHumanStance.load(std::memory_order_relaxed)))
        transmit(authentication->Sign({nr_enemy::Kind::HumanRootInterest,false,scope.hostBoot,scope.joinBoot,++serial,scope.run,scope.encounter}));
    if(!scope.host&&infected_matcher::enabled.load(std::memory_order_relaxed)&&infected_matcher::producerReady.load()){
        // Both forms renew the ordinary lease on a new host. Old hosts understand the legacy form.
        const auto kind=advertiseSelected?nr_enemy::Kind::MatcherStateInterest:nr_enemy::Kind::MatcherInterest;
        advertiseSelected=!advertiseSelected;
        SendMatcherInterest(scope,++serial,*authentication,transmit,kind);
    }
    if(scope.host&&!enemy_animation::nativeCommands)for(unsigned slot=0;slot<encounter_join::MaxEnemies;++slot){
        const auto sample=channel.OutgoingAt(slot,++serial,now);
        if(sample&&transmit(authentication->Sign(*sample)))++channel.sent;
    }
    if(scope.host&&(channel.PeerCapabilities()&nr_enemy::CapHits))channel.OutgoingHits(now,[&](nr_enemy::Packet hit){
        hit.serial=++serial;if(!transmit(authentication->Sign(hit)))return false;++channel.sent;return true;
    });
}
}
