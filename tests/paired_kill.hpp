// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/paired_kill_cache.hpp"
#include "paired_kill_poll.hpp"
namespace paired_kill_tests {
using namespace standalone::paired_kill;
struct FakeCache {
    std::array<unsigned char,4096*4> data{};
    unsigned refresh{};
    template<class T> void Set(U at,const T& value){std::memcpy(data.data()+at,&value,sizeof value);}
    template<class T> bool Read(U at,T& value){
        if(at==0xede220){++refresh;return false;}
        if(at>data.size()-sizeof value)return false;
        std::memcpy(&value,data.data()+at,sizeof value);return true;
    }
};
inline void Review(){
    FakeCache cache;
    auto read=[&](U at,auto& v){return cache.Read(at,v);};
    Controller c{};c.instance=100;c.owner=102;c.generation=7;
    cache.Set(100+0x94,7u);cache.Set(100+0xe90,U{5000});cache.Set(100+0xe98,U{6000});
    cache.Set(100+0xea0,U{7000});cache.Set(100+0xeb0,8u);cache.Set(5000,U{99});
    const auto sample=[&]()->std::optional<Controller>{
        auto value=c;if(!Resident(value,read))return {};return value;
    };
    Check(!Stable(sample),"expired cache stays unknown");
    cache.Set(6000+0x58,8u);
    Check(Stable(sample)->name==99,"resident solo controller");
    unsigned calls{};
    Check(!Stable([&]{if(++calls==2)cache.Set(100+0x94,9u);return sample();}),"allocation replaced during read");
    Check(!Stable(sample),"stale cleanup controller");
    c.instance=c.generation=0;
    Check(Stable(sample)&&!Stable(sample)->instance,"verified empty controller");
    cache.Set(100+0x610,U{5000});cache.Set(5000,U{71});cache.Set(5000+0x70,4);
    unsigned reads{};
    Check(!Primary(100,71,[&](U at,auto& v){
        if(at==100+0x610&&++reads==2)cache.Set(at,U{6000});
        return read(at,v);
    }),"primary changed around mode read");
    cache.Set(100+0x1b8,U{600});cache.Set(600+0x20,1u);cache.Set(600+0x28,U{700});
    cache.Set(700+0x14,std::uint8_t{1});cache.Set(700+8,U{1000});cache.Set(1008,2u);
    cache.Set(1000+0x640,1u);cache.Set(1000+0x638,U{3000});cache.Set(3000,U{3100});
    cache.Set(3100,U{3200});cache.Set(3100+0x12,std::uint16_t{1});cache.Set(3200,U{3300});
    cache.Set(3300+0x108,U{77});cache.Set(4000+0x18,U{77});cache.Set(4000+0x38,U{4200});
    cache.Set(4200+0x22,std::uint16_t{61});cache.Set(4200+0x1c,30.f);
    bool resident=true;
    auto clock=[&]{return CursorAt(100,77,read,[&](Cursor& cursor,bool& absolute){
        absolute=true;cursor.phase=60;cursor.sampler=22;cursor.art=4000;return resident;
    });};
    const auto final=Stable(clock);
    Check(final&&final->phase==1&&final->seconds==2,"same resident tail reaches one");
    resident=false;Check(!Stable(clock)&&cache.refresh==0,"no refresh on missing tail clock");
    std::puts("PASS r533 B1 expired cache, solo, cleanup, passive sampler and refresh calls = 0");
    Pair pair{};pair.interval=1;pair.room.scope=7;pair.move=81;pair.action=9;pair.stage=11;
    auto& a=pair.attacker;a.id=1;a.generation=3;a.slot=12;a.body=91;a.pool=92;a.owner=9;
    a.controller=10;a.instance=15;a.allocation=16;a.track=3;a.sampler=42;a.phase=.8f;
    auto& v=pair.victim;v=a;v.body=101;v.id=2;v.slot=32;v.pool=102;
    auto other=pair;++other.attacker.instance;Check(!pair.Same(other),"signed controller replacement");
    other=pair;++other.attacker.allocation;Check(!pair.Same(other),"signed allocation replacement");
    other=pair;other.attacker.phase=.1f;Check(Restart(a,other.attacker),"same action playback rewound");
    other=pair;++other.attacker.pool;Check(!pair.Same(other),"primary changed in active pair");
    {
        ModeHistory modes;
        Check(!modes.Observe(92,2)&&modes.Observe(92,4)&&!modes.Back(),"A protected");
        Check(!modes.Observe(93,4),"replacement during active sampling");
        const bool restored=modes.Observe(93,2)&&modes.Back();
        Check(!restored,"no borrowed active restore");
        modes.Observe(93,4);modes.Observe(0,-1);
        Check(!modes.Observe(93,2),"no restore across unreadable pool");
    }
    ModeHistory good;good.Observe(92,2);good.Observe(92,4);
    Check(good.Observe(92,2)&&good.Back(),"uninterrupted recovery");
    std::puts("PASS r533 B2 B3 signed controller changes, active and tail pool replacement, gap and same-pool recovery");
    Check(!FreshOwner(44,0,true)&&!FreshOwner(44,43,true)&&FreshOwner(44,44,true),"missed owner update");
    Ring<8> q;Row start{};start.kind=Kind::Start;start.pair=pair;q.Put(start);
    Row row{};row.pair.room.scope=7;row.kind=Kind::Die;row.subject=v.body;
    static Pair live;live=pair;++live.victim.generation;
    auto verifyNow=[](const Pair& p){return p.Same(live);};
    q.Put(row,Match::Actor,verifyNow);row.kind=Kind::Zero;row.subject=v.pool;
    q.Put(row,Match::Pool,verifyNow);
    live=pair;++live.victim.pool;row.kind=Kind::Readback;q.Put(row,Match::Pool,verifyNow,&v);
    live=pair;auto prior=v;++prior.generation;q.Put(row,Match::Pool,verifyNow,&prior);
    Batch b;q.Take(b);
    Check(b.rows.size()==5,"unassigned requests retained");
    for(unsigned i=1;i<b.rows.size();++i)Check(!b.rows[i].pair.move,"unverified recycled address");
    pair.playing=pair.copy=true;pair.visual=31;
    const auto missing=Stable([]{return std::optional<Controller>{};});
    Check(!missing&&a.instance==15&&!HandedBack(pair,7,9,11,0)&&!HandedBack(pair,7,9,11,30)&&
          HandedBack(pair,7,9,11,31),"transient gap preserves controller until witnessed handback");
    Check(!Outcome(0)&&!Outcome(3)&&Outcome(4)==4&&Outcome(5)==5,"unknown, escape and terminal");
    std::puts("PASS r533 S1 S2 S3 owner freshness, recycled seats, unassigned readback, handback and unknown result");
    unsigned audit{},create{};
    auto guard=[&]{++audit;return false;};auto failure=[&]{++create;return false;};
    Check(ObserveEntry([]{return false;},guard,failure)==Observer::Unsupported&&!audit&&!create,"unsupported entry");
    Check(ObserveEntry([]{return true;},guard,failure)==Observer::Conflict&&audit==1&&!create,"audit conflict");
    Check(ObserveEntry([]{return true;},[]{return true;},failure)==Observer::CreationFailed&&create==1,"trampoline failure");
    std::puts("PASS r533 S4 unsupported entry, fatal audit conflict and ordinary trampoline failure");
}


inline void Run(){
    Review();
    poll::Run();
    Ring<6> q;
    Row start{};start.kind=Kind::Start;start.frame=10;start.us=100;
    auto& p=start.pair;p.room={7,11,12,1,2,true};p.interval=1;p.action=33;p.stage=34;p.move=400;
    p.attacker={30,31,32,33,34,35,36,.5f,2.f,100,4};
    p.victim={10,11,12,13,14,15,16,.75f,3.f,1,0};
    p.attacker.owner=3;p.victim.owner=4;
    p.sampleFrame=10;p.sampleUs=100;
    Check(q.Put(start)==1,"paired start");
    auto copy=start;copy.pair.copy=true;copy.pair.interval=2;copy.pair.action=55;copy.pair.victim.body=111;copy.pair.victim.pool=113;
    copy.pair.attacker.body=131;copy.pair.victim.id=110;
    Check(q.Put(copy)==2,"second concurrent seat");
    {
        Ring<3> tiny;
        tiny.Put(start);tiny.Put(copy);
        Row kill{};kill.kind=Kind::Kill;kill.us=105;kill.pair.room.scope=7;
        tiny.Put(kill,Match::Physical);
        auto dropped=start;dropped.kind=Kind::Sample;dropped.pair.sampleUs=106;
        dropped.pair.attacker.phase=.5f;
        Check(!tiny.Put(dropped),"poll dropped by full ring");
        Batch batch;tiny.Take(batch);
        Check(batch.full==1&&batch.rows[2].pairSeq==2,"request precedes gap");
        kill.us=107;tiny.Put(kill,Match::Physical);
        copy.kind=Kind::Sample;tiny.Put(copy);copy.kind=Kind::Start;
        batch.Clear();tiny.Take(batch);
        Check(batch.rows[0].serial==4&&batch.rows[0].pairSeq==4&&batch.rows[0].pair.sampleUs==106&&
              batch.rows[1].pairSeq==2,"cached lost poll leaves hole only on affected pair");
        static Ring<3>* competing{};
        competing=&tiny;
        tiny.Put(kill,Match::Physical,[](const Pair& pair){
            Row poll{};poll.kind=Kind::Sample;poll.pair=pair;
            return !competing->Put(poll);
        });
        tiny.Put(kill,Match::Physical);batch.Clear();tiny.Take(batch);
        Check(batch.busy==1&&batch.rows.size()==2&&batch.rows[1].pairSeq==batch.rows[0].pairSeq+2,
              "contended poll leaves hole during request verification");
        competing=nullptr;
        std::puts("PASS r533 B7 full and busy losses advance pair sequence independently of journal and other seat");
    }
    Row edge{};edge.pair.room.scope=7;edge.us=105;edge.frame=11;edge.kind=Kind::KillQuiet;
    q.Put(edge,Match::Physical);edge.kind=Kind::DieQuiet;edge.subject=111;q.Put(edge,Match::Actor);
    edge.kind=Kind::Zero;edge.subject=13;edge.caller=987;
    edge.request=q.Put(edge,Match::Pool);edge.kind=Kind::Readback;q.Put(edge,Match::Pool);
    Check(!q.Put(edge)&&q.Pending(),"fixed capacity");
    Batch b;q.Take(b);
    Check(b.rows.size()==6&&b.full==1&&!q.Pending()&&b.rows[2].pair.action==33&&b.rows[3].pair.action==55&&
          b.rows[4].pair.action==33&&b.rows[5].request==5&&b.rows[4].caller==987,"request identity and bounds");
    Check(b.rows[2].pair.attacker.Remaining()==1000&&b.rows[2].pair.victim.Remaining()==750&&
          Role{}.Remaining()<0,"independent end clocks");
    for(unsigned i=0;i<6;++i)Check(b.rows[i].serial==i+1,"in-frame order");
    std::ostringstream text;b.Write(text);
    Check(text.str().find("kill-player-no-anim")<text.str().find("die-no-anim")&&
          text.str().find("\"victimSeat\":\"guest\"")!=std::string::npos,"serialized sequence and seat");
    std::puts("PASS r533 independent track clocks, both seats, ordered kill and primary readback");
    edge.kind=Kind::Draw;edge.value=99;edge.extra=10;edge.subject=11;
    Check(!q.Put(edge,Match::Body),"reject recycled draw");
    edge.value=12;Check(q.Put(edge,Match::Body)==7,"current draw");
    q.Take(b);Check(b.rows.size()==6&&q.Pending(),"retain failed sink");
    b.Clear();q.Take(b);Check(b.rows.size()==1&&b.rows.front().serial==7,"bounded wrap");
    b.Clear();edge.kind=Kind::Fact;edge.subject=10;edge.pair.room.scope=9;q.Put(edge,Match::Entity);
    edge.pair.room.scope=7;edge.us=400000;q.Put(edge,Match::Entity);
    start.kind=Kind::Exit;q.Put(start);edge.us=110;q.Put(edge,Match::Entity);
    q.Take(b);Check(!b.rows[0].pair.action&&!b.rows[1].pair.action&&!b.rows[3].pair.action,"scope age exit");
    b.Clear();start.kind=Kind::Start;p.action=0;p.victim.instance=222;q.Put(start);
    auto next=p;next.victim.instance=333;
    Check(!next.Same(p),"unsigned instance reuse");
    start.kind=Kind::VisualEnd;q.Put(start);q.Put(edge,Match::Entity);q.Take(b);
    Check(!b.rows.back().pair.victim.id,"visual handback invalidates unsigned pair");
    auto sink=std::make_unique<standalone::enemy_motion::Journal>();
    start.kind=Kind::Start;journal.Put(start);
    std::string encoded;
    sink->Drain([&](const std::string& line){encoded=line;return false;});
    Check(encoded.find("\"pairedKills\":{")!=std::string::npos,"trace-only flush");
    edge.kind=Kind::Kill;journal.Put(edge,Match::Physical);
    unsigned attempts{};
    sink->Drain([&](const std::string& line){++attempts;return line==encoded;});
    sink->Drain([&](const std::string& line){++attempts;Check(line.find("kill-player")!=std::string::npos,"next batch");return true;});
    Check(attempts==2&&!journal.Pending(),"failed sink retries before new rows");
    std::puts("PASS r533 unsigned handback, controller reuse and stored mode readback");
    std::puts("PASS r533 bounded ring, retry, generation, scope and stale attribution");
}
}
