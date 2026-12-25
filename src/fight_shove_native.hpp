#pragma once
#include "fight_shove.hpp"
#include "coop_revive_game.hpp"

namespace standalone::fight_shove {
struct NativeWorld {
    void* context{};
    Id now{};
    bystander::clips::Script Game()const{return {native_join::native::game,context};}
    Id Player()const{return guest_combat::Identify(native_join::native::Player(0)).id;}
    // A paired move, a down or a new body keeps its own animation.
    bool Free(Id player)const{
        namespace mem=native_join::native;
        const auto body=mem::Player(0);
        const auto actor=guest_combat::Identify(body);
        if(!player||actor.id!=player||!actor.Matches(body)||
           coop_revive_target::IsPatient(coop_revive_target::CurrentFrame(now),0,body))return false;
        return tw_player_paired::detail::Observe(mem::game,body,true).state==tw_player_paired::State::Ordinary;
    }
    Id Choose(Id enemy)const{
        namespace mem=native_join::native;
        const auto stance=coop_revive_play::Stance(context);
        if(!stance||*stance!=coop_revive_play::retail::Stand)return 0;
        native_join::Body self{},other{};
        const auto actor=peer_death_damage::Resolve(mem::game,enemy);
        if(!actor||!animation::ReadWorldBody(mem::Player(0),self)||!animation::ReadWorldBody(actor,other))return 0;
        const auto root=coop_revive_play::BodyRoot(self);
        return Pick({self.v[0],self.v[2]},root.yaw,{other.v[0],other.v[2]});
    }
    bool Play(Id player,Id clip)const{
        const auto game=Game();
        return game.Seconds(player,clip)>0.f&&
            game.PlayLayer(player,clip,nullptr,0.f,BlendIn,[&]{return Free(player);});
    }
    void Fade(Id player,Id clip)const{Game().Fade(player,clip,BlendOut);}
};
inline Reaction reaction; // Script thread only.
inline Id scope{};
inline void Service(void* context,Id now,bool held){
    if(held||!context||!r15_context::OwnsIdleFrame())return;
    const auto current=enemies::worldActive&&!native_join::practiceProfile?enemies::scopeVersion.load():0;
    if(current!=scope){scope=current;reaction.Reset();return;}
    if(current)reaction.Tick(NativeWorld{context,now},now);
}
}
