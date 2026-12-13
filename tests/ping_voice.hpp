#pragma once
#include "../src/enemy_ping_voice.hpp"
#include "../src/audio_wire.hpp"
#include <cstring>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace r247_ping_voice_tests {
inline void LocalExactStream(){
    namespace v=standalone::ping_voice;
    using S=v::Submission;
    constexpr std::uintptr_t image=0x10000000,actor=0x20000000,component=0x30000000;
    constexpr v::Id ellie=0x1b8811323cbfdd13ULL;
    const auto take=v::Select(ellie,0);
    if(!take||v::EventFor(ellie,take)!=v::Spotted)throw std::runtime_error("recorded Ellie mark take");
    int queued=95;
    v::Id look=ellie,process=v::Sid("Player"),character=v::Sid("ellie");
    std::uintptr_t unreadable{};
    const auto read=[&](std::uintptr_t address,auto& value){
        if(address==unreadable)return false;
        using T=std::remove_reference_t<decltype(value)>;
        if(address==image+v::MarkQueueCountRva)value=static_cast<T>(queued);
        else if(address==actor+0x180)value=static_cast<T>(look);
        else if(address==actor+0x48)value=static_cast<T>(process);
        else if(address==component+0x660)value=static_cast<T>(character);
        else throw std::runtime_error("unexpected exact-stream field");
        return true;
    };
    struct Binding {
        std::uintptr_t mine,peer;
        bool ready;
        bool Ready(v::Id)const{return ready;}
    } binding{actor,actor+0x10000,true};
    const auto resolve=[](std::uintptr_t body){return body;};
    const auto run=[&](bool remote,std::uintptr_t speaker,v::Id event,unsigned& entries){
        return v::SubmitOnBoundSeat(binding,remote,speaker,100,resolve,[&](std::uintptr_t owner){
            if(owner!=speaker)throw std::runtime_error("voice routed to the wrong body");
            if(const auto why=v::ExactStreamRefusal(image,owner,component,ellie,take,event,read))return *why;
            alignas(16) v::Request request{event,take};request.mode=2;
            volatile bool entered=false;
            if(!v::SubmitRequest(request,entered,[&]{++entries;return false;})||!entered)
                throw std::runtime_error("stock false after exact-stream entry");
            return S::Submitted;
        });
    };
    const auto expect=[&](std::optional<S> outcome,v::Id event=v::Spotted){
        unsigned entries{};
        if(run(false,actor,event,entries)!=outcome.value_or(S::Submitted))
            throw std::runtime_error("wrong local submit decision");
        if(entries!=(outcome?0u:1u))throw std::runtime_error("wrong local submit count");
    };
    unsigned entries{};
    binding.ready=false;expect(S::AudioBodies);binding.ready=true;
    if(run(false,binding.peer,v::Spotted,entries)!=S::AudioOwner||
       run(true,binding.mine,v::Spotted,entries)!=S::AudioOwner||
       run(false,0,v::Spotted,entries)!=S::AudioOwner||entries)
        throw std::runtime_error("local and partner speakers must match their seat");
    expect(std::nullopt);
    queued=96;expect(S::Queue);queued=-1;expect(S::Queue);queued=0;
    look=0;expect(S::ActorLook);look=ellie;
    process=v::Sid("NetCharacter");expect(S::ProcessType);
    process=0;expect(S::ProcessType);process=v::Sid("Player");
    character=0;expect(S::Character);character=v::Sid("ellie");
    expect(S::Take,v::Warn);
    unreadable=image+v::MarkQueueCountRva;expect(S::Queue);
    unreadable=actor+0x180;expect(S::ActorLook);
    unreadable=actor+0x48;expect(S::ProcessType);
    unreadable=component+0x660;expect(S::Character);
    unreadable=0;expect(std::nullopt);

    // On the other machine the same signed Ellie take belongs to its partner.
    // Each machine owns its queue and its speaker component.
    for(const auto guestRefusal:{S::Queue,S::Character}){
        queued=guestRefusal==S::Queue?96:0;
        character=guestRefusal==S::Character?0:v::Sid("ellie");
        expect(guestRefusal);
        std::swap(binding.mine,binding.peer);
        queued=0;character=v::Sid("ellie");entries=0;
        if(run(true,actor,v::Spotted,entries)!=S::Submitted||entries!=1)
            throw std::runtime_error("observer submits once for the same Ellie take");
        std::swap(binding.mine,binding.peer);
    }
}
inline void Run(){
    LocalExactStream();
    namespace v=standalone::ping_voice;
    const auto check=[](bool pass,const char* why){if(!pass)throw std::runtime_error(why);};
    std::array<unsigned,v::Voices.size()> appearances{};
    for(const auto& look:nr::LookCatalog){
        const auto* voice=v::ForLook(look.id);
        check(voice!=nullptr,"No Return look has a marking character");
        ++appearances[voice-v::Voices.data()];
        const auto first=v::Select(look.id,1),second=v::Select(look.id,2);
        check(first!=second&&v::Select(look.id,3)==first,"successive marks choose different exact takes");
        for(const auto take:{first,second}){
            check(v::Allowed(take)&&v::EventFor(look.id,take)==voice->event,"the speaker owns the signed take");
            for(const auto& other:v::Voices)if(other.character!=voice->character){
                check(take!=other.takes[0]&&take!=other.takes[1]&&!v::EventFor(look.id,other.takes[0]),
                      "a different body's speech cannot play from this actor");
            }
        }
    }
    for(const auto count:appearances)check(count>0,"each of the 12 speakers has a supported outfit");
    check(!v::Allowed(0)&&!v::Allowed(v::Sid("arbitrary-sound"))&&!v::Select(0,1)&&!v::EventFor(0,v::Voices[0].takes[0]),
          "unknown cue or appearance refused");
    for(const auto& voice:v::Voices){
        check(!nr_feedback::VoiceCue(voice.event)&&!nr_feedback::EnemyPainCue(voice.event)&&
              !standalone::r15_audio::wire::Generic(voice.event),"a mark cannot echo on the exertion, damage or spatial channel");
        alignas(16) v::Request request{voice.event,voice.takes[0]};request.mode=2;
        std::array<std::uint8_t,0x58> expected{};const std::int32_t priority=-1;
        std::memcpy(expected.data(),&voice.event,8);std::memcpy(expected.data()+8,&voice.takes[0],8);
        std::memcpy(expected.data()+0x50,&priority,4);expected[0x55]=2;
        check(std::memcmp(&request,expected.data(),expected.size())==0,"the native queue receives the selected event and exact take");
        request.stream=0;expected.fill(0);std::memcpy(expected.data(),&voice.event,8);
        std::memcpy(expected.data()+0x50,&priority,4);expected[0x55]=2;
        check(std::memcmp(&request,expected.data(),expected.size())==0,"ordinary audio retains its original request bytes");
    }
}
}
