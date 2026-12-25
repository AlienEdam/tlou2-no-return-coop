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
        const auto owner=[&](fo::Id now,Player want,bool finishing,const char* what){
            for(auto& pc:pcs){
                const auto f=pc.book.Find(7,pc.host,pc.host?t.hostId:t.guestId,now);
                Check(f==fo::Fight{want,finishing},what);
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
    Check(host.Find(1,true,t.hostId,1200).owner==Player::Guest&&guest.Find(1,false,t.guestId,1200).owner==Player::Guest,
          "first start wins whatever the arrival order");
    host.Stage(1,t,false,3,false,true,1210,1210);
    Check(host.Find(1,true,t.hostId,1300).owner==Player::Guest,"an old END cannot close a newer swing");
    Check(host.Find(2,true,t.hostId,1300)==fo::Fight{}&&host.Find(1,true,t.guestId,1300)==fo::Fight{},"other rooms and enemies");
    host.Stage(2,t,true,1,false,false,1310,1310);
    Check(host.Find(1,true,t.hostId,1310)==fo::Fight{}&&host.Find(2,true,t.hostId,1310).owner==Player::Host,"a new room starts clean");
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
        bool free=true,plays=true;int started{},faded{};fo::Id clip=fs::FrontClip;
        fo::Id Player(){return 5;}
        bool Free(fo::Id){return free;}
        fo::Id Choose(fo::Id enemy){return enemy==77?clip:0;}
        bool Play(fo::Id,fo::Id){started+=plays;return plays;}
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
    for(int turn=0;turn<8;++turn){
        const float yaw=turn*.785398f,s=std::sin(yaw),c=std::cos(yaw);
        Check(fs::Pick({3,4},yaw,{3+s,4+c})==fs::FrontClip&&fs::Pick({3,4},yaw,{3-s,4-c})==fs::BackClip,"front and back at every heading");
    }
    std::puts("PASS r823 the refused player is pushed once, never out of a grab, and released on time");
}
}
