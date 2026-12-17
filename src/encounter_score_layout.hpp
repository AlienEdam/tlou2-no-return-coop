#pragma once
#include "encounter_scoreboard.hpp"
#include "lib/action-follow/look_catalog.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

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
    std::string Label(float width)const{
        if(!std::isfinite(width)||width<=0)return {};
        std::string text=names[0]+" / "+names[1];
        for(unsigned i=0;i<rows.size();++i){
            const std::string_view title=titles[i];
            const auto pair=rows[i][0]+" / "+rows[i][1];
            // Prefer a break before the pair on narrow panels. This is a
            // spacing estimate only. Menu2 measures the actual glyphs.
            const auto columns=title.size()+3+pair.size();
            text+="<br>";text+=title;
            text+=float(columns)*24.f>width?"<br>":"   ";
            text+=pair;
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
        return Valid()&&b.Valid()&&left<=b.left&&top<=b.top&&right>=b.right&&bottom>=b.bottom;
    }
    bool operator==(const Box&)const=default;
};
// ScreenQuad uses the 2160-unit Menu2 canvas. Keep the lower band for grade and prompts.
struct Clearance {
    Box tab{},group{},title{},description{},modifiers{},edges{};
    bool visible{};
    const char* rejection{};
    Box descriptionInk{},titleInk{},recovered{};
    const char* measurement{};
    Box Check(){
        edges={(std::max)({tab.left,group.left,description.left}),
               (std::max)({title.bottom,description.bottom,visible?modifiers.bottom:0.f})+32.f,
               (std::min)({tab.right,group.right,description.right}),
               (std::min)({tab.bottom,group.bottom,1720.f})-12.f};
        rejection=!tab.Valid()?"invalid tab":!group.Valid()?"invalid group":
            !title.Valid()?"invalid title":!description.Valid()?"invalid description":
            visible&&!modifiers.Valid()?"invalid visible modifiers":
            edges.left>=edges.right?"no horizontal overlap":
            edges.top>=edges.bottom?(visible&&modifiers.bottom+32.f>=edges.bottom?"modifiers consume gap":
                title.bottom+32.f>=edges.bottom?"title consumes gap":"description consumes gap"):nullptr;
        return rejection?Box{}:edges;
    }
};
inline Box Space(Box tab,Box group,Box title,Box description,Box modifiers={}){
    return Clearance{tab,group,title,description,modifiers,{},modifiers.Valid()}.Check();
}
// Inset all four sides inside the details group, without crossing a title clip.
inline std::array<float,4> Margins(Box group,Box space){
    return {space.left-group.left,space.top-group.top,group.right-space.right,group.bottom-space.bottom};
}
// Local XY corners are relative to the text widget. Project both corners
// before testing containment. A narrow but shifted line can still overflow.
inline Box Project(Box widget,float width,float height,Box local){
    if(!widget.Valid()||!local.Valid()||!std::isfinite(width)||!std::isfinite(height)||
       width<=0||height<=0||local.left<0||local.top<0||local.right>width||local.bottom>height)return {};
    const float sx=widget.Width()/width,sy=widget.Height()/height;
    return {widget.left+sx*local.left,widget.top+sy*local.top,
            widget.left+sx*local.right,widget.top+sy*local.bottom};
}
inline bool Fits(Box space,Box widget,Box ink,Box clip){
    return space.Contains(widget)&&widget.Contains(ink)&&space.Contains(ink)&&clip.Contains(ink);
}
struct Shape {
    Id slot{},generation{};
    bool operator==(const Shape&)const=default;
};
struct Life {
    Id slot{};unsigned generation{};
    explicit operator bool()const{return slot&&generation;}
    bool operator==(const Life&)const=default;
};
struct Tree {
    Life page,tab,group,title,description,modifiers;
    explicit operator bool()const{return page&&tab&&group&&title&&description&&modifiers;}
};
struct Page {
    Tree tree{};
    int index{-1};
    bool closed{};
    Box space{},anchor{};
};

// Track only stock widgets. Each surviving details group has a desired
// value every frame, even after the result or the peer has gone away.
struct Site {
    Life page,tab,group;
    bool operator==(const Site&)const=default;
};
struct Layout {
    float screenWidth{},width{};
    Shape prior{};
    bool pending{true},measuring{},clearing{};
    Shape clipped{};
    std::string clippedWords{};
    bool Resized(const Page& p,float localWidth)const{
        return width!=localWidth||screenWidth!=p.space.Width();
    }
    bool Fresh(Shape before,Shape after)const{
        return before.slot&&before.generation&&before==after&&before!=prior;
    }
};
struct Panel {
    // A missed observation cannot erase which text run preceded a write.
    // Remember it with the stock site until that site is actually gone.
    struct Entry {Site site;Layout layout{};};
    std::vector<Entry> sites;
    template<class UI> void Frame(UI& ui,const Display& d,Id token,bool awaiting,const Page& p){
        const bool selected=d.room&&d.capable&&!d.retired&&token&&d.token==token&&!p.closed&&
                            p.index>=0&&unsigned(p.index)==d.boardIndex;
        if(selected&&!d.ending&&!d.ready&&awaiting)ui.End(d.room);
        const bool show=selected&&(d.ending||d.ready)&&p.tree&&p.space.Valid()&&p.anchor.Valid()&&ui.Live(p.tree);
        const Site here=show?Site{p.tree.page,p.tree.tab,p.tree.group}:Site{};
        std::erase_if(sites,[&](const Entry& e){return e.site!=here&&ui.Gone(e.site);});
        Layout* layout=nullptr;
        for(auto& e:sites){
            if(e.site==here){layout=&e.layout;continue;}
            e.layout.pending=true;
            ui.Blank(e.site,e.layout);
        }
        if(!show)return;
        if(!layout)layout=&sites.emplace_back(Entry{here}).layout;
        Id root{};
        if(!ui.Find(here,root)){layout->pending=true;ui.Suppress(here);return;}
        if(!root){
            *layout={};
            root=ui.Spawn(p.tree);
            if(!root)return;
        }
        ui.Paint(root,p,d,*layout);
    }
};
}
}
