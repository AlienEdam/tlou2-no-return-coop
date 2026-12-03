#pragma once
#include "host_hits.hpp"
#include "animation_native.hpp"
#include "world-sync/native-enemy-candidate-v15/types.hpp"

namespace standalone::guest_combat {
struct HostReach {
    using Handle=native_join::native::Handle;
    struct Source {Handle handle{};native_join::Body body{};};
    struct Close {hits::Scope scope{};hits::Target target{};Handle source{},victim{};unsigned book{};hits::Time at{};};
    std::array<Close,128> recentContacts{}; // The serialized script callback is the sole reader and writer.
    static constexpr hits::Time Window=1800;
    static bool Within(const native_join::Body& source,const std::array<float,3>& victim){
        float d2{};for(unsigned i=0;i<3;++i){const auto d=source.v[i]-victim[i];d2+=d*d;}
        return std::isfinite(d2)&&d2<=2.5f*2.5f;
    }
    static Source Player(const nr_enemy::Link& l,std::uint64_t now){
        Source out;if(!l.host||!l.Fresh(now))return {};
        out.handle=native_join::native::Seat(1);const auto actor=native_join::native::Resolve(out.handle);
        if(!actor||!animation::OwnedEncounterPartner(out.handle,actor,l.run)||!animation::ReadWorldBody(actor,out.body)||
           !native_join::ValidBody(out.body)||!animation::OwnedEncounterPartner(out.handle,actor,l.run))return {};
        return out;
    }
    void Record(const nr_enemy::Link& l,const nr_enemy::View& v,const nr_enemy::Reading& reading,const Source& source,hits::Time now){
        if(!source.handle.slot||!l.host||!v.key||!v.paired||!v.peerId||!v.alive||v.friendly||v.key.run!=l.run||
           v.key.encounter!=l.encounter||v.slot>=recentContacts.size()||reading.binding.id!=v.key.id||!Within(source.body,reading.pose.position))return;
        const auto& b=reading.binding;Handle victim{};victim.generation=b.generation;
        if(!native_join::native::Read(b.actor+0x80,victim.slot)||native_join::native::Resolve(victim)!=b.actor)return;
        recentContacts[v.slot]={{l.hostBoot,l.joinBoot,l.run,l.encounter},{v.key.spawner,v.key.occurrence,v.peerId,v.key.id},source.handle,victim,v.key.book,now};
    }
    bool Verified(const hits::Event& hit,const hits::Observation& obs,Handle source,hits::Time now)const{
        if(obs.slot>=recentContacts.size()||hit.cause!=hits::Cause::Finisher)return false;
        const auto& c=recentContacts[obs.slot];
        return c.at&&now>=c.at&&now-c.at<=Window&&c.scope==hit.scope&&c.target==hit.target&&c.source==source&&
            c.victim.slot==obs.victim.entry&&c.victim.generation==obs.victim.generation&&c.book==obs.victim.book;
    }
};
inline HostReach hostReach;
}
