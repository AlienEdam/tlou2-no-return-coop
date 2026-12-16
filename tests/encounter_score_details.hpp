#pragma once
#include "encounter_scoreboard.hpp"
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
    unsigned created{},removed{},spoken{},writes{};
    Life child{};
    bool blocked{},visible{},busy{},missing{},fits{true};
    std::string text,speech;
    void End(Room r){ledger.End(r);}
    bool Gone(const Tree&,Life)const{return missing;}
    bool Remove(Life label){
        Require(label==child,"never remove replacement widget");
        visible=false;
        if(blocked)return false;
        ++removed;child={};text.clear();missing=false;return true;
    }
    void Hide(Life label){Require(child==label,"hide owned label");visible=false;}
    Life Create(const Tree& t){
        Require(!child&&t,"only one child per board");
        child={99,++created};return child;
    }
    bool Paint(Life label,const Page&,const Display& d){
        Require(label==child,"paint only owned label");
        const auto value=Values(d).Label();
        if(text!=value){++writes;text=value;}
        visible=fits;return visible;
    }
    bool Speak(const standalone::scoreboard::Summary& s){
        if(busy)return false;
        Require(visible,"hidden text is silent");++spoken;speech=s.Speech();return true;
    }
};

inline void Board(eo::Event result,bool skip){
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
    // Deliberately no Bonus or list model. Tab position 1 maps to dictionary key 19.
    Page page{{{1,1},{2,1},{3,1},{4,1},{5,1},{6,1}},19,false,{100,300,700,900},{100,100,700,155}};
    Owner owner;
    auto step=[&](Id now,int position=1,int pending=0){
        const Page sample=fb::ScoreDetailsVisible(r,position,pending)?page:Page{};
        owner.Frame(ui,ui.ledger.View(),journal->ScoreToken(room.start),journal->AwaitingScore(token),sample,now);
    };
    step(1);
    if(!skip){step(50);step(100);}
    Require(!ui.child&&!ui.ledger.View().ending,"do not interfere with reveal or skip");
    r.tab=Sid("navigation");r.tabAnimating=false;r.waitingAnimation=false;
    step(150,1,1);Require(!ui.child,"pending page");
    step(200);step(220);
    Require(ui.visible&&ui.created==1&&ui.text=="Ellie / P2<br>Kills   0 / -<br>Headshots   1 / -<br>Accuracy   100.0% / -<br>Revives   - / -","missing partner and unknown combined totals");
    const auto first=ui.child;
    standalone::scoreboard::Packet final{Kind::Personal,Seat::Guest,room,2};
    final.ended=true;final.board.player[1]={abby,3,2,1,2};
    Require(ui.ledger.Receive(final),"late partner final");
    ui.busy=true;step(700);Require(ui.spoken==0,"stock voice has priority");
    ui.busy=false;step(800);step(900);
    Require(ui.text=="Ellie / Abby<br>Kills   0 / 0<br>Headshots   1 / 1<br>Accuracy   100.0% / 66.7%<br>Revives   2 / 0"&&
            ui.child==first&&ui.writes==2&&ui.spoken==1&&ui.speech.find("Abby.")!=std::string::npos,"final in place, no heading, one reading");
    page.index=13;++page.tree.tab.generation;step(1000,0);
    Require(!ui.visible&&ui.child==first,"another dictionary tab hides, keeps original");
    page.index=19;--page.tree.tab.generation;step(1100);
    r.infoVisible=true;step(1200);Require(!ui.visible,"Info");
    r.infoVisible=false;r.pageRun=true;step(1300,6);Require(!ui.visible,"Run");
    r.pageRun=false;step(1400);step(2100);
    Require(ui.child==first&&ui.visible&&ui.spoken==1&&ui.writes==2,"return without duplicate or replay");
    ui.fits=false;step(2200);Require(!ui.visible,"large type");
    ui.fits=true;page.tree.title.generation=0;step(2300);Require(!ui.visible,"missing weak handle");
    page.tree.title.generation=2;ui.blocked=true;step(2400);step(2500);
    Require(ui.created==1&&!ui.visible,"failed cleanup blocks duplicates");
    ui.blocked=false;step(2600);step(3000);
    Require(ui.removed==1&&ui.created==2&&ui.spoken==1&&ui.visible,"rebuilt group, same result");
    ui.missing=true;step(3200);Require(ui.created==3&&ui.removed==2,"lost leaf lifetime");
    ui.blocked=true;
    if(skip)ui.ledger.Retire(room);
    else journal->Note(token,eo::Event::PostFlow,{});
    step(3500);++page.tree.tab.generation;step(3700);
    Require(!ui.visible&&ui.created==3&&ui.spoken==1,"blocked retirement cannot show old data on replacement");
    ui.blocked=false;step(3800);
    Require(!ui.child&&ui.removed==3&&ui.spoken==1,"Next or retired results cannot bind replacements");
}
inline void Run(){
    for(auto result:{eo::Event::Complete,eo::Event::RunFailed,eo::Event::ObjectiveFailed})
        for(bool skip:{false,true})Board(result,skip);
    using standalone::scoreboard::Seat;
    using standalone::scoreboard::Kind;
    constexpr Room room{31,32,15,1};
    UI ui;Owner owner;
    ui.ledger.Begin(room,Seat::Guest,0,0,88);
    standalone::scoreboard::Packet live{Kind::Board,Seat::Host,room,1};
    live.board.player[0]={0xfc149e83ee04ed53ULL,10,7,3,1};
    Require(ui.ledger.Receive(live),"authenticated host name");
    ui.ledger.End(room);
    const Box tab{0,100,3300,1950},group{1500,200,3100,1800},title{1600,300,3000,400};
    const auto space=Space(tab,group,title,{1600,460,3000,650},{1600,660,3000,870});
    const auto m=Margins(title,space);
    Require(m[1]>title.Height()&&m[3]<0&&title.left+m[0]==space.left&&title.top+m[1]==space.top&&
            title.right-m[2]==space.right&&title.bottom-m[3]==space.bottom,"below the title despite anchor clamping");
    Page p{{{10,1},{11,1},{12,1},{13,1},{14,1},{15,1}},0,false,space,title};
    owner.Frame(ui,ui.ledger.View(),89,false,p,1);
    Require(!ui.child,"another result token cannot borrow the page");
    for(auto now:{1u,2100u,4500u})owner.Frame(ui,ui.ledger.View(),88,false,p,now);
    Require(ui.spoken==1&&ui.text=="Abby / P2<br>Kills   - / -<br>Headshots   - / 0<br>Accuracy   - / -<br>Revives   - / -","disconnected host, no stale or invented totals");
    p.closed=true;owner.Frame(ui,ui.ledger.View(),88,false,p,4700);
    Require(!ui.child,"closed board removes immediately");
    Require(space.top>870&&Fits(space,space,820,410)&&!Fits(space,space,2400,400)&&!Fits(space,space,360,1500)&&
            !Fits(space,space,NAN,150)&&!Space(tab,group,title,{1600,440,3000,1700}).Valid(),"modifier, width, scale and long translation");
    std::puts("PASS native Statistics details ownership, fit, late totals, departures and narration");
}
}
