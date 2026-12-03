// Included after the stock script adapter. The board hook has already verified
// this process's fresh run structure and the exact imported practice node.
inline bool PracticeMatches(void* context){
    if(!context||!practice::room.token)return false;
    GameNatives game{context};const auto run=game.Capture();
    if(!run.readable||run.noReturn!=1||run.active!=1||!run.structure||run.structure!=practice::room.structure)return false;
    std::uint64_t task{};
    return r15_context::CurrentTask(gameBase,task)&&practice::room.Enter(run.structure,task);
}
inline void PracticeFrame(void* context,std::uint64_t symbol,bool held,std::uint64_t now){
    GameNatives stock{context};const auto run=stock.Capture();
    if(!run.readable)return;
    if(run.noReturn!=1||run.active!=1||run.structure!=practice::room.structure){if(practice::ActiveRoom())practice::room.Bind(0);return;}
    if(symbol!=practice::RoomTask){if(practice::ActiveRoom())practice::room.Bind(0);return;}
    if(!practice::room.Enter(run.structure,symbol)||held)return;
    static std::uint64_t checked{};if(checked&&now>=checked&&now-checked<50)return;checked=now;
    if(!practice::RunnerId()){practice::room.Retry(native_join::native::game);if(!practice::RunnerId())return;}
    practice::Body runner;float before{},maximum{};if(!practice::room.ReadBody(0,runner,before,maximum)||before<=0||before>=maximum-.01f)return;
    auto due=practice::room.healAt.load();if(!due){practice::room.healAt.compare_exchange_strong(due,now+500);return;}
    if(now<due||!practice::room.Live(runner.token))return;
    enemies::Game game{context};game.SetHealth(runner.actor.id,maximum);
    practice::Body readback;float after{},cap{};
    if(!game.Faulted()&&practice::room.ReadBody(runner.component,readback,after,cap)&&readback.token==runner.token&&
       readback.actor==runner.actor&&after>=maximum-.01f){++practice::room.refills;practice::room.healAt=0;
        runner_trace::Push(runner_trace::Kind::Health,2,runner.actor.id,0,0,{before,after,maximum-before});}
}
