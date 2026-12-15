#pragma once
#include "../src/encounter_score_wire.hpp"
#include "../src/encounter_score_layout.hpp"
#include <stdexcept>

namespace encounter_score_tests {
using namespace standalone::scoreboard;
extern "C" int ScoreAdapterFixture();
inline void Require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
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
    Require(expected.kills==std::array<unsigned,2>{1,2}&&expected.Revives(Seat::Host)==3&&expected.Revives(Seat::Guest)==1,
        "host-confirmed kills and helper credits");
    Require(expected.player[0]==Personal{1,2,1,1,1}&&expected.player[1]==Personal{2,5,4,2,2},"local physical shot totals");
    Require(take(g,wire(h,920))&&!take(g,hostFinal)&&g.View().ready&&g.View().board==expected,"identical final snapshot on both PCs");
    ResultLease lease;lease.Renew(room,800);
    Require(lease.Allows(room,120799)&&!lease.Allows(room,120800)&&!lease.Allows(next,900),"detached final scoped expiry");
    h.Retire(room);Require(h.View().token==33&&h.View().retired&&h.View().ready,"return hides retained final");
    h.Begin(next,Seat::Host,19,3);g.Begin(next,Seat::Guest,19,4);
    Require(!take(g,hostFinal)&&!h.View().ready&&!g.View().ready&&h.View().board.kills[0]==0,"new encounter rejects delayed scores");
    g.Forget();Require(!take(g,offer)&&!g.View().room,"unpaired state");
    Require(Accuracy({0,5,4})=="80.0%"&&Accuracy({0,1,2})=="200.0%"&&Accuracy({})=="\xE2\x80\x94","accuracy denominator and multiple hits");
    Require(PlayerName(0x1cc6fc12c1d5e5cdULL,Seat::Guest)=="P2 Ellie"&&PlayerName(0,Seat::Host)=="P1","character labels");
    for(auto wh:{std::array{2560,1440},std::array{1920,1080},std::array{3440,1440},std::array{1280,1024}}){
        const auto r=PanelRect(wh[0],wh[1],555);
        const auto scale=(std::min)(wh[0]/3840.,wh[1]/2160.);
        const auto top=(wh[1]-2160.*scale)/2;
        Require(r.w>0&&r.h>0&&r.x>wh[0]*.69&&r.x+r.w<wh[0]&&r.y+r.h<top+2160*scale*.30,"marked region at supported aspects");
    }
    Require(PanelRect(2560,1440,290).h==0,"leave insufficient space to stock text");
    std::puts("PASS co-op encounter scoreboard ownership, signed totals, legacy discovery and Statistics layout");
}
}
