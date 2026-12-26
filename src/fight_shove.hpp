#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>
#include <optional>

// Push our own player back when they try to join a melee the partner is
// finishing. The clips and the timing follow Twelve Weeks' hit reactions.
namespace standalone::fight_shove {
using Id=std::uint64_t;
inline constexpr Id FrontClip=0x45ab7961a6229c20ULL; // ellie-1h-hr-chest-front-horizontal-a
inline constexpr Id BackClip=0x0a0394994e3ab9c9ULL;  // ellie-1h-hr-back-center-a
inline constexpr Id FreshMs=150,HoldMs=440,CooldownMs=1500;
inline constexpr float BlendIn=.06f,BlendOut=.32f;
inline std::atomic<Id> askedAt{},askedEnemy{};
inline std::atomic<Id> played{},refused{};
// The melee selector can run outside the script thread. Only leave a request.
inline void Ask(Id enemy,Id now){askedEnemy=enemy;askedAt=now;}
struct Point {float x{},z{};};
inline Id Pick(Point self,float yaw,Point enemy){
    const float x=enemy.x-self.x,z=enemy.z-self.z;
    return x*std::sin(yaw)+z*std::cos(yaw)<0.f?BackClip:FrontClip;
}
// Script thread only. World: Free, Choose, Play, Fade.
class Reaction {
    Id clip_{},player_{},until_{},last_{},seen_{};
public:
    bool Active()const{return clip_!=0;}
    template<class World> void Tick(World&& world,Id now){
        if(clip_&&(now>=until_||now<last_||!world.Free(player_))){
            world.Fade(player_,clip_);clip_=player_=0;
        }
        const Id asked=askedAt.load();
        if(!asked||asked==seen_)return;
        seen_=asked;
        if(clip_||now<asked||now-asked>FreshMs||(last_&&now>=last_&&now-last_<CooldownMs))return;
        const Id player=world.Player();
        if(!player||!world.Free(player))return;
        const Id clip=world.Choose(askedEnemy.load());
        if(!clip||!world.Play(player,clip)){++refused;return;}
        clip_=clip;player_=player;last_=now;until_=now+HoldMs;++played;
    }
    template<class World> void Stop(World&& world){
        if(clip_)world.Fade(player_,clip_);
        Reset();
    }
    void Reset(){clip_=player_=until_=last_=0;seen_=askedAt.load();}
};
}
