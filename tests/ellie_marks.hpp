#pragma once
#include "directional_marks.hpp"
#include "marking_voice.hpp"
#include "voice_submit.hpp"

namespace ellie_mark_tests {
using namespace standalone;
using enemy_ping_tests::Require;
inline void Run(){
    namespace v=ping_voice;
    using D=v::Direction;
    constexpr auto first=v::Sid("ell-gen-040213-235-53"),unknown=v::Sid("custom-player-body");
    const auto* ellie=v::ForPlayer(0,unknown);
    Require(ellie==&v::Voices.front()&&!v::ForPlayer(1,unknown),"physical Ellie with uncatalogued outfit");
    v::Rotation rotation;
    unsigned outfits{};
    for(const auto& look:nr::LookCatalog)if(v::ForLook(look.id)==ellie){
        ++outfits;
        rotation={};
        Require(v::ForPlayer(0,look.id)==ellie&&v::Choose(ellie,0,D::Right,true,rotation)==first,"all Ellie looks use the pilot");
    }
    Require(v::Choose(ellie,0,D::Right,false,rotation)==ellie->takes[0]&&v::Choose(ellie,1,D::Above,true,rotation)==ellie->takes[1]&&
            v::EventFor(*ellie,first)==v::Right,"stock fallback and directional event");
    for(const auto& other:v::Voices)if(&other!=ellie)Require(!v::EventFor(other,first),"other voices excluded");
    for(const auto& line:v::Imported){
        Require(v::MarkCaption(line.subtitle,true,[&](const auto& known){return known.stream==line.stream;})==line.text,
                "active exact take resolves its own subtitle");
        Require(!v::MarkCaption(line.subtitle,true,[](const auto&){return false;})&&
                !v::MarkCaption(line.subtitle,false,[](const auto&){return true;}),"unrelated text remains stock");
    }
    Require(v::SubtitleKey("ell-gen-040213-235-53")==0x64380bcdcd8776faULL&&
            !v::MarkCaption(12345,true,[](const auto&){return true;}),"real embedded pilot key and unknown caption");
    rotation={};
    unsigned longLines{};
    std::array<int,4> lastPhrase{-1,-1,-1,-1};
    std::array<std::array<v::Id,3>,4> lastTake{};
    for(unsigned cycle=0;cycle<24;++cycle){
        for(D direction:{D::Right,D::Left,D::Behind,D::Front}){
            const auto index=static_cast<size_t>(direction);
            const auto take=v::Choose(ellie,cycle,direction,true,rotation);
            const auto* line=v::ImportedTake(take);
            Require(line&&line->direction==direction&&v::EventFor(*ellie,take)==line->event,"catalogue directions");
            Require(lastPhrase[index]!=static_cast<int>(line->phrase),"independent direction history");
            if((direction==D::Right&&line->phrase==0)||(direction==D::Behind&&line->phrase==1))
                Require(lastTake[index][line->phrase]!=take,"alternate a phrase's two recordings");
            lastTake[index][line->phrase]=take;
            lastPhrase[index]=line->phrase;
            if(direction==D::Front&&line->phrase==2)++longLines;
            const auto saved=rotation;
            for(D fallback:{D::Above,D::Below,D::Unknown})
                Require(v::Choose(ellie,cycle,fallback,true,rotation)==ellie->takes[cycle%2],"vertical/unknown fallback");
            Require(v::Choose(ellie,cycle,direction,false,rotation)==ellie->takes[cycle%2]&&
                    saved.steps==rotation.steps&&saved.alternate==rotation.alternate,"missing bank preserves history");
        }
    }
    Require(longLines==4,"occasional long forward warning");
    for(bool host:{false,true}){
        nr_enemy::Signer signer(encounter_join::Digest{});
        const auto sign=[&](auto bytes){return signer.Mac(bytes);};
        enemy_ping_tests::Seat<decltype(sign)> a(host,sign),b(!host,sign);
        a.room.directionalMarks=b.room.directionalMarks=true;a.At(100);b.At(100);
        Require(!a.channel.Current(100).ellieMarks,"legacy peer uses stock");
        unsigned misses{};
        Require(!a.channel.PublishChosen(a.room,{},100,{},false,[&](bool){++misses;return first;})&&!misses,"miss never chooses");
        a.channel.VoiceBank(a.room,true,100);b.channel.VoiceBank(b.room,true,100);
        const auto advert=b.Send(100).front();
        auto bad=advert;bad[24]^=1;
        Require(enemy_ping::VoiceBankMarker(advert)&&!enemy_ping::Marker(advert)&&!a.Read(bad,100)&&a.Read(advert,100),"separately signed capability");
        Require(a.channel.Current(100).ellieMarks,"two English banks ready");
        rotation={};
        unsigned picks{};
        auto choose=[&](bool ready){++picks;return v::Choose(ellie,0,D::Right,ready,rotation);};
        Require(a.channel.PublishChosen(a.room,enemy_ping_tests::Runner,100,{},false,choose),"accepted press");
        Require(!a.channel.PublishChosen(a.room,enemy_ping_tests::Runner,101,{},false,choose)&&picks==1,"rejected press cannot rotate");
        for(unsigned at:{102u,103u,104u,270u}){
            for(const auto& frame:a.Send(at))Require(b.Read(frame,at),"owner to observer");
            for(const auto& frame:b.Send(at))Require(a.Read(frame,at),"observer to owner");
            a.Draw(at);b.Draw(at);
        }
        Require(a.heard.size()==1&&b.heard.size()==1&&a.heard.front().cue==first&&b.heard.front().cue==first,"one signed pilot take per seat");
        auto prototype=advert;
        prototype[2]='M';
        enemy_ping::Datagram oldBank{};
        Require(enemy_ping::Decode(prototype,oldBank),"decode bank scope");
        ++oldBank.serial;oldBank.cue=1;
        prototype=enemy_ping::Encode(oldBank);prototype[2]='V';
        const auto signature=sign(enemy_ping::Bytes(prototype).first(enemy_ping::Payload));
        std::copy(signature.begin(),signature.end(),prototype.begin()+enemy_ping::Payload);
        Require(a.Read(prototype,270)&&!a.channel.Current(270).ellieMarks,"partial or different bank uses stock");
        b.channel.VoiceBank(b.room,false,271);
        for(const auto& frame:b.Send(271))Require(a.Read(frame,271),"revoke");
        Require(!a.channel.Current(271).ellieMarks&&a.Read(advert,272)&&!a.channel.Current(272).ellieMarks,"stale peer bank cannot rearm");
    }
    for(bool newerIsHost:{false,true})for(bool legacy:{false,true}){
        nr_enemy::Signer signer(encounter_join::Digest{});
        const auto sign=[&](auto bytes){return signer.Mac(bytes);};
        enemy_ping_tests::Seat<decltype(sign)> a(newerIsHost,sign),b(!newerIsHost,sign);
        a.room.directionalMarks=b.room.directionalMarks=true;a.At(100);b.At(100);
        a.channel.VoiceBank(a.room,true,100);
        if(!legacy)b.channel.VoiceBank(b.room,false,100);
        for(const auto& frame:b.Send(100))Require(a.Read(frame,100),"missing bank advert");
        Require(a.channel.PublishChosen(a.room,enemy_ping_tests::Runner,100,{},false,[&](bool imported){
            Require(!imported,"legacy or one missing English bank");return v::Choose(ellie,1,D::Right,imported,rotation);
        }),"mixed pair accepts mark");
        for(unsigned time:{101u,102u,262u,263u,264u}){
            for(const auto& frame:a.Send(time)){
                if(legacy&&enemy_ping::VoiceBankMarker(frame))continue;
                Require(b.Read(frame,time),"mixed pair receives mark");
            }
            for(const auto& frame:b.Send(time))Require(a.Read(frame,time),"mixed pair retry");
            a.Draw(time);b.Draw(time);
        }
        Require(a.heard.size()==1&&b.heard.size()==1&&a.heard.front().cue==ellie->takes[1]&&
                b.heard.front().cue==ellie->takes[1],"one matching stock take on mixed pair");
    }
    int queue=0;v::Id field=0;unsigned guest=0,observer=0;
    auto run=[&](bool canonical,unsigned& entries){
        const auto read=[&](std::uintptr_t at,auto& out){
            using T=std::remove_reference_t<decltype(out)>;
            if(at==v::MarkQueueCountRva+0x10000)out=static_cast<T>(queue);
            else if(at==0x20180)out=static_cast<T>(unknown);
            else if(at==0x20048)out=static_cast<T>(v::Sid("Player"));
            else if(at==0x30660)out=static_cast<T>(field);
            else return false;
            return true;
        };
        const auto refused=v::ExactStreamRefusal(0x10000,0x20000,0x30000,unknown,ellie->takes[0],v::Spotted,read,canonical);
        if(!refused)++entries;
        return refused;
    };
    Require(run(false,guest)==v::Submission::Character&&!guest,"archived zero-owner pattern with empty field");
    Require(!run(true,guest)&&guest==1,"physical Ellie with empty field");
    field=v::Sid("ellie");Require(!run(true,observer)&&observer==1,"observer's Ellie submission");
    field=v::Sid("abby");Require(!run(true,guest),"incorrect skin mapping");
    queue=96;Require(run(true,guest)==v::Submission::Queue,"full queue remains pending");
    std::printf("PASS r495 Ellie mark rotation and agreements on %u catalogued outfits and a custom look, both seats, legacy and queue controls\n",outfits);
}
}
