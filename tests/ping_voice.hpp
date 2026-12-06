#pragma once
#include "../src/enemy_ping_voice.hpp"
#include "../src/audio_wire.hpp"
#include <cstring>
#include <stdexcept>

namespace r247_ping_voice_tests {
inline void Run(){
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
