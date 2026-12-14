#pragma once
#include "enemy_ping_voice.hpp"
#include "enemies.hpp"
#include "animation_native.hpp"
#include "audio.hpp"

namespace standalone::ping_voice {
inline std::atomic<std::uintptr_t> verifiedImage{};
inline bool Verify(std::uintptr_t base){
    using Pin=encounter_start_pin::Target;
    // The ordinary two player bodies use the typed, exact-stream route. The
    // separate NetCharacter arm picks a random stream and is excluded by MarkVoice.
    constexpr std::array pins={
        Pin{"VOX optional output selects return",0x334cc9,10,0x2f18f7e4695c7d85ULL},
        Pin{"VOX marks optional output complete",0x334d00,8,0xfc25a0e88e000b95ULL},
        Pin{"VOX global queue bound and insert",0x334d32,29,0x014f0602f2608790ULL},
        Pin{"VOX queue copies event and stream",0x334af6,24,0xfc0f7b0e0d8b25daULL},
        Pin{"VOX request selects exact stream",0x32f8bc,19,0xde9060da37979e79ULL},
        Pin{"VOX character selects take table",0x3310c5,70,0x627af111122dd8acULL},
        Pin{"VOX character matches take by stream",0x3311a1,50,0x0d330ba54fab2d6aULL}};
    for(const auto& pin:pins)if(!base||!enemies::Matches(base,pin)){verifiedImage=0;return false;}
    verifiedImage.store(base,std::memory_order_release);
    return true;
}

inline std::optional<unsigned> Character(bool remote,const enemy_ping::Room& room,Id now){
    namespace mem=native_join::native;
    if(!room.Ready(now))return {};
    if(!remote){
        unsigned index{};
        if(mem::Resolve(mem::Seat(0))&&mem::Read(mem::game+0x4162d0c,index)&&index<12)return index;
        return {};
    }
    auto& shared=native_join::shared;
    std::unique_lock lock(shared.mutex,std::try_to_lock);
    if(!lock)return {};
    const auto& peer=shared.other;
    if(!shared.otherAt||LocalObservationAge(now,shared.otherAt)>1000||!peer.bodyReady||
       peer.client!=room.link.host||peer.fxIncarnation!=room.bodies[room.link.host?1:0]||
       shared.local.scene!=native_join::Scene::Encounter||shared.local.place.start!=room.link.run||
       !native_join::SamePlace(shared.local.scene,shared.local.place,peer.scene,peer.place))return {};
    return peer.character;
}

inline Submission Present(void* context,bool remote,Id cue){
    namespace mem=native_join::native;
    if(!context||!mem::game||verifiedImage.load(std::memory_order_acquire)!=mem::game||!Allowed(cue)||
       !native_join::shared.actorAllowed.load()||!enemies::worldActive.load())return Submission::Context;
    const auto link=enemies::CurrentLink();
    if(!link.Fresh(GetTickCount64()))return Submission::Link;
    const auto seat=mem::Seat(remote?1:0);
    const auto actor=mem::Resolve(seat);
    Id look{};
    if(!actor||seat==mem::Seat(remote?0:1))return Submission::Seat;
    if(!mem::Read(actor+0x180,look))return Submission::Look;
    const bool ellieCue=EventFor(Voices.front(),cue)!=0;
    if(ellieCue){
        const auto now=GetTickCount64();
        if(Character(remote,enemy_ping::channel.Current(now),now)!=0u)return Submission::Character;
    }else if(!EventFor(look,cue))return Submission::Look;
    if(remote&&!animation::OwnedEncounterPartner(seat,actor,link.run))return Submission::Partner;
    if(mem::Seat(remote?1:0)!=seat||mem::Resolve(seat)!=actor)return Submission::SeatChanged;
    return r15_audio::MarkVoice(actor,look,cue,remote,ellieCue);
}
}
