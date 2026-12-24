#pragma once
#include "../src/human_fire_native.hpp"
#include "host_hits.hpp"
#include "rescue_camera_target.hpp"

namespace human_fire_fixture {
using namespace standalone::human_fire;
using FireStage=standalone::human_fire::Stage;
namespace fixture=r21_enemy_evaluation_fixture;
using fixture::Store;
struct World {
    fixture::Body npc{33,11},p1{ev::PlayerId,7},p2{ev::PartnerId,9};
    std::vector<std::uint8_t> tables;
    Ptr base=reinterpret_cast<Ptr>(tables.data())-0x2b7bbd0;
    std::array<Ptr,100> component{},appraiser{};
    std::array<Ptr,256> first{},second{};
    Ptr perception=reinterpret_cast<Ptr>(component.data()),prefs=reinterpret_cast<Ptr>(appraiser.data());
    Ptr n1=reinterpret_cast<Ptr>(first.data()),n2=reinterpret_cast<Ptr>(second.data());
    Key one{101,1,2,0},two{102,1,3,0};
    static ev::Identity Identity(const fixture::Body& b){return {b.address,reinterpret_cast<Ptr>(b.canonical.data()),b.id,b.gen};}
    ev::Subject who{Identity(npc),Identity(p1),Identity(p2),17,23,p1.Seat().slot,p2.Seat().slot};
    void RecordAt(Ptr n,Key key,mem::Handle actor,Ptr next){
        const auto v=base+0x2bd9a70;
        Store(n,v);Store(n+0x20,next);Store(n+0x760,key);Store(n+0x75c,std::uint8_t{128});
        Store(n+0xd0,std::uint8_t{2});Store(n+0xb0,actor);Store(n+12,3);
        Store(v,base+0x6b9cd0);Store(v+0x10,base+0x6bd8f0);Store(v+0x18,base+0x6bd930);
        Store(v+0x70,base+0x6b6300);Store(v+0x80,base+0x6ba1d0);Store(v+0x2a8,base+0x6b6470);
        Store(v+0x320,base+0x6b80e0);Store(v+0x3a0,base+0x6b66c0);Store(v+0x3a8,base+0x6b6540);
        Store(n+0x598,std::array<Tick,5>{Never,11,13,10,Never});
        Store(n+0x5c8,std::array<Tick,2>{12,17});Store(n+0x620,std::array<Tick,2>{40,30});
    }
    explicit World(std::size_t tableBytes=0x68000):tables(tableBytes){
        Store(npc.address,base+0x2b9c020);Store(base+0x2b9c020+0x1480,base+0x4894d0);
        Store(base+0x2b9c020+0x1490,base+0x489510);
        Store(npc.address+0x3038,perception);Store(perception,base+0x2b7bbd0);
        Store(base+0x2b7bbd0+0x90,base+0x6c4c50);Store(perception+0xc8,two);Store(perception+0x280,n1);
        Store(npc.address+0x3060,prefs);Store(prefs+0x30,p2.id);
        RecordAt(n1,one,p1.Target(),n2);RecordAt(n2,two,p2.Target(),perception+0x260);
        Store(n2+0x598,Tick{19});Store(n2+0x620,Tick{28});Store(n2+0x75d,std::uint8_t{32});
    }
    Decision Sample(FireStage kind=FireStage::Gate)const{
        Decision d{};d.life={41,82,npc.id,73,2,5,3,1,true,81};d.generation=npc.gen;d.at=123;d.frame=42;d.stage=kind;
        d.p1={p1.id,p1.gen};d.p2={p2.id,p2.gen};return d;
    }
};
inline void ContactsAndScope(){
    auto world=std::make_unique<World>();auto& w=*world;auto d=w.Sample();
    const auto c=Snapshot(w.base,w.who,d);
    Check(c.complete&&d.selected==2&&d.contactTarget==2&&d.preference==2&&d.p1.contact==1&&d.p2.contact==1&&
        d.p1.los==1&&!d.p2.los&&d.p2.forceMiss==1&&d.p1.level==3&&d.p1.seen==17&&d.p2.heard==19&&
        std::string_view(d.p1.Last())=="seen"&&std::string_view(d.p2.Last())=="heard","two real-layout contact records and independent sensory clocks");
    const auto choose=[&](Ptr stock,const ev::Subject& current,Ptr operand,bool valid=true){
        return Participant(stock,w.who,current,d,operand,valid&&StillSelected(w.base,current,c));
    };
    auto a=w.p1.address,b=w.p2.address;
    for(auto stage:{FireStage::Motion,FireStage::Gate}){
        d.stage=stage;
        Check(choose(a,w.who,b)==b&&choose(a,w.who,a)==a&&choose(a,w.who,b,false)==a&&
            choose(0,w.who,b)==0&&choose(b,w.who,b)==b&&choose(w.npc.address,w.who,b)==w.npc.address,
            "only a stock host result for a proved P2 operand can change");
        d.selected=1;Check(choose(a,w.who,b)==a,"P1 selection beats P2 preference");d.selected=2;
        auto current=w.who;++current.epoch;Check(choose(a,current,b)==a,"epoch change");
        current=w.who;++current.revision;Check(choose(a,current,b)==a,"peer remap");
        current=w.who;++current.partner.generation;Check(choose(a,current,b)==a,"P2 generation change");
        current=w.who;std::swap(current.hostSeat,current.partnerSeat);Check(choose(a,current,b)==a,"seat change");
    }
    d.stage=FireStage::Poll;Check(choose(a,w.who,b)==a,"a poll is never authority");d.stage=FireStage::Gate;
    Store(w.perception+0xc8,w.one);Check(choose(a,w.who,b)==a,"target changed after entry");
    auto held=w.Sample();Snapshot(w.base,w.who,held);
    Check(held.selected==1&&held.preference==2&&held.target==w.p1.id,"selection and preference stay separate");
    Store(w.perception+0xc8,w.two);Store(w.npc.address+0x3fd0,std::uint16_t{1});Store(w.npc.address+0x4040,w.p1.Target());
    auto script=w.Sample();Snapshot(w.base,w.who,script);
    Check(script.selected==1&&script.contactTarget==2&&choose(a,w.who,b)==a,"scripted actor takes priority over the contact");
    Store(w.npc.address+0x3fd0,std::uint16_t{});Store(w.n2+0x760,w.one);
    Check(choose(a,w.who,b)==a,"key reuse");Store(w.n2+0x760,w.two);
    Aimed(w.who,w.p2.Target(),d);Check(d.finalSeat==2&&d.aimed==ev::PartnerId&&!d.canonical,"alias resolves by body and generation");
    Aimed(w.who,{w.who.host.handle,w.p1.gen,0},d);Check(d.finalSeat==1&&d.canonical==1,"canonical P1");
    Store(b+0x94,w.p2.gen+1);auto stale=w.Sample();
    Aimed(w.who,w.p2.Target(),stale);
    Check(stale.finalSeat==-1&&stale.aimed==0&&choose(a,w.who,b)==a,"stale handle never resolves by name");
    Store(b+0x94,w.p2.gen);Store(w.n2+0x20,w.n1);auto cycle=w.Sample();
    Check(!Snapshot(w.base,w.who,cycle).complete&&cycle.selected==-1&&cycle.p2.contact==-1,"bounded traversal rejects a cycle");
}
inline void Recorder(){
    auto w=std::make_unique<World>();Journal<2> log;
    auto gate=w->Sample();auto emit=w->Sample(FireStage::Emit);emit.serial=0;
    Aimed(w->who,w->p1.Target(),emit);Check(log.Record(emit),"zero serial is a weapon call");
    Check(gate.SameFrame(emit),"same frame and life");
    for(unsigned i=0;i<5;++i){
        auto other=gate;
        if(!i)++other.frame;else if(i==1)++other.generation;else if(i==2)++other.life.guestBoot;
        else if(i==3)++other.life.occurrence;else ++other.p2.generation;
        Check(!gate.SameFrame(other),"reject unrelated observation");
    }
    gate.selected=2;gate.context=1;gate.shield=2;gate.result=4;Check(log.Record(gate),"eligible without weapon");
    gate.context=gate.shield=-2;
    gate.result=7;gate.threshold=0;Check(log.Record(gate),"refusal without attempt");
    gate.result=9;gate.obstruction=1;gate.threshold=-2;Check(log.Record(gate),"early refusal");
    auto attempt=w->Sample(FireStage::Attempt);attempt.result=1;attempt.emissions=0;Check(log.Record(attempt),"success byte alone is insufficient");
    auto search=w->Sample(FireStage::Search);search.p1.Rate(-(std::numeric_limits<float>::max)());search.p2.Rate(17.25f);Check(log.Record(search),"search outcomes");
    search.p1.Rate(std::numeric_limits<float>::quiet_NaN());Check(search.p1.search==Search::Unknown,"nonfinite rating stays unknown");
    gate.life.host=false;Check(!log.Record(gate),"guest refused");gate.life.host=true;gate.frame=0;Check(!log.Record(gate),"unknown frame refused");
    std::ostringstream text;log.Write(text);const auto json=text.str();
    for(auto field:{"\"total\":6","\"evicted\":1","\"missed\":2","\"weaponCalls\":1","\"shot\":0","\"aimedSeat\":1",
                    "\"attemptsWithoutWeapon\":1","\"eligibilityChecks\":3","\"threshold\":0","\"obstructed\":1",
                    "\"search\":\"veto\"","\"rating\":17.25","\"gateCodes\":[0,0,0,0,1,0,0,1,0,1",
                    "\"p2ShieldReads\":1","\"p1Totals\":{\"weaponCalls\":1","\"p2Totals\":{\"weaponCalls\":0,\"gateCodes\":[0,0,0,0,1,0,0,1,0,1"})
        Check(json.find(field)!=std::string::npos,"bounded stage counts, refusal detail and independent final handle");

}
inline void SelectionMatrix(){
    auto w=std::make_unique<World>();const auto& who=w->who;
    const auto host=who.host.body,partner=who.partner.body;
    const Ptr bodies[]{0,host,partner,who.enemy.body};
    const Id names[]{0,who.host.id,who.partner.id,who.enemy.id};
    unsigned cases{},changed{},guards{};
    for(unsigned stage=0;stage<unsigned(FireStage::Count);++stage){
        auto d=w->Sample(FireStage(stage));
        for(auto stock:bodies)for(auto operand:bodies)
        for(int selected=-1;selected<=3;++selected)for(int contact=-1;contact<=3;++contact)
        for(auto name:names)for(bool verified:{false,true}){
            d.selected=selected;d.contactTarget=contact;d.target=name;
            const bool replace=(d.stage==FireStage::Motion||d.stage==FireStage::Gate)&&stock==host&&operand==partner&&
                selected==2&&contact==2&&name==who.partner.id&&verified;
            const auto chosen=Participant(stock,who,who,d,operand,verified);
            Check(chosen==(replace?partner:stock),"only the two verified reads may substitute P2");
            ++cases;changed+=chosen!=stock;
        }
    }
    for(auto stage:{FireStage::Motion,FireStage::Gate}){
        auto d=w->Sample(stage);d.selected=d.contactTarget=2;d.target=who.partner.id;
        const auto refuse=[&](const ev::Subject& entered,const ev::Subject& current){
            Check(Participant(host,entered,current,d,partner,true)==host,"changed fire identity keeps P1");
            ++guards;
        };
        const auto clear=[&](auto& field,auto test){const auto saved=field;field={};test();field=saved;};
        auto now=who;
        const auto changedNow=[&]{refuse(who,now);};
        clear(now.epoch,changedNow);clear(now.revision,changedNow);
        clear(now.hostSeat,changedNow);clear(now.partnerSeat,changedNow);
        for(auto* actor:{&now.host,&now.partner,&now.enemy}){
            clear(actor->body,changedNow);clear(actor->generation,changedNow);clear(actor->id,changedNow);
        }
        const auto badRow=[&]{refuse(who,who);};
        auto& l=d.life;
        clear(l.host,badRow);clear(l.hostBoot,badRow);clear(l.guestBoot,badRow);clear(l.run,badRow);
        clear(l.encounter,badRow);clear(l.book,badRow);clear(l.spawner,badRow);clear(l.hostId,badRow);clear(l.guestId,badRow);
        clear(d.generation,badRow);clear(d.at,badRow);clear(d.frame,badRow);
        clear(d.p1.generation,badRow);clear(d.p2.generation,badRow);clear(d.p1.id,badRow);clear(d.p2.id,badRow);
        const auto badSeats=[&]{refuse(now,now);};
        clear(now.hostSeat,badSeats);clear(now.partnerSeat,badSeats);now.partnerSeat=now.hostSeat;badSeats();
    }
    Check(cases==19200&&changed==2&&guards==64,"complete guard matrix");
    std::cout<<"PASS r812 human fire 19200 selection cases, two replacements and 64 rejected identity changes\n";
}
#include "human_fire_publication.inl"
inline void Run(){
    ContactsAndScope();Recorder();SelectionMatrix();PublicationTests();
    std::cout<<"PASS r812 human fire operand, contact clocks, identity changes, search veto and no-shot decisions\n";
}

// r796 did not store the native frame, player generations or fire gates.
// Replay its actual observations with those fields unknown. No request can
// authorize the participant correction on its own.
inline void Replay(std::istream& in){
    unsigned play{},order{},rows{},shots{},unrelayed{},mismatch{},retry{},held{},switched{};
    char kind{};
    while(in>>kind>>play>>order){
        Check(play==4||play==6,"play4 or play6 input");
        Decision d{};d.p1.id=ev::PlayerId;d.p2.id=ev::PartnerId;
        if(kind=='P'){
            standalone::runner_approach::HumanPoll poll{};auto& s=poll.state;
            unsigned verified{},eligible{};Id after{};int next{};
            in>>poll.subject.hostId>>poll.generation>>poll.at>>s.target>>s.targetId>>s.see1>>s.see2>>poll.d1>>poll.d2
              >>s.move>>verified>>after>>next>>eligible;
            d.life=poll.subject;d.generation=poll.generation;d.at=poll.at;d.Poll(poll);
            if(verified){d.preferred=after;d.preference=d.Seat(after);}
            Check((d.selected==-2||d.selected==d.Seat(d.target))&&d.result==-2&&d.finalSeat==-2&&!d.Valid(),
                  "recorded target preserved without fabricating a gate or shot");
            if(d.selected==1&&d.preference==2){
                ++mismatch;held+=next==1;switched+=next==2;
                Check(Participant(11,{},{},d,0,true)==11,"readback cannot override selected P1");
            }
            if(eligible)++retry;
            if(play==4&&order==396)Check(d.p1.mm==26717&&d.p2.mm==15865&&d.selected==1&&d.preference==2&&next==1,"play4 retained P1");
            if(play==6&&order==668)Check(d.p1.mm==19532&&d.p2.mm==12874&&d.selected==1&&eligible&&next==2,"play6 unaided switch");
            ++rows;
        }else{
            Check(kind=='W',"weapon record");
            unsigned seat{};in>>d.life.hostId>>d.generation>>d.at>>d.serial>>seat;
            d.stage=FireStage::Emit;d.finalSeat=int(seat)+1;
            Check(d.finalSeat==1&&d.result==-2&&d.selected==-1&&!d.SameFrame(d),"gunfire seat zero is P1 and carries no gate");
            ++shots;if(!d.serial)++unrelayed;
        }
        Check(bool(in)&&d.at&&d.generation&&d.life.hostId,"complete retained observation");
    }
    Check(in.eof()&&rows==768&&shots==8&&unrelayed==1&&mismatch==46&&held==31&&switched==15&&retry==1,"archived totals");
    std::cout<<"PASS r812 play4/play6 retained polls "<<rows<<", P1 after P2 readback "<<held<<"/"<<mismatch
             <<", switched "<<switched<<", retry eligible "<<retry<<", P1 weapon calls "<<shots<<", unrelayed "<<unrelayed<<'\n';
}
}
