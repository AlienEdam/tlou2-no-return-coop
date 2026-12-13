// Included inside enemies. Only PresentRoot can offer a destination. The native
// UpdateRootLocator call consumes it once, before its normal matrix propagation.
namespace human_root {
using Id=std::uint64_t;
struct Offer {
    enemy_animation::Map map{};nr_enemy::Key key{};nr_enemy::Binding binding{};
    ordinary_binding::Ticket admission{};Id permit{},owner{},sequence{},frame{},tick{};RootPose pose{};
};
struct Slot {std::mutex mutex;Offer pending{};Id setterFrame{},spentFrame{},scope{},actor{};unsigned generation{};};
inline std::array<Slot,encounter_join::MaxEnemies> slots;
inline std::atomic<bool> setterInstalled{};
inline std::atomic<Id> late{},offered{},consumed{},yields{},stale{},signedYields{},attachedYields{};
inline bool Free(const enemy_animation::Map& m,const Track& t,Id now){
    namespace mem=native_join::native;
    if(!root_write::Current(root_write::Writer::EnemySetter,m.actor&&mem::Resolve({m.handle,m.generation,0})==m.actor,m.actor))return false;
    if(playback_options::Holds(m.actor,now)||r97_melee::Owns(m.scope,m.id,now)||paired_melee::channel.Protect(m,now)){++signedYields;return false;}
    tw_player_root_commit::Parent parent{};
    if(!mem::Read(m.actor+0x100,parent))return false;
    if(!tw_player_root_commit::Unparented(parent)){++attachedYields;return false;}
    if(enemy_animation::host||native_join::practiceProfile||!native_join::shared.actorAllowed||!worldActive||
       !enemy_animation::GuestControls(m,t.binding)||
       enemy_death::retail::ReadBound(base,m.actor,m.id,m.generation)!=enemy_death::Life::Alive||
       OrdinaryRootOwner(t,m,now).reason!=enemy_motion::RootAuthority::AI)return false;
    const auto phys=ReadPuppetPhysics(m.actor);
    if(!phys||phys->motion==retail::motion_writer::PhysicsDriven)return false;
    std::uintptr_t movement{},agent{},data{};unsigned kind{},handle{};
    if(!mem::Read(m.actor+0x1bc0,movement)||!movement||!mem::Read(movement+0x7cc,kind)||
       (kind==2&&!mem::Read(movement+0x7c8,handle))||
       !mem::Read(m.actor+0x1bc8,agent)||!agent||!mem::Read(agent+8,data)||!data)return false;
    if(kind==2&&handle!=UINT32_MAX){++attachedYields;return false;}
    const auto behavior=human_state::native::Behavior(m.actor);
    constexpr Id shootBehavior=9957164122803036658ull; // npc-shoot
    if(!behavior||*behavior==shootBehavior)return false;
    const auto stun=human_state::native::Stun(base,agent,data);
    const auto firing=enemy_motion::emissions[t.rosterSlot].load();
    if(!stun||*stun||(firing.scope==m.scope&&firing.id==m.id&&firing.generation==m.generation&&firing.frame==WaveFrame()))return false;
    const auto view=book.TryTrialAt(t.rosterSlot);
    return view.key==t.key&&view.paired&&view.peerId==m.peerId&&view.alive&&!view.killed&&view.peerAlive&&!view.peerKilled&&!view.friendly;
}
inline void Select(Slot& s,const enemy_animation::Map& m){
    if(s.scope==m.scope&&s.actor==m.id&&s.generation==m.generation)return;
    s.pending={};s.setterFrame=s.spentFrame=0;s.scope=m.scope;s.actor=m.id;s.generation=m.generation;
}
inline bool NeedsDecision(const enemy_animation::Map& m,Id frame,Id now){
    Track t{};if(!frame||!LookupTrack(m,now,t)||t.rosterSlot>=slots.size()||t.admission.Holding())return false;
    auto& s=slots[t.rosterSlot];
    {std::lock_guard guard(s.mutex);Select(s,m);
        if(s.spentFrame==frame||(s.pending.frame&&s.pending.sequence==t.current.sequence&&
            human_root_rules::Available(s.pending.frame,frame,s.pending.tick,now)))return false;
    }
    if(Free(m,t,now))return true;
    ++yields;return false;
}
inline bool Authorize(const enemy_animation::Map& m,const Track& t,const RootPose& pose,Id frame,Id now){
    if(!frame||t.rosterSlot>=slots.size())return false;
    const bool free=Free(m,t,now);
    auto& s=slots[t.rosterSlot];std::lock_guard guard(s.mutex);Select(s,m);
    if(!free){s.pending={};++yields;return false;}
    if(s.setterFrame==frame)++late;
    if(s.spentFrame==frame)return true;
    s.pending={m,t.key,t.binding,t.admission,t.admission.Read(),t.ownership,t.current.sequence,frame,now,pose};
    ++offered;return true;
}
inline bool Take(const enemy_animation::Map& m,RootPose& pose,Id now){
    Track live{};const auto frame=OrdinaryFrame();
    if(!frame||!LookupTrack(m,now,live)||live.rosterSlot>=slots.size())return false;
    auto& s=slots[live.rosterSlot];Offer offer{};
    {std::lock_guard guard(s.mutex);Select(s,m);s.setterFrame=frame;
        if(s.spentFrame==frame||!s.pending.frame)return false;
        offer=std::exchange(s.pending,Offer{});
    }
    if(offer.map!=m||!human_root_rules::Available(offer.frame,frame,offer.tick,now)||!enemy_animation::StillMapped(m,m.handle)||
       !Free(m,live,now)){++yields;return false;}
    Track current{};
    if(!LookupTrack(m,now,current)||current.key!=offer.key||current.binding!=offer.binding||
       current.ownership!=offer.owner||current.current.sequence!=offer.sequence||current.admission!=offer.admission||
       current.admission.Read()!=offer.permit||frame!=OrdinaryFrame()){++stale;return false;}
    std::lock_guard guard(s.mutex);
    if(!human_root_rules::Spend(s.spentFrame,frame,s.pending.frame!=0,s.scope==m.scope&&s.actor==m.id&&s.generation==m.generation)){++stale;return false;}
    pose=offer.pose;++consumed;return true;
}
}
