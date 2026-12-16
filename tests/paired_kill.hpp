// SPDX-License-Identifier: GPL-3.0-only
#pragma once
namespace paired_kill_tests {
using namespace standalone::paired_kill;
inline void Run(){
    ModeHistory modes;
    Check(!modes.Observe(-1)&&modes.Observe(2)&&!modes.Observe(2)&&modes.Observe(4)&&
          !modes.Back()&&modes.Observe(2)&&modes.Back(),"mode readback, change and return");
    Ring<6> q;
    Row start{};start.kind=Kind::Start;start.frame=10;start.us=100;
    auto& p=start.pair;p.room={7,11,12,1,2,true};p.action=33;p.stage=34;p.move=400;
    p.attacker={30,31,32,33,34,35,36,.5f,2.f,100,4};
    p.victim={10,11,12,13,14,15,16,.75f,3.f,1,0};
    p.sampleFrame=10;p.sampleUs=100;
    Check(q.Put(start)==1,"paired start");
    auto copy=start;copy.pair.copy=true;copy.pair.action=55;copy.pair.victim.body=111;copy.pair.victim.pool=113;
    copy.pair.attacker.body=131;copy.pair.victim.id=110;
    Check(q.Put(copy)==2,"second concurrent seat");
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
    std::puts("PASS r533 unsigned handback, controller reuse and vulnerability readback");
    std::puts("PASS r533 bounded ring, retry, generation, scope and stale attribution");
}
}
