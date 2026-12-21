// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "combat_observation.hpp"
#include "../src/stunned_runner_prompt.hpp"

namespace stun_watch_tests {
namespace o=standalone::combat_observation;
namespace watch=standalone::stun_observation;
namespace cr=standalone::clicker_reaction;
namespace stun=cr::native_stun;
namespace finder=standalone::stun_finder;
namespace prompt=standalone::stunned_runner_prompt;
namespace lr=standalone::limb_record;
namespace wn=standalone::enemy_wound_native;
namespace art=r262_enemy_wound_native_tests;
using o::Id;
using limb_loss_tests::Put;
using observation_tests::Window;
using Actor=lr::ServiceBatch::Actor;
inline void Proof(std::ostream& file,std::initializer_list<Id> row){
    file.write(reinterpret_cast<const char*>(row.begin()),row.size()*sizeof(Id));
}
inline o::Row Last(o::Lane lane,const char* event){
    o::Row r{};auto& ring=o::rings[lane];
    Check(ring.Copy(ring.total.load(),r)&&std::string_view(r.event)==event,"wrong observer event");
    return r;
}
struct Body {
    limb_loss_tests::Fixture f;
    std::array<Id,4> agent{},data{},clock{};
    std::array<Id,300> controller{},other{};
    Id ctl=Id(controller.data());
    explicit Body(Id id=9001):f(id){
        Put(f.a+0x1bc8,Id(agent.data()));agent[1]=Id(data.data());data[3]=ctl;
        controller[1]=other[1]=f.a;Put(f.a+0xd0,Id(clock.data()));clock[2]=20;
        Set(1,512,1234);
    }
    void Set(unsigned action,unsigned flags,Id deadline){
        Put(ctl+0x70,action);Put(ctl+0x890,flags);Put(ctl+0x738,deadline);Put(ctl+0x758,Id(88));
    }
    Actor Job()const{return {{111,3},f.a,f.who.id,8888,f.who.generation,true};}
    cr::Row Hit(bool host,bool brick,Id serial)const{
        cr::Row r{};
        r.key={{11,12,13,14},{111,3,host?8888:f.who.id,host?f.who.id:8888},serial,!host};
        r.slot=f.who.entry;r.body=f.a;r.host=host;r.local.generation=f.who.generation;
        r.peer.generation=9;r.peer.thrownImpact=brick;r.impactGeneration=brick?9:0;
        r.peer.knee=!brick;r.peer.firstFrame=1;r.peer.symbol=512;r.peer.nativeStun=2;
        r.peer.window={512,1000};r.settled=true;r.settledBullet=!brick;
        return r;
    }
};
inline unsigned calls{};
inline Id expectedController{};
inline bool __fastcall Request(Id ctl,float seconds,unsigned flags){
    ++calls;Check(ctl==expectedController&&seconds==.5f&&GetLastError()==156,"request arguments and last error");
    SetLastError(761);return flags==512;
}
inline void Sample(std::ostream& file,bool on,bool host,bool brick,Id serial){
    Body b(9001+serial);auto r=b.Hit(host,brick,serial);
    const auto now=GetTickCount64();r.at=r.peerAt=now;
    auto p=r.playback;
    std::array<Actor,1> actors{b.Job()};
    unsigned offered{};
    auto sample=[&](Id delta,Id frame){
        watch::AfterPass(33,actors,now+delta,[&]{return frame;},lr::Deciding());
    };
    {
        Window window;
        if(brick)cr::ApplyNativeStun(r,p,now,0,[]{return cr::ControlRead{cr::Control::Free};},
            [&](cr::NativeWindow w){++offered;Check(w.milliseconds==1000&&w.flags==512,"brick request");});
        Check(offered==unsigned(brick),"physical request count");
        p.nativeController=b.ctl;p.nativeRequested=true;p.nativeDeadline=1234;p.nativeFlags=512;
        p.stunReceipt.tick=now;p.stunReceipt.requested={512,1000};p.stunReceipt.Observe(now,true);p.began=now;
        lr::ServiceBatch outer;outer.Begin();
        watch::Receiver(r,p,33,b.f.a,now,b.ctl,1);
        const auto before=o::rings[o::Stun].total.load();
        sample(0,1);
        Check(o::rings[o::Stun].total==before,"no sample inside service decision");
        expectedController=b.ctl;auto request=std::exchange(stun::originalRequest,&Request);
        const auto count=calls;
        for(unsigned flags:{512u,1024u}){
            SetLastError(156);const bool accepted=stun::ObserveRequest(b.ctl,.5f,flags);
            const auto error=GetLastError();
            Check(accepted==(flags==512)&&error==761,"request return and last error");
            Proof(file,{offered,accepted,error,flags,p.nativeRequested,Id(p.nativeDeadline),p.nativeFlags});
        }
        Check(calls==count+2,"one stock call per request");
        stun::originalRequest=request;
        window.End(file);
    }
    const auto token=watch::Match(b.ctl,now);
    Check(bool(token)==on&&!watch::Match(b.ctl+8,now)&&!watch::Match(b.ctl,now+501),"exact controller and interval");
    sample(0,1);
    if(on){
        const auto row=Last(o::Stun,"after update");
        Check(row.values[0]==token&&row.values[3]&&row.values[5]&&row.values[11]&&!row.values[15],"first verified active sample");
    }
    const auto count=o::rings[o::Stun].total.load();
    sample(1,1);++actors[0].generation;sample(6,2);--actors[0].generation;
    ++actors[0].peerId;sample(7,2);--actors[0].peerId;
    Check(o::rings[o::Stun].total==count,"duplicate, changed generation and peer excluded");
    r.playback=p;p.stunReceipt.Observe(now+16,false);
    b.Set(1,0,0);
    {Window window;watch::Receiver(r,p,33,b.f.a,now+16,b.ctl,0);window.End(file);}
    sample(16,2);
    if(on){
        const auto row=Last(o::Stun,"after update");
        Check(row.values[0]==token&&row.values[13]&&row.values[14]&&row.values[15]&&row.values[16]==1234&&
              row.values[18]==512&&!row.values[8]&&!row.values[9],"16 ms same-controller deadline and flags clear");
    }
    b.Set(1,512,4321);sample(25,3);b.data[3]=Id(b.other.data());sample(32,4);
    if(on){
        auto row=Last(o::Stun,"after update");
        Check(row.values[3]&&!row.values[5]&&!row.values[13]&&!row.values[15],"controller swap is not a clear");
    }
    b.data[3]=0;sample(42,5);
    if(on)Check(!Last(o::Stun,"after update").values[3],"unreadable chain");
    b.data[3]=b.ctl;b.Set(0,0,0);sample(51,6);
    if(on)Check(!Last(o::Stun,"after update").values[13],"gap breaks comparison");
    const auto end=o::rings[o::Stun].total.load();sample(501,7);
    Check(o::rings[o::Stun].total==end,"watch expires");
    for(Id prior:{1234,2222}){
        stun::ExpiryResult(b.f.a,b.ctl,1234,512,prior,41,stun::EndSource::Knee,r.DeadlineTicket());
        if(on)Check(Last(o::Knee,"mod expiry").values[6]==Id(prior==1234),"successful expiry versus replacement");
    }
    r.key.hostOrigin=host;r.local.thrownImpact=brick;r.sample.controller=b.ctl;r.sample.descriptor=82;
    {Window window;watch::Source(r,33,now+52,2,!brick,r.peer.window);window.End(file);}
    if(on)Check(Last(o::Stun,"owner evaluation").values[3]==Id(brick),"owner evaluation on both PCs");
    Proof(file,{host,brick,offered,p.stunReceipt.firstClearAfterActive-p.stunReceipt.firstActive,p.nativeRequested,Id(p.nativeDeadline)});
}
inline unsigned participantCalls{},scanCalls{},copyCalls{},buttonCalls{};
inline Id __fastcall Participant(Id action,Id actor){
    ++participantCalls;Check(action==31,"participant input");SetLastError(101);return actor?91:0;
}
inline Id __fastcall Event(Id action,unsigned kind,Id a,Id b,unsigned i){
    ++scanCalls;Check(action==31&&kind==7&&a==53&&b==54,"event operands");SetLastError(102);return i?11:0;
}
inline void* __fastcall Copy(void* dst,const void* src){
    ++copyCalls;std::memcpy(dst,src,sizeof(Id));SetLastError(103);return dst;
}
inline bool __fastcall Button(Id pad,Id symbol,bool mode){
    ++buttonCalls;Check(pad==7&&symbol==encounter_start::Sid("melee-grab"),"grab operands");
    SetLastError(104);return mode;
}
inline void Selector(std::ostream& file,bool on){
    Check(finder::passes.Prepare(),"finder scope");
    auto part=std::exchange(finder::findParticipant,&Participant);
    auto scan=std::exchange(finder::scanAction,&Event);
    auto copy=std::exchange(finder::copyWinner,&Copy);
    auto input=std::exchange(prompt::stockInput,&Button);
    std::array<unsigned char,16> edge{};
    const auto put=[&](unsigned index){
        edge[index]=0xe8;
        const int delta=400-int(index)-5;std::memcpy(edge.data()+index+1,&delta,4);
    };
    put(2);Check(prompt::OtherCommand(edge.data(),500,7,900)==502&&
        !prompt::OtherCommand(edge.data(),500,6,900)&&!prompt::OtherCommand(edge.data(),500,7,901),"typed direct call only");
    put(10);Check(!prompt::OtherCommand(edge.data(),500,16,900),"ambiguous command refused");
    Window window;
    for(unsigned i=0;i<4;++i){
        finder::Pass pass{123};pass.valuesOnly=true;
        auto run=[&]{
            const auto participant=finder::Participant(31,i);
            Check(GetLastError()==101&&participant==(i?91:0),"participant return");
            const auto veto=participant?finder::CheckEvent(31,7,53,54,i==1):0;
            if(participant)Check(GetLastError()==102,"scan error");
            Id dst{},src=456;
            if(i==3){
                auto* ptr=finder::CopyResult(&dst,&src);
                Check(GetLastError()==103&&ptr==&dst&&dst==src,"copier return and destination");
                finder::RecordQuery(123,654,32);
            }else finder::RecordEarly(123,3,0);
            const bool result=prompt::ContextualCommand(7,encounter_start::Sid("melee-grab"),i&1);
            const auto error=GetLastError();
            Check(result==bool(i&1)&&error==104,"button result and error");
            Proof(file,{i,participant,veto,dst,result,error,Id(pass.early),Id(pass.lookup),pass.queryHandleGeneration});
        };
        finder::passes.Within(&pass,[](void* p){(*static_cast<decltype(run)*>(p))();},&run);
        Check(!finder::passes.Any()&&!finder::passes.Current(),"finder scope restored");
        const auto& s=pass.selection;
        Check(s.participants==unsigned(on)&&s.scans==unsigned(on&&i)&&s.copies==unsigned(on&&i==3)&&
            bool(s.eventResult)==(on&&i==1)&&s.copied==(on&&i==3),"pass attribution");
        std::ostringstream json;finder::WritePass(json,pass);
        if(on&&i==1)Check(json.str().find("\"cachedVeto\":true")!=std::string::npos,"cached action veto");
        if(on&&!i)Check(json.str().find("\"participantMissing\":true")!=std::string::npos,"missing participant");
        finder::Summary(pass,33,false);
    }
    window.End(file);
    Check(participantCalls==4&&scanCalls==3&&copyCalls==1&&buttonCalls==4,"no duplicated originals");
    finder::findParticipant=part;finder::scanAction=scan;finder::copyWinner=copy;prompt::stockInput=input;
}
inline Id descriptor{};
inline void __fastcall Render(Id,Id actor,std::uint8_t mode,Id,Id,std::uint8_t secondary,Id,std::uint8_t){
    alignas(16) std::array<std::byte,0x50> buffer{};buffer.fill(std::byte{0xcc});
    const auto out=Id(buffer.data());
    Check(wn::ApplyFrom(out,descriptor,actor,mode,0,secondary,0,wn::image+wn::FromNamed)==out,"named output");
    Check(std::all_of(buffer.begin(),buffer.begin()+0x48,[](auto x){return x==std::byte{};}),"suppressed helper output");
    SetLastError(401);
}
inline void Peer(std::ostream& file,bool on){
    art::Art asset{art::Head};const auto fields=art::Pick(asset,0x55a1,0,3,3);
    art::expectedAsset=asset.def();descriptor=asset.descriptor();art::changedIndex=0;art::changedLevel=3;
    auto named=std::exchange(wn::namedOriginal,&Render);
    auto apply=std::exchange(wn::applyOriginal,&art::Draw);
    for(unsigned severity:{3u,1u}){
        art::returnSeverity=static_cast<std::uint8_t>(severity);
        limb_loss_tests::Fixture f;wn::Peer peer{f.a,asset.def(),0,&fields};
        wn::Scope scope(wn::receiving,&peer);
        Window window;wn::NamedHook(fields.effect,f.a,2,0,0,0,0,1);
        const auto error=GetLastError();window.End(file);
        Check(error==401&&peer.matched&&peer.applied==(severity==3)&&!wn::namedCall.Get(),"named result and restoration");
        if(on){
            const auto row=Last(o::Limb,"named exit");
            Check(row.values[1]&&row.values[2]&&!row.values[3]&&row.values[6]&&row.values[7]==severity,"known peer result and negative delivery");
        }
        Proof(file,{error,severity,peer.entered,peer.matched,peer.applied,art::draws});
    }
    wn::namedOriginal=named;wn::applyOriginal=apply;
}
inline void Run(const char* path){
    const bool on=o::enabled.load();
    std::ofstream file(path,std::ios::binary);Id serial=0;
    for(bool host:{false,true})for(bool brick:{false,true})Sample(file,on,host,brick,++serial);
    Selector(file,on);Peer(file,on);
    Check(file.good()&&bool(o::sequence.load())==on,"decision output and recorder switch");
    std::ofstream(std::string(path)+".json")<<o::Json();
    std::puts("PASS r728 round 2 both seats, brick and knee clears, replacement, selector returns, commands and peer results");
}
inline void Benchmark(){
    constexpr unsigned frames=2048;
    std::array<std::unique_ptr<Body>,32> bodies;
    std::array<Actor,32> jobs{};
    unsigned n{};std::array<bool,64> taken{};
    for(Id id=10000;n<32;++id){
        const auto slot=o::Tag(id)%taken.size();
        if(taken[slot])continue;
        taken[slot]=true;bodies[n]=std::make_unique<Body>(id);jobs[n]=bodies[n]->Job();++n;
    }
    for(unsigned active:{0u,1u,4u,32u})for(unsigned pair=0;pair<7;++pair)for(unsigned j=0;j<2;++j){
        const bool record=bool(j^(pair&1));o::enabled=record;
        const auto begin=std::chrono::steady_clock::now();
        const Id origin=1000000ull*(1+active*20+2*pair+j);
        for(Id i=0;i<frames;++i){
            const Id now=origin+16*i;
            if(i%32==0)for(unsigned k=0;k<active;++k){
                const auto& b=*bodies[k];
                watch::Arm(watch::Binding(b.Hit(true,true,i+k+1),33,b.f.a,b.ctl),now,1234,41,42,512,1000);
            }
            watch::AfterPass(33,jobs,now,[&]{return now;},false);
            if(watch::Searching(now))finder::Summary(finder::Pass{123},33,true);
        }
        const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-begin).count();
        std::printf("r2 %u %u %u %u %.3f\n",active,pair,unsigned(record),frames,double(ns)/frames);
    }
    Check(o::rings[o::Stun].total>o::Capacity&&!o::rings[o::Stun].lost&&o::Json().find("overflow")==std::string::npos,"ring limit");
    std::puts("PASS r728 round 2 bounded watches and update costs");
}
}
