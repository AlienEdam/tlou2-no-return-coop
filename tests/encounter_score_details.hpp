#pragma once
#include "encounter_scoreboard.hpp"
#include <memory>
#include "../src/failed_results_return.hpp"
#include "../src/encounter_outcome.hpp"

namespace score_details_tests {
using namespace standalone::scoreboard::details;
using standalone::scoreboard::Display;
using standalone::scoreboard::Id;
using standalone::scoreboard::Room;
using standalone::scoreboard::Values;
using encounter_score_tests::Require;
namespace fb=standalone::failed_board;
namespace eo=standalone::encounter_outcome;
using encounter_start::Sid;

struct UI {
    standalone::scoreboard::Ledger ledger;
    Life parent{},retired{},previous{},gone{};
    bool write{true},oldReadable{true};
    std::string previousText;
    Id child{},painted{};
    unsigned created{},writes{},lookups{};
    bool lookup{true},capture{true},linked{true},fits{true},opacity{true},eligible{},hover{};
    std::string text;
    void End(Room room){ledger.End(room);}
    bool Live(const Tree& t)const{
        for(auto ref:{t.page,t.tab,t.group,t.title,t.description,t.modifiers})
            if(!ref||ref==retired)return false;
        return linked;
    }
    bool Gone(Site s)const{return s.group==gone;}
    bool Find(Site s,Id& result){
        ++lookups;
        if(!lookup)return false;
        result=parent==s.group?child:0;
        return true;
    }
    Id Spawn(const Tree& t){
        Require(!child,"one child in the stock group");
        parent=t.group;
        eligible=hover=true;text="resource default";
        return child=100+(++created);
    }
    void Empty(Id root){
        Require(root==child,"blank the named child at its current location");
        text.clear();
    }
    void Suppress(Site){}
    void Blank(Site s,Layout&){
        if(s.group==previous){if(oldReadable)previousText.clear();return;}
        if(!write)return;
        Id root{};
        if(Find(s,root)&&root)Empty(root);
    }
    void Paint(Id root,const Page& p,const Display& d,Layout&){
        Require(root==child&&parent==p.tree.group,"paint only the current child");
        painted=root;
        if(!capture)return;
        eligible=hover=false;
        if(!opacity||!fits){Empty(root);return;}
        const auto words=Values(d).Label(p.space.Width());
        if(write&&text!=words){text=words;++writes;}
    }
    void StockDestroy(){child=0;text.clear();}
};
inline Page SamplePage(){
    return {{{1,1},{2,1},{3,1},{4,1},{5,1},{6,1}},19,false,{100,300,700,900},{100,100,700,950}};
}
struct Visit {
    UI ui;
    Panel panel;
    Page page=SamplePage();
    Display d{{77,88,7,29},19,{},false,true,true,41};
    void Step(){panel.Frame(ui,d,d.token,false,page);}
};
inline void Creation(){
    for(bool moved:{true,false}){
        Visit v;auto& ui=v.ui;
        ui.capture=false;v.Step();
        Require(ui.child&&ui.text=="resource default"&&ui.hover&&ui.eligible,"no writes on unverified initial capture");
        if(moved)ui.child=500;
        else ui.StockDestroy();
        ui.lookup=false;v.Step();v.Step();
        Require(ui.created==1,"failed lookup does not authorize replacement");
        ui.lookup=ui.capture=true;v.Step();
        Require(ui.created==(moved?1u:2u)&&ui.painted==ui.child&&!ui.text.empty(),"move or removal under live group");
        const auto calls=ui.lookups;
        v.Step();Require(ui.lookups==calls+1&&ui.writes==1,"look up each frame and reuse unchanged text");
        ++v.d.token;++v.d.boardIndex;++v.page.index;
        v.d.board.kills[0]=4;v.Step();
        Require(ui.text.find("Kills   4 /")!=std::string::npos,"new board admitted without old address");
    }
    Visit lookup;lookup.ui.lookup=false;lookup.Step();
    Require(!lookup.ui.child,"unreadable name lookup never authorizes a spawn");
    Visit fault;fault.ui.opacity=false;fault.Step();fault.Step();
    Require(fault.ui.child&&fault.ui.text.empty()&&!fault.ui.eligible&&!fault.ui.hover,"empty throughout opacity failure");
    fault.ui.opacity=true;fault.Step();Require(!fault.ui.text.empty(),"preparation can recover");
    fault.ui.fits=fault.ui.opacity=false;fault.Step();
    Require(fault.ui.text.empty()&&fault.ui.created==1,"overflow clears text even when hide fails");
    for(auto member:{&Tree::page,&Tree::tab,&Tree::group,&Tree::title,&Tree::description,&Tree::modifiers}){
        Visit v;v.Step();v.ui.retired=v.page.tree.*member;
        v.Step();v.Step();v.Step();
        Require(v.ui.text.empty()&&v.ui.created==1,"unchanged generation retirement cannot churn");
        Visit early;early.ui.retired=early.page.tree.*member;early.Step();
        Require(!early.ui.child,"no initial attachment to retiring member");
    }
    Visit moved;moved.ui.linked=false;moved.Step();
    Require(!moved.ui.child,"detached details member refuses setup");
}
inline void Retry(){
    Visit v;v.Step();
    auto& ui=v.ui;
    const auto first=ui.child;
    const auto words=ui.text;
    ui.text="overwritten";v.Step();
    Require(ui.text==words&&ui.writes==2,"compare the actual label every frame");
    v.d.retired=true;v.d.capable=false;ui.lookup=false;v.Step();
    Require(ui.text==words&&ui.child==first,"missed departure lookup");
    ui.lookup=true;ui.write=false;v.Step();
    Require(ui.text==words,"failed empty write leaves a retry");
    ui.write=true;v.Step();Require(ui.text.empty()&&ui.created==1,"retirement retry without peer");
    ui.text=words;v.Step();Require(ui.text.empty(),"still empty after external changes");
    v.d.retired=false;v.d.capable=true;v.Step();
    ui.lookup=false;v.page.space={};v.Step();Require(ui.text==words,"missed overflow lookup");
    ui.lookup=true;v.Step();Require(ui.text.empty(),"overflow retries on surviving group");
    v.page=SamplePage();v.Step();Require(ui.text==words&&ui.child==first,"recovered space reuses label");

    // An unreadable old group must not block the new one or lose its empty target.
    ui.previous=ui.parent;ui.previousText=ui.text;ui.child=0;ui.parent={};ui.oldReadable=false;
    v.page.tree.group.slot=7;v.Step();
    Require(ui.created==2&&ui.text==words&&ui.previousText==words,"new group admitted independently");
    ui.oldReadable=true;v.Step();
    Require(ui.previousText.empty()&&ui.text==words&&ui.created==2,"both surviving groups reconciled");
    ui.gone=ui.previous;v.Step();Require(v.panel.sites.size()==1,"forget destroyed groups");
}
inline void Geometry(){
    const Box widget{100,300,700,900},clip{0,0,800,1000};
    const auto ink=Project(widget,600,600,{20,10,590,510});
    Require(ink==Box{120,310,690,810}&&Fits(widget,widget,ink,clip),"positioned text is inside the clip");
    Require(!Fits(widget,widget,ink,{0,0,680,1000}),"parent clips shifted text");
    for(const Box bad:{Box{20,10,610,510},Box{-5,0,555,530},Box{0,40,590,620},Box{0,-1,500,510},
                       Box{0,0,1200,900},Box{NAN,0,300,300}})
        Require(!Fits(widget,widget,Project(widget,600,600,bad),clip),"shifted or unreadable text rejected");
    Require(Project(widget,300,300,{10,20,250,260})==Box{120,340,600,820},"scaled glyph coordinates");
    Visit v;
    auto p=v.page;
    const auto values=Values(v.d);
    const auto words=values.Label(600);
    Require(values.Label(320)!=words&&values.Label(320).find("Headshots<br>")!=std::string::npos,
            "narrow panel breaks before the values");
    const Shape old{19,20},fresh{19,21};
    Layout layout{p.space.Width(),600,old,true};
    p.space.left+=10;p.space.right+=10;
    Require(!layout.Resized(p,600),"position only preserves line breaks");
    Require(layout.Resized(p,590),"a change of local scale needs reflow");
    p.space.right-=10;
    Require(words==values.Label(590)&&layout.Resized(p,600),"same words, narrower screen width");
    Require(Fits(p.space,p.space,Project(p.space,590,600,{5,5,400,500}),clip),"old ink could still fit");
    for(int i=0;i<20;++i)Require(!layout.Fresh(old,old),"delayed wrapping cannot reuse previous shape");
    Require(!layout.Fresh({},fresh)&&!layout.Fresh(fresh,old)&&layout.Fresh(fresh,fresh)&&
            !Fits(p.space,p.space,Project(p.space,590,600,{5,5,400,660}),clip),"new taller wrapping overflows");
}
inline void Visibility(eo::Event result,bool briefReveal){
    using standalone::scoreboard::Seat;
    using standalone::scoreboard::Kind;
    constexpr Room room{77,88,7,29};
    constexpr Id ellie=0x1cc6fc12c1d5e5cdULL,abby=0xfc149e83ee04ed53ULL;
    UI ui;
    auto journal=std::make_unique<eo::Journal>();
    journal->Begin(50,room.start,90,{});
    const auto token=journal->ScoreToken(room.start);
    ui.ledger.Begin(room,Seat::Host,19,ellie,token);
    Require(ui.ledger.Receive({Kind::Offer,Seat::Guest,room,1}),"paired guest");
    ui.ledger.Shot(room,true,false);ui.ledger.Shot(room,false,true);
    journal->Note(token,result,{});
    fb::ResultInputs r{};
    r.scoreVisible=true;r.post=Sid("show-score");r.page=Sid("default");
    r.tab=Sid("animating-post");r.tabAnimating=true;r.waitingAnimation=true;
    // Sample only visibility. There is no physical list, Bonus section or Skip dispatch.
    Page page=SamplePage();
    Panel panel;
    auto step=[&](Id,int position=1,int pending=0,bool pendingKnown=true){
        const Page sample=fb::ScoreDetailsVisible(r,position,pendingKnown,pending)?page:Page{};
        panel.Frame(ui,ui.ledger.View(),journal->ScoreToken(room.start),journal->AwaitingScore(token),sample);
    };
    step(1);
    if(!briefReveal){step(50);step(100);}
    Require(!ui.child&&!ui.ledger.View().ending,"hidden while navigation is unavailable");
    r.tab=Sid("navigation");r.tabAnimating=false;r.waitingAnimation=false;
    step(150,1,1);Require(!ui.child&&!ui.ledger.View().ending,"pending page");
    step(160,1,0,false);Require(!ui.child&&!ui.ledger.View().ending,"unreadable count is not zero");
    step(200);step(220);
    Require(ui.created==1&&ui.text=="Ellie / P2<br>Kills   0 / -<br>Headshots   1 / -<br>Accuracy   100.0% / -<br>Revives   - / -","missing partner and unknown combined totals");
    const auto first=ui.child;
    standalone::scoreboard::Packet final{Kind::Personal,Seat::Guest,room,2};
    final.ended=true;final.board.player[1]={abby,3,2,1,2};
    Require(ui.ledger.Receive(final),"late partner final");
    step(700);step(800);
    Require(ui.text=="Ellie / Abby<br>Kills   0 / 0<br>Headshots   1 / 1<br>Accuracy   100.0% / 66.7%<br>Revives   2 / 0"&&
            ui.child==first&&ui.writes==2,"final in place without heading");
    page.index=13;++page.tree.tab.generation;step(1000,0);
    Require(ui.text.empty()&&ui.child==first,"another dictionary tab clears the original");
    page.index=19;--page.tree.tab.generation;step(1100);
    r.infoVisible=true;step(1200);Require(ui.text.empty(),"Info");
    r.infoVisible=false;r.pageRun=true;step(1300,6);Require(ui.text.empty(),"Run");
    r.pageRun=false;step(1400);step(2100);
    Require(ui.child==first&&!ui.text.empty()&&ui.created==1,"return to the same stock child");
    ui.fits=false;step(2200);Require(ui.text.empty(),"large type");
    ui.fits=true;page.tree.title.generation=0;step(2300);Require(ui.text.empty(),"missing weak handle");
    page.tree.title.generation=2;step(2400);
    Require(ui.created==1&&!ui.text.empty(),"replaced title keeps the same group");
    ui.StockDestroy();++page.tree.group.generation;step(3050);step(3100);
    Require(ui.created==2&&!ui.text.empty(),"stock group replacement gets one new label");
    if(briefReveal)ui.ledger.Retire(room);
    else journal->Note(token,eo::Event::PostFlow,{});
    step(3500);Require(ui.child&&ui.text.empty(),"Next or retirement empties the still-live label");
    ui.StockDestroy();++page.tree.tab.generation;step(3700);
    Require(!ui.child&&ui.created==2,"retired board cannot bind a replacement");
}
inline void Run(){
    for(auto result:{eo::Event::Complete,eo::Event::RunFailed,eo::Event::ObjectiveFailed})
        for(bool briefReveal:{false,true})Visibility(result,briefReveal);
    Creation();Retry();Geometry();
    using standalone::scoreboard::Seat;
    using standalone::scoreboard::Kind;
    constexpr Room room{31,32,15,1};
    UI ui;Panel panel;
    ui.ledger.Begin(room,Seat::Guest,0,0,88);
    standalone::scoreboard::Packet live{Kind::Board,Seat::Host,room,1};
    live.board.player[0]={0xfc149e83ee04ed53ULL,10,7,3,1};
    Require(ui.ledger.Receive(live),"authenticated host name");
    ui.ledger.End(room);
    const Box tab{0,100,3300,1950},group{1500,200,3100,1800},title{1600,300,3000,400};
    const auto space=Space(tab,group,title,{1600,460,3000,650},{1600,660,3000,870});
    const auto m=Margins(group,space);
    Require(m[1]>title.Height()&&m[3]>0&&group.left+m[0]==space.left&&group.top+m[1]==space.top&&
            group.right-m[2]==space.right&&group.bottom-m[3]==space.bottom,"inset inside group below title");
    Page p{{{10,1},{11,1},{12,1},{13,1},{14,1},{15,1}},0,false,space,group};
    panel.Frame(ui,ui.ledger.View(),89,false,p);
    Require(!ui.child,"another result token cannot borrow the page");
    panel.Frame(ui,ui.ledger.View(),88,false,p);
    Require(ui.text=="Abby / P2<br>Kills   - / -<br>Headshots   - / 0<br>Accuracy   - / -<br>Revives   - / -","disconnected host, no stale or invented totals");
    p.closed=true;panel.Frame(ui,ui.ledger.View(),88,false,p);
    Require(ui.text.empty(),"closed board clears remaining text");
    Require(space.top>870&&!Space(tab,group,title,{1600,440,3000,1700}).Valid(),"modifiers and long explanation");
    std::puts("PASS native Statistics details lookup, reflow, empty fallback and late totals");
}
}
