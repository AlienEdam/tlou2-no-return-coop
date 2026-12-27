#pragma once
#include "../src/fight_owner.hpp"
#include "../src/fight_shove.hpp"
#include <cstdio>
#include <stdexcept>
namespace fight_owner_tests {
namespace fo=standalone::fight_owner;
using fo::Player;
inline void Check(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
struct Seat {fo::Book book;bool host;};
inline void Timelines(){
    const standalone::hits::Target t{841081,19,0x6001,0x6002};
    for(unsigned travel:{0u,20u,80u,150u})for(int skew:{-15,0,15}){
        Seat pcs[2]{{{},true},{{},false}};
        // The receiver subtracts its measured travel. Leave a tick of error in it.
        const auto stage=[&](bool sender,fo::Id episode,fo::Id start,bool finisher=false,bool ended=false){
            for(auto& pc:pcs){
                const bool local=pc.host==sender;
                pc.book.Stage(7,t,sender,episode,finisher,ended,local?start:fo::Id(int(start)+skew),local?start:start+travel);
            }
        };
        fo::Id packet{};
        const auto owner=[&](fo::Id now,Player want,bool finishing,const char* what){
            pcs[1].book.Receive(7,++packet,pcs[0].book.Contested(7,now));
            for(auto& pc:pcs){
                const auto f=pc.book.Find(7,pc.host,pc.host?t.hostId:t.guestId,now);
                Check(f.owner==want&&f.finishing==finishing,what);
            }
        };
        // r815 play2: the guest is mid combo when the host swings, and the enemy died 453 ms later.
        constexpr fo::Id z=10000;
        stage(false,94,z+1875);stage(false,94,z+2515);stage(false,94,z+3125);
        stage(true,33,z+3782);
        owner(z+3940,Player::Guest,false,"the combo keeps its owner through a later swing");
        stage(false,94,z+3828,true);
        owner(z+4000,Player::Guest,true,"only the owner is finishing");
        stage(true,33,z+4235,false,true);stage(false,94,z+4328,true,true);
        owner(z+4500,Player::Guest,false,"a combo gap keeps the fight and drops the finisher");
        // After the gap the player who is still swinging takes over.
        stage(true,40,z+4700);
        owner(z+5100,Player::Host,false,"an abandoned fight passes on");
        stage(false,98,z+5110,true);
        owner(z+5300,Player::Host,false,"a late finisher does not take the fight");
        owner(z+4700+fo::SilenceMs+200,Player::Guest,true,"a lost END expires");
        owner(z+20000,Player::None,false,"nobody is fighting");
    }
    // A stage that started first but arrived second still wins on both PCs.
    fo::Book host,guest;
    host.Stage(1,t,true,5,false,false,1100,1100);host.Stage(1,t,false,9,false,false,1000,1150);
    guest.Stage(1,t,false,9,false,false,1000,1000);guest.Stage(1,t,true,5,false,false,1100,1180);
    Check(guest.Find(1,false,t.guestId,1200).owner==Player::Host,"the guest waits for the host's decision");
    guest.Receive(1,2,host.Contested(1,1200));
    Check(host.Find(1,true,t.hostId,1200).owner==Player::Guest&&guest.Find(1,false,t.guestId,1200).owner==Player::Guest,
          "first start wins whatever the arrival order");
    host.Stage(1,t,false,3,false,true,1210,1210);
    Check(host.Find(1,true,t.hostId,1300).owner==Player::Guest,"an old END cannot close a newer swing");
    Check(host.Find(2,true,t.hostId,1300)==fo::Fight{}&&host.Find(1,true,t.guestId,1300)==fo::Fight{},"other rooms and enemies");
    host.Stage(2,t,true,1,false,false,1310,1310);
    Check(host.Find(1,true,t.hostId,1310)==fo::Fight{}&&host.Find(2,true,t.hostId,1310).owner==Player::Host,"a new room starts clean");
    // Review 1: a wrong travel estimate gave each PC its own winner.
    for(int start:{-200,-16,0,16,200})for(int error:{-120,-20,0,20,120}){
        fo::Book pcs[2];
        const fo::Id mine=5000,theirs=fo::Id(5000+start);
        pcs[0].Stage(1,t,true,1,false,false,mine,mine);pcs[0].Stage(1,t,false,1,false,false,fo::Id(int(theirs)+error),5400);
        pcs[1].Stage(1,t,false,1,false,false,theirs,theirs);pcs[1].Stage(1,t,true,1,false,false,fo::Id(int(mine)-error),5400);
        Check(pcs[1].Find(1,false,t.guestId,5400).owner==Player::Host,"undecided");
        const auto send=pcs[0].Contested(1,5400);
        pcs[1].Receive(1,1,send);
        for(fo::Id now=5400;now<5890;now+=70)
            Check(pcs[0].Find(1,true,t.hostId,now).owner==pcs[1].Find(1,false,t.guestId,now).owner,"both PCs use the host's decision");
        auto old=send;for(auto& d:old)d.ownerHost=!d.ownerHost;
        pcs[1].Receive(1,1,old);
        Check(pcs[0].Find(1,true,t.hostId,5500).owner==pcs[1].Find(1,false,t.guestId,5500).owner,"a repeated packet changes nothing");
        Check(pcs[1].Find(1,false,t.guestId,5400+fo::DecisionMs).owner==Player::Host,"a lost decision never gives the guest the last point");
    }
    // Review 2: the guest wins, pauses and comes back while the host fights on.
    for(bool packets:{false,true}){
        fo::Book g;
        g.Stage(1,t,false,1,false,false,1000,1000);g.Stage(1,t,true,1,false,false,1100,1140);
        fo::Decisions rows{};rows[0]={t,false,1650};g.Receive(1,1,rows);
        Check(g.Find(1,false,t.guestId,1200).owner==Player::Guest,"the guest opened first");
        if(packets){
            g.Receive(1,2,{});
            Check(g.Find(1,false,t.guestId,1210).owner==Player::Host,"a decision the host dropped is over");
        }
        g.Stage(1,t,false,1,false,true,1050,1050);g.Stage(1,t,true,2,false,false,1500,1540);
        g.Stage(1,t,false,2,false,false,1600,1600);
        Check(g.Find(1,false,t.guestId,1610).owner==Player::Host,"a new swing cannot reuse the old decision");
    }
    {
        fo::Book g;fo::Decisions rows{};rows[0]={t,false,1508};
        g.Stage(1,t,false,1,false,false,1000,1000);g.Receive(1,1,rows);
        g.Stage(1,t,true,1,false,false,1008,1016);
        Check(g.Find(1,false,t.guestId,1032).owner==Player::Guest,"the host's late move keeps the decision");
    }
    for(bool finish:{false,true}){
        fo::Book lost;lost.Stage(1,t,true,1,finish,false,1000,1000);
        const auto limit=1000+(finish?fo::FinishMs:fo::SilenceMs);
        Check(lost.Find(1,false,t.guestId,limit-1).owner==Player::Host&&lost.Find(1,false,t.guestId,limit).owner==Player::None,"a lost END lets go");
    }
    fo::Book reused;
    reused.Stage(1,t,true,1,false,false,1000,1000,77);
    Check(reused.Find(1,false,t.guestId,1010,8)==fo::Fight{Player::Host,false,77},"the living body keeps its fight");
    Check(reused.Find(1,false,t.guestId,1020,9)==fo::Fight{}&&reused.Find(1,false,t.guestId,1030,9)==fo::Fight{},"a reused number starts clean");
    reused.Stage(1,t,false,2,false,false,1100,1100);
    Check(reused.Find(1,false,t.guestId,1110,9).owner==Player::Guest,"and can be fought again");
    fo::Book full;
    for(unsigned i=0;i<40;++i)full.Stage(1,{100+i,0,1000+i,2000+i},true,1,false,false,1000+i,1000+i);
    Check(full.Find(1,true,2031,1050).owner==Player::Host&&full.Find(1,true,2032,1050).owner==Player::None,"a full book keeps living fights");
    full.Stage(1,{900,0,9001,9002},false,1,false,false,9000,9000);
    Check(full.Find(1,true,9002,9001).owner==Player::Guest,"quiet rows are reused");
    std::puts("PASS r823 first melee player keeps the fight on both PCs across combo gaps, delay and lost ends");
}
inline void Shove(){
    namespace fs=standalone::fight_shove;
    struct World {
        bool free=true,plays=true,shove=true;int started{},faded{};fo::Id clip=fs::FrontShove,last{};
        fo::Id Player(){return 5;}
        bool Free(fo::Id){return free;}
        fo::Id Choose(fo::Id enemy){return enemy==77?clip:0;}
        bool Play(fo::Id,fo::Id c){const bool ok=plays&&(shove||fs::Hold(c)==fs::HoldMs);started+=ok;if(ok)last=c;return ok;}
        void Fade(fo::Id,fo::Id){++faded;}
    } w;
    fs::Reaction r;r.Reset();
    r.Tick(w,1000);Check(!w.started,"no request");
    // The stock selector repeats the refused press about every 30 ms.
    for(fo::Id at=1000;at<3200;at+=30){fs::Ask(77,at);r.Tick(w,at+5);}
    Check(w.started==2&&w.faded==2,"a held press pushes once per cooldown and always lets go");
    fs::Ask(77,5000);r.Tick(w,5000+fs::FreshMs+1);Check(w.started==2,"an old request is dropped");
    w.free=false;fs::Ask(77,6000);r.Tick(w,6000);Check(w.started==2,"a paired or downed player keeps their own move");
    w.free=true;fs::Ask(77,7000);r.Tick(w,7000);w.free=false;r.Tick(w,7030);
    Check(w.started==3&&w.faded==3&&!r.Active(),"a grab takes over at once");
    w.free=true;w.plays=false;fs::Ask(77,9000);r.Tick(w,9000);Check(!r.Active()&&w.faded==3,"a missing clip leaves the player alone");
    w.plays=true;fs::Ask(77,9100);r.Tick(w,9100);Check(w.started==4,"a failed clip starts no cooldown");
    r.Stop(w);Check(w.faded==4&&!r.Active(),"a room change lets go");r.Stop(w);Check(w.faded==4,"once");
    for(int turn=0;turn<8;++turn){
        const float yaw=turn*.785398f,s=std::sin(yaw),c=std::cos(yaw);
        Check(fs::Pick({3,4},yaw,{3+s,4+c})==fs::FrontShove&&fs::Pick({3,4},yaw,{3-s,4-c})==fs::BackShove,"front and back at every heading");
    }
    // A character without the shove keeps the earlier flinch, in the same direction.
    r.Reset();w={};w.shove=false;w.clip=fs::BackShove;fs::Ask(77,20000);r.Tick(w,20000);
    Check(w.started==1&&w.last==fs::BackClip,"a missing shove falls back");
    r.Tick(w,20439);Check(r.Active(),"the flinch holds");r.Tick(w,20440);Check(!r.Active(),"and ends on its own time");
    w.shove=true;w.clip=fs::FrontShove;fs::Ask(77,23000);r.Tick(w,23000);
    r.Tick(w,23655);Check(r.Active()&&w.last==fs::FrontShove,"the shove holds");r.Tick(w,23656);Check(!r.Active(),"for its recorded length");
    std::puts("PASS r823 the refused player is pushed once, never out of a grab, and released on time");
    // The partner's kill frees a held player: one shove, no swing from the struggle press.
    r.Reset();w={};w.free=false;
    for(fo::Id at=30000;at<30100;at+=16){fs::Held(77,at);r.Tick(w,at);}
    fs::Killed(77,30100);fs::Held(77,30100);r.Tick(w,30101);
    Check(!w.started&&fs::StopsPress(30101),"still held: no shove yet, the press is stopped");
    w.free=true;r.Tick(w,30133);Check(w.started==1&&fs::StopsPress(30600)&&!fs::StopsPress(30633),"freed: one shove and half a second without a swing");
    for(fo::Id at=30150;at<33000;at+=16)r.Tick(w,at);
    Check(w.started==1&&w.faded==1&&!fs::StopsPress(33000),"only once for one kill");
    // r828 review: one blast kills the holder and another enemy, in either order or a tick apart.
    for(int order=0;order<3;++order){
        r.Reset();w={};w.free=false;fs::Held(77,35000);
        if(order==1)fs::Killed(78,35005);
        fs::Killed(77,35005);
        Check(fs::StopsPress(35005),"the press is stopped before the next script tick");
        if(order!=1)fs::Killed(78,order?35021:35005);
        fs::Held(77,35021);r.Tick(w,35022);w.free=true;r.Tick(w,35040);
        Check(w.started==1&&fs::StopsPress(35530)&&!fs::StopsPress(35540),"a second kill changes nothing");
        fs::Killed(77,35060);for(fo::Id at=35060;at<37500;at+=16)r.Tick(w,at);
        Check(w.started==1,"a repeated receipt does not shove twice");
    }
    // r828 review 2: the player got out by themselves, then the partner killed that enemy.
    for(bool moving:{true,false}){
        r.Reset();w={};fs::Held(77,38000);fs::Out(moving);fs::Killed(77,38292);r.Tick(w,38306);
        Check(!w.started&&!fs::StopsPress(38306)&&!fs::StopsPress(38708),"an escaped grab leaves the next swing alone");
    }
    // The kill came first, and the player reads free one frame before the shove.
    r.Reset();w={};w.free=false;fs::Held(77,39000);fs::Killed(77,39005);r.Tick(w,39010);
    w.free=true;fs::Out(false);r.Tick(w,39024);Check(w.started==1,"a kill keeps the holder until the shove");
    // The stock break-free started after the kill.
    r.Reset();w={};fs::Held(77,39500);fs::Killed(77,39505);fs::Out(true);r.Tick(w,39520);
    Check(!w.started,"a stock break-free is not followed by ours");
    // The stock break-free keeps the player busy past the window.
    r.Reset();w={};w.free=false;fs::Held(77,40000);fs::Killed(77,40010);
    for(fo::Id at=40016;at<40700;at+=16)r.Tick(w,at);
    w.free=true;r.Tick(w,40700);Check(!w.started,"no second shove after the stock one");
    // Another enemy's death, an old hold and a new room do nothing.
    r.Reset();w={};fs::Held(77,50000);fs::Killed(78,50010);r.Tick(w,50020);Check(!w.started&&!fs::StopsPress(50020),"another enemy");
    r.Reset();fs::Held(77,51000);fs::Killed(77,51400);r.Tick(w,51410);Check(!w.started,"a grab that ended before the kill");
    r.Reset();fs::Held(77,52000);fs::Killed(77,52010);r.Reset();r.Tick(w,52020);Check(!w.started,"a new room");
    std::puts("PASS r828 a partner's kill shoves the freed player once and drops the struggle press");
}
}
