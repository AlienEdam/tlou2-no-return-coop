#pragma once
#include "join_editor.hpp"

namespace r260_join_caret_tests {
inline void Run() {
    using namespace r258_join_editor_tests;
    editor::CaretVisibility visibility;
    unsigned writes{};
    std::uintptr_t target{};
    bool visible{};
    auto update=[&](std::uintptr_t widget,bool editing) {
        visibility.Update(widget,editing,[&](std::uintptr_t id,bool show) {
            ++writes;
            target=id;
            visible=show;
        });
    };
    update(0,false);
    for(unsigned frame=0;frame<180;++frame)update(17,true);
    Require(writes==0,"a focused stock caret can play every frame of its own pulse");
    update(17,false);
    update(17,false);
    Require(writes==1&&target==17&&!visible,"losing window focus hides the caret once");
    update(17,true);
    update(17,true);
    Require(writes==2&&target==17&&visible,"returning to the same editor restores the stock caret once");
    update(17,false);
    update(19,false);
    Require(writes==4&&target==19&&!visible,"a replacement caret is hidden while the window is inactive");
    update(0,false);
    update(19,true);
    Require(writes==4,"a closed and reopened editor owns its new caret even at a reused address");

    Field field;
    Screen screen{field};
    editor::Pointer pointer;
    screen.pointer={100,240};
    Require(pointer.Poll(1,false,screen,true)&&field.Cursor().caret==0,"the empty address accepts its first click");
    field.Type(L'1');
    field.Replace("10.22.5",{});
    screen.pointer={136,240};
    Require(pointer.Poll(2,false,screen,true)&&field.Cursor().caret==3,"click places the caret after the IP separator");
    field.Type(L'9');
    Require(field.Text()=="10.922.5"&&field.Cursor().caret==4,"typing inserts at the visible glyph boundary");
    editor::Point point{};
    Require(editor::CanvasPoint(1280,720,2560,1440,point)&&point.x==1920&&point.y==1080,
        "the reported 1440p viewport maps to native GUI coordinates");
    std::cout<<"PASS r260 Join Run retains the stock fading caret through editing and window focus changes\n";
}
}
