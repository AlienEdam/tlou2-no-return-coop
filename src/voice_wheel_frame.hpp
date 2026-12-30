#pragma once
#include "voice_wheel.hpp"
#include <Windows.h>

// One script update of the wheel. World makes the game calls, so tests can run the
// same steps with pauses, loads, open pages and faults.
namespace standalone::voice_wheel {
enum class Block:unsigned {None,Held,Scene,Paused,Window,Page,OtherWheel,Count};
inline constexpr const char* BlockNames[]{"none","held","scene","paused","window","page","other_wheel"};
static_assert(std::size(BlockNames)==static_cast<unsigned>(Block::Count));

template<class World> class Frame {
    static constexpr Id LoadMs=5000;
    static constexpr unsigned Tries=600,FaultCost=100; // About ten seconds of updates, or six faults.
    Control control_;
    bool shown_{},laid_{},visible_{};
    unsigned hover_{~0u},scene_{},tries_{};
    Id asked_{},cursorOn_{},last_{};

    // Widget calls are only safe while the level runs.
    bool Safe(World& w,bool held)const{return !held&&w.Playing()&&!w.Paused();}
    Block Blocked(World& w,bool held)const{
        return held?Block::Held:!w.Playing()?Block::Scene:w.Paused()?Block::Paused:!w.Window()?Block::Window:
            w.PageOpen()?Block::Page:w.OtherWheel()?Block::OtherWheel:Block::None;
    }
    bool Drawn(World& w,unsigned character,const Output& out,Id now){
        tries_=Tries;
        const auto root=w.Root();
        if(!root){
            laid_=false;
            if(!asked_||now-asked_>=LoadMs){asked_=now;shown_=true;w.SpawnRoot();}
            return false;
        }
        asked_=0;shown_=true;
        if(!w.Loaded())return false; // The menu can take a few frames to load.
        w.Show();
        if(!laid_){w.Layout(character);laid_=true;hover_=~0u;}
        if(cursorOn_!=root){cursorOn_=root;w.SpawnCursor();}
        if(hover_!=out.hover){hover_=out.hover;w.Mark(character,out.hover);}
        w.Aim(out.x,out.y);
        return w.Visible();
    }
    bool Draw(World& w,unsigned character,const Output& out,Id now){
        __try{return Drawn(w,character,out,now);}
        __except(EXCEPTION_EXECUTE_HANDLER){w.Fault();return false;}
    }
    // The game can miss its own menu for an update, for example right after a pause.
    // Only a menu that reads as hidden is finished, so this tries again, but not forever.
    void Clear(World& w){
        laid_=false;
        bool gone{};unsigned cost=1;
        __try{gone=w.Root()&&w.Hide();}
        __except(EXCEPTION_EXECUTE_HANDLER){w.Fault();cost=FaultCost;}
        tries_=tries_>cost?tries_-cost:0;
        if(gone||!tries_){shown_=false;asked_=0;}
    }
    // A wheel left over from before a pause goes on the first safe update after it.
    void Close(World& w,bool held){
        w.Steer(0);visible_=false;
        if(shown_&&Safe(w,held))Clear(w);
    }
public:
    void Step(World& w,Id now,bool held){
        if(!w.Available()){Close(w,held);return;}
        Input in;in.now=now;in.key=w.Key();
        if(!in.key&&!control_.Open()){control_.Step(in);Close(w,held);return;}
        const auto block=Blocked(w,held);
        const bool wasOpen=control_.Open();
        in.usable=block==Block::None&&(!wasOpen||w.Scene()==scene_);
        in.cancel=w.Cancel();in.visible=visible_;
        if(in.usable)in.character=w.Character();
        w.Mouse(wasOpen,in.dx,in.dy);
        const auto out=control_.Step(in);
        if(!in.usable)w.Refused(block);
        if(out.open){
            if(!wasOpen){scene_=w.Scene();w.Opened();}
            w.Steer(now+100); // Keeps the camera still, and lets go by itself.
            visible_=Draw(w,in.character,out,now);
            if(!w.Available())Close(w,held);
            return;
        }
        Close(w,held);
        if(!out.speak)return;
        const auto* line=voice_lines::Choose(in.character,out.speak-1,static_cast<unsigned>(now*2654435761u>>7),last_);
        if(line&&w.Speak(*line,out.speak,now))last_=line->take;
    }
};
}
