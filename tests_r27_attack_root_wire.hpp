#pragma once
#include "src/r27_attack_root.hpp"
#include "src/world-sync/native-enemy-candidate-v15/wire.hpp"

inline void R27AttackRootWireTests(){
    namespace ar=standalone::r27_attack_root;
    constexpr std::uint32_t firstUs=0xfffff000u,secondUs=firstUs+16000u;
    constexpr nr_enemy::Link host{51,52,1,2,1000,true,true,true};
    nr_enemy::Sample first{};
    first.hostBoot=51;first.joinBoot=52;first.run=1;first.encounter=2;first.spawner=71;
    first.occurrence=3;first.look=72;first.sequence=1;first.poseReady=true;first.capturedUs=firstUs;
    first.attack={101,102,103,103,104,firstUs,{}};
    auto second=first;second.capturedUs=second.attack.capturedUs=secondUs;second.sequence=2;
    second.attack.relative.position[0]=2.f;
    second.attack.relative.rotation={0.f,.70710678f,0.f,.70710678f};
    const ar::Key key{4,first.spawner,first.occurrence,first.look,101,102,103,103};
    nr_enemy::Signer signer(encounter_join::Digest{});
    nr_enemy::Packet packet{nr_enemy::Kind::Observation,true,51,52,1,1,2,second},decoded{};
    auto wire=signer.Sign(packet);
    Check(signer.Read(wire,decoded)&&decoded.sample.attack==second.attack&&decoded.sample.pose==first.pose,
          "animated travel survives the authenticated enemy packet even when the physical locator stands still");
    wire[nr_enemy::PayloadBytes-16]^=1;
    Check(!signer.Read(wire,decoded),"mutating the attack observation invalidates its signature");
    auto plain=nr_enemy::Encode(packet);plain.back()=1;
    Check(!nr_enemy::Decode(plain,decoded),"unknown attack fields cannot be silently consumed");
    packet.host=false;
    Check(!nr_enemy::Decode(nr_enemy::Encode(packet),decoded),"a guest cannot publish the host attacker's animated root");
    auto invalid=second;invalid.attack.relative.position[1]=12.f;
    Check(!nr_enemy::Valid(invalid),"reject unreasonable actor-relative animation offsets");
    invalid=second;invalid.attack.relative.rotation[3]=std::numeric_limits<float>::quiet_NaN();
    Check(!nr_enemy::Valid(invalid),"reject a nonfinite animated rotation");
    auto outgoing=std::make_unique<nr_enemy::Channel>();outgoing->LinkState(host);
    outgoing->Capture(first,1000);
    auto base=first;base.attack={};base.capturedUs+=9000;++base.sequence;
    outgoing->Capture(base,1009);
    auto carried=outgoing->OutgoingAt(0,31,1010);
    Check(carried&&carried->sample.attack==first.attack&&carried->sample.capturedUs!=first.attack.capturedUs,
          "an ordinary pre-root capture carries the last completed joint job with its own timestamp");
    base.capturedUs=firstUs+81000;++base.sequence;outgoing->Capture(base,1081);
    carried=outgoing->OutgoingAt(0,32,1081);
    Check(carried&&!carried->sample.attack.episode,"late ordinary captures expire the old animated joint");
    auto receiver=std::make_unique<nr_enemy::Channel>();auto guest=host;guest.host=false;receiver->LinkState(guest);
    nr_enemy::Packet offer{nr_enemy::Kind::Observation,true,51,52,1,1,2,first};
    Check(receiver->Receive(offer,1000),"guest accepts the authenticated source appearance");
    offer.serial=2;offer.sample=second;
    Check(receiver->Receive(offer,1016),"same source appearance advances");
    auto seen=receiver->IncomingFor(first.spawner,first.occurrence);
    Check(seen&&seen->lookSinceSequence==first.sequence&&seen->lookSinceUs==firstUs,"source appearance keeps its initial bound across clock wrap");
    offer.sample.attack={};++offer.sample.look;++offer.serial;++offer.sample.sequence;offer.sample.capturedUs+=4000;
    Check(receiver->Receive(offer,1020),"a body-only sample changes the observed host appearance");
    --offer.sample.look;++offer.serial;++offer.sample.sequence;offer.sample.capturedUs+=4000;
    Check(receiver->Receive(offer,1024),"the original appearance can be observed again");
    seen=receiver->IncomingFor(first.spawner,first.occurrence);
    Check(seen&&seen->lookSinceSequence==offer.sample.sequence&&seen->lookSinceUs==offer.sample.capturedUs,
          "returning to the same host look establishes a new bound even with no attack metadata");
    auto history=std::make_unique<ar::History>();
    Check(history->Push(4,first,1000)&&history->Push(4,second,1016),"store signed samples across the host microsecond clock wrap");
    standalone::r97_roots::Pose result{};
    Check(history->At(key,firstUs+8000,firstUs,1018,result)&&std::fabs(result.position[0]-1.f)<.0001f&&
          result.rotation[1]>.38f&&result.rotation[1]<.39f,"interpolate independent authored translation and yaw at the host display clock");
    auto repeated=second;++repeated.sequence;repeated.capturedUs+=5000;
    Check(!history->Push(4,repeated,1080)&&!history->At(key,secondUs,firstUs,1167,result),
          "ordinary re-sends cannot renew the animation job's lifetime");
    for(unsigned i=0;i<5;++i){
        auto wrong=key;
        if(i==0)++wrong.episode;else if(i==1)++wrong.ordinal;else if(i==2)++wrong.hostId;
        else if(i==3)++wrong.guestId;else ++wrong.name;
        Check(!history->At(wrong,secondUs,firstUs,1017,result),"a different phase or participant cannot borrow the authored root");
    }
    Check(!history->At(key,secondUs,secondUs+1,1018,result)&&!history->At(key,secondUs+81000,firstUs,1080,result),
          "an older binding or a gap in host samples leaves the stock animated joint available");
    auto replacement=second;++replacement.attack.generation;replacement.capturedUs+=4000;
    replacement.attack.capturedUs=replacement.capturedUs;++replacement.sequence;
    replacement.attack.relative.position[0]=5.f;
    Check(history->Push(4,replacement,1020)&&!history->At(key,firstUs+8000,firstUs,1021,result)&&
          history->At(key,replacement.capturedUs,firstUs,1021,result)&&result.position[0]==5.f,
          "a new source generation cannot blend with the previous generation's root");
    auto next=replacement;++next.sequence;++next.capturedUs;++next.attack.capturedUs;++next.attack.episode;
    Check(history->Push(5,next,1030)&&!history->At(key,secondUs,firstUs,1030,result)&&!history->Push(4,replacement,1031),
          "an old encounter cannot replace or display a new encounter's attack");
}
