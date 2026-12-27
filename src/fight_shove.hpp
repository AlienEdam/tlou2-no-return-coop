#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>
#include <optional>

// Push our own player back when the mod refuses their melee to protect the
// partner's, or when the partner's hit kills the enemy holding them.
namespace standalone::fight_shove {
using Id=std::uint64_t;
// The stock break-free move plays these for 656 ms (r826, 2026-12-27).
inline constexpr Id FrontShove=0x32f7ec927a1b5d76ULL; // ellie-interrupt-front
inline constexpr Id BackShove=0x9986e7da11b2ded8ULL;  // ellie-interrupt-back
// Twelve Weeks' hit reactions, for a character without the shove loaded.
inline constexpr Id FrontClip=0x45ab7961a6229c20ULL; // ellie-1h-hr-chest-front-horizontal-a
inline constexpr Id BackClip=0x0a0394994e3ab9c9ULL;  // ellie-1h-hr-back-center-a
inline constexpr Id FreshMs=150,HoldMs=440,ShoveMs=656,CooldownMs=1500;
inline constexpr Id KillMs=1500,HeldMs=300,FreedMs=500;
inline constexpr float BlendIn=.06f,BlendOut=.32f;
inline std::atomic<Id> askedAt{},askedEnemy{};
inline std::atomic<Id> played{},refused{},shoved{},freed{},stoppedPresses{};
// The melee selector can run outside the script thread. Only leave a request.
inline void Ask(Id enemy,Id now){askedEnemy=enemy;askedAt=now;}
// Script thread: the enemy that holds our own player in a native grab.
struct Seen {Id enemy{},at{};};
inline Seen holder{},killed{};
inline void Held(Id enemy,Id now){holder={enemy,now};}
// The player is seen outside the hold. Another move means they got out by themselves
// or by the stock break-free. With no move, only a recorded kill keeps the holder.
inline void Out(bool moving){if(moving||killed.enemy!=holder.enemy)holder={};}
// The struggle press must not become a swing in the same moment.
inline std::atomic<Id> freedUntil{};
// Script thread: the partner's hit killed this enemy, as measured by the damage
// receipt. Only the holder's death counts, so other kills cannot replace it.
inline void Killed(Id enemy,Id now){
    if(!enemy||holder.enemy!=enemy||now<holder.at||now-holder.at>HeldMs||
       (killed.enemy==enemy&&now>=killed.at&&now-killed.at<=KillMs))return;
    killed={enemy,now};freedUntil=now+FreedMs;
}
inline bool StopsPress(Id now){return now<freedUntil.load();}
inline Id Hold(Id clip){return clip==FrontShove||clip==BackShove?ShoveMs:HoldMs;}
inline Id Flinch(Id shove){return shove==BackShove?BackClip:FrontClip;}
struct Point {float x{},z{};};
inline Id Pick(Point self,float yaw,Point enemy){
    const float x=enemy.x-self.x,z=enemy.z-self.z;
    return x*std::sin(yaw)+z*std::cos(yaw)<0.f?BackShove:FrontShove;
}
// Script thread only. World: Free, Choose, Play, Fade.
class Reaction {
    Id clip_{},player_{},until_{},last_{},seen_{},released_{};
public:
    bool Active()const{return clip_!=0;}
    template<class World> void Tick(World&& world,Id now){
        if(clip_&&(now>=until_||now<last_||!world.Free(player_))){
            world.Fade(player_,clip_);clip_=player_=0;
        }
        if(Release(world,now))return;
        const Id asked=askedAt.load();
        if(!asked||asked==seen_)return;
        seen_=asked;
        if(clip_||now<asked||now-asked>FreshMs||(last_&&now>=last_&&now-last_<CooldownMs))return;
        const Id player=world.Player();
        if(!player||!world.Free(player))return;
        Start(world,now,player,world.Choose(askedEnemy.load()));
    }
private:
    template<class World> void Start(World& world,Id now,Id player,Id clip){
        if(clip&&!world.Play(player,clip))clip=Hold(clip)==ShoveMs&&world.Play(player,Flinch(clip))?Flinch(clip):0;
        if(!clip){++refused;return;}
        clip_=clip;player_=player;last_=now;until_=now+Hold(clip);++played;shoved+=Hold(clip)==ShoveMs;
    }
    // The hold ends a moment after the kill arrives. A stock break-free move keeps
    // the player busy for longer than HeldMs, so it never gets a second shove.
    template<class World> bool Release(World& world,Id now){
        const Id at=killed.at,enemy=killed.enemy;
        if(!at||at==released_||now<at)return false;
        if(now-at>KillMs){released_=at;return false;}
        if(holder.enemy!=enemy||now<holder.at||now-holder.at>HeldMs)return false;
        freedUntil=now+FreedMs;
        if(clip_||now-holder.at<1)return false;
        const Id player=world.Player();
        if(!player||!world.Free(player))return false;
        released_=at;++freed;
        const Id clip=world.Choose(enemy);
        Start(world,now,player,clip?clip:FrontShove);
        return true;
    }
public:
    template<class World> void Stop(World&& world){
        if(clip_)world.Fade(player_,clip_);
        Reset();
    }
    void Reset(){clip_=player_=until_=last_=0;seen_=askedAt.load();released_=0;holder=killed={};freedUntil=0;}
};
}
