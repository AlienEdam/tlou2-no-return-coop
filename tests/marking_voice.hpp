#pragma once
#include "enemy_ping_transport.hpp"
#include "../src/enemy_ping_reticle.hpp"
#include "../src/enemy_ping_voice.hpp"
#include "../src/lib/enemy/wire.hpp"
#include <cstdio>

namespace r250_marking_voice_tests {
namespace fixture=enemy_ping_tests;
namespace ping=standalone::enemy_ping;
namespace hud=standalone::enemy_ping_hud;
namespace voice=standalone::ping_voice;
using ping::Id;

struct Input {
    bool down{};
    Id time{},target{};
    unsigned casts{},hits{};
    bool ButtonDown(bool& value) const {value=down;return true;}
    bool Aiming() const {return true;}
    bool StartCast(hud::CastTicket& ticket) {ticket={time,0,0};++casts;return true;}
    hud::Poll PollCast(hud::CastTicket ticket,Id& hit) {
        if(time<ticket.frame+40)return hud::Poll::Waiting;
        hit=target;++hits;return hud::Poll::Finished;
    }
};

struct Speaker {
    std::array<unsigned,3> queued{};
    unsigned deferred{},shown{};
};

template<class Seat> void Present(Seat& seat,Speaker& speaker,Id clock,Id time,Id look,bool local){
    std::array<bool,2> visible{};
    seat.At(clock);
    seat.channel.Present(seat.room,clock,
        [&](ping::Target target){return ping::Resolve(seat.roster,seat.room.link,target);},
        [&](Id sid,unsigned age){
            const bool runner=sid==seat.roster.runner.key.id;
            fixture::Require((runner||sid==seat.roster.clicker.key.id)&&age<ping::LifetimeMs,"mark resolves to this display's enemy");
            visible[runner?0u:1u]=true;++speaker.shown;
        },
        [&](bool fromHere,Id take,Id serial){
            fixture::Require(serial>=1&&serial<=3&&fromHere==local,"mark belongs to the character who pressed the button");
            const auto index=static_cast<size_t>(serial-1);
            fixture::Require(take==voice::Select(look,index),"the original marker's exact take survived delivery");
            const int queueCount=time<900?96:95;
            if(!voice::MarkQueueAvailable(queueCount)){++speaker.deferred;return ping::VoiceResult::Pending;}
            alignas(16) voice::Request request{voice::EventFor(look,take),take};request.mode=2;
            bool submittedMark=false;
            const bool consumed=voice::SubmitRequest(request,submittedMark,[&]{
                if(queueCount<96)++speaker.queued[index];
                return false; // Retail queues a priority -1 line without filling its optional request output.
            });
            return consumed?ping::VoiceResult::Played:ping::VoiceResult::Pending;
        });
    if(time==2100||time==2800)fixture::Require(visible[0]&&visible[1],"two deliberate marks stay independently visible");
    if(time==3500)fixture::Require(!visible[0]&&visible[1],"the runner mark expires while the clicker remains marked");
    if(time==8200)fixture::Require(!visible[0]&&!visible[1],"holding the button past expiry does not renew the mark");
    if(time==9500)fixture::Require(visible[0]&&!visible[1],"a released button can start a fresh mark on the same runner");
    if(time==12200)fixture::Require(!visible[0]&&!visible[1],"the new mark also expires after three seconds");
}

struct Result {Speaker owner,observer;unsigned presses{},hits{},droppedOffers{},droppedConfirms{},replays{};};

template<class Sign> Result Exercise(bool hostMarks,const Sign& sign){
    fixture::Seat<Sign> owner(hostMarks,sign),observer(!hostMarks,sign);
    const Id look=hostMarks?0xb24049aeb2888ba3ULL:0x86be255a91b57160ULL; // Ellie and Dina.
    hud::Reticle reticle;const hud::Player player{0x8100,73};Input input;Result result;
    auto exchange=[&](auto& from,auto& to,Id sendAt,Id receiveAt){
        for(const auto& wire:from.Send(sendAt)){
            ping::Datagram packet;fixture::Require(ping::Decode(wire,packet),"decode signed mark traffic");
            if(packet.serial==1&&packet.kind==ping::Kind::Offer&&!result.droppedOffers){++result.droppedOffers;continue;}
            if(packet.serial==1&&packet.kind==ping::Kind::Confirm&&!result.droppedConfirms){++result.droppedConfirms;continue;}
            fixture::Require(to.Read(wire,receiveAt)&&to.Read(wire,receiveAt),"receiver accepts original and repeated signed packet");
            ++result.replays;
        }
    };
    for(Id t=0;t<=12200;t+=20){
        const Id a=t+1000,b=t+42000;
        input.time=t;input.down=(t>=100&&t<400)||(t>=1800&&t<8400)||(t>=9000&&t<9120);
        input.target=(t>=1800&&t<8400)?owner.roster.clicker.key.id:owner.roster.runner.key.id;
        owner.At(a);
        for(unsigned callback=0;callback<2;++callback){
            if(const Id sid=reticle.Tick(input,owner.room.generation,player,a)){
                const auto target=ping::FromLocal(owner.roster,owner.room.link,sid);
                fixture::Require(owner.Publish(target,voice::Select(look,result.presses),a),"one new mark per intentional reticle edge");
                ++result.presses;
            }
        }
        exchange(owner,observer,a,b);exchange(observer,owner,b,a);
        for(unsigned callback=0;callback<2;++callback){
            Present(owner,result.owner,a,t,look,true);Present(observer,result.observer,b,t,look,false);
        }
    }
    fixture::Require(input.casts==3&&input.hits==3&&result.presses==3,"three press edges survive held input, duplicate callbacks and later re-mark");
    result.hits=input.hits;
    return result;
}

inline void Run(){
    encounter_join::Digest key{};key[6]=250;nr_enemy::Signer signer(key);
    const auto sign=[&](auto bytes){return signer.Mac(bytes);};
    const std::array rows={Exercise(true,sign),Exercise(false,sign)};
    for(size_t i=0;i<rows.size();++i){
        const auto& r=rows[i];const auto& o=r.owner.queued;const auto& p=r.observer.queued;
        std::printf("R250_MARK_PRESS origin=%s presses=%u hits=%u owner=%u,%u,%u observer=%u,%u,%u deferred=%u,%u dropped=%u,%u duplicates=%u highlightFrames=%u,%u\n",
                    i?"guest":"host",r.presses,r.hits,o[0],o[1],o[2],p[0],p[1],p[2],r.owner.deferred,r.observer.deferred,
                    r.droppedOffers,r.droppedConfirms,r.replays,r.owner.shown,r.observer.shown);
    }
    for(const auto& r:rows){
        const std::array<unsigned,3> singles{1,1,1};
        fixture::Require(r.owner.queued==singles&&r.observer.queued==singles,"each deliberate mark queues one exact warning on both PCs");
        fixture::Require(r.owner.deferred&&r.observer.deferred&&r.droppedOffers==1&&r.droppedConfirms==1&&r.replays>=9,
                         "queue deferral and independent network retries actually occurred in both directions");
    }
    std::puts("PASS r250 one marking quote per press on both PCs through deferred audio and packet retries");
}
}
