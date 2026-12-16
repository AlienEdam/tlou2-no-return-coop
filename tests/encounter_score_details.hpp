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
    unsigned created{},removed{},spoken{},writes{},attached{},queued{};
    Life child{};
    bool blocked{},visible{},busy{},missing{},fits{true},lookup{true},capture{true};
    bool fault{},badSetup{},readable{true},defer{},launchFails{},linked{true};
    Life retired{};
    std::string text,speech;
    Box placement{};
    Request worker;
    void End(Room r){ledger.End(r);}
    bool Live(const Tree& t)const{
        if(!t||!linked)return false;
        for(auto member:{t.page,t.tab,t.group,t.title,t.description,t.modifiers})
            if(member==retired)return false;
        return true;
    }
    Health Check(const Tree& t,const Child& label)const{
        if(!readable)return Health::Unknown;
        if(!Live(t))return Health::Retired;
        return missing||label.handle!=child?Health::Gone:Health::Live;
    }
    bool Remove(Child& label,Life){
        Require(label.raw==child.slot&&attached==1,"never remove replacement widget");
        if(!readable||(!label.handle&&(!lookup||!capture)))return false;
        label.handle=child;
        visible=false;
        if(blocked)return false;
        ++removed;--attached;child={};text.clear();missing=false;return true;
    }
    void Hide(const Child& label){
        Require(child==label.handle,"hide owned label");
        if(readable)visible=false;
    }
    void Spawn(Child& label,const Tree& t){
        if(!lookup)return;
        Require(!attached&&Live(t),"only one child per live tree");
        child={99,++created};++attached;
        label.raw=child.slot;
    }
    bool Setup(Child& label,const Tree&){
        Require(label.raw==child.slot,"owner records spawn before first hide");
        if(fault)throw std::runtime_error("first opacity");
        if(!capture)return false;
        label.handle=child;
        return !badSetup;
    }
    bool Changing(const Page& p,const Display& d)const{
        return placement!=p.space||text!=Values(d).Label();
    }
    bool Paint(const Child& label,const Page& p,const Display& d){
        Require(label.handle==child&&Live(p.tree),"paint only owned label on a live tree");
        const auto value=Values(d).Label();
        if(text!=value){++writes;text=value;}
        placement=p.space;
        visible=fits;return visible;
    }
    bool VoiceReady()const{return !busy;}
    bool Start(const Request& r){
        if(!r->Begin())return false;
        Require(visible&&!r->stop,"a cancelled worker cannot start");
        if(!r->Accepted())return false;
        ++spoken;speech=r->words;return true;
    }
    bool Launch(const Request& r){
        ++queued;
        if(launchFails)return false;
        worker=r;
        if(!defer&&Start(r))r->phase=Phase::Completed;
        return true;
    }
};

inline Page SamplePage(){
    return {{{1,1},{2,1},{3,1},{4,1},{5,1},{6,1}},19,false,{100,300,700,900},{100,100,700,950}};
}
struct Visit {
    UI ui;
    Owner owner;
    Page page=SamplePage();
    Display d{{77,88,7,29},19,{},false,true,true,41};
    void Step(Id now){owner.Frame(ui,d,d.token,false,page,now);}
    void Final(){
        d.ready=true;d.board.player[1]={0xfc149e83ee04ed53ULL,3,2,1,2};
        d.board.kills[1]=4;
    }
    void Queue(){
        ui.defer=true;Step(1);Step(2100);
        Require(ui.worker&&ui.worker->phase==Phase::Queued&&ui.spoken==0,"held before voice setup");
    }
};
inline void Creation(){
    for(unsigned failure=0;failure<3;++failure){
        Visit v;auto& ui=v.ui;
        ui.fault=failure==0;ui.badSetup=failure==1;ui.capture=failure!=2;
        ui.blocked=true;
        try{v.Step(1);}
        catch(const std::runtime_error& e){
            Require(ui.fault&&std::string_view(e.what())=="first opacity","unexpected setup exception");
            v.owner.Fault(ui);
        }
        Require(ui.attached==1&&v.owner.label.removing&&v.owner.label.raw==99,"pending child retained on failure");
        ui.lookup=false;v.Step(1500);v.Step(3000);
        Require(ui.attached==1&&ui.created==1&&!ui.visible,"failed lookup or delayed destruction blocks respawn");
        v.d.retired=true;ui.blocked=false;v.Step(4500);
        if(!ui.capture)Require(ui.attached==1&&v.owner.label,"no proof of removal from failed capture");
        ui.capture=true;ui.lookup=true;v.Step(5000);
        Require(!ui.attached&&!v.owner.label&&ui.removed==1,"retirement drains failed setup once");
    }
    Visit lookup;lookup.ui.lookup=false;lookup.Step(1);
    Require(!lookup.ui.attached,"unreadable name lookup never authorizes a spawn");
    for(auto member:{&Tree::page,&Tree::tab,&Tree::group,&Tree::title,&Tree::description,&Tree::modifiers}){
        Visit v;v.Step(1);v.ui.retired=v.page.tree.*member;
        v.Step(2);v.Step(1300);v.Step(3000);
        Require(!v.ui.attached&&v.ui.created==1&&v.ui.removed==1,"retirement with unchanged generation cannot churn");
        Visit early;early.ui.retired=early.page.tree.*member;early.Step(1);
        Require(!early.ui.attached,"no initial attachment to retiring member");
    }
    Visit moved;moved.ui.linked=false;moved.Step(1);
    Require(!moved.ui.attached,"detached details member refuses setup");
}
inline void Narration(){
    // Hold a worker during setup, publish a final and change the explanation.
    Visit late;late.Queue();auto partial=late.ui.worker;
    late.Final();late.ui.fits=false;late.Step(2110);
    Require(!late.ui.Start(partial)&&partial->phase==Phase::Cancelled,"superseded worker cannot read stale data");
    late.ui.fits=true;late.Step(2120);auto beforeMove=late.ui.worker;
    Require(beforeMove->Begin(),"worker reached voice submission");
    late.page.space.top+=60;late.Step(2140);
    Require(!beforeMove->Accepted(),"a held submission cannot consume the newer reading");
    Require(!late.ui.Start(beforeMove)&&late.ui.Start(late.ui.worker)&&late.ui.speech.find("Abby.")!=std::string::npos&&
            late.ui.speech.find("Kills 4.")!=std::string::npos,"latest words start once after reflow");
    late.ui.worker->phase=Phase::Completed;late.Step(5000);
    Require(late.ui.spoken==1,"successful reading is never repeated");

    Visit playing;playing.Queue();auto active=playing.ui.worker;
    Require(playing.ui.Start(active),"start partial reading");
    playing.Final();playing.page.space.top+=80;playing.ui.fits=false;playing.Step(2110);
    const auto space=playing.page.space;playing.page.space={};playing.Step(2150);
    playing.page.space=space;playing.ui.fits=true;playing.Step(2200);
    Require(!active->stop&&playing.ui.queued==1&&playing.ui.spoken==1,"same-result update cannot interrupt started speech");
    playing.ui.readable=false;playing.page.index=-1;playing.Step(2300);
    Require(active->stop&&playing.owner.label,"departure cancels playback even with an unreadable root");
    active->phase=Phase::Interrupted;playing.ui.readable=true;playing.page.index=19;playing.Step(5000);
    Require(playing.ui.spoken==1&&playing.ui.queued==1,"no second reading after started departure");

    Visit away;away.Queue();auto old=away.ui.worker;
    away.page.index=-1;away.Step(2200);
    Require(old->stop&&!away.ui.Start(old),"departure cancels unstarted work");
    away.page.index=19;away.Final();away.Step(2300);away.Step(2800);
    Require(away.ui.Start(away.ui.worker)&&away.ui.spoken==1,"return can read a previously unstarted result");

    Visit retry;retry.Queue();retry.ui.worker->FailSetup();retry.Step(2200);retry.Step(3200);
    Require(retry.ui.queued==2&&retry.ui.Start(retry.ui.worker),"failed voice setup can retry");
    retry.ui.worker->phase=Phase::Failed;retry.Step(3300);retry.Step(4300);
    Require(retry.ui.queued==3,"failed playback has an explicit retry outcome");
    retry.ui.worker->FailSetup();retry.Step(4400);retry.Step(9999);
    Require(retry.ui.queued==3,"voice failure retries bounded");
    Visit refused;refused.ui.launchFails=true;refused.Step(1);refused.Step(2100);refused.Step(2200);
    Require(refused.owner.voice.failures==1&&!refused.ui.spoken,"failed thread creation is not a reading");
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
    Measurement m;const Shape old{19,20},fresh{19,21};
    m.Changed(old);
    for(int i=0;i<20;++i)Require(!m.Fresh(old,old),"age alone cannot confirm a late final layout");
    Require(!m.Fresh({},fresh)&&!m.Fresh(fresh,old)&&m.Fresh(fresh,fresh)&&!m.Fresh(old,old),
            "only a stable new shape can replace the measured run");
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
    Owner owner;
    auto step=[&](Id now,int position=1,int pending=0,bool pendingKnown=true){
        const Page sample=fb::ScoreDetailsVisible(r,position,pendingKnown,pending)?page:Page{};
        owner.Frame(ui,ui.ledger.View(),journal->ScoreToken(room.start),journal->AwaitingScore(token),sample,now);
    };
    step(1);
    if(!briefReveal){step(50);step(100);}
    Require(!ui.child&&!ui.ledger.View().ending,"hidden while navigation is unavailable");
    r.tab=Sid("navigation");r.tabAnimating=false;r.waitingAnimation=false;
    step(150,1,1);Require(!ui.child&&!ui.ledger.View().ending,"pending page");
    step(160,1,0,false);Require(!ui.child&&!ui.ledger.View().ending,"unreadable count is not zero");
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
    Require(ui.removed==1&&ui.created==2&&ui.spoken==1&&ui.visible,"replaced title, same result");
    ++page.tree.group.generation;step(3050);step(3100);
    Require(ui.created==3&&ui.removed==2&&ui.visible,"distinct details group replacement");
    ui.missing=true;step(3200);step(3250);
    Require(ui.created==4&&ui.removed==3,"lost leaf lifetime");
    ui.blocked=true;
    if(briefReveal)ui.ledger.Retire(room);
    else journal->Note(token,eo::Event::PostFlow,{});
    step(3500);++page.tree.tab.generation;step(3700);
    Require(!ui.visible&&ui.created==4&&ui.spoken==1,"blocked retirement cannot show old data on replacement");
    ui.blocked=false;step(3800);
    Require(!ui.child&&ui.removed==4&&ui.spoken==1,"Next or retired results cannot bind replacements");
}
inline void Run(){
    for(auto result:{eo::Event::Complete,eo::Event::RunFailed,eo::Event::ObjectiveFailed})
        for(bool briefReveal:{false,true})Visibility(result,briefReveal);
    Creation();Narration();Geometry();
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
    const auto m=Margins(group,space);
    Require(m[1]>title.Height()&&m[3]>0&&group.left+m[0]==space.left&&group.top+m[1]==space.top&&
            group.right-m[2]==space.right&&group.bottom-m[3]==space.bottom,"inset inside group below title");
    Page p{{{10,1},{11,1},{12,1},{13,1},{14,1},{15,1}},0,false,space,group};
    owner.Frame(ui,ui.ledger.View(),89,false,p,1);
    Require(!ui.child,"another result token cannot borrow the page");
    for(auto now:{1u,2100u,4500u})owner.Frame(ui,ui.ledger.View(),88,false,p,now);
    Require(ui.spoken==1&&ui.text=="Abby / P2<br>Kills   - / -<br>Headshots   - / 0<br>Accuracy   - / -<br>Revives   - / -","disconnected host, no stale or invented totals");
    p.closed=true;owner.Frame(ui,ui.ledger.View(),88,false,p,4700);
    Require(!ui.child,"closed board removes immediately");
    Require(space.top>870&&!Space(tab,group,title,{1600,440,3000,1700}).Valid(),"modifiers and long explanation");
    std::puts("PASS native Statistics details ownership, fit, late totals, departures and narration");
}
}
