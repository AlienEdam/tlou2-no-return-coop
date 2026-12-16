#pragma once
#include "encounter_scoreboard.hpp"
#include "lib/action-follow/look_catalog.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

namespace standalone::scoreboard {
inline std::string PlayerName(Id look,Seat seat){
    const auto* entry=nr::FindLook(look);
    if(!entry)return seat==Seat::Host?"P1":"P2";
    const std::string_view label=entry->name;
    std::string name(label.substr(0,label.find('-')));
    name.front()=char(name.front()-'a'+'A');
    return name;
}
inline std::string Accuracy(const Personal& p){
    if(!p.fired)return "-";
    // One stock shot can hit several targets. Retain the original counts.
    const auto tenth=(Id(p.hit)*1000+p.fired/2)/p.fired;
    return std::to_string(tenth/10)+"."+std::to_string(tenth%10)+"%";
}
struct Summary {
    using Pair=std::array<std::string,2>;
    Pair names;
    std::array<Pair,4> rows;
    static constexpr const char* titles[]{"Kills","Headshots","Accuracy","Revives"};
    std::string Label()const{
        std::string text=names[0]+" / "+names[1];
        for(unsigned i=0;i<rows.size();++i)
            text+="<br>"+std::string(titles[i])+"   "+rows[i][0]+" / "+rows[i][1];
        return text;
    }
    std::string Speech()const{
        std::string text;
        for(unsigned n=0;n<2;++n){
            text+=names[n]+". ";
            for(unsigned i=0;i<rows.size();++i)
                text+=std::string(titles[i])+" "+(rows[i][n]=="-"?"unavailable":rows[i][n])+". ";
        }
        return text;
    }
};
inline Summary Values(const Display& d){
    Summary s;
    for(unsigned n=0;n<2;++n){
        const auto seat=static_cast<Seat>(n);
        const auto& p=d.board.player[n];
        const bool own=d.ending&&seat==d.local;
        s.names[n]=PlayerName(p.look,seat);
        s.rows[0][n]=d.ready||(own&&seat==Seat::Host)?std::to_string(d.board.kills[n]):"-";
        s.rows[1][n]=d.ready||own?std::to_string(p.head):"-";
        s.rows[2][n]=d.ready||own?Accuracy(p):"-";
        // A revive also needs the other player's confirmed restoration.
        s.rows[3][n]=d.ready?std::to_string(d.board.Revives(seat)):"-";
    }
    return s;
}

namespace details {
struct Box {
    float left{},top{},right{},bottom{};
    float Width()const{return right-left;}
    float Height()const{return bottom-top;}
    bool Valid()const{
        return std::isfinite(left)&&std::isfinite(top)&&std::isfinite(right)&&std::isfinite(bottom)&&
               Width()>0&&Height()>0;
    }
    bool Contains(Box b)const{
        return Valid()&&b.Valid()&&left<=b.left+1&&top<=b.top+1&&right+1>=b.right&&bottom+1>=b.bottom;
    }
    bool operator==(const Box&)const=default;
};
// ScreenQuad uses the 2160-unit Menu2 canvas. Keep the lower band for grade and prompts.
inline Box Space(Box tab,Box group,Box title,Box description,Box modifiers={}){
    if(!tab.Valid()||!group.Valid()||!title.Valid()||!description.Valid())return {};
    const float top=(std::max)({title.bottom,description.bottom,modifiers.bottom})+32.f;
    const Box region{(std::max)({tab.left,group.left,description.left}),top,
                     (std::min)({tab.right,group.right,description.right}),
                     (std::min)({tab.bottom,group.bottom,1720.f})-12.f};
    return region.Valid()?region:Box{};
}
// Native anchors clamp to [0,1]. Stretch to the title, then inset its four
// edges in canvas units. Negative right/bottom margins extend beyond the title.
inline std::array<float,4> Margins(Box title,Box space){
    return {space.left-title.left,space.top-title.top,title.right-space.right,title.bottom-space.bottom};
}
inline bool Fits(Box space,Box actual,float width,float height){
    return space.Contains(actual)&&std::isfinite(width)&&std::isfinite(height)&&
           width>0&&height>0&&width+4<=actual.Width()&&height+4<=actual.Height();
}
struct Life {
    Id slot{};unsigned generation{};
    explicit operator bool()const{return slot&&generation;}
    bool operator==(const Life&)const=default;
};
struct Tree {
    Life page,tab,group,title,description,modifiers;
    explicit operator bool()const{return page&&tab&&group&&title&&description&&modifiers;}
    bool operator==(const Tree&)const=default;
};
struct Result {
    Room room{};Id token{};unsigned index{};
    bool operator==(const Result&)const=default;
};
struct Page {
    Tree tree{};
    int index{-1};
    bool closed{};
    Box space{},anchor{};
};
enum class Action {Remove,Hide,End,Show};
inline Action Decide(const Display& d,Id token,bool awaiting,const Page& page){
    if(!d.room||!d.capable||d.retired||!token||d.token!=token||page.closed)return Action::Remove;
    if(page.index<0||unsigned(page.index)!=d.boardIndex)return Action::Hide;
    if(!d.ending&&!d.ready)return awaiting?Action::End:Action::Hide;
    return page.tree&&page.space.Valid()&&page.anchor.Valid()?Action::Show:Action::Hide;
}

// All native mutations are confined to the owned label. A hidden tab keeps its
// child. An unresolved removal blocks a replacement, even after retirement.
struct Owner {
    Life label{};
    Tree tree{};
    Result bound{},spoken{};
    Id visibleSince{},nextSpeech{},nextCreate{};
    Tree attempted{};
    Result attemptedKey{};
    template<class UI> void Frame(UI& ui,const Display& d,Id token,bool awaiting,const Page& page,Id now){
        const Result key{d.room,d.token,d.boardIndex};
        const auto action=Decide(d,token,awaiting,page);
        if(action==Action::End)ui.End(d.room);
        const bool replaced=page.index>=0&&unsigned(page.index)==d.boardIndex&&page.tree&&tree!=page.tree;
        if(label&&(action==Action::Remove||bound!=key||replaced||ui.Gone(tree,label))){
            visibleSince=0;
            if(!ui.Remove(label))return;
            label={};tree={};bound={};
        }
        if(action!=Action::Show){
            if(label)ui.Hide(label);
            visibleSince=0;
            return;
        }
        if(!label){
            if(attemptedKey==key&&attempted==page.tree&&now<nextCreate)return;
            attemptedKey=key;attempted=page.tree;
            label=ui.Create(page.tree);
            if(!label){nextCreate=now+1000;return;}
            nextCreate=0;
            tree=page.tree;bound=key;
        }
        if(!ui.Paint(label,page,d)){
            ui.Hide(label);visibleSince=0;return;
        }
        if(!visibleSince)visibleSince=now;
        // Give the final exchange and stock introduction time to finish.
        if(spoken!=key&&now>=visibleSince+(d.ready?350u:2000u)&&now>=nextSpeech){
            if(ui.Speak(Values(d)))spoken=key;
            else nextSpeech=now+100;
        }
    }
};
}
}
