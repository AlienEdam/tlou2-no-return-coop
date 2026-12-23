#pragma once
#include "../src/infected_matcher_draw.hpp"
#include "../src/lib/enemy/wire.hpp"
#include <stdexcept>
void TestInfectedMatcherDraw(void(*)(std::uintptr_t,unsigned,void*,float(*)(void*,bool),standalone::infected_matcher::Clip));
namespace infected_matcher_tests {
namespace m=standalone::infected_matcher;
inline void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
inline m::Intent Input(){
    m::Intent i{};i.set=17;i.posture=21;i.scale=1;i.desired[2]=1;i.facing[2]=1;i.faceValid=true;
    i.captured=0xfffffff0;i.gait=m::Gait::Travel;return i;
}
}
#include "infected_matcher_link.hpp"
namespace infected_matcher_tests {
inline void Run(const char* evidencePath=nullptr){
    auto h=Input();auto local=h;
    m::ResidentSets known;
    Check(known.Allows(h,local,1),"local native profile");
    local.set=99;Check(!known.Allows(h,local,1),"unresolved set");
    known.Confirm(h,1);
    Check(known.Allows(h,local,1)&&!known.Allows(h,local,2),"resident set is tied to a lifetime");
    ++local.posture;Check(!known.Allows(h,local,1),"incompatible cover or tag context");

    m::History hist;hist.Push({1,100,8,h,2.f});
    Check(hist.At(16,200)&&!hist.At(7,200)&&!hist.At(16,130000),"capture wrap, future and expiry");
    hist.Push({2,200,32,{},2.f});
    Check(!hist.At(32,300)&&hist.At(31,300),"ordinary fallback boundary is time aligned");
    hist.Push({1,300,40,h,2.f});Check(!hist.At(41,350),"late packet cannot undo a fallback");
    m::Draw d{};d.gait=m::Gait::Travel;d.moving=true;
    m::Clip walk{0xc9c7cf8a46fffda6ULL,.25f,m::Gait::Travel};
    Check(m::Classify(walk.sid)==walk.gait&&m::Classify(0x4002634fa408aa22ULL)==m::Gait::Idle,"archived run and idle identifiers");
    Check(!m::Usable(d,walk,walk,true)&&m::Usable(d,walk,{},false),"consecutive held moving clip");
    auto next=walk;next.phase=.3f;Check(m::Usable(d,next,walk,true),"advancing stock motion");
    d.gait=m::Gait::Idle;Check(!m::Usable(d,{1,.3f,m::Gait::Idle},{},false),"moving root with idle clip");
    m::Phases phases;d.gait=m::Gait::Idle;d.moving=false;d.frame=100;
    const m::Clip idle{0x4002634fa408aa22ULL,.25f,m::Gait::Idle};
    Check(phases.Accept(d,idle),"first idle observation");++d.frame;
    Check(!phases.Accept(d,idle)&&!phases.Accept(d,idle),"a second job on a held render still falls back");
    auto breathe=idle;breathe.phase=.27f;Check(phases.Accept(d,breathe),"advancing idle");
    d.gait=m::Gait::LowTravel;Check(!m::Usable(d,next,walk,true),"standing output for low host");
    nr_enemy::Sample s{};s.hostBoot=10;s.joinBoot=20;s.run=1;s.encounter=2;s.spawner=42;s.sequence=8;
    s.look=44;s.pose.rotation={0,0,0,1};s.poseReady=true;s.capturedUs=16;s.sourceId=1;s.targetId=2;s.sourceGeneration=9;s.sourceSkeleton=17;
    nr_enemy::Packet p{nr_enemy::Kind::MatcherMotion,true,10,20,1,1,2,s};p.matcher=h;
    nr_enemy::Packet got{};encounter_join::Digest key{};key[1]=5;nr_enemy::Signer signer(key);
    auto wire=signer.Sign(p);Check(wire.size()==256&&signer.Read(wire,got)&&got.matcher.set==h.set&&got.matcher.gait==h.gait&&
        got.matcher.desired==h.desired&&got.sample.velocity==s.velocity,"authenticated input bound to unchanged root");
    auto selected=h;selected.gait=m::Gait::Selected;selected.selectedClip=walk.sid;selected.selectedPhase=31.f;
    p.matcher=selected;
    Check(signer.Read(signer.Sign(p),got)&&got.matcher==selected,"selected asset and phase survive authenticated transport");
    p.matcher.selectedClip=0;Check(!nr_enemy::Decode(nr_enemy::Encode(p),got),"empty selected asset is rejected");
    p.matcher=selected;p.matcher.selectedPhase=std::numeric_limits<float>::infinity();
    Check(!nr_enemy::Decode(nr_enemy::Encode(p),got),"nonfinite selected phase is rejected");
    p.matcher=h;
    wire.back()^=1;Check(!signer.Read(wire,got),"bad MAC");
    p.matcher.scale=std::numeric_limits<float>::quiet_NaN();Check(!nr_enemy::Decode(nr_enemy::Encode(p),got),"invalid input");
    p.matcher=h;p.sample.attack.episode=1;Check(!nr_enemy::Decode(nr_enemy::Encode(p),got),"signed attack cannot contain ordinary intent");
    p.sample=s;p.kind=nr_enemy::Kind::BoundMotion;
    const auto host=nr_enemy::Encode(p);p.matcher={};
    Check(nr_enemy::Encode(p)==host&&nr_enemy::Decode(host,got)&&!m::Valid(got.matcher),"host payload ignores all matcher fields");
    nr_enemy::Channel channel;channel.LinkState({10,20,1,2,100,true,true,true});
    nr_enemy::Packet interest{nr_enemy::Kind::MatcherInterest,false,10,20,1,1,2};
    Check(channel.Receive(interest,100)&&channel.WantsMatcher(100)&&!channel.Receive(interest,101),"authenticated-link interest serial");
    Check(!channel.WantsSelected(100),"legacy interest requests only the catalogue format");
    interest.kind=nr_enemy::Kind::MatcherStateInterest;++interest.serial;
    Check(channel.Receive(interest,101)&&channel.WantsSelected(101)&&!channel.WantsSelected(100000),"signed selected-track lease expires");
    channel.Reset();Check(!channel.WantsMatcher(102)&&!channel.WantsSelected(102),"room reset clears negotiation");

    namespace native=standalone::enemies::matcher_native;
    {
        static_assert(native::actors.size()==32 && encounter_join::MaxEnemies==128);
        native::Map live{};live.actor=1;
        auto& last=native::actors.back();
        last.Bind(live);last.feed.frame=41;
        native::GuestCover(31,live,42);
        Check(last.Frame(42).cover&&!last.feed.frame,"last guest matcher row keeps cover");
        const auto clock=standalone::ordinary_transition::frameClock.exchange(+[]()->m::Id{return 43;});
        last.feed.frame=42;
        native::GuestProtected(31,live);
        Check(last.protectedFrame==43&&!last.feed.frame,"last guest matcher row keeps protection");
        for(auto& row:native::actors)row.feed.frame=44;
        live.actor=2;
        for(unsigned slot=32;slot<encounter_join::MaxEnemies;++slot){
            native::GuestProtected(slot,live);
            native::GuestCover(slot,live,45);
        }
        standalone::ordinary_transition::frameClock.store(clock);
        for(auto& row:native::actors){
            Check(row.feed.frame==44&&row.body!=live,"out-of-bank guest slot cannot alias a matcher row");
            row.feed={};
        }
        last.Bind({});
        std::cout<<"PASS r570 guest protected and cover draws keep slot 31 and skip slots 32 through 127 including 34\n";
    }
    {
        native::Actor row{};
        native::Current current{};current.endpoint.intent=selected;
        current.firstSequence=4;current.target=h.captured;
        m::Draw draw{};draw.frame=70;draw.epoch=1;draw.sequence=4;draw.captured=h.captured;draw.gait=m::Gait::Selected;
        row.feed=draw;row.feed.reason=m::Reason::Admitted;row.feed.matched=true;
        m::Clip localClip{walk.sid,31.f,m::Gait::Selected};auto wrong=localClip;++wrong.sid;
        Check(!native::Admit(row,current,draw,&wrong),"different selected asset falls back");
        wrong=localClip;wrong.phase+=2.f;
        Check(!native::Admit(row,current,draw,&wrong),"same asset outside the host phase window falls back");
        Check(native::Admit(row,current,draw,&localClip),"same asset inside the host phase window is usable");
        auto& captured=row.Frame(80);captured.built=true;captured.sampled=true;captured.input=h;
        captured.output={selected.selectedClip,selected.selectedPhase,m::Gait::Selected};captured.drawn=h.captured;
        m::Intent outgoing{};
        Check(!native::Select(row,h.captured,outgoing)&&native::Select(row,h.captured,outgoing,true)&&
              outgoing==selected,"a legacy peer never receives a selected-asset request");
        auto& newer=row.Frame(81);newer.built=true;newer.output=captured.output;++newer.output.sid;newer.drawn=h.captured+1;
        Check(!native::Select(row,h.captured+1,outgoing,true),"a changed selected asset breaks the previous capture");
    }
    native::Bytes b{};std::memcpy(b.data()+0x40,&h.set,8);std::memcpy(b.data()+0x1b0,&h.scale,4);
    const auto original=native::ReadInput(b);Check(m::Valid(original),"native input read");
    auto changed=b;const std::uint32_t count=1;const std::uint64_t tag=123;const float weight=.5f;
    std::memcpy(changed.data()+0x1a0,&count,4);std::memcpy(changed.data()+0x110,&tag,8);std::memcpy(changed.data()+0x170,&weight,4);
    Check(native::ReadInput(changed).posture!=original.posture,"weighted native tags carry posture context");
    native::StoreValues(b.data(),h);
    auto expected=native::ReadInput(b);Check(expected.desired==h.desired&&expected.faceValid&&expected.facing==h.facing&&expected.set==h.set,"actual steering offsets");
    native::StoreValues(b.data(),original);Check(native::ReadInput(b).posture==original.posture,"local callbacks and tags preserved");
    wchar_t temp[MAX_PATH]{},ini[MAX_PATH]{};
    Check(GetTempPathW(MAX_PATH,temp)&&GetTempFileNameW(temp,L"mch",0,ini),"temporary offline INI");
    namespace en=standalone::enemies;
    for(const auto value:{L"hybrid",L"host",L"puppet",L"local",L"",static_cast<const wchar_t*>(nullptr)}){
        Check(WritePrivateProfileStringW(L"NoReturnCoop",L"EnemyCopyMotion",value,ini)!=0,"write option");
        en::ReadRootLocatorOption(ini);
        const bool hybrid=!value||!*value||std::wstring_view(value)==L"hybrid";
        const bool other=value&&(std::wstring_view(value)==L"puppet"||std::wstring_view(value)==L"local");
        Check(m::enabled==hybrid&&en::requestHostMotion!=other,"hybrid enables the matcher and retains host roots");
        const auto status=en::MotionStatus();
        Check((status.find("\"infectedMatcherPipeline\":")!=std::string::npos)==hybrid,"both-seat counters require only hybrid mode");
        if(hybrid)Check(status.find("\"enemyCopyMotion\":\"hybrid\"")!=std::string::npos,"observable option");
    }
    Check(WritePrivateProfileStringW(L"NoReturnCoop",L"EnemyCopyMotion",L"host",ini)!=0,"select plain host for journal control");
    en::ReadRootLocatorOption(ini);
    DeleteFileW(ini);
    TestInfectedMatcherDraw(&link::Run);
    std::ostringstream off;
    Check(!m::enabled,"draw fixture restored explicit host mode");
    m::WriteJournal(off);
    Check(off.str().empty(),"explicit host emits no matcher journal");
    m::enabled=true;
    m::Draw observed{};
    observed.scope=989;observed.id=111;observed.frame=450;observed.generation=2;
    observed.reason=m::Reason::Protected;
    m::Record(observed,m::Route::Protected);
    ++observed.frame;observed.reason=m::Reason::NoInput;observed.measured=true;observed.error=1.25f;
    m::Record(observed,m::Route::Host);
    std::ostringstream batch;
    m::WriteJournal(batch);m::enabled=false;
    const auto journal=batch.str();
    if(evidencePath){
        Check(!journal.empty()&&journal.front()==',',"matcher journal fragment");
        std::ofstream evidence(evidencePath);
        evidence<<'{'<<journal.substr(1)<<"}\n";
        evidence.close();Check(evidence.good(),"write both-seat matcher fixture journal");
    }
    Check(journal.find("\"handoff\":\"enter signed\",\"steeringErrorM\":null")!=std::string::npos&&
          journal.find("\"handoff\":\"return to ordinary\",\"steeringErrorM\":1.25")!=std::string::npos,
          "signed handoff and measured error on refused feed");
    Check(journal.find("\"reason\":\"host input unavailable\",\"route\":\"host replay\"")!=std::string::npos&&
          journal.find("\"infectedMatcherJournalDrops\":0")!=std::string::npos,"journal records actual route and loss");
    Check(journal.find("\"side\":\"host\"")!=std::string::npos&&journal.find("\"side\":\"guest\"")!=std::string::npos&&
          journal.find("\"foreground\":\"selected motion track\"")!=std::string::npos&&
          journal.find("\"layerResult\":\"guestTrackExtraLayer\"")!=std::string::npos&&
          journal.find("\"decisionGate\":\"guestRigDifferent\"")!=std::string::npos&&
          journal.find("\"infectedMatcherBuildDrops\":0")!=std::string::npos,"both seats retain the foreground, layer and rig gate per build");
    std::cout<<"PASS selected motion asset, live receiver rig and per-build matcher evidence\n";
    std::cout<<"PASS infected matcher journal handoffs and measured fallback error\n";
    std::cout<<"PASS infected matcher verifies signed input, local stance and same-draw host replay\n";
}
inline void Archive(const char* input,const char* output){
    std::ifstream in(input);std::ofstream out(output);Check(in.good()&&out.good(),"open recorded root tape");
    char event{};unsigned stamp{};m::Id life{},serial{},at{};std::size_t count{};
    std::map<m::Id,m::History> histories;
    while(in>>event>>life){
        auto& history=histories[life];
        if(event=='R'){history={};continue;}
        Check(static_cast<bool>(in>>serial>>at>>stamp),"complete archive event");
        if(event=='S')history.Push({serial,at,stamp,{},0});
        else{
            Check(event=='D'&&!history.At(stamp,at),"legacy draw fabricated a matcher input");
            out<<serial<<" host\n";++count;
        }
    }
    Check(count&&in.eof()&&out.good(),"complete recorded root tape");
}
}
