#pragma once
#include "../src/enemy_ping.hpp"
#include <stdexcept>

namespace enemy_ping_tests {
namespace ping=standalone::enemy_ping;
using ping::Id;
using ping::Target;
inline void Require(bool condition,const char* what){if(!condition)throw std::runtime_error(what);}
inline constexpr Target Runner{0xe4,0},Clicker{0xe4,1};
struct Roster {
    nr_enemy::View runner{},clicker{};
    nr_enemy::View TrialView(Id spawner,unsigned ordinal)const{
        for(const auto& v:{runner,clicker})if(v.key.spawner==spawner&&v.key.occurrence==ordinal)return v;
        return {};
    }
    nr_enemy::View Local(Id sid)const{
        for(const auto& v:{runner,clicker})if(v.key.id==sid)return v;
        return {};
    }
};
inline nr_enemy::View Live(Target t,Id localSid,Id peerSid){
    nr_enemy::View v;
    v.key={17,2,8,t.spawner,localSid,t.occurrence};v.following=v.paired=v.alive=v.peerAlive=true;v.peerId=peerSid;
    return v;
}
template<class Sign> struct Seat {
    const Sign& sign;
    ping::Channel channel;
    ping::Room room;
    Roster roster;
    struct Voice {bool local;Id cue,serial;};
    std::vector<Voice> heard;
    std::vector<Id> drawn;
    std::vector<unsigned> ages;
    unsigned voiceAttempts{};
    bool voiceReady=true;
    explicit Seat(bool host,const Sign& sign):sign(sign){
        room={{101,309,17,2,1,true,host,true},host?44u:73u,{23,61}};
        roster={Live(Runner,host?0x938:0x7b0,host?0x7b0:0x938),Live(Clicker,host?0x939:0x7b1,host?0x7b1:0x939)};
        At(1);
    }
    void At(Id now){room.link.at=now;channel.Set(room,now);}
    std::vector<ping::Buffer> Send(Id now){
        At(now);std::vector<ping::Buffer> batch;
        channel.Send(now,sign,[&](auto data){
            Require(data.size()==ping::WireSize,"enemy ping fixed wire size");
            ping::Buffer b;std::copy(data.begin(),data.end(),b.begin());batch.push_back(b);return true;
        });
        return batch;
    }
    bool Read(const ping::Buffer& b,Id now){
        At(now);return channel.Receive(b,now,[&](auto payload,auto signature){
            const auto expected=sign(payload);return std::equal(expected.begin(),expected.end(),signature.begin());
        });
    }
    bool Publish(Target t,Id cue,Id now){At(now);return channel.Publish(room,t,cue,now);}
    void Draw(Id now){
        At(now);drawn.clear();ages.clear();channel.Present(room,now,
            [&](Target t){return ping::Resolve(roster,room.link,t);},
            [&](Id sid,unsigned age){Require(age<ping::LifetimeMs,"draw after expiry");drawn.push_back(sid);ages.push_back(age);},
            [&](bool local,Id cue,Id serial){
                ++voiceAttempts;
                if(!voiceReady)return ping::VoiceResult::Pending;
                heard.push_back({local,cue,serial});return ping::VoiceResult::Played;
            });
    }
};

template<class Sign> void Duplex(bool firstIsHost,const Sign& sign){
    Seat<Sign> a(firstIsHost,sign),b(!firstIsHost,sign);
    Require(ping::FromLocal(a.roster,a.room.link,a.roster.runner.key.id)==Runner,"owner reticle resolves spawn ordinal zero");
    Require(!ping::FromLocal(a.roster,a.room.link,b.roster.runner.key.id),"peer script ID never identifies a local body");
    Require(a.Publish(Runner,7001,10)&&a.Publish(Clicker,7002,10)&&b.Publish(Runner,9001,10),"both seats publish distinct marking voices");
    Require(!a.Publish(Runner,7001,11)&&!a.Publish({Runner.spawner,128},7001,11),"active repeated press and invalid ordinal refused");
    a.Draw(11);b.Draw(11);
    Require(a.drawn.size()==2&&b.drawn.size()==1&&a.heard.size()==2&&b.heard.size()==1,"owners see and voice local marks immediately");
    auto offers=a.Send(11);auto peerOffer=b.Send(11);
    Require(offers.size()==2&&peerOffer.size()==1,"all local marks sent");
    Require(!a.Read(offers[0],12),"self reflection refused");
    auto damaged=offers[0];damaged.back()^=0x80;
    Require(!b.Read(damaged,12),"bad authentication refused");
    Seat<Sign> other(!firstIsHost,sign);other.room.link.encounter++;other.At(12);
    Require(!other.Read(offers[0],12),"another encounter refused");
    Require(b.Read(offers[1],14)&&b.Read(offers[1],14)&&a.Read(peerOffer.front(),14),"reordered and repeated offers accepted harmlessly");
    auto single=b.Send(14);auto peerProbe=a.Send(14);
    Require(single.size()==1&&peerProbe.size()==1,"a duplicate offer cannot make a second probe");
    // Lose each first probe and first offer. Each side retries until the owner confirms.
    auto aRetry=a.Send(172);auto bRetry=b.Send(175);
    for(const auto& packet:aRetry)b.Read(packet,176);
    for(const auto& packet:bRetry)a.Read(packet,176);
    for(Id t=180;t<800;t+=20){
        for(const auto& packet:a.Send(t)){b.Read(packet,t+1);b.Read(packet,t+1);}
        for(const auto& packet:b.Send(t+2)){a.Read(packet,t+3);a.Read(packet,t+3);}
        a.Draw(t+4);b.Draw(t+4);
    }
    Require(a.drawn.size()==2&&b.drawn.size()==2&&a.heard.size()==3&&b.heard.size()==3,"duplex overlapping marks draw once and each quote plays once");
    Require(std::count_if(a.heard.begin(),a.heard.end(),[](auto v){return !v.local&&v.cue==9001;})==1,"guest marker voice belongs to its owner");
    Require(std::count_if(b.heard.begin(),b.heard.end(),[](auto v){return !v.local&&(v.cue==7001||v.cue==7002);})==2,"remote local body and original two cues");
    Require(std::find(b.drawn.begin(),b.drawn.end(),b.roster.clicker.key.id)!=b.drawn.end(),"observer follows its own body for the second occurrence");
    Require(a.Send(810).empty()&&b.Send(810).empty(),"acknowledged marks add no idle traffic");
    b.roster.runner.peerKilled=true;b.Draw(812);
    Require(b.drawn.size()==1&&b.drawn[0]==b.roster.clicker.key.id,"peer kill retires the exact occurrence");
    b.roster.runner.peerKilled=false;b.Draw(813);
    Require(b.drawn.size()==1,"a retired occurrence never inherits the old mark on revival");
    b.roster.clicker.key.id++;b.Draw(814);
    Require(b.drawn.empty(),"local roster body replacement retires visible mark");
    for(Id t=1050;t<3050;t+=250){a.At(t);b.At(t);}
    a.Draw(3050);b.Draw(3050);
    Require(a.drawn.empty()&&b.drawn.empty(),"both three-second marks expire");
    Require(a.Publish(Runner,7001,3051),"re-mark after expiry");
}
template<class Sign> void DelayedAndStale(const Sign& sign){
    Seat<Sign> a(true,sign),b(false,sign);
    Require(a.Publish(Runner,74,10),"publish negotiation fixture");
    const auto offer=a.Send(10).front();
    Require(b.Read(offer,31),"received offer");
    auto probe=b.Send(32).front();
    Require(a.Read(probe,44),"received receiver challenge");
    auto confirmation=a.Send(45).front();
    // An observer whose enemy has not appeared yet waits without playing the wrong voice.
    b.roster.runner.paired=false;b.Draw(48);
    Require(b.Read(confirmation,49)&&b.Read(confirmation,50),"duplicate signed confirmation");
    b.Draw(50);Require(b.heard.empty()&&b.drawn.empty(),"voice waits for paired live target");
    b.roster.runner.paired=true;b.voiceReady=false;b.Draw(57);
    Require(b.heard.empty()&&b.drawn.size()==1,"marker independent of voice-bank readiness");
    b.voiceReady=true;b.Draw(65);b.Draw(216);
    Require(b.heard.empty()&&b.voiceAttempts==1,"unavailable voice is not polled every game frame");
    b.Draw(217);b.Draw(218);
    Require(b.heard.size()==1&&!b.heard[0].local&&b.heard[0].cue==74,"deferred owner quote plays once");
    b.room.bodies[1]++;b.Draw(240);
    Require(!b.Read(confirmation,242)&&b.drawn.empty(),"body reincarnation clears marks and rejects the previous binding");
    b.room.bodies[1]--;b.At(248);
    Require(!b.Read(confirmation,249),"returning to a previous binding cannot authorize an old confirmation");
    for(Id t=300;t<7400;t+=250){a.At(t);b.At(t);}
    Require(b.Read(offer,7400),"a delayed isolated first datagram is only an offer");
    auto lateProbe=b.Send(7401).front();
    Require(!a.Read(lateProbe,7402)&&a.Send(7402).empty(),"expired owner cannot confirm a delayed first datagram");
    b.Draw(7403);Require(b.drawn.empty()&&b.heard.size()==1,"no stale mark or quote on the observer");
    auto wrong=confirmation;wrong[5]=2;
    Require(!b.Read(wrong,7403),"noncanonical role refused");
    b.roster.runner.friendly=true;
    Require(!ping::FromLocal(b.roster,b.room.link,b.roster.runner.key.id),"friendly cannot be selected");
    b.roster.runner.friendly=false;b.roster.runner.guestDeathReported=true;
    Require(!ping::FromLocal(b.roster,b.room.link,b.roster.runner.key.id),"reported enemy death cannot be marked");
    Seat<Sign> quiet(false,sign);quiet.voiceReady=false;
    Require(quiet.Publish(Clicker,58,80),"unavailable-bank fixture");
    for(Id t=80;t<3080;t+=10)quiet.Draw(t);
    const auto attempts=quiet.voiceAttempts;quiet.voiceReady=true;quiet.Draw(3080);quiet.Draw(3400);
    Require(attempts==19&&quiet.voiceAttempts==attempts&&quiet.heard.empty()&&quiet.drawn.empty(),
            "expiry cancels an unavailable warning without playing it late");
}
template<class Sign> void StallsAndOverlap(const Sign& sign){
    Seat<Sign> a(true,sign),b(false,sign);
    auto deliver=[&](Id t){
        for(const auto& packet:a.Send(t))Require(b.Read(packet,t+1),"guest accepts matching duplex packet");
        for(const auto& packet:b.Send(t+2))Require(a.Read(packet,t+3),"host accepts matching duplex packet");
        a.Draw(t+4);b.Draw(t+4);
    };
    Require(a.Publish(Runner,44,100),"initial owner mark");
    for(Id t=100;t<350;t+=20)deliver(t);
    Require(a.heard.size()==1&&b.heard.size()==1,"a single mark reached both seats");
    for(auto* seat:{&a,&b}){
        // A script/HUD stall can make the body lease temporarily unavailable while the signed
        // session remains present. Do not present or capture until the original bodies return.
        ping::Room unknown=seat->room;unknown.link.at=630;unknown.bodies={};
        seat->channel.Set(unknown,630);
        Require(!seat->channel.Current(630).Ready(630)&&!seat->channel.Publish(seat->room,Clicker,9,630),"suspend during unverified body samples");
        seat->Draw(1240);
        Require(seat->drawn.size()==1&&seat->ages[0]>=1100&&seat->heard.size()==1,"same binding resumes original mark age and never repeats sound");
    }
    for(Id t=1450;t<2500;t+=250){a.At(t);b.At(t);}
    b.Draw(2500);
    Require(b.ages.size()==1&&ping::Opacity(b.ages[0])<.7f,"original mark fading out");
    Require(b.Publish(Runner,61,2501),"second owner can mark the same visible enemy");
    for(Id t=2510;t<2750;t+=20)deliver(t);
    Require(a.drawn.size()==1&&b.drawn.size()==1&&ping::Opacity(a.ages[0])==1.f&&ping::Opacity(b.ages[0])==1.f,
            "a new mark on a fading enemy shows the stronger opacity on both screens");
    Require(a.heard.size()==2&&b.heard.size()==2,"overlap still speaks both owners once");
    a.roster.runner.friendly=true;a.Draw(2780);
    a.roster.runner.friendly=false;a.Draw(2800);
    Require(a.drawn.empty()&&a.heard.size()==2,"previously verified target changed faction and lost both marks");
    auto disconnected=b.room;disconnected.link.connected=false;b.channel.Set(disconnected,2801);
    b.Draw(2810);
    Require(b.drawn.empty()&&b.heard.size()==2,"explicit disconnect clears even if the same identities return");
}
template<class Sign> void Run(const Sign& sign){
    Duplex(true,sign);Duplex(false,sign);DelayedAndStale(sign);StallsAndOverlap(sign);
}
}
