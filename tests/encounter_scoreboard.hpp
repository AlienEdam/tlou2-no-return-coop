#pragma once
#include "../src/encounter_score_wire.hpp"
#include "../src/encounter_score_layout.hpp"
#include <stdexcept>

namespace encounter_score_tests {
using namespace standalone::scoreboard;
extern "C" int ScoreAdapterFixture();
inline void Require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
inline void AccuracyExchange(const encounter_join::Signer& sign){
    const Room r{15,24,5,1};
    Packet decoded{},p{Kind::Board,Seat::Host,r,1,{},true,9};
    for(unsigned count=0;count<=10000;++count){
        p.board.accuracy={count,10000-count};
        Require(Decode(sign,Encode(sign,p),decoded)&&decoded.board==p.board&&decoded.boardIndex==9,"NCS2 hundredths");
    }
    p.board.accuracy={UnknownAccuracy,UnknownAccuracy};
    auto w=Encode(sign,p);
    Require(Decode(sign,w,decoded)&&decoded.board==p.board&&Marker(w),"both unknown");
    w[Payload-1]^=1;Require(!Decode(sign,w,decoded),"accuracy is signed");
    w[3]='1';Require(!Marker(w)&&!Decode(sign,w,decoded),"reject older scores");
    for(auto invalid:{10001u,65535u,UINT32_MAX-1}){
        p.board.accuracy[1]=invalid;
        Require(!Decode(sign,Encode(sign,p),decoded),"invalid percent");
    }
    p.board.accuracy={0,UnknownAccuracy};p.ended=false;
    Require(!Decode(sign,Encode(sign,p),decoded),"live percent refused");
    p.ended=true;p.kind=Kind::Personal;p.sender=Seat::Guest;
    Require(!Decode(sign,Encode(sign,p),decoded),"guest cannot author host percent");

    auto deliver=[&](Ledger& target,const Packet& packet){
        return Decode(sign,Encode(sign,packet),decoded)&&target.Receive(decoded);
    };
    auto begin=[&](Ledger& h,Ledger& g){
        h.Begin(r,Seat::Host,9,17,33);g.Begin(r,Seat::Guest,9,19,41);
        Require(deliver(g,*h.Send(r,1))&&deliver(h,*g.Send(r,2)),"discover NCS2");
        h.Shot(r,false,true);g.Shot(r,true,false);g.Restore(r,9);
        h.End(r);g.End(r);
    };
    Ledger host,guest;
    begin(host,guest);
    host.Statistics(r,42,10);
    Require(!host.View().read.Due(10),"tab end and stale event do not authorize a read");
    host.Statistics(r,33,10);guest.Statistics(r,41,10);
    auto pending=host.View();
    host.RecordAccuracy(pending,10,34,7777,nullptr);
    host.Statistics(r,33,33);
    Require(host.View().read.refusals==1&&!host.View().read.Due(109)&&host.View().read.Due(110)&&
            !host.View().read.Due(4010)&&host.View().read.statistics==10,"bounded retry and duplicate Statistics");
    const auto earlyGuest=*guest.Send(r,11);
    Require(deliver(host,earlyGuest)&&host.View().ready,"no wait on guest count");
    const auto earlyHost=*host.Send(r,12);
    guest.RecordAccuracy(guest.View(),14,41,0,nullptr);
    const auto lateGuest=*guest.Send(r,15);
    Require(deliver(guest,earlyHost)&&guest.View().ready&&guest.View().board.accuracy[1]==UnknownAccuracy,
            "an in-flight unknown can publish while the guest waits for echo");
    auto wrong=lateGuest;wrong.boardIndex=8;
    Require(!deliver(host,wrong),"stale board");
    host.RecordAccuracy(host.View(),110,33,6666,nullptr);
    const auto middle=*host.Send(r,111);
    Require(deliver(guest,middle)&&deliver(host,lateGuest)&&!deliver(host,earlyGuest),"independent late results");
    const auto complete=*host.Send(r,112);
    Require(deliver(guest,complete)&&!deliver(guest,complete)&&!deliver(guest,middle)&&
            guest.View().board==host.View().board&&guest.View().board.accuracy==std::array<unsigned,2>{6666,0},
            "paired final converges once");
    wrong=complete;++wrong.seq;wrong.board.kills[0]++;
    Require(!deliver(guest,wrong),"late final cannot change kills");
    wrong=complete;wrong.seq+=2;wrong.board.accuracy[0]=9000;
    Require(!deliver(guest,wrong),"host count immutable");
    wrong=lateGuest;++wrong.seq;wrong.board.accuracy[1]=5;
    Require(!deliver(host,wrong),"guest count immutable");
    wrong=lateGuest;wrong.seq+=2;wrong.board.player[1].restored++;
    Require(!deliver(host,wrong),"late personal cannot change revives");

    Ledger h2,g2;begin(h2,g2);
    g2.Statistics(r,41,10);g2.RecordAccuracy(g2.View(),11,41,0,nullptr);
    wrong=earlyHost;wrong.board.accuracy[1]=1;
    Require(!deliver(g2,wrong)&&!deliver(g2,earlyHost)&&!g2.View().ready,"bad echo consumes signed sequence");
    wrong=middle;wrong.board.player[1].hit++;
    Require(!deliver(g2,wrong)&&!deliver(g2,middle)&&!g2.View().ready,"incorrect personal echo");
    Require(deliver(g2,complete)&&g2.View().ready,"fresh correct echo");

    std::array<unsigned,6> order{0,1,2,3,4,5};
    const Packet messages[]{earlyGuest,lateGuest,earlyHost,middle,complete,complete};
    unsigned schedules{};
    do{
        Ledger h,g;begin(h,g);
        h.Statistics(r,33,10);g.Statistics(r,41,10);
        h.RecordAccuracy(h.View(),11,33,6666,nullptr);
        g.RecordAccuracy(g.View(),11,41,0,nullptr);
        for(auto i:order){
            auto& receiver=i<2?h:g;
            const auto before=receiver.View();
            deliver(receiver,messages[i]);
            const auto after=receiver.View();
            Require(!before.ready||after.ready,"final never reopens");
            if(after.ready)Require(after.board.player==complete.board.player&&after.board.kills==complete.board.kills&&
                                   after.board.grabs==complete.board.grabs,"frozen gameplay totals");
        }
        Require(h.View().ready&&g.View().ready&&h.View().board==complete.board&&g.View().board==complete.board,"mixed order");
        ++schedules;
    }while(std::next_permutation(order.begin(),order.end()));
    Require(schedules==720,"all six-message orders");
    host.Retire(r);host.Begin(r,Seat::Host,9,17,33);
    Require(host.View().retired&&!host.View().read.Due(115),"retired result stays closed");
    host.Forget();host.Begin(r,Seat::Host,9,17,34);host.Statistics(r,34,10);
    host.RecordAccuracy(pending,110,33,10000,nullptr);
    Require(host.View().read.attempts==0&&host.View().board.accuracy[0]==UnknownAccuracy,"reused room, stale read");
    std::puts("PASS NCS2 native accuracy, 10001 counts, signed scope, guest echo and 720 late/duplicate orders");
}
inline void Run(){
    Require(ScoreAdapterFixture()!=0,"stock call adapters preserve original arguments, stack and return");
    const Room room{15,24,5,1},next{15,24,6,1};
    Ledger h,g;h.Begin(room,Seat::Host,13,1,33);g.Begin(room,Seat::Guest,13,2,41);
    Require(SameShooter(140,3,140,3)&&!SameShooter(140,2,140,3)&&!SameShooter(150,3,140,3)&&
        !SameShooter(0,0,0,0),"physical seat and live generation");
    Require(StockShot(true,3,2,4).count&&!StockShot(true,3,2,4).head&&!StockShot(false,-1,2,2).count&&
        !StockShot(false,1,1,2).head&&!StockShot(false,1,2,-1).head&&StockShot(false,1,2,2).head,"stock slots and head bit");
    encounter_join::Digest key{};key[3]=17;const encounter_join::Signer sign(key);
    auto wire=[&](Ledger& owner,Id now){
        auto p=owner.Send(room,now);Require(p.has_value(),"expected scoreboard datagram");
        return Encode(sign,*p);
    };
    auto take=[&](Ledger& other,const Wire& w){
        Packet p;return Decode(sign,w,p)&&other.Receive(p);
    };
    const auto offer=wire(h,10);
    Packet discovered;
    Require(Decode(sign,offer,discovered)&&discovered.kind==Kind::Offer&&discovered.board==Board{},
            "old peer receives discovery only");
    Require(!h.Send(room,300)&&!h.View().ready,"silent legacy peer");
    Require(take(g,offer),"authenticated offer");
    const auto first=wire(g,20);
    Require(take(h,first)&&!take(h,first)&&!take(g,first),"direction and duplicate");
    auto corrupt=first;corrupt[63]^=1;
    Require(!Decode(sign,corrupt,discovered)&&!Decode(sign,Bytes(first).first(22),discovered),"tamper or truncated");
    auto otherKey=key;otherKey[3]=8;
    Require(!Decode(encounter_join::Signer(otherKey),first,discovered),"wrong pair key");
    const Life a{91,4001,0},b{91,4012,1},c{201,4441,0},npc{201,4442,1};
    h.Enemy(room,a,Seat::Guest,false);h.Enemy(room,a,{},true);h.Enemy(room,a,Seat::Host,true);
    h.Enemy(room,b,{},true);h.Enemy(room,b,Seat::Host,false);
    h.Enemy(room,c,Seat::Guest,true);h.Enemy(room,npc,{},true);
    h.NativeDeath(room,4990,Seat::Guest); // no confirmed hostile death
    h.NativeDeath(room,b.actor,Seat::Guest); // weaker than the actual host fatal writer
    h.NativeDeath(room,c.actor,Seat::Host);h.Enemy(room,c,Seat::Guest,false); // stronger signed guest debit corrects attribution
    g.Enemy(room,a,Seat::Host,true);h.Enemy(next,c,Seat::Guest,true);
    h.Shot(room,true,false);h.Shot(room,true,false);h.Shot(room,false,true);
    for(unsigned i=0;i<5;++i)g.Shot(room,true,false);
    for(unsigned i=0;i<4;++i)g.Shot(room,false,i<2);
    h.Restore(room,9);h.Restore(room,9);g.Restore(room,7);g.Restore(room,8);
    h.Freed(room,Seat::Host,122);h.Freed(room,Seat::Host,122);g.Freed(room,Seat::Guest,7);
    auto live=wire(g,350);Require(take(h,live)&&!h.View().ready,"live owner totals");
    auto bad=discovered;
    bad.kind=Kind::Personal;bad.room=room;bad.sender=Seat::Guest;bad.seq=100;bad.board.kills[0]=99;
    Require(!Decode(sign,Encode(sign,bad),discovered),"guest cannot claim kills");
    bad.board={};bad.board.player[1].head=2;
    Require(!Decode(sign,Encode(sign,bad),discovered),"invalid head count");
    g.End(room);h.End(room);g.Shot(room,true,false);
    auto lost=wire(g,400);auto retry=wire(g,640);
    Require(take(h,retry)&&!take(h,lost)&&h.View().ready,"lost and reordered final owner reports");
    auto hostFinal=wire(h,700);
    const auto expected=h.View().board;
    Require(expected.kills==std::array<unsigned,2>{1,2}&&expected.Revives(Seat::Host)==2&&expected.Revives(Seat::Guest)==1&&
            expected.grabs==std::array<unsigned,2>{1,0},
        "host-confirmed kills and helper credits");
    Require(expected.player[0]==Personal{1,2,1,1,1}&&expected.player[1]==Personal{2,5,4,2,2},"local physical shot totals");
    Require(take(g,wire(h,920))&&!take(g,hostFinal)&&g.View().ready&&g.View().board==expected,"identical final snapshot on both PCs");
    ResultLease lease;lease.Renew(room,800);
    Require(lease.Allows(room,120799)&&!lease.Allows(room,120800)&&!lease.Allows(next,900),"detached final scoped expiry");
    h.Retire(room);Require(h.View().token==33&&h.View().retired&&h.View().ready,"return hides retained final");
    h.Begin(next,Seat::Host,19,3);g.Begin(next,Seat::Guest,19,4);
    Require(!take(g,hostFinal)&&!h.View().ready&&!g.View().ready&&h.View().board.kills[0]==0,"new encounter rejects delayed scores");
    g.Forget();Require(!take(g,offer)&&!g.View().room,"unpaired state");
    AccuracyExchange(sign);
    std::puts("PASS co-op encounter scoreboard ownership, signed totals, legacy discovery and Statistics layout");
}
}
