#pragma once

namespace standalone::coop_time {
// Each operation supplies the observations it actually needs. For example,
// opening a menu needs a page, applying a clock does not. A missing input can
// veto this operation, never end a preparation or retire a visible page.
struct Inputs {
    bool room=true,player=true,manager=true,script=true,clock=true,hud=true,page=true;
    constexpr bool Valid()const{return room&&player&&manager&&script&&clock&&hud&&page;}
};
} // namespace standalone::coop_time
