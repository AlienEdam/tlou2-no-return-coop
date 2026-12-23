#pragma once
#include "encounter_scoreboard.hpp"
#include <cmath>
#include <string>

namespace standalone::scoreboard {
struct AccuracyCell {
    unsigned count{UnknownAccuracy};
    std::array<char,64> text{'-'};
    bool operator==(const AccuracyCell&)const=default;
};
using AccuracyCells=std::array<AccuracyCell,2>; // Indexed by seat, including the displayed text in traces.

namespace section {
// The archive gives both templates a 100-unit row and contents a one-unit gap.
// All coordinates below are Menu2 units. No font or character width estimates.
inline constexpr unsigned Rows=4;
inline constexpr float Pitch=101.f,Height=Pitch*(Rows+1)-1.f;
inline constexpr const char* Titles[]{"Kills","Headshots","Accuracy","Revives"};
using Grid=std::array<std::array<std::string,2>,Rows>;
inline Grid Values(const Board& board,Seat local,const AccuracyCells& cellsBySeat={}){
    Grid cells;
    for(unsigned col=0;col<2;++col){
        const auto seat=col?Other(local):local;
        const auto n=Index(seat);
        const auto& p=board.player[n];
        cells[0][col]=std::to_string(board.kills[n]);
        cells[1][col]=std::to_string(p.head);
        cells[2][col]=cellsBySeat[n].count==board.accuracy[n]?cellsBySeat[n].text.data():"-";
        cells[3][col]=std::to_string(board.Revives(seat));
    }
    return cells;
}
struct Box {
    float left{},top{},right{},bottom{};
    float Height()const{return bottom-top;}
    float Width()const{return right-left;}
    bool Valid()const{
        return std::isfinite(left)&&std::isfinite(top)&&std::isfinite(right)&&std::isfinite(bottom)&&
               Width()>0&&Height()>0;
    }
};
inline bool Near(float a,float b){return std::fabs(a-b)<=1.f;}
struct Layout {
    Box group,list,mask,view,bar,contents;
    float scale{};
    bool Fits(float inset)const{
        if(!group.Valid()||!list.Valid()||!mask.Valid()||!view.Valid()||!bar.Valid()||!contents.Valid()||
           !std::isfinite(scale)||scale<=0||group.Height()/scale<Height+60+4*Pitch)return false;
        return Near(list.top,group.top+scale*inset)&&Near(list.bottom,group.bottom)&&
               Near(mask.top,list.top)&&Near(mask.bottom,list.bottom)&&
               Near(view.top,list.top+30*scale)&&Near(view.bottom,list.bottom-30*scale)&&
               Near(bar.top,list.top+64*scale)&&Near(bar.bottom,list.bottom-64*scale);
    }
    float BottomInset()const{return (list.bottom-contents.bottom)/scale;}
};
inline bool SameResult(const Display& before,const Display& after,Id token){
    return after.room&&after.capable&&!after.retired&&token&&token==after.token&&
           before.token==token&&before.room==after.room&&before.boardIndex==after.boardIndex&&before.local==after.local;
}
}
}
