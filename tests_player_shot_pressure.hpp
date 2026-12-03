#pragma once
#include "src/player_shot_events.hpp"
#include "src/world-sync/native-enemy-candidate-v15/wire.hpp"
#include <stdexcept>
#include <vector>

namespace shot_pressure_tests {
namespace s=standalone::player_shots;
using Id=s::Id;
using Bytes=std::vector<std::uint8_t>;
constexpr Id Start=3200;
inline void Need(bool pass,const char* what){if(!pass)throw std::runtime_error(what);}
inline encounter_join::Digest Key(){encounter_join::Digest key{};key[7]=91;key[12]=202;return key;}
struct Node {
    nr_enemy::Signer signer{Key()};
    s::Channel ch;
    s::Context scope{};
    s::BodyPair bodies{{13,21,4},{27,55,9}};
    explicit Node(bool host){
        scope.link={77,98,0,0,Start,true,host,true};scope.rules=35;scope.board[0]=19;
        scope.scene=native_join::Scene::Encounter;scope.place={0x4d2,0x600,2};
        scope.localLook=host?127:895;scope.remoteLook=host?895:127;
        Refresh(Start);
    }
    void Refresh(Id t){scope.link.at=t;ch.SetContext(scope,t);ch.SetBodies(bodies,t);}
    bool Add(const s::Event& e,Id t){return ch.Publish(ch.Current(t),e,t);}
    std::vector<Bytes> Send(Id t,bool transmit=true){
        std::vector<Bytes> batch;
        ch.Send(t,[&](s::Span p){return signer.Mac(p);},[&](s::Span p){
            batch.emplace_back(p.begin(),p.end());return transmit;
        });
        return batch;
    }
    bool Receive(const Bytes& data,Id t){
        return ch.Receive(data,t,[&](s::Span p,s::Span tag){
            const auto hash=signer.Mac(p);return std::equal(hash.begin(),hash.end(),tag.begin(),tag.end());
        });
    }
};
struct Pair {
    Node sender,observer;
    explicit Pair(bool host):sender(host),observer(!host){}
    void Exchange(Id t){
        sender.Refresh(t);observer.Refresh(t);
        sender.scope.peerIncarnation=observer.ch.AdvertisedIncarnation(t);
        observer.scope.peerIncarnation=sender.ch.AdvertisedIncarnation(t);
        sender.Refresh(t);observer.Refresh(t);
    }
};
inline s::Kind KindOf(const Bytes& data){return static_cast<s::Kind>(data.at(4));}
inline s::Event Track(Id n){
    s::Event e;e.kind=s::Kind::ThrowTrack;e.cue=s::MolotovItem;e.objectId=n;e.start={2,3,5};e.direction={1,2,4};return e;
}
inline s::Event Sound(){
    s::Event e;e.kind=s::Kind::Sound;e.cue=0xf5363301a2ac71a0ULL;e.origin=1;e.start={2,3,5};return e;
}
inline s::Event Mine(s::Kind k,Id n){
    s::Event e;e.kind=k;e.cue=s::TrapMineItem;e.objectId=n;
    if(k==s::Kind::MinePlace){e.start={2,3,5};e.direction={0,1,0};e.rotation={0,0,0,1};}
    return e;
}
inline s::Event Flame(bool on){
    s::Event e;e.kind=s::Kind::Flame;e.cue=s::FlamethrowerItem;e.objectId=32;e.style=on?1:0;return e;
}
inline void Incarnations(bool host){
    Pair p(host);auto& a=p.sender;auto& b=p.observer;
    const auto plant=Mine(s::Kind::MinePlace,10);
    Need(a.ch.AdvertisedIncarnation(Start)==1&&!a.Add(plant,Start)&&a.Send(Start).empty(),"valid local body advertises while a zero peer cannot enqueue");
    p.Exchange(Start);
    Need(a.Add(plant,Start)&&a.Add(Mine(s::Kind::MinePlace,11),Start),"two real prior-incarnation plants");
    const auto old=a.Send(Start);Need(old.size()==2&&b.Receive(old[0],Start+1),"one old plant arrives, one remains unseen");
    b.ch.Present(Start+1,[](const auto&,const auto&,auto& work){work.entry=88;return s::Presentation::Pending;});
    ++b.bodies.remote.generation;b.Refresh(Start+2);
    Need(b.ch.AdvertisedIncarnation(Start+2)==2&&!b.Receive(old[1],Start+3),"unseen age-zero mine cannot cross a recipient generation change");
    b.ch.Present(Start+3,[](const auto&,const auto&,auto&)->s::Presentation{throw std::runtime_error("old pending plant survived rebind");});
    Need(a.Add(plant,Start+3),"sender can still have the previous heartbeat");
    auto staleTarget=a.Send(Start+3);Need(staleTarget.size()==1&&!b.Receive(staleTarget[0],Start+3),"obsolete destination signature is refused");
    p.Exchange(Start+4);p.Exchange(Start+5);
    Need(a.ch.AdvertisedIncarnation(Start+5)==1&&b.ch.AdvertisedIncarnation(Start+5)==2&&a.Send(Start+5).empty(),
         "peer heartbeat invalidates only old work and cannot oscillate seat tokens");
    Need(a.Add(plant,Start+5),"sender immediately uses the acknowledged partner");
    const auto fresh=a.Send(Start+5);Need(fresh.size()==1&&b.Receive(fresh[0],Start+6),"new destination incarnation accepted");
    ++a.bodies.local.generation;a.Refresh(Start+7);
    Need(a.ch.AdvertisedIncarnation(Start+7)==2&&a.Add(plant,Start+7),"sender announces its replacement");
    auto early=a.Send(Start+7);
    Need(early.size()==1&&!b.Receive(early[0],Start+8),"receiver must learn a new initiating seat");
    p.Exchange(Start+9);
    Need(b.Receive(early[0],Start+10)&&!b.Receive(fresh[0],Start+10),"fresh initiating seat is accepted as soon as its heartbeat arrives");
    b.ch.SetBodies({},Start+11);Need(!b.ch.AdvertisedIncarnation(Start+11),"gone body advertises zero");
    a.scope.peerIncarnation=0;a.Refresh(Start+11);
    Need(a.ch.AdvertisedIncarnation(Start+11)==2&&!a.Add(plant,Start+11)&&a.Send(Start+60).empty(),
         "zero peer cancels retry backlog without changing the sender incarnation");
}
inline void Capacity(bool host){
    Pair p(host);p.Exchange(Start);
    auto& a=p.sender;auto& b=p.observer;
    unsigned tracks{},sounds{};
    for(unsigned i=0;i<256;++i){
        if(a.Add(Track(i+1),Start))++tracks;
        if(a.Add(Sound(),Start))++sounds;
    }
    Need(tracks>96&&sounds>96&&tracks<256&&sounds<256,"separate bounded detail and discharge capacity");
    const auto place=Mine(s::Kind::MinePlace,713),remove=Mine(s::Kind::MineRemove,713);
    for(const auto& e:{place,remove,Flame(true),Flame(false)})Need(a.Add(e,Start),"lifecycle retains room under dual saturation");
    auto batch=a.Send(Start);
    Need(batch.size()==24&&std::count_if(batch.begin(),batch.end(),[](const auto& bts){return KindOf(bts)==s::Kind::Flame;})==2&&
         std::any_of(batch.begin(),batch.end(),[](const auto& bts){return KindOf(bts)==s::Kind::Sound;})&&
         std::any_of(batch.begin(),batch.end(),[](const auto& bts){return KindOf(bts)==s::Kind::ThrowTrack;}),
         "the first congested datagram batch serves all three lanes");
    Bytes plant,clear,flameOn,flameOff;
    unsigned nTracks{},nSounds{};
    for(unsigned round=0;!batch.empty();++round){
        Need(round<24,"bounded send schedules every first transmission");
        for(const auto& one:batch){
            switch(KindOf(one)){
            case s::Kind::MinePlace:plant=one;break;
            case s::Kind::MineRemove:clear=one;break;
            case s::Kind::Flame:if(flameOn.empty())flameOn=one;else flameOff=one;break;
            case s::Kind::Sound:Need(b.Receive(one,Start+1),"independent incoming sound capacity");++nSounds;break;
            default:Need(b.Receive(one,Start+1),"independent incoming detail capacity");++nTracks;break;
            }
        }
        batch=a.Send(Start);
    }
    Need(nTracks==tracks&&nSounds==sounds&&b.Receive(clear,Start+2)&&b.Receive(flameOff,Start+2)&&
         b.Receive(plant,Start+2)&&b.Receive(flameOn,Start+2)&&!b.Receive(clear,Start+2),
         "full receiver still accepts reordered lifecycle once");
    unsigned started{},retired{},observedStops{},soundReady{},draws{},firstLife{},firstSound{},firstDetail{};Id lastFlame{};bool live{},audio{};
    for(unsigned frame=0;frame<33;++frame){
        const auto now=Start+2+12*frame;p.Exchange(now);
        b.ch.Present(now,[&](const s::Event& e,const s::BodyPair&,s::SoundAttempt& attempt){
            ++draws;
            if(e.kind==s::Kind::MinePlace){
                if(!frame)++firstLife;
                if(!attempt.entry){attempt.entry=778;++started;return s::Presentation::Pending;}
                Need(attempt.entry==778,"pending placement retains its one native object");live=true;return s::Presentation::Played;
            }
            if(e.kind==s::Kind::MineRemove){
                if(!frame)++firstLife;
                if(!live)return s::Presentation::Pending;
                live=false;++retired;return s::Presentation::Played;
            }
            if(e.kind==s::Kind::Flame){
                if(!frame)++firstLife;
                if(attempt.serial>lastFlame){lastFlame=attempt.serial;audio=e.style!=0;if(!audio)++observedStops;}
                return s::Presentation::Played;
            }
            if(e.kind==s::Kind::Sound){
                if(!frame)++firstSound;
                if(!attempt.entry){attempt.entry=static_cast<std::uintptr_t>(attempt.serial);return s::Presentation::Pending;}
                Need(attempt.entry==attempt.serial,"queued bank keeps its own native process");++soundReady;
            }else if(!frame)++firstDetail;
            return s::Presentation::Played;
        });
    }
    Need(firstLife==4&&firstSound&&firstDetail&&draws>32&&started==1&&retired==1&&!live&&observedStops==1&&!audio&&soundReady,
         "first presentation reserves lifecycle; a pending bank and a mine complete without double-starting");
}
inline void LateHoles(bool host){
    Pair p(host);p.Exchange(Start);auto& a=p.sender;auto& b=p.observer;
    Need(a.Add(Mine(s::Kind::MineRemove,83),Start)&&a.Add(Track(1),Start),"delayed mine and detail serials");
    const auto delayed=a.Send(Start);Need(delayed.size()==2,"first-send hole fixture");
    unsigned total{};
    for(unsigned batch=0;batch<24;++batch){
        const auto t=Start+1+batch;
        for(unsigned i=0;i<16;++i)Need(a.Add(Track(100+16*batch+i),t),"subsequent detail submitted");
        const auto packets=a.Send(t);Need(packets.size()==16,"first-send detail count");
        for(const auto& msg:packets)Need(b.Receive(msg,t),"later detail is authentic");
        b.ch.Present(t,[&](const auto&,const auto&,auto&){++total;return s::Presentation::Played;});
    }
    Need(total==384&&b.Receive(delayed[0],Start+25)&&b.Receive(delayed[1],Start+25)&&
         !b.Receive(delayed[0],Start+26)&&!b.Receive(delayed[1],Start+26),
         "384 newer pellet/track ordinals cannot erase a lifecycle event or an in-window detail hole");
    unsigned closes{};
    b.ch.Present(Start+26,[&](const auto& e,const auto&,auto&){if(e.kind==s::Kind::MineRemove)++closes;return s::Presentation::Played;});
    Need(closes==1,"one delayed closure across the high-volume lane");
    const auto resend=a.Send(Start+55);Need(resend.size()==1&&!b.Receive(resend.front(),Start+55),"a real same-serial retry never replays the terminal");
}
inline void FailedSend(bool host){
    Pair p(host);p.Exchange(Start);auto& a=p.sender;auto& b=p.observer;
    Need(a.Add(Track(61),Start)&&a.Add(Mine(s::Kind::MineRemove,62),Start),"prepare socket back-pressure");
    Need(a.Send(Start,false).size()==2&&a.Send(Start+1,false).empty(),"a refused socket holds work with bounded retry backoff");
    Need(a.Send(Start+17,false).size()==2&&a.Send(Start+34,false).size()==2,"failed submissions spend no successful attempts");
    const auto recovered=a.Send(Start+51);
    Need(recovered.size()==2&&b.Receive(recovered[0],Start+51)&&b.Receive(recovered[1],Start+51),"even a single-send track survives until the socket accepts it");
}
inline void FaultedBatch(bool host){
    Pair p(host);p.Exchange(Start);auto& a=p.sender;auto& b=p.observer;
    Need(a.Add(Track(31),Start)&&a.Add(Mine(s::Kind::MineRemove,32),Start)&&a.Add(Track(33),Start),"three independent source observations");
    unsigned signs{};bool signFault{};Bytes first;
    try{
        a.ch.Send(Start,[&](s::Span data){
            if(++signs==2)throw std::runtime_error("injected signer failure");
            return a.signer.Mac(data);
        },[&](s::Span data){first.assign(data.begin(),data.end());return true;});
    }catch(const std::runtime_error&){signFault=true;}
    const auto untouched=a.Send(Start);const auto retry=a.Send(Start+17);
    Need(signFault&&signs==2&&!first.empty()&&untouched.size()==1&&retry.size()==1&&
         KindOf(untouched[0])==s::Kind::ThrowTrack&&KindOf(retry[0])==s::Kind::MineRemove,
         "signer error reaches outer handler, unentered work can send immediately and original failed serial retries");
    Need(b.Receive(first,Start+18)&&b.Receive(retry[0],Start+18)&&b.Receive(untouched[0],Start+18),"recovered work authenticates");
    bool drawFault{};unsigned entered{};Id partial{};
    try{
        b.ch.Present(Start+18,[&](const auto&,const auto&,s::SoundAttempt& attempt)->s::Presentation{
            ++entered;partial=attempt.serial;throw std::runtime_error("injected failure after native entry");
        });
    }catch(const std::runtime_error&){drawFault=true;}
    unsigned remainder{};
    b.ch.Present(Start+18,[&](const auto&,const auto&,s::SoundAttempt& attempt){
        Need(attempt.serial!=partial,"partial native effect never re-enters");++remainder;return s::Presentation::Played;
    });
    Need(drawFault&&entered==1&&remainder==2&&!b.Receive(first,Start+19),
         "frame failure reaches outer handler while all unentered work and duplicate suppression survive");
}
inline void Run(){
    for(bool host:{true,false}){Incarnations(host);Capacity(host);LateHoles(host);FailedSend(host);FaultedBatch(host);}
}
}
