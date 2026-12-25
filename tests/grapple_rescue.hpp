#pragma once
#include "../src/grapple_rescue_native.hpp"
#include "../src/enemy_stun.hpp"
#include "saved_action.hpp"
#include "grapple_rescue_press.hpp"
#include "rescue_owner_search.hpp"
#include "rescue_condition.hpp"
#include "rescue_clip_residency.hpp"
#include "finisher_clip_residency.hpp"
#include <fstream>

namespace grapple_rescue_tests {
namespace g=standalone::grapple_rescue;
namespace f=r21_enemy_evaluation_fixture;
using g::Id;
using g::Step;
using Packet=std::vector<std::uint8_t>;

struct PhysicalHelperLayerFixture {
    mutable unsigned plays{};
    mutable std::optional<float> phase;
    float Seconds(Id helper,Id clip)const{return helper==17&&clip==41?1.f:0.f;}
    std::optional<float> CurrentPhase(Id,Id)const{return phase;}
    template<class Current> bool PlayLayer(Id,Id,const g::Pose* reference,float start,float,Current current)const{
        if(reference||!current())return false;
        ++plays;phase=start;return true;
    }
};
inline void PhysicalHelperLayer(){
    PhysicalHelperLayerFixture api;
    Id lastClip{},ourClip{},adjusted{};standalone::bystander::RescueDraw signedHelper{41,.4f,{}};
    const auto draw=[&](Id now,bool bound){return g::NativePresentationLayer(api,17,signedHelper,now,lastClip,ourClip,adjusted,[&]{return bound;});};
    Check(!draw(100,false)&&!api.plays&&draw(101,true)==.4f&&api.plays==1,"signed helper phase starts its stock layer without a locator");
    Check(draw(102,true)==.4f&&api.plays==1,"duplicate helper phase keeps playing the stock layer");
    api.phase=.1f;
    Check(draw(302,true)==.4f&&api.plays==2,"helper drift corrects at the existing native threshold");
    lastClip=ourClip=0;api.phase=.42f;
    Check(draw(500,true)==.42f&&api.plays==2,"already-playing physical helper keeps its native phase");
    std::puts("PASS r334 physical rescue helper retains its stock layer while the two copy roles use the reference");
}
inline void SaveSpeech(){
    namespace v=standalone::voice_rows;
    namespace m=standalone::r97_melee;
    nr_enemy::Link host{11,22,3,4,1000,true,true,true},guest=host;guest.host=false;
    nr_enemy::Signer auth{ej::Digest{}};
    auto sign=[&](g::Bytes b){return auth.Mac(b);};
    auto verify=[&](g::Bytes b,g::Bytes tag){const auto mac=sign(b);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
    m::Messages source{m::Stream::PlayerDodges},peer{m::Stream::PlayerDodges};
    Packet extra;
    auto tap=[&](g::Bytes b){
        if(b[6]==0xf0)extra.assign(b.begin(),b.end());
        else Check(peer.Receive(b,guest,1,1000,verify),"unchanged capabilities accepted");
        return true;
    };
    source.Send<m::PlayerCatalogue::IncludeEscapeRoots>(host,1,1000,sign,tap,true);
    Check(!extra.empty()&&peer.SupportsExactSpeech(1)&&!peer.SupportsExactSpeech(1,true),"prior victim speech alone is insufficient");
    Check(peer.Receive(extra,guest,1,1000,verify)&&peer.SupportsExactSpeech(1,true)&&!peer.SupportsExactSpeech(2,true),"scoped rescue speech");
    std::puts("PASS r675 save speech negotiated independently of victim speech");
    constexpr Id women[]{v::Sid("dina"),v::Sid("ellie"),v::Sid("abby"),v::Sid("mel"),v::Sid("marlene"),v::Sid("yara")};
    auto lookup=[](Id who,Id event,Id n){return v::Choice{who,event,1+n%5,5,true};};
    for(auto who:v::Players)for(auto listener:v::Players){
        const auto line=v::HelperLine(who,listener,17,lookup);
        const bool female=std::find(std::begin(women),std::end(women),listener)!=std::end(women);
        Check(line&&line.voice==who&&line.event==(female?v::FemaleSave:v::MaleSave),"save is addressed to freed listener");
    }
    Check(!v::HelperLine(0,v::Players[0],1,lookup)&&!v::HelperLine(v::Players[1],0,1,lookup)&&
          !v::HelperLine(v::Players[1],v::Players[0],0,lookup),"no improvised voice or press");
    std::puts("PASS r675 all 144 helper and freed listener combinations");
    for(bool seat:{false,true}){
        g::Channel tx,rx;
        tx.Latest(1,0);rx.Latest(1,0);
        const g::Attempt id{{{7,8,9,1},12,g::Variant::Wall,seat},17};
        const auto line=v::HelperLine(v::Players[1],v::Players[0],17,lookup);
        const auto n=g::Notice(host,id,990,line);
        Check(n.event==v::FemaleSave&&n.speaker==!seat&&n.Fresh(1990)&&!n.Fresh(989)&&!n.Fresh(1991),"guest clock and speaker");
        Packet bytes;unsigned sent{};
        auto send=[&](g::Bytes packet){Check(g::SaveMarker(packet),"separate notice");++sent;bytes.assign(packet.begin(),packet.end());return true;};
        tx.Announce(1,1000,n);
        for(Id now:{1000,1001,1050,1500,1501}){host.at=now;tx.SendFrames(host,1,now,sign,send);}
        Check(sent==3&&!bytes.empty(),"bounded retransmission");
        auto hear=[&](nr_enemy::Link l,Id now,bool capable=true){
            l.at=now;return rx.Receive(bytes,l,1,now,verify,false,false,nullptr,false,false,false,false,capable);
        };
        Check(!hear(host,1100)&&!hear(guest,1100,false)&&!hear(guest,1991),"refuse wrong direction, old peer and expired first copy");
        auto other=guest;other.run++;
        Check(!hear(other,1100),"foreign run");
        bytes.back()^=1;Check(!hear(guest,1100),"invalid signature");bytes.back()^=1;
        bytes[3]='2';Check(!g::Marker(bytes),"unsupported notice version");bytes[3]='1';
        Check(hear(guest,1100)&&!hear(guest,1101)&&!rx.Voice(2,1101).press&&rx.Voice(1,1101)==n&&
              rx.Voice(1,1102)==n&&!rx.Voice(1,1991).press,"busy frame retains the request only while fresh");
        rx.FinishVoice(1,n,g::SaveResult::Retry);
        Check(rx.Voice(1,1102)==n,"busy standing read leaves the same notice pending");
        rx.FinishVoice(1,n,seat?g::SaveResult::Skipped:g::SaveResult::Issued);
        Check(!hear(guest,1102)&&!rx.Voice(1,1102).press,"once across repeated delivery and consumption");
        for(unsigned lane=0;lane<4;++lane)Check(!rx.Latest(1,lane).sequence&&!tx.Published(1,lane).sequence,"no rescue action");
        tx.Publish(1,1502,id,Step::Released,{},false,g::Family::Knife,{},{},{},true);
        Check(tx.Published(1,3).sequence==1,"speech consumed no decision number");
    }
    std::puts("PASS r675 authenticated helper notice, both seats, bounded retries, no movement or rescue lane changes");
    namespace h=standalone::hostage;
    g::Channel tx,rx;tx.Latest(42,0);rx.Latest(42,0);
    h::channel.Connect(42,500);
    const g::Attempt id{{{7,8,9,1},12,g::Variant::Open,false},18};
    const auto n=g::Notice(host,id,1000,v::HelperLine(v::Players[1],v::Players[0],18,lookup));
    tx.Announce(42,1851,n);
    auto send=[&](Id now){
        bool accepted=false;host.at=now;guest.at=now+150;
        tx.SendFrames(host,42,now,sign,[&](g::Bytes b){
            accepted=rx.Receive(b,guest,42,guest.at,verify,false,false,nullptr,false,false,false,false,true);
        });
        return accepted;
    };
    Check(!send(1851),"701 ms heartbeat gap plus 150 ms each way expires the first copy");
    h::Channel heartbeatPeer;heartbeatPeer.Connect(42,1000);
    auto heartbeat=[&](Id now){
        guest.at=now;host.at=now+150;
        heartbeatPeer.Send(guest,42,now,sign,[&](g::Bytes b){Check(h::channel.Receive(b,host,42,host.at,verify),"heartbeat recovered");});
    };
    heartbeat(1751);
    Check(send(1901)&&rx.Voice(42,2051).echo==1751,"repeat signed with newest guest time");
    const auto pending=rx.Voice(42,2051);
    heartbeat(1801);
    Check(send(1951)&&rx.Voice(42,2101).echo==1801,"new clock reaches deferred press");
    rx.FinishVoice(42,pending,g::SaveResult::Issued);
    Check(!rx.Voice(42,2101).press&&!send(2001),"newer copy cannot undo submission");
    h::channel.Connect(0,0);
    std::puts("PASS r675 recovered heartbeat refreshes a deferred notice without repeating the request");
}


inline void Capability(){
    namespace melee=standalone::r97_melee;
    nr_enemy::Link host{11,22,3,4,1000,true,true,true},guest=host;guest.host=false;
    melee::Messages h{melee::Stream::PlayerDodges},gPeer{melee::Stream::PlayerDodges};
    nr_enemy::Signer auth{ej::Digest{}};auto sign=[&](g::Bytes b){return auth.Mac(b);};
    auto verify=[&](g::Bytes b,g::Bytes tag){auto mac=sign(b);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
    Packet hOffer,gOffer;
    const auto capture=[](Packet& feature){return [&feature](g::Bytes bytes){
        if(bytes.size()>6&&bytes[6]==0x73)feature.assign(bytes.begin(),bytes.end());return true;};};
    auto hostOut=capture(hOffer),guestOut=capture(gOffer);
    h.Send<melee::PlayerCatalogue::IncludeTerminalRoles>(host,1,1000,sign,hostOut,true);
    gPeer.Send<melee::PlayerCatalogue::IncludePlayerLayer>(guest,1,1000,sign,guestOut,true);
    Check(!hOffer.empty()&&gOffer.empty()&&!h.SupportsRescue(1)&&!gPeer.SupportsRescue(1),"older advertisement cannot enable rescue");
    host.at=guest.at=3100;
    gPeer.Send<melee::PlayerCatalogue::IncludeTerminalRoles>(guest,1,3100,sign,guestOut,true);
    Check(!gOffer.empty()&&h.Receive(gOffer,host,1,3100,verify)&&gPeer.Receive(hOffer,guest,1,3100,verify)&&
        h.SupportsRescue(1)&&gPeer.SupportsRescue(1)&&!h.SupportsRescue(2),"both signed peers negotiate the independent rescue feature");
    Packet hFamilies,gFamilies;
    const auto familyPacket=[](Packet& output){return [&output](g::Bytes bytes){
        if(bytes.size()>6&&bytes[6]==0x74)output.assign(bytes.begin(),bytes.end());return true;};};
    auto hostFamilies=familyPacket(hFamilies),guestFamilies=familyPacket(gFamilies);
    host.at=guest.at=5500;
    h.Send<melee::PlayerCatalogue::IncludeRescueFamilies>(host,1,5500,sign,hostFamilies,true);
    Check(!hFamilies.empty()&&gPeer.Receive(hFamilies,guest,1,5500,verify)&&
        !gPeer.SupportsRescueFamilies(1)&&!h.SupportsRescueFamilies(1),"both sides must advertise the stock families");
    gPeer.Send<melee::PlayerCatalogue::IncludeRescueFamilies>(guest,1,5500,sign,guestFamilies,true);
    Check(!gFamilies.empty()&&h.Receive(gFamilies,host,1,5500,verify)&&gPeer.SupportsRescueFamilies(1)&&
        h.SupportsRescueFamilies(1)&&!h.SupportsRescueFamilies(2),"authenticated family advertisement is scoped on both peers");
    Packet refit;
    const auto collect=[&](g::Bytes b){if(b.size()>6&&b[6]==0xe7)refit.assign(b.begin(),b.end());return true;};
    host.at=guest.at=8000;
    const bool prior=standalone::playback_options::rescueApproachAssist.exchange(true);
    h.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(host,1,8000,sign,collect,true);
    standalone::playback_options::rescueApproachAssist=prior;
    Check(!gPeer.SupportsSprintRefit(1)&&!refit.empty()&&gPeer.Receive(refit,guest,1,8000,verify)&&
          gPeer.SupportsSprintRefit(1)&&!gPeer.SupportsSprintRefit(2),"sprint support confined to advertised encounter");
}

inline void Exchange(bool victimHost,g::Variant variant,g::Family family=g::Family::Knife){
    const g::Grab grab{{18,35,71,2},6,variant,victimHost};
    nr_enemy::Link own{11,22,3,4,1000,true,victimHost,true},help=own;help.host=!own.host;
    g::Channel sender,receiver;
    nr_enemy::Signer signer{ej::Digest{}};
    const auto sign=[&](g::Bytes b){return signer.Mac(b);};
    const auto verify=[&](g::Bytes b,g::Bytes tag){auto mac=sign(b);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
    const auto take=[&](g::Channel& from,const nr_enemy::Link& link,Id now){
        Packet packet;
        from.SendFrames(link,1,now,sign,[&](g::Bytes b){packet.assign(b.begin(),b.end());});
        Check(g::Marker(packet)&&!standalone::hits::IsWire(packet),"signed rescue bypasses the ordinary wound receiver");return packet;
    };
    sender.Publish(1,1000,{grab,0},Step::Offer);
    auto offer=take(sender,own,1001);
    Check(receiver.Receive(offer,help,1,1001,verify)&&receiver.Latest(1,0).id.grab==grab,"victim advertises exact open or wall hold");
    sender.Clear(1,0);
    auto wrong=help;++wrong.encounter;
    Check(!receiver.Receive(offer,wrong,1,1002,verify)&&!receiver.Receive(offer,own,1,1002,verify),"room and seat fence");
    offer.back()^=1;Check(!receiver.Receive(offer,help,1,1002,verify),"bad rescue MAC refused");
    auto malformed=receiver.Latest(1,0);malformed.family=g::Family::Blade;
    Check(!g::Valid(malformed,victimHost),"an offer cannot prescribe a stock family before the physical press");
    g::HelperChoice physical;g::OwnerChoice owner;unsigned starts{},releases{},ordinary{};
    Check(physical.Reserve(grab,7,1003)&&!physical.Reserve(grab,8,1004),"hold cannot make a second attempt");
    const auto id=physical.current;receiver.Publish(1,1003,id,Step::Request);
    auto request=take(receiver,help,1004);
    Check(sender.Receive(request,own,1,1005,verify)&&sender.Receive(request,own,1,1006,verify),"duplicate signed request received");
    g::Channel disconnected;
    Check(!disconnected.Receive(request,nr_enemy::Link{},1,1006,verify)&&!disconnected.Latest(1,1).id.press,
          "a disconnected victim cannot admit a rescue request");
    g::OwnerChoice interrupted;unsigned lateStarts{};
    const auto late=[&]{++lateStarts;return true;};
    Check(interrupted.Decide(id,grab,true,false,late,true)==Step::Request&&
          interrupted.Decide(id,{},true,false,late)==Step::Ordinary&&
          interrupted.Decide(id,grab,true,false,late)==Step::Ordinary&&!lateStarts,
          "a grab ending during the pending search retires that press");
    unsigned stockDamageCalls{},fixtureHp=50;
    const auto decide=[&]{const auto r=sender.Latest(1,1);
        return owner.Decide(r.id,grab,r.Fresh(1006,g::PressLife),false,[&]{++starts;++stockDamageCalls;fixtureHp-=25;return true;});};
    Check(decide()==Step::Started&&decide()==Step::Started&&starts==1,"one native start for two accepted requests");
    g::RescueDraws entry{};entry[1].world.position[2]=1.2f;
    sender.Publish(1,1006,id,Step::Started,entry,true,family);auto start=take(sender,own,1006);
    g::RescueDraws poses{};
    for(unsigned i=0;i<3;++i){poses[i].clip=grab.Stock(family).clips[i];poses[i].phase=.2f+i*.1f;
        poses[i].world.position[0]=float(i+1);poses[i].world.rotation={0,1,0,0};}
    sender.Publish(1,1033,id,Step::Phase,poses,false,family);auto phase=take(sender,own,1033);
    if(family!=g::Family::Knife)Check(!receiver.Receive(phase,help,1,1034,verify),"legacy rescue cannot consume an extended family");
    Check(receiver.Receive(phase,help,1,1034,verify,true)&&receiver.Reply(1).family==family&&receiver.Reply(1).draws==poses,"three distinct roots, facings, clips and phases round trip");
    auto referenceMessage=receiver.Reply(1);referenceMessage.reference=standalone::bystander::Pose{};referenceMessage.reference->position[1]=2;
    auto extended=g::Encode(own,referenceMessage,0);const auto tag=sign(extended);
    extended.insert(extended.end(),tag.begin(),tag.end());g::Channel referenceReceiver;
    auto damaged=extended;damaged.back()^=1;
    Check(!referenceReceiver.Receive(extended,help,1,1034,verify,true)&&
          !referenceReceiver.Receive(damaged,help,1,1034,verify,true,false,nullptr,true)&&
          referenceReceiver.Receive(extended,help,1,1034,verify,true,false,nullptr,true)&&
          referenceReceiver.Reply(1).reference==referenceMessage.reference&&referenceReceiver.Reply(1).draws==poses,
          "only a requesting rescue observer can receive the authenticated common reference with three ordered roles");
    auto swapped=receiver.Reply(1);std::swap(swapped.draws[1],swapped.draws[2]);
    Check(!g::Valid(swapped,victimHost),"swapped victim and infected roles refused");
    swapped=receiver.Reply(1);swapped.draws[2].phase=NAN;Check(!g::Valid(swapped,victimHost),"invalid phase refused");
    releases+=owner.Release();releases+=owner.Release();sender.Publish(1,1040,id,Step::Released,poses,true,family);auto end=take(sender,own,1040);
    Check(receiver.Receive(end,help,1,1042,verify,true)&&physical.Reply(id,receiver.Reply(1).step)&&receiver.Reply(1).draws==poses,"release retains the last measured three roles when start is missing");
    Check(receiver.Receive(start,help,1,1043,verify,true)&&receiver.Latest(1,2).draws==entry&&receiver.Receive(phase,help,1,1044,verify,true)&&receiver.Reply(1).step==Step::Released,
          "late start and phase cannot revive an interrupted action");
    ordinary+=physical.TakeOrdinary();
    Check(starts==1&&releases==1&&stockDamageCalls==1&&fixtureHp==25&&!ordinary&&!physical.Reply(id,Step::Started),"accepted one start, zero ordinary, one release");

    for(unsigned reason=0;reason<5;++reason){
        physical.Button(false);Check(physical.Reserve(grab,10+reason,1080),"next independent press");
        auto current=grab;if(reason==2)++current.token;if(reason==3)++current.target.guest;
        const bool fresh=reason!=4;unsigned probes{};
        const auto reject=[&]{return owner.Decide(physical.current,current,fresh,false,[&]{++probes;return false;});};
        Check(reject()==Step::Ordinary&&reject()==Step::Ordinary&&probes==(reason<2?1u:0u),"invalid clip, failed clearance, escaped victim, replaced enemy, expired press");
        Check(physical.Reply(physical.current,Step::Ordinary)&&!physical.Reply(physical.current,Step::Started),"decision final before ordinary replay");
        ordinary+=physical.TakeOrdinary();ordinary+=physical.TakeOrdinary();
    }
    Check(ordinary==5&&starts==1&&releases==1,"one ordinary attempt for each independent rejection");
    physical.Button(false);Check(physical.Reserve(grab,20,1100),"fresh cancel candidate");
    Check(physical.Message(1100+g::PressLife+1)==Step::Cancel,"unanswered request changes only to cancel");
    auto canceled=owner.Decide(physical.current,grab,true,true,[&]{++starts;return true;});
    Check(canceled==Step::Ordinary&&owner.Decide(physical.current,grab,true,false,[&]{++starts;return true;})==canceled&&starts==1,"cancel before a late request is final");
    receiver.Clear(1,1);receiver.Publish(1,1200,physical.current,Step::Request);
    help.at=own.at=1500;
    auto delayed=take(receiver,help,1200+g::PressLife+1);
    Check(sender.Receive(delayed,own,1,1560,verify)&&!sender.Latest(1,1).Fresh(1560,g::PressLife),"first delivery of an old retry retains publication age");
    Check(!sender.Latest(2,1).sequence&&!sender.Receive(request,own,1,1561,verify),"retired local scope cannot reopen");
}
inline bool pressed{},insertOnPoll{},stockSawCombo{};inline unsigned insertions{};
inline g::Vector direction{},strength{};inline g::Command delivered{};
inline bool __fastcall Button(Id,Id,bool){return pressed;}
inline void __fastcall Enqueue(Id queue,Id sid,const g::Vector* a,const g::Vector* b,float time,unsigned char merge,unsigned char flag){
    Check(sid==g::Symbol("melee-attack"),"restored native command name");
    ++insertions;delivered.queue=queue;delivered.direction=*a;delivered.strength=*b;delivered.time=time;delivered.merge=merge;delivered.flag=flag;
}
inline void __fastcall Poll(Id queue,Id body){
    stockSawCombo=g::Combo(body+0x4cb0,g::Symbol("melee-attack-combo"),true);
    if(stockSawCombo&&insertOnPoll)
        g::Queue(queue,g::Symbol("melee-attack"),&direction,&strength,3.25f,2,1);
}
inline void VictimSuccessors(f::State& scene);
#include "rescue_sprint.inl"
#include "rescue_placed_release.inl"
inline void Physical(f::State& s){
    VictimSuccessors(s);
    const auto savedPoll=g::stockPoll;const auto savedButton=g::stockButton;const auto savedQueue=g::stockEnqueue;
    g::stockPoll=&Poll;g::stockButton=&Button;g::stockEnqueue=&Enqueue;
    std::array<std::uint8_t,0x650> ctl{};const auto controller=reinterpret_cast<Id>(ctl.data()),queue=controller+0x1a0;
    f::Store(s.host.address+0x3108,controller);f::Store(controller+0x118,s.host.address);
    const auto scope=standalone::enemies::scopeVersion.load();g::ResetInput(scope);
    g::Cast c;c.body={s.host.address,s.partner.address,s.npc.address};
    for(unsigned i=0;i<3;++i)c.actor[i]=standalone::guest_combat::Identify(c.body[i]);
    const g::Grab grab{{18,35,71,2},6,g::Variant::Open,false};
    std::array<std::uint8_t,0x1160> swing{};
    const auto swingAt=reinterpret_cast<Id>(swing.data());
    f::Store(swingAt+0x1108,s.host.Seat());
    standalone::victim_roots::Action solo{swingAt,standalone::r97_melee::FreePlayerSwings.front()};
    Check(!g::HelperActionRefusal(c,solo),"a verified targetless helper swing may yield to a fresh press");
    f::Store(swingAt+0x1108+sizeof(g::mem::Handle),s.npc.Target());
    Check(std::string_view(g::HelperActionRefusal(c,solo))=="helper swing has another participant",
        "a helper fighting another actor keeps the physical fight");
    {
        std::array<std::uint8_t,0x100> definition{},track{},row{};
        std::array<Id,2> actionSlot{0,swingAt};
        const auto at=[](auto& v){return reinterpret_cast<Id>(v.data());};
        const auto base=g::mem::game;
        const auto originalTable=*reinterpret_cast<Id*>(s.host.address);
        f::Store(s.host.address,base+standalone::tw_player_locator::PlayerVtable);
        f::Store(controller,base+standalone::tw_player_paired::ControllerTable);
        f::Store(controller+0x130,g::mem::Handle{at(actionSlot),17});
        f::Store(swingAt+0x94,17u);solo.generation=17;
        f::Store(swingAt+0xe90,at(definition));f::Store(at(definition),solo.name);
        f::Store(at(definition)+0x68,at(track));f::Store(at(track)+0x20,Id{144});
        f::Store(swingAt+0x10e8,at(row));f::Store(at(row),base+standalone::tw_player_paired::PlayerRow);
        f::Store(at(row)+0x10,swingAt);f::Store(at(row)+0x40,c.actor[0].id);f::Store(at(row)+0xd0,c.actor[0].handle);
        bool targetOnly{};
        Check(!g::HelperActionRefusal(c,solo,&targetOnly)&&targetOnly,"single registered helper may retry against the signed infected target");
        f::Store(at(definition)+0x70,at(track));
        Check(g::HelperActionRefusal(c,solo),"an authored second track stays occupied");
        f::Store(at(definition)+0x70,Id{});f::Store(at(row)+0xd0,c.actor[2].handle);f::Store(at(row)+0x40,c.actor[2].id);
        Check(g::HelperActionRefusal(c,solo),"target registered as a performer is not a solo helper");
        f::Store(at(row)+0xd0,c.actor[0].handle);f::Store(at(row)+0x40,c.actor[0].id);
        ++solo.generation;Check(g::HelperActionRefusal(c,solo),"recycled helper action remains occupied");
        f::Store(controller+0x130,g::mem::Handle{});f::Store(s.host.address,originalTable);
    }
    const auto offer=[&](bool facing){g::offered.store(std::make_shared<const g::Candidate>(
        g::Candidate{scope,GetTickCount64(),grab,c,facing?g::Reach::Contact:g::Reach::Distant}));};
    const auto tick=[&](bool down){pressed=down;g::PollInput(queue,s.host.address);};
    Check(g::SameQueue(s.host.address,queue)&&c.Bound(false),"bind controller and canonical handles with distinct physical aliases");
    g::inputEnabled=true;insertions=0;insertOnPoll=false;tick(false);tick(true);
    offer(true);insertOnPoll=true;tick(true);
    Check(insertions==1&&!g::choice.deferred,"a button held before the grab stays ordinary");
    {
        namespace sr=standalone::struggle_release;
        tick(false);g::ResetInput(scope);g::inputEnabled=true;g::offered.store(nullptr);insertions=0;tick(false);
        const auto before=sr::guard.ignored.load();
        sr::guard.Arm(s.host.address,GetTickCount64());tick(true);
        Check(!insertions&&sr::guard.ignored==before+1,"a press right after the holder died is not queued");
        tick(false);offer(true);sr::guard.Arm(s.host.address,GetTickCount64());tick(true);
        Check(g::choice.deferred&&!insertions&&sr::guard.ignored==before+1,"the same press still starts a partner's rescue");
        tick(false);Check(g::choice.Reply(g::choice.current,Step::Ordinary),"the host refuses that rescue");
        tick(false);tick(false);
        Check(!insertions&&!g::choice.deferred&&sr::guard.ignored==before+2,"a refused rescue does not bring the swing back");
        offer(true);sr::guard.Arm(s.host.address,GetTickCount64());tick(true);
        Check(g::choice.deferred,"another guarded press starts a rescue");
        sr::guard.Clear();tick(false);Check(g::choice.Reply(g::choice.current,Step::Ordinary),"the refusal comes after the quiet time");
        tick(false);tick(false);
        Check(!insertions&&sr::guard.ignored==before+3,"a late refusal does not bring the swing back either");
        tick(false);g::ResetInput(scope);g::inputEnabled=true;g::offered.store(nullptr);tick(false);tick(true);
        Check(insertions==1,"the next press swings as usual");
        tick(false);g::ResetInput(scope);g::inputEnabled=true;offer(true);
    }
    tick(false);insertions=0;insertOnPoll=false;tick(true);
    const auto edge=g::tracePress;Check(edge.press&&!g::choice.deferred,"mapped edge independently observable before native queue");
    direction={1,.5f,0,-1};strength={.3f,.4f,2,8};const auto a=direction,b=strength;
    insertOnPoll=true;tick(true);tick(true);
    Check(g::choice.deferred&&g::choice.current==edge&&!insertions,"reserve by value once on a held physical press");
    direction={};strength={};Check(g::choice.Reply(edge,Step::Ordinary),"owner authorizes original ordinary path");
    tick(true);tick(true);
    Check(insertions==1&&delivered.direction==a&&delivered.strength==b&&delivered.queue==queue&&
        delivered.time==3.25f&&delivered.merge==2&&delivered.flag==1,"one original native command, original vectors, flags and clock");
    tick(false);offer(true);tick(true);const auto accepted=g::choice.current;
    Check(accepted.press>edge.press&&g::choice.Reply(accepted,Step::Started),"second physical tap accepts rescue");
    tick(true);Check(g::choice.Reply(accepted,Step::Released),"interrupted committed rescue ends");tick(true);
    Check(insertions==1,"interruption never requeues accepted input");
    tick(false);offer(false);tick(true);tick(true);Check(insertions==2,"out-of-reach tap enters ordinary queue once");
    tick(false);offer(true);f::Store(s.npc.address+0x94,s.npc.gen+1);tick(true);
    Check(insertions==3&&!c.Bound(false),"recycled infected cannot capture the physical input");
    f::Store(s.npc.address+0x94,s.npc.gen);tick(false);

    // PC1 press 25. The retail script compares the infected's rear axis to the approach.
    // These are the archived displayed locators, including the helper's side-on rotation.
    g::Candidate rear{scope,GetTickCount64(),grab,c};
    rear.placement[0].world.position={-105.857f,4.1523f,184.720f,1.f};
    rear.placement[0].world.rotation={0,.200292f,0,.979736f};
    rear.placement[2].world.position={-106.678f,4.15732f,184.856f,1.f};
    rear.placement[2].world.rotation={0,-.669592f,0,.742729f};
    rear.reach=g::MeasureReach(rear.placement[0].world,rear.placement[2].world,&rear.admittedByApproach);
    Check(rear.reach==g::Reach::Contact&&rear.admittedByApproach,"press 25 is inside the retail 1.6 m and 55 degree gates");
    g::offered.store(std::make_shared<const g::Candidate>(rear));
    const auto beforeReserved=g::rearApproachReservations.load();const auto beforeOrdinary=insertions;
    tick(false);tick(true);tick(true);
    Check(g::choice.deferred&&insertions==beforeOrdinary&&g::rearApproachReservations==beforeReserved+1,
          "one mapped tap reserves the stock candidate without starting a free swing");
    Check(g::choice.Reply(g::choice.current,Step::Ordinary),"stock can decline the reserved approach");
    tick(false);tick(false);
    Check(insertions==beforeOrdinary+1,"a stock refusal restores the original command once");
    // Press 1 was both outside contact range and on the wrong side of the infected.
    g::Pose earlyHelper{},earlyInfected{};
    earlyHelper.position={-106.278f,4.32713f,191.246f,1.f};earlyHelper.rotation={0,.939326f,0,-.343026f};
    earlyInfected.position={-104.475f,4.32713f,190.723f,1.f};earlyInfected.rotation={0,-.67624f,0,.736681f};
    bool overrideUsed=true;
    Check(g::MeasureReach(earlyHelper,earlyInfected,&overrideUsed)==g::Reach::Behind&&!overrideUsed,
          "archived front-side approach retains the original free swing");
    std::puts("PASS r325 archived rescue approach reaches the physical queue and a stock refusal restores one command");

    std::array<Id,20> def{};std::array<Id,5> track{};std::array<Id,2> list{};Id fn=0x1234;
    struct Result {Id def;std::array<g::mem::Handle,4> actors;};
    Result selected{reinterpret_cast<Id>(def.data()),{s.host.Seat(),s.npc.Target(),{}, {}}};
    g::Selection scan;scan.attempt={grab,1};scan.handles={c.actor[0].handle,c.actor[1].handle,c.actor[2].handle};
    scan.current=[](const void* ptr){return *static_cast<const bool*>(ptr);};bool fit=true;scan.binding=&fit;
    def[0]=grab.Stock().entry;def[1]=g::Symbol("buddy-melee-struggle-saves");def[0x68/8]=reinterpret_cast<Id>(track.data());
    track[4]=grab.Stock().intro;def[0x80/8]=reinterpret_cast<Id>(list.data());list={1,reinterpret_cast<Id>(&fn)};
    const std::array<Id,5> searchArgs{0,0,0,0,1};
    scan.args=searchArgs.data();
    Check(!g::Selected(scan,&selected),"a missing stock result cannot commit the named entry");
    scan.witness.found=true;
    scan.predicateSeen=true;
    Check(!g::Selected(scan,&selected),"naming a stock rescue cannot bypass the predicate");
    scan.passedPredicate=fn;Check(g::Selected(scan,&selected),"actual selected entry, predicate, track and roles authorize commit");
    g::Cast victimCast=c;
    std::swap(victimCast.body[0],victimCast.body[1]);std::swap(victimCast.actor[0],victimCast.actor[1]);
    const auto stockFit=[&](const g::Attempt& tap,g::Family family=g::Family::Knife){
        g::Selection decision=scan;
        decision.attempt=tap;decision.family=family;decision.binding=&victimCast;
        decision.current=[](const void* ptr){return static_cast<const g::Cast*>(ptr)->Bound(true);};
        decision.handles={victimCast.actor[0].handle,victimCast.actor[1].handle,victimCast.actor[2].handle};
        Result stockResult{selected.def,{decision.handles[0],decision.handles[2],{}, {}}};
        def[0]=tap.grab.Stock(family).entry;track[4]=tap.grab.Stock(family).intro;
        return g::Selected(decision,&stockResult);
    };
    // The search still owns its original Cast while stock may relocate an actor.
    // Commit must see the live handle on its new body before it can accept.
    {
        const auto original=victimCast.body[2];const auto handle=victimCast.actor[2].handle;
        std::array<std::uint64_t,0x100/8> relocated{};
        const auto moved=reinterpret_cast<Id>(relocated.data());
        relocated[0x80/8]=handle.slot;relocated[0xc0/8]=victimCast.actor[2].id;
        std::memcpy(reinterpret_cast<char*>(relocated.data())+0x94,&handle.generation,sizeof(handle.generation));
        f::Store(handle.slot+8,moved);
        Check(!stockFit({grab,1}),"rescue commit refused the old infected after relocation");
        victimCast.body[2]=moved;
        Check(stockFit({grab,1}),"fresh rescue cast resolves relocated infected on its original life");
        f::Store(moved+0x94,handle.generation+1);
        Check(!stockFit({grab,1}),"replacement life cannot accept a stale rescue");
        f::Store(handle.slot+8,original);victimCast.body[2]=original;
    }
    grapple_rescue_press_tests::Replay(scope,c,tick,insertions,insertOnPoll,stockFit);
    rescue_clip_residency_tests::Replay(scope,c,tick,insertions,insertOnPoll,stockFit);
    finisher_clip_residency_tests::Run();
    def[0]=grab.Stock().entry;track[4]=grab.Stock().intro;
    fit=false;Check(!g::Selected(scan,&selected),"late escape or death fails the final live guard");
    fit=true;track[4]=grab.Stock().clips[0];Check(!g::Selected(scan,&selected),"wrong entry animation fails closed");
    track[4]=grab.Stock().intro;selected.actors[1]=s.partner.Target();
    Check(!g::Selected(scan,&selected),"substitute victim cannot take infected slot");
    selected.actors[1]=s.npc.Target();
    scan.selected=&selected;scan.returnedDefinition=selected.def;
    using Action=standalone::victim_roots::Action;
    const Action active{0x5500,grab.Stock().entry,{},9};
    const auto confirm=[&](const std::optional<Action>& before,const Action& after){
        return g::ConfirmStartedSave(scan,before,after,selected.def,selected.actors);
    };
    Check(confirm(Action{},active)&&confirm(Action{active.instance,active.name,{},8},active),"new entry and reused action with new generation");
    Check(!confirm(active,active)&&!confirm(std::nullopt,active),"old or unmeasured helper action is not a receipt");
    ++selected.actors[1].generation;Check(!confirm(Action{},active),"receipt rejects a different infected generation");--selected.actors[1].generation;
    selected.actors[3]=selected.actors[0];Check(!confirm(Action{},active),"receipt rejects additional actors");selected.actors[3]={};
    {
        auto recorded=active;recorded.name=grab.Stock().entry;
        std::array<g::mem::Handle,4> participants{c.actor[0].handle,c.actor[2].handle};
        Check(g::SameStartedEntry(recorded,recorded,grab.Stock().entry,participants,c),"original helper entry survives a scene lookup gap");
        auto reused=recorded;++reused.generation;
        Check(!g::SameStartedEntry(recorded,reused,grab.Stock().entry,participants,c),"reused entry allocation cannot hold the save");
        ++participants[1].generation;
        Check(!g::SameStartedEntry(recorded,recorded,grab.Stock().entry,participants,c),"another infected generation cannot hold the save");
    }
    scan.committing=true;Check(!confirm(Action{},active),"bound constructor retains its own verdict");scan.committing=false;
    std::array<Id,5> infTrack{};
    def[0]=grab.Stock().sync;track[4]=grab.Stock().clips[0];def[0x70/8]=reinterpret_cast<Id>(infTrack.data());infTrack[4]=grab.Stock().clips[2];
    Check(g::SyncDefinition(&selected,c,grab.Stock()),"stock helper and infected continuation can pass the ordinary bystander filter");
    const Action syncAction{0x5500,grab.Stock().sync,{},10};
    Check(confirm(Action{},syncAction),"new authored sync is a receipt for the selected pair");
    infTrack[4]=grab.Stock().clips[1];Check(!confirm(Action{},syncAction),"wrong synchronized track cannot confirm a save");
    std::puts("PASS r463 stock start readback requires a new generation or instance and the signed authored pair");
    Check(!g::SyncDefinition(&selected,c,grab.Stock()),"another paired animation keeps normal bystander arbitration");
    insertOnPoll=true;
    rescue_owner_search_tests::Replay(scope,c,tick,insertions);
    g::ResetInput(scope);g::inputEnabled=true;insertOnPoll=true;tick(false);
    const auto beforeHostInput=insertions;
    tick(true);tick(false);
    Check(insertions==beforeHostInput+1,"press before the signed hold enters the normal queue");
    auto held=grab;held.victimHost=true;
    g::Candidate hostOffer{scope,GetTickCount64(),held,c,g::Reach::Behind};
    hostOffer.helperRefusal="helper melee action occupied";
    hostOffer.hostHold=g::HostHold{29,55};
    hostOffer.samplePress=[](const g::Cast&,g::Pose& pose){pose.position[0]=1.25f;return true;};
    const auto publish=[&]{hostOffer.at=GetTickCount64();g::offered.store(std::make_shared<const g::Candidate>(hostOffer));};
    publish();insertOnPoll=false;tick(true);
    g::offered.store({});insertOnPoll=true;tick(true);
    const auto claimed=g::choice.current;
    Check(g::choice.rescueOnly&&g::choice.deferred&&insertions==beforeHostInput+1,
          "END between rising edge and queue cannot turn a consumed press into a swing");
    auto msg=g::channel.Published(scope,1);
    Check(msg.id==claimed&&msg.hostHold&&msg.hostHold->helper.position[0]==1.25f&&msg.hostHold->hold==*hostOffer.hostHold,
          "physical poll publishes the immutable press pose and signed grab generation");
    tick(false);publish();tick(true);
    Check(g::choice.current==claimed&&g::channel.Published(scope,1).sequence==msg.sequence,"repeat retains original request and time");
    tick(false);g::offered.store({});tick(true);
    Check(g::choice.current==claimed&&insertions==beforeHostInput+1&&g::channel.Published(scope,1).sequence==msg.sequence,
          "repeat while the signed response is in flight cannot swing when the offer disappears");
    Check(g::choice.Reply(claimed,Step::Ordinary),"host refusal reaches the real input reservation");
    tick(false);tick(false);
    Check(insertions==beforeHostInput+1&&!g::choice.deferred,"refusal cannot enqueue a native swing on a later poll");
    g::ResetInput(scope);g::inputEnabled=true;tick(false);publish();tick(true);
    g::ResetInput(scope+1);g::inputEnabled=true;tick(false);
    Check(!g::choice.Reply(claimed,Step::Started)&&insertions==beforeHostInput+1,"new encounter drops pending input and delayed decisions");
    std::puts("PASS r375 physical guest poll consumes a signed grab press without enqueuing or restoring melee");
    {
        g::ResetInput(scope);g::inputEnabled=true;tick(false);publish();tick(true);
        const auto attempt=g::choice.current;
        const auto tap=g::choice.since;
        const auto countBefore=insertions;
        Check(attempt.press&&g::choice.rescueOnly&&g::choice.Reply(attempt,Step::Started),"physical tap starts rescue");
        g::AttachmentTrace tail{};
        tail.Observe(scope,g::choice,{},tap+400);
        Check(!tail.reported,"a start alone has no playback stop");
        tail.Stopped(scope,attempt,tap+500,"presentation timed out");
        tail.Observe(scope,g::choice,{},tap+600);
        for(Id elapsed=601;elapsed<1000;++elapsed)tail.Observe(scope,g::choice,{},tap+elapsed);
        const auto traced=g::journal.Json();
        Check(tail.reported==1&&traced.find("\"inputAgeMs\":600,\"sincePresentationStopMs\":100")!=traced.npos&&
              traced.find("\"reason\":\"presentation timed out\"")!=traced.npos,"bounded trace records age and reason");
        tick(false);g::offered.store({});tick(true);
        Check(g::choice.current==attempt&&g::choice.state==Step::Started&&insertions==countBefore,
              "without release a tap still joins the original request");
        tail.CopySample(scope,attempt,tap+1000,.4f);
        tail.Observe(scope,g::choice,{},tap+1190);
        tail.CopySample(scope,attempt,tap+1210,.6f);
        tail.Observe(scope,g::choice,{},tap+1560);
        Check(!tail.reported,"fresh copy samples reset only the diagnostic gap");
        tail.Observe(scope,g::choice,{},tap+1561);
        Check(tail.reported==1&&g::journal.Json().find("\"sinceLastCopySampleMs\":351")!=std::string::npos,
              "independent copy samples can lapse without main presentation");
        tail.Observe(scope,g::choice,{},tap+33000);
        tick(false);tick(true);
        Check(insertions==countBefore&&g::choice.current==attempt&&g::choice.state==Step::Started,
              "a long gap does not release the physical queue");
        Check(g::choice.Reply(attempt,Step::Released),"matching end releases ownership");
        tail.Observe(scope,g::choice,{},tap+34000);
        tick(false);tick(true);
        Check(!tail.reason&&insertions==countBefore+1,"ordinary melee resumes on signed release");
        std::puts("PASS rescue playback gaps trace the retained melee reservation without releasing the physical queue");
    }
    SprintPress(scope,c,held,queue,tick);
    PlacedRelease(scope,c,tick);
    g::ResetInput(scope);g::stockPoll=savedPoll;g::stockButton=savedButton;g::stockEnqueue=savedQueue;
    f::Store(s.host.address+0x3108,Id{});
}
inline constexpr unsigned RetailOffsets[][4]={
        {0x5160,0x1f00,0x3070,0x18418},{0x60e0,0x1b20,0x5920,0x190d0},
        {0x26c0,0x5350,0x5b10,0x18148},{0x0ba0,0x5540,0x5d00,0x18060},
        {0x68a0,0x1d10,0x5ef0,0x18368},{0x66b0,0x3830,0x09b0,0x187e8}};
// Exercise the same event interpreter and commit checks that receive the stock
// row in play. The VM executes the actor-name program from the private bank.
inline void VictimSuccessors(f::State& scene){
    namespace vm=rescue_condition_tests;
    namespace prompt=standalone::partner_grab_prompt;
    const auto bank=vm::Read(L"NR_RESCUE_STOCK");
    if(bank.empty())return;
    const auto at=[](const auto& object){return reinterpret_cast<Id>(&object);};
    const auto word=[&](Id offset){
        Id result{};Check(offset<=bank.size()&&bank.size()-offset>=8,"stock actor program field");
        std::memcpy(&result,bank.data()+offset,8);return result;
    };
    const auto stock=std::exchange(prompt::stockRemoval,+[](Id* out,Id fn,unsigned count,const Id* args)->Id*{
        Check(vm::current&&fn==vm::current->root.Id()&&count==12,"stock victim symbol program and arity");
        vm::Args input{};std::copy_n(args,count,input.begin());
        *out=vm::Execute(*vm::current,vm::current->root,input);SetLastError(711);return out;
    });
    const auto previousOwner=g::nativeSync.load(),previousVictim=g::victimSync.exchange({});
    const auto previousVm=vm::current;
    unsigned checkedStarts{};
    bool crossedTick=false;
    const auto replay=[&](g::Cast cast,bool localVictim,g::Variant variant,g::Family family,
                          Id token,Id press,unsigned generation,Id observedPerformer,Id bankEntry=0){
        g::Grab grab{{18,cast.actor[2].id,cast.actor[2].id,1},token,variant,localVictim};
        auto move=grab.Stock(family);
        const auto entry=bankEntry?bankEntry:RetailOffsets[g::MoveIndex(variant,family)][0];
        const auto stockRows=word(word(entry+0xb0)+8);
        const auto targetOf=[&](unsigned index){return word(word(word(word(stockRows+index*0x38+0x28))+24));};
        move.entry=word(entry);move.victim=targetOf(4);move.sync=targetOf(5);
        for(unsigned index=0;index<static_cast<unsigned>(word(16)>>32);++index){
            const Id item=40+24ull*index;
            if(word(item)==move.victim){
                const Id victimDef=word(item+16),track=word(victimDef+0x68);
                Check(track&&!word(victimDef+0x70),"authored victim action has one performer track");
                move.clips[1]=word(track+0x20);break;
            }
        }
        g::Message signedPhase{};signedPhase.id={grab,press};signedPhase.received=100;signedPhase.step=g::Step::Phase;
        Check(g::VictimSampleGate(signedPhase,move,100),"helper intro alone cannot replay the victim");
        signedPhase.draws[1].clip=move.clips[1];signedPhase.draws[1].phase=0;
        Check(move.clips[1]&&!g::VictimSampleGate(signedPhase,move,110)&&g::VictimSampleGate(signedPhase,move,251),
            "fresh authored victim alone admits playback and stale phases cannot restart it");
        auto partial=signedPhase;partial.sequence=1;partial.hostDecision=true;partial.family=family;
        partial.draws[0].clip=move.intro;partial.draws[0].phase=0;
        partial.draws[2].clip=move.clips[2];partial.draws[2].phase=0;
        Check(g::SampleWorlds(7,partial.draws,[](unsigned role,g::Pose&){return role==1;})==2&&
            partial.RoleMask()==2&&!g::VictimSampleGate(partial,move,110)&&
            (bankEntry||g::Valid(partial,true)),"saved-player sample survives missing helper and grabber poses");
        const auto code=word(word(stockRows+4*0x38+0x28)+0x18);
        Check(code&&code+80<=bank.size()&&!word(word(stockRows+5*0x38+0x28)+0x18),"only row 4 has the actor override");
        vm::Script program(bank,static_cast<unsigned>(code));
        vm::Context evaluation{program,program,program,0};vm::current=&evaluation;
        std::array<Id,0x1150/8> action{};
        std::array<Id,0xb8/8> def{};
        std::array<Id,6*0x38/8> rows{};
        const Id victimName=move.victim;
        std::array<Id,4> selectedTarget{0,0,1,at(victimName)};
        std::array<Id,4> parameters{at(selectedTarget),0,0,program.Id()};
        std::array<Id,2> list{6,at(rows)};
        def[0]=move.entry;def[1]=g::Symbol("buddy-melee-struggle-saves");def[0xb0/8]=at(list);
        f::Store(at(action)+0x94,generation);action[0xe90/8]=at(def);
        f::Store(at(action)+0x1108,cast.actor[0].handle);f::Store(at(action)+0x1118,cast.actor[2].handle);
        const auto row=at(rows)+4*0x38;
        f::Store(row+0x10,std::uint8_t{109});f::Store(row+0x28,at(parameters));
        vm::Args args{};args[10]=at(action);args[11]=row;
        const auto scope=standalone::enemies::scopeVersion.load();
        auto owner=std::make_shared<const g::NativeSync>(g::NativeSync{scope,GetTickCount64()+30000,
            {grab,press},cast,family,!localVictim,generation,move.entry,{g::Symbol("fixture-struggle"),87}});
        const auto evaluate=[&](){
            Id out{};Check(prompt::SaveEvent(&out,program.Id(),12,args.data())==&out&&GetLastError()==711,"stock return buffer and last error");
            return out;
        };
        g::nativeSync.store({});
        const auto original=evaluate();
        Check(original==g::Symbol("player")&&original==observedPerformer,"stock selects the recorded physical performer");
        g::nativeSync.store(owner);g::victimSync.store(owner);
        Check(evaluate()==cast.actor[1].id,"victim successor resolves the grabbed actor");
        // Reproduce the order on PC2: the sampled intro disappears while the
        // native save fact is still set. Stock can relocate it before removal.
        const auto savedCallbacks=prompt::saveCallbacks;
        const auto savedCount=prompt::saveCount;
        auto cursor=prompt::BeforeSave();cursor.accepted=at(action);
        const auto holds=[&](const g::Attempt& attempt,Id currentScope){
            return prompt::CommittedIntroActive(cursor,attempt,cast,family,localVictim,currentScope,GetTickCount64());
        };
        prompt::SaveCallback set{};
        set.setter=true;set.action=at(action);set.generation=generation;set.move=move.entry;
        set.helper=cast.actor[0].id;set.infected=cast.actor[2].id;set.ended=1;
        prompt::saveCallbacks[prompt::saveCount++%prompt::saveCallbacks.size()]=set;
        Check(holds(owner->id,scope),
            "lost controller sample retains this native intro and its victim");
        auto other=owner->id;++other.press;
        Check(!holds(other,scope)&&
              !holds(owner->id,scope+1),
            "another press or room cannot retain the intro");
        auto replaced=set;++replaced.generation;
        prompt::saveCallbacks[(prompt::saveCount-1)%prompt::saveCallbacks.size()]=replaced;
        Check(!holds(owner->id,scope),"recycled intro generation releases");
        prompt::saveCallbacks[(prompt::saveCount-1)%prompt::saveCallbacks.size()]=set;
        auto removed=set;removed.setter=false;removed.action+=0x9570;removed.removed=set.helper;
        prompt::saveCallbacks[prompt::saveCount++%prompt::saveCallbacks.size()]=removed;
        Check(!holds(owner->id,scope),"stock removal closes the relocated intro");
        prompt::saveCallbacks=savedCallbacks;prompt::saveCount=savedCount;
        std::array<Id,16> target{move.victim,def[1]};
        std::array<Id,5> victimTrack{};victimTrack[4]=move.clips[1];
        target[0x68/8]=at(victimTrack);
        struct Descriptor {Id def;std::array<g::mem::Handle,4> roles;};
        Descriptor descriptor{at(target),{cast.actor[0].handle,cast.actor[2].handle}};
        Check(!g::VictimCommitMatches(*owner,at(action),row,&descriptor,scope),"helper cannot own the victim track");
        namespace successors=g::successors;
        static unsigned constructorCalls{};
        const auto previousStock=std::exchange(standalone::victim_roots::stock,+[](void*)->std::uintptr_t{
            ++constructorCalls;return 0;
        });
        Check(successors::activeRequest.Prepare(),"victim request fiber context");
        const auto source=g::AuthoredVictim(*owner,at(action),row);
        Check(source.move==move.victim&&source.program==program.Id(),"signed event captures authored victim move and selector");
        Check(successors::victimDispatch.Prepare(),"saved lookup fiber context");
        const auto previousLookup=std::exchange(successors::stockLookup,+[](Id lookupResult,Id)->Id{
            SetLastError(821);return lookupResult;
        });
        const auto serial=successors::records.Stock(scope,at(action),generation,grab.Stock(family).entry,
            cast.actor[0].id,cast.actor[2].id);
        Check(serial!=0,"active saved lookup journal");
        successors::VictimDispatch dispatch{owner,at(action),row,source,{serial,0}};
        static Id deadBody{};
        const auto oldDead=std::exchange(standalone::coop_revive_health::stockDead,+[](Id body){return body==deadBody;});
        const auto checkLabel=[&](const char* label){
            bool matched=false;
            successors::records.Edit(serial,[&](const successors::Intro& intro){
                matched=intro.rows[0].actorLookup&&std::string_view(intro.rows[0].actorLookup)==label&&!intro.rows[1].actorLookup;
            });
            Check(matched,"only the saved row records its lookup decision");
        };
        auto lookupCases=[&]{
            const auto lookup=[&](Id actor,Id name){
                const auto result=successors::ResolveSavedPlayer(actor,name);
                Check(GetLastError()==821,"preserve lookup last error");
                return result;
            };
            const auto helperBody=cast.body[0],victimBody=cast.body[1],name=cast.actor[1].id;
            Check(lookup(helperBody,name)==helperBody,"unwitnessed lookup stays stock");
            Check(lookup(helperBody,evaluate())==victimBody&&lookup(helperBody,name)==helperBody,
                  "only the exact authored lookup can resolve a helper alias once");
            checkLabel("helper alias resolved to saved player");
            for(auto body:{helperBody,victimBody}){
                deadBody=body;
                Check(lookup(helperBody,evaluate())==helperBody,"dead player cannot authorize alias correction");
                checkLabel("saved player or helper dead or unreadable");
            }
            deadBody=0;
            Check(lookup(victimBody,evaluate())==victimBody,"stock victim remains unchanged");
            checkLabel("stock victim");
            Check(!lookup(0,evaluate())&&
                  lookup(cast.body[2],evaluate())==cast.body[2],"correct, absent and unrelated actors stay stock");
            evaluate();
            Check(lookup(helperBody,cast.actor[0].id)==helperBody,"unrelated name stays stock");
            evaluate();
            g::victimSync.store(std::make_shared<const g::NativeSync>(*owner));
            Check(lookup(helperBody,name)==helperBody,"replacement receipt cannot inherit lookup");
            g::victimSync.store(owner);
            evaluate();
            f::Store(at(action)+0x94,generation+1);
            Check(lookup(helperBody,name)==helperBody,"recycled intro blocks helper correction");
            f::Store(at(action)+0x94,generation);
            evaluate();
            f::Store(at(action)+0x1118,cast.actor[1].handle);
            Check(lookup(helperBody,name)==helperBody,"replaced grabber blocks helper correction");
            f::Store(at(action)+0x1118,cast.actor[2].handle);
            args[11]=row+0x38;
            Check(lookup(helperBody,evaluate())==helperBody,"paired sibling cannot authorize lookup");
            args[11]=row;
        };
        successors::victimDispatch.Within(&dispatch,[](void* raw){(*static_cast<decltype(lookupCases)*>(raw))();},&lookupCases);
        successors::stockLookup=previousLookup;
        successors::SelectionEvent request{{},nullptr,owner,at(action),row,source};
        const auto commit=[&]{
            const auto before=constructorCalls;
            successors::activeRequest.Within(&request,[](void* args){standalone::victim_roots::NaturalPhase(args);},&descriptor);
            return constructorCalls-before;
        };
        g::nativeSync.store({}); // Handback, before stock removes the intro.
        auto sixth=owner->id;sixth.press=owner->id.press+2;
        Check(evaluate()==cast.actor[1].id&&!g::EndVictimIntro(scope,set.move,generation+1,set.helper,set.infected,set.helper)&&
              !g::EndVictimIntro(scope,set.move,generation,set.helper,set.infected,set.infected),
              "early release preserves victim until matching stock removal");
        successors::victimRetry.store({});
        const auto conflict=[&](unsigned part,g::mem::Handle actor){
            f::Store(at(action)+0x1108+sizeof(g::mem::Handle)*part,actor);
            Check(evaluate()==original&&!g::AuthoredVictim(*owner,at(action),row).move,
                  "conflicting source cannot resolve the saved-player selector");
            descriptor.roles[0]=cast.actor[1].handle;
            Check(commit()==0,"unchanged correct victim descriptor cannot rescue a conflicting intro");
            descriptor.roles[0]=cast.actor[0].handle;
            Check(commit()==0&&!successors::victimRetry.load(),"conflicting source also refuses helper recovery");
            f::Store(at(action)+0x1108+sizeof(g::mem::Handle)*part,
                     part==0?cast.actor[0].handle:part==1?cast.actor[2].handle:g::mem::Handle{});
        };
        conflict(1,cast.actor[1].handle);conflict(0,cast.actor[2].handle);
        conflict(2,cast.actor[1].handle);conflict(3,cast.actor[0].handle);
        Check(commit()==0&&successors::victimRetry.load(),"wrong performer queues recovery without reaching the stock constructor");
        standalone::victim_roots::Action occupied{};
        occupied.instance=at(action);occupied.generation=generation;occupied.name=move.entry;
        g::OwnerChoice afterRelease;afterRelease.last=owner->id;afterRelease.result=Step::Released;
        bool tried=false;
        Check(afterRelease.Decide(sixth,grab,true,false,[&]{tried=true;return !g::HelperActionRefusal(cast,occupied);})==Step::Ordinary&&
              tried&&g::victimSync.load()==owner&&evaluate()==cast.actor[1].id,
              "press 6 sees stock busy and cannot steal the victim after press 4 releases");
        descriptor.roles[0]=cast.actor[1].handle;
        request.corrected=dispatch.corrected;
        Check(request.corrected,"helper correction captured by the request");
        for(auto body:{cast.body[0],cast.body[1]}){
            deadBody=body;
            Check(!commit(),"death during selection blocks corrected constructor");
        }
        deadBody=0;
        Check(commit()==1,"stock receives the corrected performer once and retains its own verdict");
        request.corrected=false;
        standalone::coop_revive_health::stockDead=oldDead;
        f::Store(at(action)+0x94,generation+1);
        Check(commit()==0,"a recycled action during selection cannot reach the constructor");
        f::Store(at(action)+0x94,generation);
        f::Store(at(action)+0x1108,g::mem::Handle{});
        Check(!g::CurrentVictimCast(*owner,at(action),scope)&&commit()==1,
            "selected victim survives predecessor releasing its helper slot during search");
        descriptor.roles[1]=cast.actor[0].handle;
        Check(commit()==0,"a changed grabber cannot inherit the captured row");
        descriptor.roles[1]=cast.actor[2].handle;
        f::Store(at(action)+0x1108,cast.actor[0].handle);
        Check(successors::victimScript.Prepare(),"saved-player script fiber");
        auto script=successors::VictimScript{cast,localVictim,move.victim,[](const void*){return true;},nullptr};
        script.selected=&descriptor;
        const auto scriptBefore=constructorCalls;
        auto otherDescriptor=descriptor;otherDescriptor.roles[0]=cast.actor[0].handle;
        successors::victimScript.Within(&script,[](void* args){standalone::victim_roots::FromScript(args);},&otherDescriptor);
        Check(!script.consumed&&script.check.gate&&constructorCalls==scriptBefore,
            "a different descriptor for the victim move cannot reach the constructor");
        bool issued=false;
        const auto issue=[&]{return g::IssueSavedPlayerAction(cast.actor[1].id,cast.actor[2].id,move.victim,123,issued,
            []{return true;},[&](const auto& argsForScript){
                Check(argsForScript==std::array<Id,8>{cast.actor[1].id,cast.actor[2].id,move.victim,123,1,0,0,0},
                    "stock victim start uses its own locator, exact grabber and authored fit");
                successors::victimScript.Within(&script,[](void* args){
                    standalone::victim_roots::FromScript(args);
                    standalone::victim_roots::FromScript(args);
                },&descriptor);
            });};
        // Exercise the queued retry decision and FromScript guard. The launch
        // callback bypasses StartVictimSolo (route, locator and live controller checks).
        std::array<Id,0x1150/8> struggleBody{};
        f::Store(at(struggleBody)+0x1108,cast.actor[2].handle);
        f::Store(at(struggleBody)+0x1118,cast.actor[1].handle);
        g::Action originalHold{};originalHold.instance=at(struggleBody);
        originalHold.name=owner->struggle.move;originalHold.generation=owner->struggle.generation;
        const auto recover=[&](g::Action current,bool invoke,Id delay=1){
            const auto pending=successors::victimRetry.load();
            Check(bool(pending),"production constructor queued the retry");
            unsigned calls{};
            bool sampledAfterTake=false;
            g::RetryVictimSolo([&]{
                sampledAfterTake=!successors::victimRetry.load();
                return pending->requested+delay;
            },[&](const g::Cast& actors){
                Check(actors==cast,"recovery uses the committed cast");return std::optional{current};
            },[&](const auto& receipt,const g::Move& chosen,Id,Id){
                Check(receipt.owner==owner&&receipt.CurrentSource()&&chosen.victim==move.victim&&chosen.clips[1]==move.clips[1],
                      "retry uses the original victim and selected clip");
                ++calls;if(invoke)Check(issue(),"retry issued through the saved-player script");
            });
            Check(sampledAfterTake&&!successors::victimRetry.load(),"retry clock sampled after taking the new request");return calls;
        };
        // Change the source binding after the script selected the correct
        // descriptor. Use the production retry source check at final commitment.
        const auto queued=successors::victimRetry.load();
        Check(queued&&queued->CurrentSource(),"source current before the final call");
        if(!bankEntry){saved_action_tests::Run(*queued,move);++checkedStarts;}
        script.binding=queued.get();
        script.current=[](const void* raw){return static_cast<const successors::VictimRetry*>(raw)->CurrentSource();};
        f::Store(at(action)+0x1118,cast.actor[1].handle);
        successors::victimScript.Within(&script,[](void* args){standalone::victim_roots::FromScript(args);},&descriptor);
        Check(!script.consumed&&script.check.gate&&constructorCalls==scriptBefore&&
              std::string_view(script.check.gate)=="signed victim start expired or controller changed",
              "binding changed between selection and constructor blocks the final stock call");
        f::Store(at(action)+0x1118,cast.actor[2].handle);
        Check(recover(originalHold,true)==1&&!issue()&&script.consumed&&constructorCalls==scriptBefore+1,
            "signed saved-player script constructs once on its actual seat");
        descriptor.roles[0]=cast.actor[0].handle;
        Check(!commit(),"helper queues recovery before source changes");
        f::Store(at(action)+0x1118,cast.actor[1].handle);
        Check(!recover(originalHold,false),"a later source conflict cancels the queued retry");
        f::Store(at(action)+0x1118,cast.actor[2].handle);
        auto replacementHold=originalHold;++replacementHold.generation;
        Check(!commit()&&!recover(replacementHold,false),"replacement struggle generation stays busy");
        replacementHold=originalHold;++replacementHold.name;
        Check(!commit()&&!recover(replacementHold,false),"replacement struggle move stays busy");
        if(!crossedTick){
            const auto entered=GetTickCount64();
            while(GetTickCount64()==entered)Sleep(1);
            Check(!commit()&&successors::victimRetry.load()&&successors::victimRetry.load()->requested>entered,
                  "constructor published after the original frame clock");
            g::RetryVictimSolo([]{return GetTickCount64();},
                [&](const g::Cast&){return std::optional{originalHold};},
                [&](const auto&,const g::Move&,Id,Id){crossedTick=true;});
            Check(crossedTick,"a publication during the frame survives the earlier script clock");
        }
        Check(!commit()&&recover({},false,150)==1,"empty controller permits recovery at the inclusive deadline");
        Check(!commit()&&!recover(originalHold,false,151),"expired retry cannot reach the launch callback");
        const auto removeInDispatch=[&]{
            Check(!commit(),"wrong helper still refused before handback");
            auto receipt=successors::RemovingRow(at(action),set.helper,set.helper);
            Check(receipt&&!successors::RemovingRow(at(action),set.helper,set.infected),"only exact helper removal");
            successors::CloseIntro(scope,set.move,generation,set.helper,set.infected,set.helper,receipt);
            Check(!g::victimSync.load()&&receipt->CurrentSource(),"only the single saved row survives stock removal");
            return receipt;
        };
        const auto retired=removeInDispatch();
        f::Store(at(action)+0x94,generation+1); // stock can now recycle the retired allocation
        Check(recover({},false)==1&&!retired->CurrentSource(),"one retry without touching a retired action");
        f::Store(at(action)+0x94,generation);g::victimSync.store(owner);
        auto breaking=originalHold;breaking.name=g::Symbol("defender-standing-struggle-break-front");
        removeInDispatch();
        Check(!recover(breaking,false),"an intervening break owns its controller");
        g::victimSync.store(owner);removeInDispatch();
        Check(!recover({},false,151),"retired row has the same deadline");
        g::victimSync.store(owner);removeInDispatch();
        g::victimSync.store(std::make_shared<const g::NativeSync>(*owner));
        Check(!recover({},false),"a replacement intro cancels a retired row");
        g::victimSync.store(owner);
        if(!bankEntry){
            const auto handle=cast.actor[2].handle;
            std::array<Id,32> movedBody{};
            f::Store(at(movedBody)+0x94,handle.generation);
            movedBody[0x80/8]=handle.slot;movedBody[0xc0/8]=cast.actor[2].id;
            auto& moves=standalone::rescue_turn::relocations;
            const auto start=moves.count;
            const auto retiredMove=removeInDispatch();
            f::Store(handle.slot+8,at(movedBody));
            auto draws=signedPhase.draws;draws[2].clip=move.clips[2];draws[2].phase=.25f;
            g::turn::Lost(cast,owner->id,scope,localVictim,"phase","fixture retirement",&draws);
            Check(!cast.Bound(localVictim)&&retiredMove->CurrentSource()&&moves.count==start+1,
                  "the same runner keeps the exact retired source");
            const auto& observed=moves.data[start%moves.data.size()];
            Check(observed.sameLife&&observed.key.press==press&&observed.key.localVictim==localVictim&&
                  observed.oldBody==cast.body[2]&&observed.newBody==at(movedBody)&&observed.oldEntity==cast.actor[2].id&&
                  observed.newEntity==observed.oldEntity&&observed.oldGeneration==handle.generation&&
                  observed.newGeneration==handle.generation&&observed.phase==.25f&&observed.lost,
                  "move journal preserves the two addresses, life, phase and loss");
            unsigned reads{},launches{};
            g::RetryVictimSolo([&]{return retiredMove->requested+1;},
                [&](const g::Cast& fresh){Check(fresh.Bound(localVictim)&&fresh.body[2]==at(movedBody),"resolved retry");++reads;return std::optional{g::Action{}};},
                [&](const auto&,const auto&,Id,Id){++launches;});
            Check(reads==1&&launches==1&&moves.count==start+1&&!successors::watchedRow.load()&&
                  !g::nativeSync.load()&&owner->cast==cast,"retry follows one move without republishing");
            f::Store(at(movedBody)+0x94,handle.generation+1);
            g::turn::Lost(cast,owner->id,scope,localVictim,"start","fixture replacement");
            Check(moves.count==start+2&&!moves.data[(start+1)%moves.data.size()].sameLife&&
                  !cast.Bound(localVictim),"slot reuse is not a same-life move");
            f::Store(handle.slot+8,cast.body[2]);
            g::turn::Lost(cast,owner->id,scope,localVictim,"start","unchanged");
            Check(cast.Bound(localVictim)&&moves.count==start+2,"no move record for the original body");
            {
                // Occupied player getter with an out-of-date action cache. Confirm
                // the fixture works, then make any extra controller read observable.
                static Id currentInstance{},getterCalls{};
                auto stale=action;std::array<Id,12> resource{};
                stale[0xe98/8]=at(resource);stale[0xea0/8]=1;resource[0x58/8]=2;
                auto active=occupied;currentInstance=active.instance=at(stale);
                f::Store(at(stale)+0xd18,active.lineage);
                const auto getter=reinterpret_cast<Id>(+[](Id)->Id{++getterCalls;return currentInstance;});
                const auto savedGetter=standalone::melee_getter::testGetter.exchange(getter);
                std::array<Id,0xea0/8> table{};table[standalone::melee_getter::Slot/8]=getter;
                Id savedTable{},instance{};
                Check(g::mem::Read(cast.body[0],savedTable),"fixture player table");
                f::Store(cast.body[0],at(table));
                Check(standalone::victim_roots::ReadCurrentInstance(cast.actor[0],cast.body[0],instance)&&
                      instance==at(stale)&&!standalone::tw_player_dodge_root::CurrentDefinition(active),"occupied stale cache");
                const auto initial=stale;const auto calls=getterCalls;
                standalone::rescue_turn::Row sample{};
                Check(g::turn::ReadPoses(cast,localVictim,sample,&draws,[](const g::Actor&,Id,g::Pose&){return false;})&&
                      sample.roles[2].phase==.25f&&getterCalls==calls&&initial==stale&&resource[0x58/8]==2,
                      "passive poses use supplied phases and leave the occupied controller alone");
                f::Store(cast.body[0],savedTable);standalone::melee_getter::testGetter.store(savedGetter);
                currentInstance=0;
            }
            std::array<Id,5> enemyTrack{};enemyTrack[4]=move.clips[2];
            auto pairDef=def;pairDef[0]=move.sync;
            std::array<Id,5> pairedHelper{};pairedHelper[4]=move.clips[0];
            pairDef[0x68/8]=at(pairedHelper);pairDef[0x70/8]=at(enemyTrack);
            Descriptor paired{at(pairDef),{cast.actor[0].handle,cast.actor[2].handle}};
            // Re-run the one-shot consumer and final FromScript check on the original bodies.
            const auto retryThroughCall=[&](unsigned interruption){
                g::victimSync.store(owner);
                descriptor.roles[0]=cast.actor[0].handle;
                const auto armed=removeInDispatch();
                Descriptor breakAction{at(target),{cast.actor[1].handle,cast.actor[2].handle}};
                standalone::victim_roots::RecordContestBirth(&paired,at(action));
                if(interruption==1)standalone::victim_roots::RecordContestBirth(&breakAction,at(struggleBody));
                if(interruption==5){
                    breakAction.roles[0]={};
                    standalone::victim_roots::RecordContestBirth(&breakAction,at(struggleBody));
                }
                bool incompatible=interruption==2;
                const auto liveRoles=[&](const g::Actor& actor,Id){
                    return std::optional{incompatible&&actor==cast.actor[2]?occupied:g::Action{}};
                };
                const auto ready=[&]{return g::RetryCastCurrent(*armed,cast,{},liveRoles);};
                auto localScript=successors::VictimScript{cast,localVictim,move.victim,
                    [](const void* raw){return (*static_cast<const decltype(ready)*>(raw))();},&ready};
                descriptor.roles[0]=cast.actor[1].handle;localScript.selected=&descriptor;
                const auto baseline=constructorCalls;
                bool called=false;
                g::RetryVictimSolo([&]{return armed->requested+1;},[](const g::Cast&){return std::optional{g::Action{}};},
                    [&](const auto&,const auto& chosen,Id,Id){
                        g::IssueSavedPlayerAction(cast.actor[1].id,cast.actor[2].id,chosen.victim,123,called,ready,
                            [&](const auto&){
                                if(interruption==3)incompatible=true;
                                if(interruption==4)standalone::victim_roots::RecordContestBirth(&breakAction,at(struggleBody));
                                successors::victimScript.Within(&localScript,[](void* selected){
                                    standalone::victim_roots::FromScript(selected);
                                },&descriptor);
                            });
                    });
                Check(constructorCalls==baseline+unsigned(!interruption)&&called==(interruption==0||interruption==3||interruption==4)&&
                      !successors::watchedRow.load(),"only a clean unchanged cast reaches the saved-player constructor");
                descriptor.roles[0]=cast.actor[0].handle;
            };
            for(unsigned interruption=0;interruption<=5;++interruption)retryThroughCall(interruption);
            g::victimSync.store(owner);
        }
        descriptor.roles[0]=cast.actor[1].handle;
        struct CopyApi {
            Id expected{},clip{};mutable unsigned plays{};mutable std::optional<float> phase{};
            std::optional<float> CurrentPhase(Id who,Id which)const{return who==expected&&which==clip?phase:std::nullopt;}
            float Seconds(Id who,Id which)const{return who==expected&&which==clip?1.f:0.f;}
            bool PlayLayer(Id who,Id which,const g::Pose* root,float time,float, bool(*check)())const{
                if(!check()||root||who!=expected||which!=clip)return false;
                ++plays;phase=time;return true;
            }
        } copy{cast.actor[1].id,move.clips[1]};
        Id lastClip{},ownedClip{},adjusted{};
        const auto draw=[&]{return g::SignedCopyVictim(copy,cast.actor[1].id,signedPhase.draws[1],100,lastClip,ownedClip,adjusted,+[]{return true;});};
        Check(draw().has_value()&&draw().has_value()&&copy.plays==1,"copy victim samples its signed TW clip without a second start");
        successors::victimRetry.store({});

        Check(g::EndVictimIntro(scope,set.move,generation,set.helper,set.infected,set.helper)&&
              !g::victimSync.load()&&evaluate()==original&&commit()==0,
              "matching stock removal closes even a yielding selection");
        g::nativeSync.store(owner);g::victimSync.store(owner);
        standalone::victim_roots::stock=previousStock;
        Check(g::VictimCommitMatches(*owner,at(action),row,&descriptor,scope),"stock can commit the expected victim");
        auto relocated=action;args[10]=at(relocated);
        standalone::victim_roots::Action recorded{},movedEntry{};
        recorded.instance=at(action);recorded.generation=generation;recorded.name=move.entry;
        movedEntry=recorded;movedEntry.instance=at(relocated);
        std::array<g::mem::Handle,4> roles{cast.actor[0].handle,cast.actor[2].handle};
        Check(g::SameStartedEntry(recorded,movedEntry,move.entry,roles,cast),"same generated intro survives a controller address move");
        ++movedEntry.generation;
        Check(!g::SameStartedEntry(recorded,movedEntry,move.entry,roles,cast),"replacement controller generation rejected");
        movedEntry.generation=generation;roles[1]=cast.actor[1].handle;
        Check(!g::SameStartedEntry(recorded,movedEntry,move.entry,roles,cast),"relocated controller must still have the original grabber");
        Check(evaluate()==cast.actor[1].id&&g::VictimCommitMatches(*owner,at(relocated),row,&descriptor,scope),"entry relocation preserves its generation and cast");
        args[11]=row+0x38;
        Check(evaluate()==original&&!g::VictimCommitMatches(*owner,at(relocated),args[11],&descriptor,scope),"synchronized sibling keeps its stock resolution");
        args[11]=row;parameters[3]=0;
        Check(evaluate()==original,"another program on the entry keeps its result");parameters[3]=program.Id();
        f::Store(at(relocated)+0x94,generation+1);
        Check(evaluate()==original&&!g::VictimCommitMatches(*owner,at(relocated),row,&descriptor,scope),"replacement entry generation refused");
        f::Store(at(relocated)+0x94,generation);
        f::Store(cast.body[1]+0x94,cast.actor[1].handle.generation+1);
        Check(evaluate()==original&&!g::VictimCommitMatches(*owner,at(relocated),row,&descriptor,scope),"changed victim life refused");
        f::Store(cast.body[1]+0x94,cast.actor[1].handle.generation);
        auto expired=*owner;expired.through=0;g::victimSync.store(std::make_shared<const g::NativeSync>(expired));
        Check(evaluate()==original&&!g::VictimCommitMatches(expired,at(relocated),row,&descriptor,scope),"expired grant refused");
        g::nativeSync.store({});g::victimSync.store({});vm::current=previousVm;
    };
    const auto castFor=[](Id helper,Id victim,Id infected){
        g::Cast cast;cast.body={helper,victim,infected};
        for(unsigned i=0;i<cast.actor.size();++i)cast.actor[i]=standalone::guest_combat::Identify(cast.body[i]);
        return cast;
    };
    for(bool local:{false,true})for(auto variant:{g::Variant::Open,g::Variant::Wall})
        for(auto family:{g::Family::Knife,g::Family::Blade,g::Family::Fists}){
            const auto cast=castFor(local?scene.partner.address:scene.host.address,local?scene.host.address:scene.partner.address,scene.npc.address);
            replay(cast,local,variant,family,13,4,50,scene.host.id);
        }
    Check(checkedStarts==12,"saved action boundary checked for six moves on both seats");
    std::puts("PASS r610 saved action fourth argument restores the first pose on both seats and rejects binding, movement and alignment failures");
    unsigned stockFamilies{};
    const auto definitionCount=static_cast<unsigned>(word(16)>>32);
    for(unsigned i=0;i<definitionCount;++i){
        const Id def=word(40+24ull*i+16);
        if(!def||word(def+8)!=g::Symbol("buddy-melee-struggle-saves"))continue;
        const Id list=word(def+0xb0);
        if(!list||word(list)<6)continue;
        const Id rows=word(list+8);
        if(!rows||bank.at(rows+4*0x38+16)!=109||bank.at(rows+5*0x38+16)!=109)continue;
        ++stockFamilies;
        for(bool local:{false,true}){
            const auto cast=castFor(local?scene.partner.address:scene.host.address,local?scene.host.address:scene.partner.address,scene.npc.address);
            replay(cast,local,g::Variant::Open,g::Family::Fists,19,1,55,scene.host.id,def);
        }
    }
    Check(stockFamilies==20,"covered six infected and fourteen human authored victim events");
    {
        namespace rt=standalone::rescue_turn;
        rt::Watch watch{{1,2,3,4,5,true,false},{11,12,13},{21,22,23},20,100};
        Check(watch.Match(12,22,100)&&watch.Match(11,20,99)&&!watch.Match(12,21,99)&&!watch.Match(12,22,101),
              "turn observation requires the exact role, clip and interval");
        rt::Program program{};program.clip=22;
        const auto asset=[](Id clip){return rt::Track{clip,31};};
        const unsigned cmds[]={0x20003,5,0x60007,9,22,0,3,0,0x2000b,2,0x60008,3,2,4,0,0,0x2000a,4,0x20004,0};
        rt::Inspect(program,cmds,static_cast<unsigned>(std::size(cmds)),asset);
        Check(program.complete&&program.found&&program.all==3&&program.related==1,
              "separate unrelated mirror from flip downstream of the saved track");
        for(bool remote:{false,true}){
            rt::Publish({{1,2,3,4,5,!remote,false},{11,12,13},{21,22,23},20,100,7});
            const auto inspect=[&](std::initializer_list<unsigned> tail){
                rt::Program list{};
                Check(rt::Watching(list,remote,7,90),"watch correct saved seat");
                std::vector<unsigned> words{0x20003,5,0x60007,9,22,0,3,std::bit_cast<unsigned>(15.5f)};
                words.insert(words.end(),tail);words.insert(words.end(),{0x20004,0});
                rt::Inspect(list,words.data(),static_cast<unsigned>(words.size()),asset);
                return list;
            };
            const auto joint=inspect({0xa000c,3,0,0,0,0,0,0,0,0,0x2000a,3});
            const auto unrelated=inspect({0x40022,2,45,0,0x40021,3,45,0,0x2000a,3});
            const auto restored=inspect({0x40022,3,45,0,0x2000d,3,0x40021,1,45,0,0x2000a,1});
            Check(joint.complete&&!joint.related&&unrelated.complete&&!unrelated.related&&
                  restored.complete&&restored.related==1,"slot replacement clears ancestry and same-list restore transfers it");
            Check(!inspect({0x40021,3,77,0,0x2000a,3}).complete&&!inspect({0x200ff,3}).complete,
                  "unresolved snapshots and unknown writers remain incomplete");
            std::ostringstream units;rt::Write(units,restored);
            Check(units.str().find("\"frameIndex\":15.5,\"frameCount\":31")!=std::string::npos,
                  "resolved local frame count accompanies fractional frame index");
        }
        rt::Publish({});
        standalone::finisher_lookup::Row lookup{};
        lookup.generation=8;lookup.lookup={0,1};
        native_join::BoundAssetSample banks{};
        banks.generation=7;banks.attempt=2;banks.assets.partnerBanks.meleeReady=3;
        lookup.Banks(banks,2);
        Check(!lookup.bound,"a recycled partner cannot supply finisher readiness");
        banks.generation=8;lookup.Banks(banks,3);
        Check(!lookup.bound,"a prior room cannot supply finisher readiness");
        lookup.Banks(banks,2);
        std::ostringstream observed;
        standalone::finisher_lookup::Write(observed,lookup);
        Check(observed.str().find("\"drawable\":[0,1]")!=std::string::npos&&
              observed.str().find("\"ready\":3")!=std::string::npos,"drawable refusal is independent of loaded bank count");
        rt::Ring<rt::Row,2> ring;
        rt::Row row{};row.edge="fixture";row.key=watch.key;
        row.roles[1].rendered=g::Pose{};row.roles[1].rendered->rotation[1]=std::numeric_limits<float>::quiet_NaN();
        for(unsigned i=0;i<3;++i){row.key.frame=i;ring.Add(row);}
        std::ostringstream out;ring.Json(out);
        const auto text=out.str();
        Check(text.find("\"overwritten\":1")!=std::string::npos&&text.find("nan")==std::string::npos&&
              text.find("\"render\":0")==std::string::npos,"turn observations are bounded and invalid samples are null");
    }
    std::puts("PASS r585 saved-player lookup corrects only a verified helper alias on both seats before stock selection");
    std::puts("PASS r566 round 3 runner move invalidates original binding and retry, logs life and loss on both seat assignments");
    std::puts("PASS r566 round 3 passive pose reader skips occupied stale controller on both seat assignments");
    std::puts("PASS r566 saved row survives exact removal once and yields to conflicting actions on both seat assignments");
    std::puts("PASS r566 rescue turn trace filters roles and expires with bounded finite evidence");
    std::puts("PASS victim retry reads its clock after take, enforces 150 ms and rejects a changed final binding");
    std::puts("PASS all 20 authored rescue victim actions preserve both seat assignments through selection and native commit");
    wchar_t path[MAX_PATH]{};
    if(GetEnvironmentVariableW(L"NR_RESCUE_VICTIM_PRESSES",path,MAX_PATH)){
        std::ifstream in{std::filesystem::path(path)};Check(in.good(),"archived victim successor presses");
        unsigned local{},generation{},helperGen{},victimGen{},enemyGen{},count{};
        Id token{},press{},entry{},helper{},victim{},enemy{},observed{};
        while(in>>local>>token>>press>>entry>>generation>>helper>>helperGen>>victim>>victimGen>>enemy>>enemyGen>>observed){
            unsigned index{};
            while(index<g::Moves.size()&&g::Moves[index].entry!=entry)++index;
            Check(index<g::Moves.size()&&local<=1,"recorded rescue family and seat");
            f::Body h(helper,helperGen),v(victim,victimGen),e(enemy,enemyGen);
            const auto seats=g::mem::game+0x41227b0;
            f::Store(seats,local?v.Seat():h.Seat());f::Store(seats+16,local?h.Seat():v.Seat());
            replay(castFor(h.address,v.address,e.address),local!=0,static_cast<g::Variant>(index%2),
                static_cast<g::Family>(index/2),token,press,generation,observed);
            f::Store(seats,scene.host.Seat());f::Store(seats+16,scene.partner.Seat());++count;
        }
        Check(count&&in.eof(),"complete archive successor press cohort");
        std::cout<<"PASS replayed stock victim selector and signed cast for "<<count<<" recorded rescue press(es)\n";
    }
    vm::current=previousVm;g::nativeSync.store(previousOwner);g::victimSync.store(previousVictim);prompt::stockRemoval=stock;
    std::puts("PASS stock rescue victim successor selects the grabbed player in all six families on both seats");
}
inline void Retail(){
    wchar_t file[MAX_PATH]{},module[MAX_PATH]{};
    if(!GetEnvironmentVariableW(L"NR_R225_RETAIL",file,MAX_PATH)||!GetEnvironmentVariableW(L"NR_RESCUE_STOCK",module,MAX_PATH))return;
    HANDLE imageFile=CreateFileW(file,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    Check(imageFile!=INVALID_HANDLE_VALUE,"archived rescue retail image");
    HANDLE mapping=CreateFileMappingW(imageFile,nullptr,PAGE_READONLY|SEC_IMAGE,0,0,nullptr);Check(mapping!=nullptr,"rescue image mapping");
    auto view=MapViewOfFile(mapping,FILE_MAP_READ,0,0,0);Check(view!=nullptr,"rescue image view");auto base=reinterpret_cast<Id>(view);
    Check(standalone::pin_match::Matches(base,standalone::retail::rescue_capture::RescueVmDispatch),"rescue observation dispatch ABI on archived retail");
    for(const auto& pin:standalone::retail::grappleInputPins)Check(standalone::pin_match::Matches(base,pin),pin.name);
    const auto target=[&](Id call){int disp{};std::uint8_t op{};Check(g::mem::Read(base+call,op)&&op==0xe8&&g::mem::Read(base+call+1,disp),"stock direct call");return call+5+disp;};
    namespace event=standalone::retail::rescue_save_event;
    Check(standalone::pin_match::Matches(base,event::VictimLookup)&&target(event::LookupCall)==event::LookupActor&&
          standalone::pin_match::Matches(base,event::Arguments)&&target(event::Call)==event::Interpreter,
          "stock save setter uses the authored event dispatch call");
    Check(target(0xece12c)==0xece150&&target(0xece261)==0x1d9d2e0&&target(0xece2c8)==0xec1ef0&&target(0xe3ff18)==0x1355de0&&target(0xe3f7e5)==0xe84e50,"retail input, definition and predicate call targets");
    UnmapViewOfFile(view);CloseHandle(mapping);CloseHandle(imageFile);
    std::ifstream input(std::filesystem::path(module),std::ios::binary);Check(input.good(),"archived stock rescue module");
    std::vector<char> bytes{std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>()};
    const auto word=[&](Id offset){Id v{};Check(offset<=bytes.size()&&bytes.size()-offset>=8,"stock module offset");std::memcpy(&v,bytes.data()+offset,8);return v;};
    const auto& offsets=RetailOffsets;
    static_assert(std::size(offsets)==g::Moves.size());
    for(unsigned i=0;i<std::size(offsets);++i){
        const auto& m=g::Moves[i];const auto& o=offsets[i];auto clip=[&](unsigned row,unsigned field){return word(word(row+field)+0x20);};
        Check(word(o[0])==m.entry&&word(o[1])==m.sync&&word(o[2])==m.victim&&word(o[0]+8)==g::Symbol("buddy-melee-struggle-saves"),"stock open/wall modules and stages");
        const auto list=word(o[0]+0x80);Check(static_cast<unsigned>(word(list))==1&&word(word(list+8))==o[3],"one actual stock entry condition");
        Check(clip(o[0],0x68)==m.intro&&!word(o[0]+0x70)&&clip(o[1],0x68)==m.clips[0]&&clip(o[1],0x70)==m.clips[2]&&
            clip(o[2],0x68)==m.clips[1]&&!word(o[2]+0x70),"separate helper, victim and infected animation roles");
        const auto events=word(o[0]+0xb0);
        const auto count=static_cast<unsigned>(word(events));
        const auto rows=word(events+8);
        Check(rows&&count>=6&&count<=256,"rescue entry event table");
        unsigned transitions{};
        for(unsigned index=0;index<count;++index){
            const auto row=rows+0x38ull*index;
            if((word(row+0x10)&0xff)!=109)continue;
            Check(index==4||index==5,"unexpected rescue successor row");
            const auto parameters=word(row+0x28);
            const auto selection=word(parameters);
            Check(parameters&&selection&&word(selection+0x10)==1,"one authored successor per rescue event");
            const auto names=word(selection+0x18);
            Check(names&&word(names)==(index==4?m.victim:m.sync),"entry event selects the corresponding stock successor");
            ++transitions;
        }
        Check(transitions==2,"stock rescue requires both successor events");
    }
    std::puts("PASS all six stock rescue entries request the victim action and the helper-infected pair");
    std::cout<<"PASS r302 all eighteen retail rescue definitions bind the six entry predicates and three authored roles\n";
    std::cout<<"PASS r283 archived retail mapped melee, required fit predicates and six open and wall rescue definitions\n";
}
inline void RescueOwnerEvent(){
    namespace pg=standalone::partner_grab_prompt;
    namespace re=standalone::rescue_event;
    g::Message offer{};offer.sequence=7;offer.received=100;offer.step=g::Step::Offer;
    offer.id.grab={{11,12,13,1},77,g::Variant::Open,false};
    offer.decision=g::ClipDecision{g::AllFamilies};offer.ownerEvent=true;
    re::OwnerOffer proof{8,7,218,g::OfferIdentity(offer.id.grab)};
    Check(g::Valid(offer,false)&&g::OwnerOfferMatches(proof,offer,130),"fresh signed physical victim query");
    nr_enemy::Link host{};host.host=true;nr_enemy::Link guest{};
    g::Message decoded{};auto bytes=g::Encode(guest,offer,0);
    Check(g::Decode(bytes,host,decoded)&&decoded.ownerEvent,"signed offer preserves native event result");
    offer.ownerEvent=false;
    Check(!g::OwnerOfferMatches(proof,offer,130),"legacy or withdrawn event carries no proof");
    offer.ownerEvent=true;++offer.sequence;
    Check(g::OwnerOfferMatches(proof,offer,130)&&!g::OwnerOfferMatches(proof,offer,400),"refreshed event, expired event");
    ++offer.id.grab.token;
    Check(!g::OwnerOfferMatches(proof,offer,130),"other action generations cannot authorize a fit");
    re::Sample sample{};sample.asked=sample.bound=sample.partnerVictim=true;sample.queries=1;
    sample.filter=0;sample.event=218;sample.mask=1;sample.lookup=11;sample.partner=sample.character=22;
    sample.physical=33;sample.actorId=sample.victim=44;sample.actorGeneration=sample.generation=55;
    Check(sample.MissingPartnerAction(218)&&!sample.MissingPartnerAction(215),"exact missing replica scan");
    sample.action=66;Check(!sample.MissingPartnerAction(218),"stock action keeps its own scan");
    sample.action.reset();sample.actorGeneration=56;
    Check(!sample.MissingPartnerAction(218),"replaced victim cannot consume the owner's event");

    std::array<pg::SaveCallback,16> rows{};
    const pg::SaveCursor cursor{0,11,0,true};
    rows[0]={10,11,11,22,0,33,44,55,true};
    Check(pg::EntryCallbackActive(cursor,rows,1,0,22,33,44),"stock setter keeps exact intro active");
    Check(!pg::EntryCallbackActive(cursor,rows,1,1,22,33,44)&&
          !pg::EntryCallbackActive(cursor,rows,17,0,22,33,44),"lost or overwritten callbacks cannot extend ownership");
    rows[1]=rows[0];rows[1].setter=false;
    Check(!pg::EntryCallbackActive(cursor,rows,2,0,22,33,44),"native removal closes the callback lease");
    Check(!pg::FinishedSave(cursor,rows,1,0,22,33,44)&&!pg::FinishedSave(cursor,rows,2,0,22,33,44),
        "an accepted start or unrelated removal earns no rescue");
    rows[1].removed=33;
    Check(pg::FinishedSave(cursor,rows,2,0,22,33,44)&&!pg::FinishedSave(cursor,rows,2,1,22,33,44)&&
        !pg::FinishedSave(cursor,rows,2,0,22,33,45),"completed rescue requires the same cast and all callbacks");
    rows[1].ended=0;Check(!pg::FinishedSave(cursor,rows,2,0,22,33,44),"an unfinished removal earns no rescue");
    wchar_t file[32768]{};
    if(GetEnvironmentVariableW(L"NR_R479_ENTRY_LIFETIMES",file,32768)){
        std::ifstream input{std::filesystem::path(file)};unsigned press{},n{};
        Id action{},move{},helper{},infected{},began{},ended{},removed{},release{},removedInstance{};unsigned gen{};
        while(input>>press>>action>>move>>helper>>infected>>gen>>began>>ended>>removed>>release>>removedInstance){
            Check(press==++n&&ended<removed&&ended<release,"archive setter precedes removal and release");
            rows={};rows[0]={began,ended,action,move,0,helper,infected,gen,true};rows[1]=rows[0];
            rows[1].began=removed;rows[1].action=removedInstance;rows[1].setter=false;
            const pg::SaveCursor recorded{0,action,0,true};
            Check(pg::EntryCallbackActive(recorded,rows,removed<=release?2:1,0,move,helper,infected)==(press<3),
                  "recorded release decision compared with the stock callback journal");
            Check(!pg::EntryCallbackActive(recorded,rows,2,0,move,helper,infected),"relocated removal closes the original entry");
        }
        Check(input.eof()&&n==3,"all three native entry lifetimes replayed");
    }
    std::puts("PASS signed stock struggle results and native rescue removal lifetimes");
}
inline void HoldAndSelection(){
    // PC1's repeated standing-hold publications 211..239 all identify owner episode 211.
    constexpr Id episode=211,holdMove=0x5338de5a78a316a6ULL;
    g::Grab observed{{0x74b9395b6091f8aaULL,0x74d7b067d7ce65bcULL,0x74d7b067d7ce65bcULL,1},0,g::Variant::Open,true};
    std::array<g::Actor,3> actors{{{{100,168071},10},{{200,163183},20},{{300,217796},observed.target.host}}};
    standalone::victim_roots::Action a{400,holdMove,{},101};
    g::HoldLifetime hold;
    const auto offered=hold.Bind(observed,actors,a,episode,true);
    ++a.lineage.step;
    Check(!hold.Bind(observed,actors,a,0,true)&&hold.grab==offered,"a missing signed source cannot authorize a stale native pose");
    Check(hold.Bind(observed,actors,a,episode,true)==offered,"re-observing the signed hold recovers the original token");
    ++a.generation;a.instance=416;
    Check(hold.Bind(observed,actors,a,episode,true)==offered,"signed standing loop retains the offer across a native replacement");
    g::OwnerChoice owner;g::Attempt request{offered,21};unsigned starts{};
    const auto start=[&]{++starts;return true;};
    Check(owner.Decide(request,hold.grab,true,false,start)==Step::Started&&
        owner.Decide(request,hold.grab,true,false,start)==Step::Started&&starts==1,"one fresh press during the continued hold");
    owner.Release();hold.End();
    Check(owner.Decide({offered,24},hold.grab,true,false,start)==Step::Ordinary&&starts==1,"the press after the signed exit stays ordinary");
    auto next=hold.Bind(observed,actors,a,episode+1,true);Check(next!=offered,"a new grab on the same runner receives a new offer");
    Check(hold.Bind(observed,actors,a,episode+2,true)!=next,"a different signed episode fences a reused allocation");
    next=hold.grab;++actors[0].handle.generation;
    Check(hold.Bind(observed,actors,a,episode+2,true)!=next,"a replaced helper generation cannot inherit a tap");
    hold.End();next=hold.Bind(observed,actors,a,0,true);++a.generation;
    Check(hold.Bind(observed,actors,a,0,true)!=next,"an untracked new allocation cannot inherit an unsigned wall or open hold");

    hold.End();a.lineage={71,1,99};next=hold.Bind(observed,actors,a,0,true);
    ++a.lineage.step;++a.instance;++a.generation;
    Check(hold.Bind(observed,actors,a,0,true)==next,"a continuously shared native successor retains its hold");
    hold.sharedLastFrame=false;++a.lineage.step;++a.instance;++a.generation;
    Check(hold.Bind(observed,actors,a,0,true)!=next,"a sampling gap requires new proof of the native hold");
    for(auto variant:{g::Variant::Open,g::Variant::Wall}){
        observed.variant=variant;
        for(auto family:{g::Family::Knife,g::Family::Blade,g::Family::Fists}){
            const auto& available=observed.Stock(family);
            unsigned accepted{};
            auto selected=g::SelectStock(true,[&](g::Family candidate){
                const auto& move=observed.Stock(candidate);
                auto missing=g::MissingClip(move,[&](unsigned role,Id clip){
                    return clip==available.clips[role]||(role==0&&clip==available.intro);
                });
                if(missing)return g::Trial::Next;
                ++accepted;return g::Trial::Started;
            });
            Check(selected==family&&accepted==1,"stock intro and each role's own clip select one compatible family");
        }
    }
    unsigned attempts{};
    Check(!g::SelectStock(false,[&](g::Family f){++attempts;Check(f==g::Family::Knife,"legacy family");return g::Trial::Next;})&&
        attempts==1,"older peer retains the original stock rescue");
    attempts=0;
    Check(!g::SelectStock(true,[&](g::Family){++attempts;return g::Trial::Refused;})&&attempts==1,
        "a definitive refusal after entering a constructor cannot try a second one");
    g::Pose helper{{-398.376f,14.9515f,-163.606f,1.f},{0,-.119083f,0,.992884f}};
    g::Pose enemy{{-398.727f,14.9515f,-162.924f,1.f},{0,.990043f,0,.140765f}};
    Check(g::MeasureReach(helper,enemy)==g::Reach::Contact,"PC1 press 14 faces the displayed runner within one metre");
}
inline void HostPress(){
    // The same helper and the same guest-sampled axis isolate the placement term at press 3.
    const g::Pose holdoutHelper{{-129.296f,-21.7134f,639.191f,1},{0,-.568223f,0,.822874f}};
    g::Pose grabber{{-129.969f,-21.7226f,639.248f,1},{0,-.287641f,0,.957738f}};
    Check(g::StockPressReach(holdoutHelper,grabber)==g::Reach::Contact,"recorded guest approach clears facing");
    grabber.position={-129.766f,-21.7156f,638.800f,1};
    Check(g::StockPressReach(holdoutHelper,grabber)==g::Reach::Behind&&g::ApproachProjection(holdoutHelper,grabber)<0,
          "host position alone crosses the facing boundary with the guest axis held fixed");
    std::puts("PASS r387 rescue replay distinguishes facing from distance at the signed press");
    // PC1 button-edge helper pose and the same LAN decision-frame infected pose.
    const g::Pose helper1{{1108.27f,-9.75f,179.938f,1},{0,.314738f,0,.949179f}};
    const g::Pose enemy1{{1108.02209f,-9.67683411f,181.189941f,1},{0,.575695753f,0,.817664087f}};
    const g::Pose helper4{{1107.77f,-9.71189f,180.378f,1},{0,-.512689f,0,.858574f}};
    const g::Pose enemy4{{1108.15808f,-9.69395256f,181.04422f,1},{0,.519809067f,0,.854282498f}};
    Check(g::StockPressReach(helper1,enemy1)==g::Reach::Behind&&
          g::StockPressReach(helper4,enemy4)==g::Reach::Contact,
          "recorded press 1 fails stock approach and press 4 reaches the stock defender-facing test");
    const g::Grab grab{{18,35,71,2},6,g::Variant::Open,true};
    nr_enemy::Link host{11,22,3,4,1000,true,true,true},guest=host;guest.host=false;
    g::Pose pose{},infectedPose{};
    infectedPose.position[2]=2.59f;Check(g::RescuePressNear(pose,infectedPose),"press within the latency allowance");
    infectedPose.position[2]=2.61f;Check(!g::RescuePressNear(pose,infectedPose),"ordinary press outside reservation");
    g::Message m{};m.id={grab,19};m.sequence=5;m.step=Step::Request;
    m.decision=g::ClipDecision{g::AllFamilies};m.hostDecision=true;
    m.hostHold=g::RescuePress{{31,42},1000,pose};
    for(unsigned delay:{30u,120u,53u,97u}){
        g::Message received{};
        Check(g::Decode(g::Encode(guest,m,delay),host,received)&&received.hostHold&&
              received.hostHold->hold==m.hostHold->hold&&received.hostHold->tick==1000&&
              received.hostHold->helper.rotation==pose.rotation&&received.age==delay,"reported pose and original press survive jitter");
    }
    g::Channel channel;
    channel.Publish(1,1000,m.id,Step::Request,{},false,g::Family::Knife,m.decision,{},m.hostHold);
    const g::Pose hostEnemy{{-308.934f,16.4356f,-450.35f,1},{0,.996114f,0,.0880698f}};
    auto first=*m.hostHold;
    first.helper.position={-309.166f,16.4041f,-448.694f,1};
    auto later=first;
    later.tick=1100;
    later.helper.position={-309.364f,16.4118f,-449.213f,1};
    Check(g::StockPressReach(first.helper,hostEnemy)==g::Reach::Distant&&
          g::StockPressReach(later.helper,hostEnemy)==g::Reach::Contact,"archived first and second taps against one host placement");
    auto wrong=later;
    ++wrong.hold.generation;
    const g::Attempt edge{grab,20};
    Check(!channel.RefreshPress(2,m.id,edge,later)&&!channel.RefreshPress(1,m.id,edge,wrong)&&
          channel.RefreshPress(1,m.id,edge,later)&&!channel.RefreshPress(1,m.id,edge,first),"refresh requires same hold and newer press time");
    g::Message received{};
    Check(g::Decode(g::Encode(guest,channel.Published(1,1),30),host,received)&&received.id==m.id&&
          received.hostHold&&received.hostHold->helper.position==later.helper.position,"one pending attempt carries the new signed pose");
    g::OwnerChoice once;unsigned commits=0;
    for(auto id:{m.id,received.id})Check(once.Decide(id,grab,true,false,[&]{++commits;return true;})==Step::Started,"one rescue decision");
    Check(commits==1,"a refreshed pose cannot duplicate a stock commit");
    std::puts("PASS same-hold rescue tap refreshes the signed pose and preserves one host commit");
    auto reverse=m;reverse.id.grab.victimHost=false;
    reverse.step=Step::Started;reverse.hostHold.reset();reverse.decision.reset();
    Check(g::Valid(reverse,true)&&!g::Valid(reverse,false),"only host starts the reverse rescue");
    reverse.step=Step::Released;
    Check(g::Valid(reverse,true)&&!g::Valid(reverse,false),"only host releases the reverse rescue");
    infectedPose.position={0,0,1,1};
    Check(g::StockPressReach(pose,infectedPose)==g::Reach::Contact,"reported approach and facing in stock range");
    infectedPose.rotation={0,1,0,0};
    Check(g::StockPressReach(pose,infectedPose)==g::Reach::Behind,"wrong approach fails against the signed helper");
    g::HelperChoice h;
    Check(h.Reserve(grab,19,1000,true),"consume first press");
    h.Button(false);
    Check(!h.Reserve(grab,20,1030,true),"follow-up press shares the pending decision");
    Check(h.Reply(m.id,Step::Ordinary)&&!h.TakeOrdinary()&&!h.deferred,"host refusal drops the original command");
    h.Button(false);
    Check(h.Reserve(grab,20,1200,true)&&h.Reply({grab,20},Step::Released)&&!h.TakeOrdinary(),"early END drops the command");
    std::puts("PASS r375 host rescue press pose, jitter, repeat and no swing on refusal");
}
inline void SuccessorRecords(){
    namespace trace=g::successors;
    trace::Records records;
    const auto& m=g::Moves.front();
    g::Attempt id{};id.press=19;id.grab.token=7;id.grab.victimHost=true;
    const std::array<Id,3> cast{10,20,30};
    const auto serial=records.Stock(3,81,12,m.entry,10,30);
    Check(serial&&serial==records.Stock(3,82,12,m.entry,10,30),"entry relocation retains both successor rows");
    records.Edit(serial,[&](trace::Intro& i){i.press=id.press;i.grab=id.grab.token;i.cast=cast;});
    records.Update({serial,0},[](trace::Row& r){++r.visits;r.gate="stock eligibility returned false";});
    records.Update({serial,1},[&](trace::Row& r){
        r.dispatches=r.requests=r.commits=1;r.returned=r.accepted=r.handlerReturned=true;
        r.allocation={93,m.sync,15,{10,30},{100,300}};
    });
    records.Measured(3,id,m,0,{93,m.sync,14},{21,10,m.clips[0],.2f},false);
    records.Measured(3,id,m,0,{93,m.sync,15},{23,10,m.clips[0],.4f},false);
    records.Measured(3,id,m,0,{93,m.sync,15},{29,10,m.clips[0],.9f},false);
    records.End(serial,30);
    const auto guest=records.Presentation(3,id,m,cast);
    Check(guest!=serial&&guest==records.Presentation(3,id,m,cast),"signed presentation is a distinct, idempotent record");
    records.Measured(3,id,m,1,{},{31,20,m.clips[1],.1f},true);
    auto json=records.Json();
    for(const auto* evidence:{"stock eligibility returned false","\"stockReturn\":true","\"id\":93",
        "[10,100],[30,300]","\"ms\":23","\"ms\":31","signed presentation on this seat"})
        Check(json.find(evidence)!=std::string::npos,"successor record serializes individual outcomes");
    Check(json.find("\"ms\":21")==std::string::npos&&json.find("\"ms\":29")==std::string::npos,
        "first sample is specific to the returned action generation");
    const auto failed=records.Stock(3,83,16,m.entry);
    records.Update({failed,0},[](trace::Row& r){r.dispatches=r.requests=1;r.returned=true;});
    records.End(failed,40);json=records.Json();
    Check(json.find("stock request declined")!=std::string::npos&&json.find("intro removed before row evaluation")!=std::string::npos,
        "dispatched failure and unvisited sibling stay distinguishable");
    std::cout<<"PASS r479 rescue successor status record and first measured samples\n";
}
inline void Run(){
    SuccessorRecords();
    HostPress();
    RescueOwnerEvent();
    PhysicalHelperLayer();Capability();SaveSpeech();
    HoldAndSelection();
    for(bool host:{false,true})for(auto v:{g::Variant::Open,g::Variant::Wall})for(auto f:{g::Family::Blade,g::Family::Fists})Exchange(host,v,f);
    std::cout<<"PASS r302 signed hold continuity, displayed reach, stale release and negotiated stock families on both seats\n";
    for(bool host:{false,true})for(auto v:{g::Variant::Open,g::Variant::Wall})Exchange(host,v);
    g::Pose h{},e{};e.position[2]=1.59f;Check(g::MeasureReach(h,e)==g::Reach::Contact,"helper faces enemy within reach");
    e.position[2]=1.61f;Check(g::MeasureReach(h,e)==g::Reach::Approach,"enemy outside stock contact range");
    e.position[2]=-1;Check(g::MeasureReach(h,e)==g::Reach::Behind,"infected behind helper");
    std::cout<<"PASS r283 both helper seats, signed three-role phases, held input, retry, stale grab, interruption and single outcome\n";
    {
        standalone::enemy_stun::ButtonEdge edge;
        Check(!edge.Rise(1,12,true)&&!edge.Rise(1,12,false)&&edge.Rise(1,12,true)&&!edge.Rise(1,12,true),
              "physical melee press is distinct from a held input and a presenter callback");
        Check(!edge.Rise(2,12,true)&&!edge.Rise(2,14,true),"room and physical actor changes require a new edge");
    }
    {
        static constexpr char source[]="t2r/src/game/scriptx/melee/buddy-standing/imports/buddy-standing-macros.dcx";
        const auto stock=g::stockDebugFailure;
        g::stockDebugFailure=+[](Id* out,Id,const Id*,void*)->Id*{*out=713;return out;};
        g::Selection selection{};selection.fiber=GetCurrentFiber();selection.insidePredicate=true;
        Check(g::selecting.Prepare(),"rescue selection fiber storage");
        g::WithSelection(selection,[&]{
            Id value{},args[]{0,0,1350};
            Check(g::FitFailure(&value,3,args,nullptr)==&value&&value==713&&!selection.failedLine&&selection.unverifiedLine==1350,
                  "unverified VM source cannot name a stock fit condition");
            args[1]=reinterpret_cast<Id>(source);args[2]=1379;
            g::FitFailure(&value,3,args,nullptr);
            Check(selection.failedLine==1379&&std::string_view(g::FitCondition(1379))=="line of motion","exact retail macro and line name the rejected condition");
        });
        g::stockDebugFailure=stock;
    }
    f::NativeBoundary(&Physical);
    std::puts("PASS r320 physical rescue retry preserves registered performers and stunned-target input edges");
    std::cout<<"PASS r283 physical melee queue replay by value and exact stock predicate, cast and clip at commit\n";
    Retail();
}
}
