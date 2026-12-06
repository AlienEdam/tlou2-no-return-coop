#pragma once
#include "../src/enemy_ping_reticle.hpp"

namespace enemy_ping_hud_fixture {
namespace hud = standalone::enemy_ping_hud;
struct Game {
    bool down{}, aim{}, canRead=true, canStart=true, ready{};
    hud::Id frame=20, candidate=555;
    unsigned aimQueries{}, kicks{}, polls{};
    bool ButtonDown(bool& result) const { result=down; return canRead; }
    bool Aiming() { ++aimQueries; return aim; }
    bool StartCast(hud::CastTicket& ticket) {
        ++kicks;
        ticket={frame,1,0};
        return canStart;
    }
    hud::Poll PollCast(hud::CastTicket ticket, hud::Id& hit) {
        ++polls;
        Check(ticket.number==0 && ticket.pool==1 && ticket.frame==frame,"pending cast retained its real ticket");
        if (!ready) return hud::Poll::Waiting;
        hit=candidate;
        return hud::Poll::Finished;
    }
};
inline void Run() {
    hud::Reticle reticle;
    const hud::Player first{0x1000,7}, replacement{0x1000,8};
    Game game;
    auto tick=[&](hud::Id time){ return reticle.Tick(game,1,first,time); };
    game.down=game.aim=true;
    Check(!tick(1)&&!tick(2)&&game.kicks==0,"button inherited from a menu cannot mark");
    game.down=false;
    tick(3);
    game.down=true;
    game.aim=false;
    Check(!tick(4)&&game.kicks==0,"ordinary flashlight press leaves marking idle");
    game.aim=true;
    Check(!tick(5)&&game.aimQueries==1,"raising aim with the button already held cannot mark");
    game.down=false;
    tick(6);
    game.down=true;
    Check(!tick(7)&&game.kicks==1&&game.polls==0,"actual aimed press captures one reticle cast");
    Check(!tick(8)&&game.kicks==1&&game.polls==1,"holding cannot submit another query");
    game.ready=true;
    game.down=game.aim=false;
    Check(tick(9)==555&&tick(10)==0&&game.polls==2,"the first hit is delivered once after releasing the button");
    game.down=game.aim=true;
    tick(11);
    Check(!reticle.Tick(game,2,first,12)&&game.polls==2,"new encounter cancels the pending hit");
    game.down=false;
    reticle.Tick(game,2,first,13);
    game.down=true;
    reticle.Tick(game,2,first,14);
    Check(!reticle.Tick(game,2,replacement,15)&&game.polls==2,"same handle slot with a new generation cannot inherit a hit");
    game.down=false;
    tick(16);
    game.down=true;
    tick(17);
    Check(!tick(1018)&&game.polls==2,"hung frame expires before touching the physics ticket");
    game.down=false;
    tick(1020);
    game.down=true;
    tick(1021);
    Check(!tick(1000)&&game.polls==2,"backward time cannot revive a retained ticket");
    game.canRead=false;
    Check(!tick(1022),"unreadable controls disarm the reticle");
    game.canRead=true;
    Check(!tick(1023),"held button after a controls failure cannot create a press");
    game.down=false;
    tick(1024);
    game.down=true;
    game.canStart=false;
    const auto priorKicks=game.kicks;
    Check(!tick(1025)&&!tick(1026)&&game.kicks==priorKicks+1&&game.polls==2,"failed camera cast is not retried while held");
    game.down=false;
    tick(1027);
    game.down=game.canStart=true;
    tick(1028);
    Check(!reticle.Tick(game,0,first,1029)&&game.polls==2,"leaving a joined encounter discards pending input");
    game.down=false;
    tick(1030);
    game.down=true;
    tick(1031);
    Check(reticle.Tick(game,1,first,1032,false)==555,"another script context can finish the local player's already-owned physics query");
    const unsigned priorContextKicks=game.kicks;
    Check(!tick(1033)&&game.kicks==priorContextKicks,"a button held across foreign input context is never a fresh local edge");
    Check(hud::OwnsNewTicket({0,0,0},{0,0,1},0),"zero can be an actual first ticket");
    Check(hud::OwnsNewTicket({1,346,2},{1,346,4},349),"another native cast may have entered before ours");
    Check(!hud::OwnsNewTicket({1,80,2},{1,80,3},81),"a ticket for a previous object is refused");
    Check(!hud::OwnsNewTicket({0,80,200},{0,80,200},0),"full engine queue cannot alias zero");
    Check(!hud::OwnsNewTicket({0,0,0},{1,0,1},0),"cast cannot cross physics buffer rollover");
    Check(!hud::OwnsNewTicket({1,32,1},{1,40,2},41),"replacement buffer cannot claim an earlier cast");
    Check(!hud::OwnsNewTicket({1,32,1},{1,32,2},34),"past-end ticket refused");
    const hud::CastTicket posted{20,0,32};
    Check(hud::Phase(posted,21,0)==hud::PhysicsPhase::Waiting &&
          hud::Phase(posted,22,1)==hud::PhysicsPhase::Previous,
          "following callback can precede the physics pool flip; wait for the owned completed buffer");
    Check(hud::Phase(posted,20,1)==hud::PhysicsPhase::Previous &&
          hud::Phase(posted,22,0)==hud::PhysicsPhase::Expired &&
          hud::Phase(posted,23,1)==hud::PhysicsPhase::Expired &&
          hud::Phase(posted,19,1)==hud::PhysicsPhase::Expired,
          "pool flip is authoritative and a stale, missed or regressed frame cannot alias an older result");
    Check(hud::Opacity(0)==0.f && hud::Opacity(60)==.5f && hud::Opacity(120)==1.f &&
        hud::Opacity(2000)==1.f && hud::Opacity(2500)==.5f && hud::Opacity(3000)==0.f &&
        hud::Opacity(UINT64_MAX)==0.f,"manual mark fades through its three-second lifetime");
}
}
