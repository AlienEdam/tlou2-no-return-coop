#pragma once
#include "../src/enemy_transport.hpp"

static void PairedMeleeUnits(){
    namespace pm=standalone::paired_melee;
    namespace an=standalone::enemy_animation;
    nr_enemy::Link join{41,52,3,4,1000,true,false,true},host=join;host.host=true;
    constexpr std::uint64_t version=8;
    const pm::Pair pair{901,55,92,0x8f61ea104e447d5aULL,2,false};
    const an::Map guestActor{501,55,12,901,version,7,2,92},hostActor{601,92,15,901,version,9,2,55};
    const pm::NativeVictim receiver{hostActor.actor,hostActor.generation};
    auto target=[&](const pm::Pair& p){return p.spawner==901&&p.ordinal==2&&p.hostId==92&&p.guestId==55?receiver:pm::NativeVictim{};};
    ej::Digest key{};key[0]=22;nr_enemy::Signer signer(key);
    auto sign=[&](auto data){return signer.Mac(data);};
    auto verify=[&](auto data,auto mac){const auto expected=signer.Mac(data);return std::equal(expected.begin(),expected.end(),mac.begin(),mac.end());};
    pm::Channel sender,listener;pm::Local guest;guest.scope=pm::From(join);guest.pair=pair;guest.version=version;guest.actor=501;guest.generation=7;
    guest.observed=true;guest.at=1000;sender.Observe(guest);
    standalone::r97_melee::VisualPhase selected{version,12,pair.move,pair.spawner,pair.hostId,pair.guestId,71,
        guest.actor,801,guest.generation,18,pair.ordinal,false};
    Check(pm::GuestPairMatches(guest,selected,801,71,18),"a verified guest finisher owns this victim");
    auto ordinary=guest;ordinary.pair.move=nr_runner::Sid("fist-light-attack-left-1-hit-inf");
    Check(!pm::GuestPairMatches(ordinary,selected,801,71,18)&&!pm::GuestPairMatches(ordinary,{},801,71,18),
          "an ordinary strike retains the host flinch and root with or without a previous finisher");
    auto retired=selected;retired.episode=0;auto changed=selected;++changed.hostId;
    Check(!pm::GuestPairMatches(guest,selected,801,71,19)&&!pm::GuestPairMatches(guest,changed,801,71,18)&&
          !pm::GuestPairMatches(guest,retired,801,71,18),"replaced actor, different enemy and ended pair cannot own a victim");
    auto signedDefense=guest;signedDefense.pair.npcAttacker=true;signedDefense.episode=selected.episode;
    auto& defenseWindow=standalone::r97_melee::defense;defenseWindow.Reset();
    Check(!pm::Protects(signedDefense,guestActor,1000)&&defenseWindow.Observe(selected,1000)&&pm::Protects(signedDefense,guestActor,1001),
          "defensive pose ownership needs the signed NPC stage observed against this player");
    defenseWindow.End(version,selected.episode);
    Check(!pm::Protects(signedDefense,guestActor,1002),"an ended defense releases immediately between script observations");
    defenseWindow.Reset();
    auto local=guest;local.host=true;local.actor=0;local.generation=0;local.pair={};listener.Observe(local);
    Check(sender.Protect(guestActor,1010)&&!sender.Protect(hostActor,1010),"only the local native melee NPC gets the guest pose exception");
    pm::Channel observed;
    pm::Clock start{},same{},again{};
    observed.Observe(guest);
    Check(observed.Protect(guestActor,1010,&start)&&start,"paired draw belongs to the observed action");
    observed.Observe(guest);
    Check(observed.Protect(guestActor,1011,&same)&&same==start,"renewing an observation keeps its draw");
    observed.Observe({});observed.Observe(guest);
    Check(observed.Protect(guestActor,1012,&again)&&again!=start,"same move after release starts a new pair");
    auto different=guestActor;++different.generation;Check(!sender.Protect(different,1010),"guest PID with a recycled handle is refused");
    different=guestActor;++different.peerId;Check(!sender.Protect(different,1010),"both PCs' different enemy IDs must agree");
    different=guestActor;++different.scope;Check(!sender.Protect(different,1010),"another actor mapping epoch cannot use the pose exception");
    Check(!sender.Protect(guestActor,1000+pm::ObservationLife+1),"absence of a fresh native pair releases guest animation");
    pm::Sample joints;joints.count=2;joints.joints[0]={123,{.70710678f,0,0,.70710678f}};joints.joints[1]={987,{0,0,0,1}};
    sender.Capture(guest,guestActor,joints,1010);
    std::vector<std::uint8_t> bytes;auto tx=[&](std::span<const std::uint8_t> data){bytes.assign(data.begin(),data.end());return true;};
    sender.Send(join,version,1030,sign,tx);Check(bytes.size()==pm::Header+pm::Tag+32,"two rotations share one signed UDP datagram");
    auto first=bytes;pm::Sample decoded;
    Check(pm::Decode(bytes,decoded,verify)&&decoded.age==30&&decoded.pair==pair&&decoded.scope==guest.scope,"signed sender observation age and exact NPC pair survive encoding");
    auto altered=bytes;altered[4]^=128;
    Check(!pm::Decode(altered,decoded,verify),"attacker direction is authenticated");
    auto other=host;++other.encounter;listener.Receive(bytes,other,version,1030,verify,target);
    other=host;++other.joinBoot;listener.Receive(bytes,other,version,1030,verify,target);
    listener.Receive(bytes,join,version,1030,verify,target);
    listener.Receive(bytes,host,version,1030,verify,[](const pm::Pair&){return pm::NativeVictim{};});
    Check(!listener.accepted.load(),"foreign encounters, boot, wrong direction and missing mapped victims cannot show a reaction");
    listener.Receive(bytes,host,version,1030,verify,target);
    Check(listener.ForHost(hostActor,1040,&decoded)&&decoded.pair==pair&&decoded.joints[0].q[0]>.70f,"host receives exact named victim rotations");
    different=hostActor;++different.generation;Check(!listener.ForHost(different,1040),"recycled host body cannot inherit an accepted victim pose");
    different=hostActor;++different.actor;Check(!listener.ForHost(different,1040),"another host pointer cannot assume the reverse sample");
    local.hostContactB=hostActor.id;listener.Observe(local);Check(!listener.ForHost(hostActor,1040),"host player's own current attack takes priority on this target");
    local.hostContactA=hostActor.id;local.hostContactB=1234;listener.Observe(local);Check(!listener.ForHost(hostActor,1040),"host player's own current defense takes priority too");
    local.hostContactA=1233;listener.Observe(local);Check(listener.ForHost(hostActor,1040),"simultaneous host melee with a different NPC is independent");
    local.observed=false;listener.Observe(local);Check(!listener.ForHost(hostActor,1040),"unavailable local host native action does not authorize a render write");
    local.observed=true;local.at=1190;listener.Observe(local);
    Check(listener.ForHost(hostActor,1199)&&!listener.ForHost(hostActor,1200),"reported sender age and receiver time jointly expire the reverse sample");
    Check(!listener.NeedHostProbe(version,1200)&&!listener.MayShow(hostActor.actor),"a lost stop packet returns the host to its idle render fast path");
    guest.pair.npcAttacker=true;guest.at=1210;sender.Observe(guest);sender.Capture(guest,guestActor,joints,1210);
    sender.Send(join,version,1220,sign,tx);listener.Receive(bytes,host,version,1220,verify,target);
    Check(listener.ForHost(hostActor,1225,&decoded)&&decoded.pair.npcAttacker,"NPC attacking the guest carries its signed, reversed native participant ordering");
    listener.Presented(decoded);
    auto defense=bytes;sender.Observe({});sender.Send(join,version,1275,sign,tx);
    Check(bytes.size()==pm::Header+pm::Tag&&pm::Decode(bytes,decoded,verify)&&!decoded.count&&decoded.pair.npcAttacker,"ending a native pair explicitly revokes only its last move");
    listener.Receive(bytes,host,version,1280,verify,target);listener.Receive(defense,host,version,1281,verify,target);listener.Receive(first,host,version,1282,verify,target);
    Check(!listener.ForHost(hostActor,1283)&&listener.accepted==3,"late move poses cannot revive a signed end");
    auto maximum=joints;maximum.scope=guest.scope;maximum.pair=pair;maximum.serial=55;maximum.count=pm::MaxRotations;
    for(unsigned i=0;i<maximum.count;++i)maximum.joints[i]={10u+i,{0,0,0,1}};
    auto outer=pm::Encode(maximum,sign);Check(outer.size()==pm::MaxBytes&&pm::Decode(outer,decoded,verify),"maximum complete pose stays below 1200 bytes");
    maximum.joints[3]=maximum.joints[4];outer=pm::Encode(maximum,sign);
    Check(!pm::Decode(outer,decoded,verify),"ambiguous joint names cannot write either host bone");
    an::Layout layout;layout.rig={3,5,5,99};layout.jointNames[1]=124;layout.jointNames[2]=124;layout.jointNames[3]=123;layout.uniqueNames[3]=true;
    an::VictimMap mapping;auto names=joints;names.joints[1].name=124;mapping.Resolve(layout,names);
    Check(mapping.indices[0]==3&&mapping.indices[1]<0,"duplicate destination names stay native while a unique named parent and joint map normally");
    sender.Reset();listener.Reset();Check(!sender.MayCapture(guestActor.actor)&&!listener.MayShow(hostActor.actor),"world teardown clears both render fast paths immediately");
    listener.Receive(defense,host,version+1,1290,verify,target);
    Check(listener.accepted==3&&!listener.MayShow(hostActor.actor),"an accepted pre-disconnect packet cannot revive on a rejoin with the same boot and encounter");
    auto anotherRun=host;++anotherRun.run;auto newer=joints;newer.scope=pm::From(anotherRun);newer.pair=pair;newer.serial=1;
    listener.Receive(pm::Encode(newer,sign),anotherRun,version+1,1291,verify,target);
    Check(listener.accepted==3,"the sender's sequence remains monotonic across runs on the same boot");
    newer.serial=4;listener.Receive(pm::Encode(newer,sign),anotherRun,version+1,1292,verify,target);
    Check(listener.accepted==4,"a new run on the same peer boot accepts the next real serial");
    ++anotherRun.joinBoot;newer.scope=pm::From(anotherRun);newer.serial=1;
    listener.Receive(pm::Encode(newer,sign),anotherRun,version+2,1293,verify,target);
    Check(listener.accepted==5,"a genuinely restarted peer can begin at serial one");
    const auto sentReport=sender.Status(),seenReport=listener.Status();
    Check(sentReport.find("\"lastCapture\":{")!=std::string::npos&&seenReport.find("\"lastPresentation\":{")!=std::string::npos&&
          seenReport.find("\"participantOrder\":\"npc-attacks-guest\"")!=std::string::npos&&seenReport.find("\"guestEnemyId\":55,\"hostEnemyId\":92")!=std::string::npos,
          "closed-session reports retain the last truly recorded and presented native pair after teardown");
}
