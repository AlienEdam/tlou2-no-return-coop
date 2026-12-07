#pragma once
#include "enemy_ping_transport.hpp"
#include "../src/enemy_ping_direction.hpp"
#include <limits>

namespace directional_mark_tests {
namespace voice=standalone::ping_voice;
namespace ping=standalone::enemy_ping;
namespace join=encounter_join;
using Direction=voice::Direction;
using enemy_ping_tests::Require;
using ping::Id;

inline native_join::Body Facing(float x,float y,float z,float yaw){
    return {{x,y,z,1.f,0.f,std::sin(yaw*.5f),0.f,std::cos(yaw*.5f)}};
}
inline void Boundaries(){
    const auto listener=Facing(0,0,0,0);
    const auto at=[&](float x,float y,float z){return voice::Classify(listener,{x,y,z});};
    for(float x:{-2.f,2.f})for(float z:{-2.f,2.f}){
        const auto axial=z>0?Direction::Front:Direction::Behind;
        const auto lateral=x>0?Direction::Left:Direction::Right;
        Require(at(x,0,z)==axial&&at(x*.999f,0,z)==axial&&at(x*1.001f,0,z)==lateral,
                "both sides of every 45-degree boundary, including the tie");
    }
    for(float sign:{-1.f,1.f}){
        const auto vertical=sign>0?Direction::Above:Direction::Below;
        Require(at(0,sign*1.999f,1)==Direction::Front&&at(0,sign*2.f,1)==vertical&&at(0,sign*2.f,0)==vertical,
                "minimum vertical separation is inclusive in either direction");
        Require(at(3,sign*2.999f,0)==Direction::Left&&at(3,sign*3.f,0)==vertical&&at(3,sign*3.001f,0)==vertical,
                "elevation wins at 45 degrees");
        Require(at(.499f*sign,0,0)==Direction::Unknown&&at(.5f*sign,0,0)==(sign>0?Direction::Left:Direction::Right),
                "half-metre bearing threshold");
    }
    Require(at(0,0,0)==Direction::Unknown&&at(0,1,0)==Direction::Unknown,"coincident and ambiguous bearings");
    const auto east=Facing(8,5,-3,1.57079633f);
    auto same=east;
    for(unsigned i=4;i<8;++i)same.v[i]=-same.v[i];
    Require(voice::Classify(east,{12,5,-3})==Direction::Front&&voice::Classify(same,{8,5,-8})==Direction::Left&&
            voice::Classify(east,{8,5,2})==Direction::Right,"translated and quarter-turned listener, either quaternion sign");
    auto verticalFace=listener;verticalFace.v[4]=verticalFace.v[7]=std::sqrt(.5f);
    const float nan=std::numeric_limits<float>::quiet_NaN();
    Require(voice::Classify(verticalFace,{2,0,0})==Direction::Unknown&&at(nan,0,1)==Direction::Unknown&&
            at(100001.f,0,1)==Direction::Unknown&&voice::Classify({}, {1,0,0})==Direction::Unknown,
            "unusable horizontal heading and invalid world data fall back");
}

inline void SideWarnings(){
    // Known world points for a listener looking along +Z, then along +X.
    const auto check=[](const auto& listener,std::array<float,3> left,std::array<float,3> right){
        const Id look=native_join::menu::Sid("joel-player-t1-hospital");
        for(unsigned take:{0u,1u}){
            const auto event=[&](const auto& target){
                return voice::EventFor(look,voice::Select(look,take,voice::Classify(listener,target)));
            };
            Require(event(left)==voice::Left && event(right)==voice::Right,"known sides select Joel's authored left and right voice events");
        }
    };
    check(Facing(10,1,20,0),{13,1,20},{7,1,20});
    check(Facing(10,1,20,1.57079633f),{10,1,17},{10,1,23});
}

inline void Catalogue(){
    std::array<bool,voice::Voices.size()> checked{};
    std::vector<Id> unique;
    for(const auto& look:nr::LookCatalog){
        const auto* speaker=voice::ForLook(look.id);
        Require(speaker!=nullptr,"supported look has a marking voice");
        const auto index=static_cast<std::size_t>(speaker-voice::Voices.data());
        if(checked[index])continue;
        checked[index]=true;
        const bool hasBank=speaker->character!="ellie"&&speaker->character!="abby"&&
                           speaker->character!="bill"&&speaker->character!="marlene";
        const bool manny=speaker->character=="manny";
        const std::array expected={voice::Forward,voice::Behind,manny?voice::LeftQuiet:voice::Left,
                                   manny?voice::RightQuiet:voice::Right,voice::Above,voice::Below};
        for(std::size_t i=0;i<expected.size();++i)for(unsigned variant:{0u,1u}){
            const Id take=voice::Select(look.id,variant,static_cast<Direction>(i));
            Require(voice::Allowed(take)&&voice::EventFor(look.id,take)==(hasBank?expected[i]:speaker->event),
                    "direction uses the exact speaker's stock event");
            if(!hasBank){Require(take==voice::Select(look.id,variant),"unsupported speaker keeps original pair");continue;}
            Require(std::find(unique.begin(),unique.end(),take)==unique.end(),"distinct take for each actor, bearing and variation");
            unique.push_back(take);
            for(const auto& other:voice::Voices)if(&other!=speaker)
                Require(!voice::EventFor(other,take),"cannot speak another player's recording");
        }
    }
    Require(unique.size()==96&&!voice::Select(0,0,Direction::Behind)&&!voice::Allowed(0),"exact directional bank coverage");
}

inline bool Negotiate(bool hostMarks,bool modern,const join::Signer& signer){
    const auto senderRole=hostMarks?join::Role::Join:join::Role::Host;
    join::Session listener(senderRole,hostMarks?309:101);
    join::Session marker(hostMarks?join::Role::Host:join::Role::Join,hostMarks?101:309);
    auto receive=[&](join::Message message){
        const auto bytes=signer.Sign(message);join::Message decoded{};
        Require(signer.Authentic(bytes)&&join::Decode(std::span(bytes).first(join::PayloadBytes),decoded),"signed Hello round trip");
        marker.Receive(decoded,100,nullptr,[]{return join::BoardState{};},[](auto){});
    };
    Require(!marker.SupportsDirectionalMarks(),"unadvertised peer starts with legacy warnings");
    listener.Tick(100,true,{},nullptr,[&](join::Message hello){
        Require(hello.directionalMarks&&hello.type==join::Type::Hello,"current peer advertises mark support");
        const auto current=join::Encode(hello);
        hello.directionalMarks=false;
        const auto legacy=join::Encode(hello);
        Require(current[34]==1&&legacy[34]==0&&
                std::equal(current.begin(),current.begin()+34,legacy.begin())&&
                std::equal(current.begin()+35,current.end(),legacy.begin()+35),"old Hello parser accepts and ignores the capability byte");
        hello.directionalMarks=modern;receive(hello);
    });
    const bool capable=marker.SupportsDirectionalMarks();
    join::Message restarted{};restarted.role=senderRole;restarted.sender=999;receive(restarted);
    Require(capable==modern&&!marker.SupportsDirectionalMarks(),"new boot cannot inherit positional support");
    return capable;
}

struct Bearing {std::array<float,3> target;Direction listener,marker;Id recording;};
template<class Sign> void BothSeats(bool hostMarks,bool modern,const Bearing& bearing,const Sign& sign,const join::Signer& control){
    enemy_ping_tests::Seat<Sign> owner(hostMarks,sign),observer(!hostMarks,sign);
    owner.At(300);owner.room.directionalMarks=Negotiate(hostMarks,modern,control);
    native_join::Presence here{},peer{};
    here.scene=peer.scene=native_join::Scene::Encounter;
    here.place=peer.place={5,7,owner.room.link.run};
    here.body=Facing(8,4,-2,0);peer.body=Facing(8,4,-2,3.14159265f);
    peer.fxIncarnation=owner.room.bodies[hostMarks?1:0];peer.client=hostMarks;peer.bodyReady=true;
    const auto& marked=bearing.target;
    auto sample=[&](Id received){return voice::Listener(owner.room,here,peer,received,300);};
    const auto listener=sample(50);
    Require(listener.has_value()==modern&&!sample(49),"250 ms freshness and legacy fallback");
    const auto direction=listener?voice::Classify(*listener,marked):Direction::Unknown;
    Require(direction==(modern?bearing.listener:Direction::Unknown)&&voice::Classify(here.body,marked)==bearing.marker,
            "marker and listener face opposite ways; only the listener determines the call");
    auto wrong=peer;wrong.fxIncarnation++;
    Require(!voice::Listener(owner.room,here,wrong,300,300),"replaced partner body rejected");
    wrong=peer;wrong.place.start++;
    Require(!voice::Listener(owner.room,here,wrong,300,300),"different run rejected");
    wrong=peer;wrong.client=!wrong.client;
    Require(!voice::Listener(owner.room,here,wrong,300,300),"other role rejected");
    const Id look=0x86be255a91b57160ULL; // Dina, patrol.
    const Id cue=voice::Select(look,0,direction);
    Require(cue==(modern?bearing.recording:voice::Sid("din-gen-warn-plyr-cpr-001")),
            "authored directional take or original generic warning");
    Require(owner.Publish(enemy_ping_tests::Runner,cue,300),"first press publishes one cue");
    Require(!owner.Publish(enemy_ping_tests::Runner,cue,301),"active mark keeps its cooldown");
    peer.body=here.body;
    Require(voice::Classify(peer.body,marked)==bearing.marker,"listener turns before presentation");
    owner.voiceReady=observer.voiceReady=false;
    owner.Draw(301);
    const auto offer=owner.Send(302).front();
    Require(observer.Read(offer,304)&&observer.Read(offer,305),"duplicated signed offer");
    const auto probe=observer.Send(306).front();
    Require(owner.Read(probe,308),"signed probe");
    const auto confirm=owner.Send(309).front();
    Require(observer.Read(confirm,311)&&observer.Read(confirm,312),"duplicated signed confirmation");
    observer.Draw(312);
    owner.voiceReady=observer.voiceReady=true;
    for(Id now:{480u,481u,640u}){owner.Draw(now);observer.Draw(now);}
    Require(owner.heard.size()==1&&observer.heard.size()==1&&owner.heard[0].local&&!observer.heard[0].local&&
            owner.heard[0].cue==cue&&observer.heard[0].cue==cue&&owner.heard[0].serial==observer.heard[0].serial,
            "one unchanged mark on the physical speaker and partner copy after a turn, deferred voice and retries");
}
inline void Run(){
    Boundaries();SideWarnings();Catalogue();
    join::Digest key{};key[0]=43;
    join::Signer control(key);nr_enemy::Signer marks(key);
    const auto sign=[&](auto data){return marks.Mac(data);};
    constexpr Bearing cases[]{
        {{8,4,4},Direction::Behind,Direction::Front,voice::Sid("din-gen-enmy-loc-bhnd-cpr-001")},
        {{2,4,-2},Direction::Left,Direction::Right,voice::Sid("din-gen-enmy-loc-left-cpr-001")},
        {{14,4,-2},Direction::Right,Direction::Left,voice::Sid("din-gen-enmy-loc-right-cpr-001")}
    };
    for(const auto& bearing:cases)for(bool host:{false,true})for(bool modern:{false,true})BothSeats(host,modern,bearing,sign,control);
    std::puts("PASS r301 known listener left and right select the authored warnings at two headings");
    std::puts("PASS r285 listener-relative mark boundaries, stock speaker ownership and one signed callout on both seats");
}
}
