#pragma once
#include "../src/coop_revive_outcome.hpp"
#include <fstream>

namespace revive_outcome_tests {
using namespace standalone::coop_revive_outcome;
inline void Run(){
    wchar_t path[MAX_PATH]{};
    std::ofstream cases;
    if(GetEnvironmentVariableW(L"NR_R249_TRANSITIONS",path,MAX_PATH)){
        cases.open(std::filesystem::path(path),std::ios::trunc);
        Check(bool(cases),"open the No Return transition replay");
    }
    for(unsigned role=0;role<2;++role){
        Seat a{1000,11,9,3,0,1}, b{2000,22,7,4,0,100};
        if(role)std::swap(a,b);
        auto sample=[&](const char* name,Message m,bool enabled,bool here,bool there,Suppress expected){
            const auto action=Decide(m,a,b,enabled,here,there);
            Check(action==expected,name);
            if(cases.is_open())cases<<role<<' '<<name<<' '<<m.kind<<' '<<m.victim<<' '<<b.id<<' '<<(action==Suppress::None)<<' '<<EndsEncounter(m.kind)<<'\n';
        };
        sample("owner-down",{PlayerDied,a.handle,a.generation},true,true,false,Suppress::Patient);
        sample("copy-of-downed-player",{PlayerDied,b.handle,b.generation},true,false,true,Suppress::Partner);
        sample("buddy-death",{NpcDied,0,0,b.id},true,false,true,Suppress::Partner);
        sample("anonymous-down",{PlayerDied},true,true,false,Suppress::Anonymous);
        sample("anonymous-healthy",{PlayerDied},true,false,false,Suppress::None);
        sample("wrong-generation",{PlayerDied,b.handle,b.generation+1},true,false,true,Suppress::None);
        sample("infected-killed-by-patient",{NpcDied,a.handle,a.generation,818},true,true,false,Suppress::None);
        sample("unknown-npc",{NpcDied,b.handle,b.generation,0},true,false,true,Suppress::None);
        sample("stock-death",{PlayerDied,a.handle,a.generation},false,false,false,Suppress::None);
        sample("team-wipe",{PlayerDied,a.handle,a.generation},false,true,true,Suppress::None);
        sample("objective-failure",{Sid("player-encounter-failed")},true,true,false,Suppress::None);
        sample("defense-failure",{Sid("defense-buddy-died")},true,false,true,Suppress::None);
        sample("abandon",{Sid("rogue-run-abandoned")},true,true,false,Suppress::None);
        sample("success",{Sid("encounter-complete")},true,false,true,Suppress::None);
        a.dead=1;
        sample("actual-local-death",{PlayerDied},true,false,true,Suppress::None);
        a.dead=0;b.dead=-1;
        sample("unresolved-anonymous",{PlayerDied},true,false,true,Suppress::None);
    }
    std::puts("PASS r249 recoverable player and buddy deaths on both roles preserve stock No Return outcomes");
}
}
