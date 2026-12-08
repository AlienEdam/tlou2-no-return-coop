#pragma once
#include "melee_camera.hpp"

namespace failed_encounter_camera_tests {
namespace cam=standalone::r26_melee_camera;
namespace nav=standalone::navigation;
namespace native=r21_enemy_evaluation_fixture;
namespace board=standalone::failed_board;

enum class Change { None, ReplaceGeneration, CloseBoard };
struct Probe {
    native::State& actors;
    Change change{};
    unsigned selections{},resets{},updates{};
    int screen{},setSelector{},resetSelector{},result{};
    bool expectedSkip{};
};
inline Probe* probe{};

inline void* __fastcall StockSelection(void* screen,const char*,unsigned,const char*,
                                      const void* selector,const void*,const void*){
    auto& p=*probe;
    Check(screen==&p.screen&&GetLastError()==163,"the stock camera receives the original destination and entry error");
    if(selector==&p.setSelector)++p.selections;
    else {Check(selector==&p.resetSelector,"the stock camera receives the original reset");++p.resets;}
    SetLastError(291);
    return &p.result;
}

inline void __fastcall StockUpdate(void* controller,std::uintptr_t){
    auto& p=*probe;
    Check(controller==&p&&GetLastError()==79,"the player's original camera controller still runs");
    ++p.updates;
    if(p.change==Change::CloseBoard)board::lifetime.Finish(board::lifetime.Active());
    if(p.change==Change::ReplaceGeneration){
        auto next=p.actors.partner.Seat();
        ++next.generation;
        native::Store(p.actors.partner.address+0x94,next.generation);
        native::Store(cam::mem::game+0x41227c0,next);
        nav::EndConstruction(p.actors.partner.address,nav::Self(p.actors.partner.address));
    }
    SetLastError(163);
    const auto result=cam::Select<false>(&p.screen,"camera",59,"melee",&p.setSelector,nullptr,nullptr);
    const auto error=GetLastError();
    Check(result==(p.expectedSkip?nullptr:&p.result)&&error==(p.expectedSkip?163u:291u),
          "the active selection preserves the stock result or declines the failed partner request");
    SetLastError(163);
    const auto reset=cam::Select<true>(&p.screen,"camera",59,"melee",&p.resetSelector,nullptr,nullptr);
    Check(reset==&p.result&&GetLastError()==291,"the post-failure reset still returns from stock");
    SetLastError(731);
}

inline void Exercise(native::State& actors){
    Probe p{actors};probe=&p;
    const auto oldSet=cam::nativeSet;
    const auto oldUpdate=cam::nativeUpdate;
    const auto current=nav::current,previous=nav::previous,constructing=nav::constructing;
    nav::current={};nav::previous={};nav::constructing={};
    cam::nativeSet=&StockSelection;cam::nativeUpdate=&StockUpdate;
    Check(cam::remoteUpdates.Prepare(),"the failed-run camera fixture has an update scope");
    const auto call=[&](std::uintptr_t requester,bool skip,Change change=Change::None){
        const auto sets=p.selections,resets=p.resets,updates=p.updates;
        const auto premise=cam::failedRunPartnerSetsSkipped.load();
        p.expectedSkip=skip;p.change=change;
        SetLastError(79);
        cam::Update(&p,requester);
        Check(GetLastError()==731&&!cam::remoteUpdates.Any()&&p.updates==updates+1&&p.resets==resets+1&&
              p.selections==sets+(skip?0u:1u)&&cam::failedRunPartnerSetsSkipped.load()==premise+(skip?1u:0u),
              "the stock set and reset calls, completed update and premise count agree");
    };
    // PC1 forwarded eight completed partner sets followed by the ninth, interrupted stock call.
    standalone::enemies::worldActive=false;
    board::lifetime.Fail(1);
    call(actors.partner.address,false); // A seat without a recorded construction.
    nav::EndConstruction(actors.partner.address,nav::Self(actors.partner.address));
    standalone::guest_combat::activeHost=false;
    for(unsigned i=0;i<9;++i)call(actors.partner.address,true);
    const auto stats=cam::Stats();
    Check(stats.find("\"reason\":\"failed run partner active camera\",\"failedEncounter\":1")!=std::string::npos,
          "a post-failure camera refusal names the native encounter");
    call(actors.host.address,false);
    call(actors.other.address,false);
    call(0,false);
    native::Store(cam::mem::game+0x41227b0,actors.partner.Seat());
    call(actors.partner.address,false); // The physical seat takes precedence.
    native::Store(cam::mem::game+0x41227b0,actors.host.Seat());
    standalone::guest_combat::activeHost=true;
    standalone::enemies::worldActive=true;
    native_join::shared.actorAllowed=false;
    call(actors.partner.address,false); // A closed actor gate alone was not the recorded premise.
    standalone::enemies::worldActive=false;
    call(actors.partner.address,true);
    call(actors.partner.address,false,Change::ReplaceGeneration);
    native::Store(actors.partner.address+0x94,actors.partner.gen);
    native::Store(cam::mem::game+0x41227c0,actors.partner.Seat());
    call(actors.partner.address,false,Change::CloseBoard);
    call(actors.partner.address,false);
    native_join::shared.actorAllowed=true;
    standalone::enemies::worldActive=true;
    nav::current=current;nav::previous=previous;nav::constructing=constructing;
    cam::remoteUpdates.Close();cam::nativeSet=oldSet;cam::nativeUpdate=oldUpdate;probe=nullptr;
}
inline void Run(){
    native::NativeBoundary(&Exercise);
    std::puts("PASS r331 failed-run partner camera sets stop before stock while physical sets and stock resets complete");
}
}
