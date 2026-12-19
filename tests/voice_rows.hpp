#pragma once
#include "../src/voice_rows.hpp"
namespace voice_row_tests {
using namespace standalone::voice_rows;
inline void Run(){
    auto require=[](bool ok){if(!ok)throw std::runtime_error("voice row invariant");};
    unsigned calls{};
    auto lookup=[&](Id v,Id e,Id){
        ++calls;
        return Choice{v,e,e==HelpAbby?0ULL:123ULL,e==HelpAbby?0u:1u,true};
    };
    for(auto voice:Players){
        require(Rescue(voice,Players[0],1,0,lookup).event==Grab);
        require(Rescue(voice,Players[0],2,0,lookup).event==Help);
        require(Rescue(voice,Players[1],3,0,lookup).event==Desperate);
        require(Rescue(voice,Players[1],4,0,lookup).event==Struggle);
    }
    for(unsigned failure=0;failure<4;++failure){
        unsigned fallbacks{};
        auto fault=[&](Id v,Id e,Id seed){
            if(e!=Grab){++fallbacks;return Choice{v,e,17,1,true};}
            if(!failure)return Choice{};
            if(failure==1)return Pick(v,e,100,seed,[](Id,auto&){return false;});
            return Choice{v,e,0,0,failure==2};
        };
        const auto line=Rescue(Players[0],Players[1],1,0,fault);
        require(bool(line)==(failure>=2)&&fallbacks==unsigned(failure>=2));
    }
    for(auto voice:Players){
        TakePlan host{},guest{};
        auto takes=[](Id v,Id e,Id n){
            if(e!=PlayerGrab&&e!=Struggle)return Choice{v,e};
            return Choice{v,e,1+n%5,5,true};
        };
        Id last{};
        for(Id grab=1;grab<=10;++grab)for(unsigned stage=1;stage<=4;++stage){
            auto h=host.Select(voice,Players[1],stage,grab,77,takes);
            require(bool(h));
            host.Row(h.event).issued=h.take;
            if(stage==1){require(h.take!=last);last=h.take;}
            if(stage==2&&grab==5)continue;
            auto g=guest.Select(voice,Players[1],stage,grab,77,takes);
            require(g&&g.event==h.event&&g.take==h.take);
            guest.Row(g.event).issued=g.take;
        }
    }
    std::puts("PASS r633 ten paired grabs per voice, missed help, unreadable companion and confirmed fallback");
    calls=0;
    require(!Rescue(0,Players[0],1,0,lookup)&&!Rescue(Players[0],99,2,0,lookup)&&
        !Rescue(Players[1],Players[0],5,0,lookup)&&!calls);
    require(!Rescue(Players[0],Players[1],1,0,[](Id,Id,Id){return Choice{};}));
    require(!Pick(1,2,3,0,[](Id,auto&){return false;}));
    require(Effort(Sid("vox-eff-gen-infected-struggle"))&&!Effort(Struggle));
    namespace wire=standalone::r15_audio::wire;
    const nr_enemy::Link host{11,22,3,4,1000,true,true,true};
    auto guest=host;guest.host=false;
    auto offer=wire::PainOffer(host);
    std::array<std::uint8_t,wire::Bytes> signedOffer{};
    std::copy(offer.begin(),offer.end(),signedOffer.begin());
    auto valid=[](auto,auto){return true;};
    require(wire::SupportsPain(signedOffer,guest,1000,valid)&&
        !wire::SupportsPain(signedOffer,host,1000,valid)&&
        !wire::SupportsPain(signedOffer,guest,1000,[](auto,auto){return false;}));
    signedOffer[3]='C';require(!wire::SupportsPain(signedOffer,guest,1000,valid));
    wire::Packet packet{{wire::Kind::EnemyVoice,0,Sid("vox-eff-inf-hit-melee"),0,55,2},host,1,0},decoded{};
    require(!wire::Valid(packet)&&!wire::Decode(wire::Encode(packet),decoded));
    for(auto cue:{nr_feedback::InfectedMedium,nr_feedback::InfectedSharp,nr_feedback::InfectedBlunt}){
        packet.event.cue=cue;
        require(wire::Decode(wire::Encode(packet),decoded)&&decoded.event.cue==cue&&decoded.event.spawner==55&&
            decoded.event.ordinal==2&&wire::Accept(decoded,guest,1000)&&wire::Compatible(decoded.event,true)&&
            !wire::Compatible(decoded.event,false));
        decoded.event.spawner=0;require(!wire::Valid(decoded));
    }
    packet.event.cue=Sid("vox-eff-gen-fight-take-med-blnt");
    require(wire::Valid(packet)&&wire::Compatible(packet.event,false));
    std::puts("PASS r633 authenticated pain capability, three retail cues, old cue rejection and human control");
    std::puts("PASS r633 bound rescue rows, listener variants, empty and unavailable voices");
}
}
