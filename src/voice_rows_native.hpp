#pragma once
#include "voice_rows.hpp"
#include "audio_identity.hpp"
#include "enemy_ping_voice.hpp"
#include "retail_pins.hpp"
#include "lib/method6/enemy/feedback_routes.hpp"

namespace standalone::voice_rows {
namespace identity=r15_audio::identity;
namespace pins=retail::voice_rows;
using identity::Read;
inline std::atomic<Id> verified{};
inline void Verify(Id image){
    for(const auto& pin:pins::Pins)if(!pin_match::Matches(image,pin))return;
    verified=image;
}
// Use the same definition, character lookup and exact-take comparison as
// the stock queue consumer. Never retain pointers into the character bank.
inline Choice Lookup(Id voice,Id event,Id seed){
    const auto image=verified.load();
    if(!image||!voice||!event)return {voice,event,0,0,false,true};
    __try{
        const auto definition=reinterpret_cast<Id(*)(Id)>(image+pins::Event.rva)(event);
        Id kind{},name{};
        if(!definition||!Read(definition-8,kind)||kind!=0x956a152fb15efc31ULL||
           !Read(definition,name)||name!=event)return {voice,event,0,0,false,true};
        const auto row=reinterpret_cast<Id(*)(Id,Id)>(image+pins::Character.rva)(definition,voice);
        return Pick(voice,event,row,seed,[](Id at,auto& field){return Read(at,field);});
    }__except(EXCEPTION_EXECUTE_HANDLER){return {voice,event,0,0,false,true};}
}
struct Speaker {
    Id actor{},component{},voice{};
    identity::Body owner{};
};
inline const char* Bind(Speaker& s,bool enemy){
    const auto image=verified.load();
    if(!image)return "voice pins";
    s.owner=identity::BodyOf(s.actor);
    if(!s.owner)return "missing body";
    Id table{},getter{},method{};
    if(!Read(s.actor,table)||!Read(table+0x648,getter)||!getter)return "getter";
    __try{
        if(enemy){
            if(getter!=image+0x47f330)return "enemy getter";
            if(!Read(s.actor+0x22b8,s.component))return "component read";
        }else s.component=reinterpret_cast<Id(*)(Id)>(getter)(s.actor);
    }__except(EXCEPTION_EXECUTE_HANDLER){return "getter fault";}
    if(!s.component)return "component";
    if(identity::Handle(s.component+0x50)!=s.owner)return "component owner";
    if(!Read(s.component,table)||!Read(table+0xf8,method)||method!=image+nr_feedback::routes::VoiceSubmit.rva)
        return "submit method";
    if(!Read(table+0x188,method)||method!=image+retail::speech::Pins[retail::speech::Vox].rva)return "queue consumer";
    if(!Read(s.component+0x660,s.voice)||!s.voice)return "missing voice";
    return identity::Resolve(s.owner)==s.actor?nullptr:"stale body";
}
inline bool Available(){
    std::int32_t count{};
    return verified&&Read(verified.load()+ping_voice::MarkQueueCountRva,count)&&ping_voice::MarkQueueAvailable(count);
}
inline bool Issue(const Speaker& s,const Choice& line,unsigned char mode,bool& returned){
    alignas(16) ping_voice::Request request{line.event,line.take};
    request.mode=mode;
    __try{
        returned=reinterpret_cast<bool(*)(Id,const void*)>(verified.load()+nr_feedback::routes::VoiceSubmit.rva)(s.component,&request);
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
}
