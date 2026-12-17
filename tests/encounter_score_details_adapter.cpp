// Isolated Windows fixture. Build by itself with MSVC /std:c++20 /EHsc /I src.
// The production adapter below sees only local memory and stub menu calls.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include "encounter_score_trace.hpp"

// This isolated executable counts ordinary C++ allocations so that native
// exceptions after formatting are tested under the plugin's /EHsc model.
static long allocations{},allocationsMade{};
void* operator new(std::size_t n){
    if(auto p=std::malloc(n?n:1)){++allocations;++allocationsMade;return p;}
    throw std::bad_alloc{};
}
void operator delete(void* p)noexcept{if(p){--allocations;std::free(p);}}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}

namespace fake {
using Id=std::uint64_t;
using namespace standalone::scoreboard::details;
struct Pin {Id rva;};
struct Node {alignas(16) unsigned char data[0x700]{}; Id weak[2]{},parent{}; Box box{};};
Node nodes[16];
bool nested{},writeFault{},dropWrite{};
unsigned changes[16]{},faults{},hidden{};
int indexOf(Id p){return int(reinterpret_cast<Node*>(p)-nodes);}
bool capture=true,opacityFault{},lookupFault{},prepFault{},readable=true;
unsigned spawned{},attached{};
float alpha{};
Box ink{10,10,400,260};
Id obj(int i){return reinterpret_cast<Id>(&nodes[i]);}
Id slot(int i){return reinterpret_cast<Id>(nodes[i].weak);}
template<class T> void put(Id a,T value){std::memcpy(reinterpret_cast<void*>(a),&value,sizeof(value));}
// Menu2 stores a pivot-relative origin followed by the local dimensions.
void localRect(Id widget,Box b){
    put(widget+0x1d0,std::array{0.f,0.f,b.Width(),b.Height()});
}
void make(int i,int parent,Box b){
    auto& n=nodes[i];n={};n.weak[1]=obj(i);n.parent=parent?obj(parent):0;n.box=b;
    put(obj(i)+0x94,1u);localRect(obj(i),b);
}
void init(){
    make(1,0,{0,0,1000,1800});make(2,1,{0,0,1000,1700});make(3,2,{100,100,700,1000});
    make(4,3,{100,100,700,180});make(5,3,{100,180,700,268});make(6,3,{100,188,700,268});
    capture=readable=true;opacityFault=lookupFault=prepFault=false;
    spawned=attached=0;alpha=0;ink={10,10,400,260};
}
int current=7;
int leaf(){return nested?10:current;}
bool eligible[16]{};
std::string literal;
unsigned writes{},lookups{},measured{};
bool delayRect{},visibilityFault{},getterFault{},boundsFault{},previousReadable{},needRead{};
unsigned readbacks{};
std::string priorText;
bool canFocus(int node){
    if(!eligible[node])return false;
    const auto parent=nodes[node].parent;
    return !parent||indexOf(parent)<7||canFocus(indexOf(parent));
}
Id find(Id p,const char* name,bool){
    ++lookups;
    if(p==obj(11)){if(!previousReadable)RaiseException(0xe0123401,0,0,nullptr);return obj(12);}
    if(p!=obj(3))std::abort();
    if(lookupFault)RaiseException(0xe0123401,0,0,nullptr);
    return std::strcmp(name,"nrPairedEncounterStatistics")==0&&attached?obj(current):0;
}
Id spawn(Id p,const char* resource,const char* name,bool,Id,const void*,Id,Id){
    if(p!=obj(3)||attached||std::strcmp(name,"nrPairedEncounterStatistics")||std::strcmp(resource,"menu/components/label-multiline"))std::abort();
    make(current,3,{100,300,700,988});++spawned;++attached;alpha=1;
    if(nested){make(9,current,nodes[current].box);make(10,9,nodes[current].box);}
    eligible[current]=true;
    if(nested)eligible[9]=eligible[10]=true;
    put(obj(current)+0x22a,std::uint8_t{1});literal="resource default";
    return obj(current);
}
void setFocusEnabled(Id p,bool enabled){
    ++changes[indexOf(p)];eligible[indexOf(p)]=enabled;
    put(p+0x4e0,std::uint8_t(enabled?0:1));
}
void opacity(Id p,float a){if(p!=obj(current))std::abort();++changes[indexOf(p)];if(a==0)++hidden;if(opacityFault)RaiseException(0xe0123402,0,0,nullptr);alpha=a;}
void place(Id p,const std::array<float,4>& m){
    ++changes[indexOf(p)];if(nested&&p==obj(10)){nodes[10].box=nodes[current].box;localRect(p,nodes[10].box);return;}
    if(p!=obj(current))std::abort();
    if(delayRect)return;
    auto g=nodes[3].box;
    auto b=Box{g.left+m[0],g.top+m[1],g.right-m[2],g.bottom-m[3]};
    nodes[current].box=b;
    localRect(p,b);
}
Id child(Id p){if(p==obj(3))return attached?obj(5):0;if(prepFault){++faults;RaiseException(0xe0123403,0,0,nullptr);}return nested?(p==obj(current)?obj(9):p==obj(9)?obj(10):0):0;}
Id next(Id p){return p==obj(5)?obj(current):0;}
const char* widgetName(Id p){return p==obj(current)?"nrPairedEncounterStatistics":"focusedDescription";}
Box stockInk{};
bool showModifiers{},changeRun{},missingDescription{},unreadableDescription{};
unsigned stockReads{};
void bounds(Id widget,float* a){
    if(widget==obj(5)){
        ++stockReads;a[0]=stockInk.left;a[1]=stockInk.top;a[4]=stockInk.right;a[5]=stockInk.bottom;
        if(changeRun)put(widget+0x600,Shape{11,2});
        return;
    }
    if(boundsFault)RaiseException(0xe0123405,0,0,nullptr);++measured;a[0]=ink.left;a[1]=ink.top;a[4]=ink.right;a[5]=ink.bottom;}
void check(bool pass,const char* why){if(!pass){std::puts(why);std::exit(1);}}
}
namespace native_join {
namespace address_editor {using Bounds=fake::Box;}
namespace pin {
inline fake::Pin SpawnWidget{(fake::Id)fake::spawn},TopPage{(fake::Id)fake::child},NextPage{(fake::Id)fake::next};
}
namespace native_address {
using fake::Id;
inline fake::Pin SetAlpha{(Id)fake::opacity};
struct Weak {
    Id slot{};unsigned generation{};
    static Weak Capture(Id body){
        if(!body||(!fake::capture&&body==fake::obj(fake::current)))return {};
        return {(Id)reinterpret_cast<fake::Node*>(body)->weak,1};
    }
};
bool ReadScreenBounds(Id w,address_editor::Bounds& box){
    if(!w||(fake::unreadableDescription&&w==fake::obj(5)))return false;
    box=reinterpret_cast<fake::Node*>(w)->box;
    return std::isfinite(box.left)&&std::isfinite(box.top)&&std::isfinite(box.right)&&std::isfinite(box.bottom);
}
void Rect(Id p,const std::array<float,4>& m,unsigned,const float*){fake::place(p,m);}
const char* WidgetTextSource(Id p){
    if(fake::getterFault)RaiseException(0xe0123404,0,0,nullptr);
    if(fake::needRead){++fake::readbacks;fake::needRead=false;}
    if(p==fake::obj(12))return fake::priorText.c_str();
    if(p!=fake::obj(fake::leaf()))std::abort();
    return fake::literal.c_str();
}
bool SetText(Id p,const char* value){
    fake::needRead=true;
    if(p==fake::obj(12)){fake::priorText=value;return true;}
    if(p!=fake::obj(fake::leaf()))std::abort();
    ++fake::changes[fake::leaf()];
    if(fake::writeFault)return false;
    if(!fake::dropWrite)fake::literal=value;
    ++fake::writes;return true;
}
}
}
namespace standalone {
namespace retail::scoreboard {
using fake::Id;
inline fake::Pin CheckedFind{(Id)fake::find},TextBounds{(Id)fake::bounds};
inline fake::Pin ComponentCast{1},TextCast{2},DisableFocus{(Id)fake::setFocusEnabled};
}
namespace encounter_outcome {struct Journal {fake::Id ScoreToken(unsigned){return 41;}bool AwaitingScore(fake::Id){return true;}}journal;}
namespace failed_board {
inline bool returnSupported=true;
enum class Foreground {Scores};
namespace return_ui {
using fake::Id;
struct ScoreTab {
    int boardIndex{-1};Id page{},selected{};bool closed{},found{},left{};
    const char* reason{"menu manager missing"};
};
Foreground Read(Id,Id,ScoreTab* out);
struct Navigation{
    static bool Slot(Id,unsigned offset,Id& query){query=(Id)fake::widgetName;return offset==0x28;}
    static bool Visible(Id w,bool& b){
        if(fake::visibilityFault&&w==fake::obj(2))RaiseException(0xe0123406,0,0,nullptr);
        b=w!=fake::obj(6)||fake::showModifiers;return true;
    }
    static bool Eligible(Id p){return fake::canFocus(fake::indexOf(p));}
};
inline bool away{};
Foreground Read(Id,Id,ScoreTab* out){
    if(away){out->found=out->left=true;out->reason="run tab";return Foreground::Scores;}
    bool visible{};
    if(Navigation::Visible(fake::obj(2),visible)&&visible)*out={19,fake::obj(1),fake::obj(2),false,true,false,nullptr};
    return Foreground::Scores;
}
Id Object(fake::Pin pin,Id w){return pin.rva==1||(pin.rva==2&&(w==fake::obj(fake::leaf())||w==fake::obj(12)||w==fake::obj(5)))?w:0;}
}
}
namespace scoreboard {
inline bool installed=true,detailsSupported=true;
struct TestWindow {};
TestWindow GetForegroundWindow(){return {};}
DWORD GetCurrentProcessId(){return 42;}
DWORD GetWindowThreadProcessId(TestWindow,DWORD* pid){*pid=42;return 0;}
namespace mem {
inline Id game{};
template<class T> bool Read(Id a,T& value){
    if(!a||(!fake::readable&&a==fake::slot(3)+8))return false;
    std::memcpy(&value,reinterpret_cast<const void*>(a),sizeof(value));return true;
}
template<class T> bool Write(Id a,T value){++fake::changes[fake::indexOf(a-0x22a)];fake::put(a,value);return true;}
Id Resolve(details::Life h){
    Id body{};unsigned gen{};std::uint8_t flag{};
    return Read(h.slot+8,body)&&body&&Read(body+0x94,gen)&&gen==h.generation&&Read(body+0xc,flag)&&!(flag&1)?body:0;
}
Id WidgetParent(Id w){return w?reinterpret_cast<fake::Node*>(w)->parent:0;}
bool WidgetWithin(Id w,Id p){for(;w;w=WidgetParent(w))if(w==p)return true;return false;}
Id WidgetFind(Id,const char* name){
    if(fake::missingDescription&&!std::strcmp(name,"focusedDescription"))return 0;
    const char* names[]={"detailsContainer","focusedTitle","focusedDescription","modifiersDetailsGroup"};
    for(int i=0;i<4;++i)if(!std::strcmp(names[i],name))return fake::obj(i+3);
    return 0;
}
}
}
#include "encounter_score_ui.inl"
}
namespace fake {
standalone::scoreboard::Display d;
// Component checks exercise a single panel operation. Visit tests use PanelFrame.
void step(){panel.Frame(native,d,41,true,d.retired?Page{}:Observe(100));}
void reset(){
    visibilityFault=getterFault=boundsFault=needRead=false;
    nested=writeFault=dropWrite=false;
    init();current=7;panel={};decision={};decision.board=19;labelVisit={};
    missingDescription=unreadableDescription=showModifiers=changeRun=false;stockReads=0;stockInk={1,4,500,55};put(obj(5)+0x600,Shape{14,1});d={{51,52,4,2},19,{},false,true,true,41};
    std::fill_n(eligible,16,false);delayRect=false;literal.clear();writes=lookups=measured=0;
}
void shaped(unsigned gen){put(obj(leaf())+0x600,Shape{11,gen});}
bool passive(){return !eligible[current]&&(!nested||(!eligible[9]&&!eligible[10]))&&!(nodes[current].data[0x22a]&1);}
void visible(){
    step();check(!literal.empty()&&alpha==0,"stage original words");
    shaped(1);step();check(alpha==1&&passive()&&!literal.empty(),"original measurements");
}
void Readback(){
    for(bool retire:{true,false}){
        reset();visible();
        const auto old=literal;
        if(retire)d.retired=true;
        else nodes[1].box.right=470;
        dropWrite=true;
        for(int i=0;i<5;++i){
            auto reads=readbacks;
            if(i==0)step();else panel.Frame(native,d,41,true,Page{});
            check(alpha==0&&literal==old&&attached==1&&spawned==1&&readbacks==reads+1,
                  "ignored clear must read back and suppress immediately");
        }
        dropWrite=false;panel.Frame(native,d,41,true,Page{});
        check(literal.empty()&&alpha==0&&attached==1,"confirmed empty retry");
        if(!retire){
            nodes[1].box.right=1000;step();shaped(2);step();
            check(literal==old&&alpha==1&&spawned==1,"show only after recovered fit and text");
        }
    }
    reset();visible();d.ready=true;dropWrite=true;
    const auto n=readbacks;step();
    check(readbacks==n+1&&alpha==0,"ignored final not read back in the same pass");
    dropWrite=false;step();shaped(2);step();check(alpha==1,"final retry did not recover");
    std::puts("PASS adapter verifies ignored retirement, clipping and final writes before revealing the label");
}
void Measurements(){
    for(bool overflow:{false,true}){
        reset();visible();d.ready=true;step();const auto final=literal;
        readable=false;step();check(alpha==0,"unreadable group revealed pending final");
        readable=true;
        for(int n=0;n<8;++n){step();check(alpha==0&&literal==final,"lost prior shape during gap");}
        if(overflow)ink.bottom=750;
        shaped(2);step();
        check(overflow?(literal.empty()&&alpha==0):(literal==final&&alpha==1),"wrong recovered final fit");
    }
    reset();visible();d.ready=true;step();shaped(2);
    const auto expected=literal;
    ink.bottom=NAN;step();check(alpha==0&&literal==expected,"invalid measurement was treated as clipping");
    ink.bottom=260;nodes[1].box.right=NAN;step();
    check(alpha==0&&literal==expected,"unreadable ancestor was treated as clipping");
    nodes[1].box.right=1000;step();check(alpha==1,"readable final remained suppressed");
    std::puts("PASS adapter preserves a pending final through unreadable frames for fitting and taller text");
    reset();visible();const auto old=literal;
    nodes[5].box.bottom+=.5f;step();
    check(alpha==1&&nodes[current].box.top==300.5f,"half-unit movement lost the summary");
    reset();visible();
    delayRect=true;nodes[5].box.bottom+=15;step();
    check(alpha==0&&nodes[current].box.top==300,"missed position remained visible");
    delayRect=false;step();
    check(alpha==1&&nodes[current].box.top==315&&literal==old&&spawned==1,"position-only placement did not retry");
    nodes[current].box.top-=8;step();
    check(nodes[current].box.top==315&&alpha==1,"external position drift ignored");
    std::puts("PASS adapter re-reads placement and repairs missed position-only changes and external movement");
}
void Faults(){
    reset();nested=prepFault=true;step();
    check(alpha==0&&!eligible[current]&&eligible[9]&&eligible[10]&&!canFocus(9)&&!canFocus(10),
          "first failed child walk left a focusable descendant");
    prepFault=false;visible();check(passive()&&spawned==1,"nested preparation failed to recover");
    reset();
    using namespace standalone::scoreboard;
    ledger.Begin(d.room,Seat::Host,19,0,41);
    check(ledger.Receive({Kind::Offer,Seat::Guest,d.room,1}),"full frame pairing");
    ledger.End(d.room);PanelFrame(1);shaped(1);PanelFrame(2);
    check(alpha==1&&attached==1,"full frame did not show its label");
    visibilityFault=true;nodes[5].box.bottom+=15;
    for(int i=0;i<3;++i){PanelFrame(3);check(alpha==0&&spawned==1,"page observation fault left visible text");}
    visibilityFault=false;PanelFrame(4);
    check(labelVisit.withheld&&literal.empty(),"observation fault did not hold");
    standalone::failed_board::return_ui::away=true;PanelFrame(5);standalone::failed_board::return_ui::away=false;
    ledger.Forget();
    std::puts("PASS adapter excludes focus before the first nested walk and suppresses faults during page observation");
    for(bool getter:{true,false}){
        reset();visible();
        getterFault=getter;boundsFault=!getter;
        const auto outstanding=allocations,issued=allocationsMade;
        for(int i=0;i<128;++i){step();check(alpha==0,"fault after formatting left text visible");}
        check(allocationsMade>issued&&allocations==outstanding,"temporary formatted text leaked across native faults");
        getterFault=boundsFault=false;step();
        check(alpha==1&&attached==1,"getter or measurement fault failed to recover");
    }
    std::puts("PASS adapter releases temporary strings across 128 getter and 128 measurement faults and recovers");
}
void Groups(){
    reset();visible();
    make(11,2,nodes[3].box);make(12,11,nodes[current].box);
    priorText="old result";previousReadable=false;
    panel.sites.push_back({{{slot(1),1},{slot(2),1},{slot(11),1}}});
    step();check(!priorText.empty()&&!literal.empty()&&panel.sites.size()==2,"old group blocked active group");
    previousReadable=true;decision.cleared=false;step();
    check(!decision.cleared,"old group clear attributed to selected group");
    check(priorText.empty()&&!literal.empty()&&panel.sites.size()==2,"two live slots did not reconcile");
    put(obj(11)+0x94,2u);priorText="replacement";step();
    check(priorText=="replacement"&&panel.sites.size()==1,"same slot generation did not retire the old group");
    std::puts("PASS adapter reconciles separate live stock slots and retires a replaced generation without writing to it");
}
void Interrupted(){
    using namespace standalone::scoreboard;
    using standalone::failed_board::return_ui::away;
    for(auto seat:{Seat::Host,Seat::Guest}){
        reset();ledger.Forget();ledger.Begin(d.room,seat,19,0,41);
        check(ledger.Receive({Kind::Offer,Other(seat),d.room,1}),"pair for interrupted reflow");
        ledger.End(d.room);
        decisions.signal=true;PanelFrame(10);
        decisions.signal=true;shaped(1);PanelFrame(11);
        check(alpha==1&&!literal.empty(),"original missing");
        nodes[3].box.right-=10;PanelFrame(12);
        check(alpha==0&&panel.sites.front().layout.measuring,"resize not pending");
        away=true;PanelFrame(13);
        check(literal.empty()&&!panel.sites.front().layout.measuring,"clear kept old measurement");
        away=false;shaped(2);ink={};
        check(ledger.Receive({seat==Seat::Host?Kind::Personal:Kind::Board,Other(seat),d.room,2,{},true}),
              "late final after clear");
        PanelFrame(14);
        check(!literal.empty()&&alpha==0,"return required ink for empty text");
        for(int i=0;i<40;++i)PanelFrame(15+i);
        check(alpha==0,"stale run exposed restored words");
        PanelFrame(55);check(alpha==0&&!labelVisit.withheld,"pending run was a failure");shaped(3);
        ink={10,10,400,260};PanelFrame(56);
        check(alpha==1&&spawned==1,"fresh final did not reveal on revisit");
        away=true;PanelFrame(57);away=false;
        ledger.Forget();
    }
    const auto trace=decisions.Json();
    check(trace.find("\"total\":4,")!=std::string::npos&&
          trace.find("\"firstLabelFailure\":\"\"")!=std::string::npos&&
          trace.find("\"finalReveal\":56")!=std::string::npos,"visit trace missing");
    std::puts(trace.c_str());
    reset();visible();nodes[3].box.right-=10;step();
    dropWrite=true;panel.Frame(native,d,41,true,Page{});
    check(!literal.empty()&&alpha==0&&panel.sites.front().layout.measuring,"ignored clear cancelled reflow");
    step();check(alpha==0,"failed clear exposed stale text");
    dropWrite=false;shaped(2);step();
    check(!literal.empty()&&alpha==0&&!panel.sites.front().layout.clearing,"clear retry lost return");
    shaped(3);step();check(alpha==1&&spawned==1,"retry did not recover");
    DecisionTrace sample;
    sample.enabled=false;sample.signal=true;sample.Begin(1);sample.Finish();
    check(sample.Json().find("\"total\":0,")!=std::string::npos,"disabled trace recorded");
    sample.enabled=true;
    for(int i=1;i<=18;++i){
        sample.signal=true;sample.Begin(i);sample.frame.finished=true;sample.frame.Fail("unsupported");sample.Finish();
    }
    check(sample.Json().find("\"visits\":[{\"visit\":3,")!=std::string::npos,"unbounded visit trace");
    std::puts("PASS adapter interrupted resize, confirmed and ignored clears, pending shape, both seats, late final, revisit and bounded trace");
}
void VisitFailures(){
    using namespace standalone::scoreboard;
    using standalone::failed_board::return_ui::away;
    enum Case {Normal,Missing,Overflow,Flat,Unreadable,EmptyDescription,EmptyInk,EmptyText,Unstable,Ancestor,Intermediate,Modifiers,Detached,Disjoint,Full,Lookup,Write,Count};
    for(auto seat:{Seat::Host,Seat::Guest})for(int test=Normal;test<Count;++test){
        reset();ledger.Forget();ledger.Begin(d.room,seat,19,0,41);
        check(ledger.Receive({Kind::Offer,Other(seat),d.room,1}),"visit pair");
        ledger.End(d.room);
        make(1,0,{0,0,3840,2160});make(15,1,{120,120,3720,2020});
        make(14,15,{120,260,2040,2020});make(2,14,{120,390,2040,2020});
        make(13,2,nodes[2].box);make(3,13,{2183,548,3723,1659});
        make(4,3,{2183,548,2796,604});make(5,3,{2183,677,3723,1327});
        make(6,3,{2183,1407,3723,1659});put(obj(5)+0x600,Shape{14,1});
        stockInk={1,4,1445,55};
        const Id start=200+100*test;
        PanelFrame(start);
        check(decision.layout.edges==Box{2183,1359,2040,1647}&&decision.space==Box{2183,1359,3723,1647}
              &&spawned==1&&!alpha,"stock right column rejected");
        shaped(1);PanelFrame(start+1);
        check(alpha==1&&decision.fit&&!labelVisit.withheld,"normal reveal");
        switch(test){
        case Missing:missingDescription=true;break;
        case Overflow:stockInk.bottom=720;break;
        case Flat:nodes[5].box.bottom=677;break;
        case Unreadable:unreadableDescription=true;break;
        case EmptyDescription:stockInk={};break;
        case EmptyInk:ink={};break;
        case EmptyText:literal.clear();break;
        case Unstable:changeRun=true;break;
        case Ancestor:nodes[15].box.right=2400;break;
        case Intermediate:nodes[13].box.right=2000;break;
        case Modifiers:showModifiers=true;break;
        case Detached:nodes[3].box.left+=5;break;
        case Disjoint:nodes[5].box.left=3740;nodes[5].box.right=3790;break;
        case Full:stockInk.bottom=980;break;
        case Lookup:lookupFault=true;break;
        case Write:literal="changed";dropWrite=true;break;
        }
        PanelFrame(start+2);
        if(test==Normal){
            check(alpha==1&&decision.fit&&!labelVisit.withheld,"normal visit suppressed");
            away=true;PanelFrame(start+3);away=false;
            continue;
        }
        check(labelVisit.withheld&&decision.reason&&(!alpha||literal.empty()),"failed check did not hide");
        if(test==Overflow)check(decision.layout.descriptionInk.bottom==1397&&decision.space.top==1429&&
            literal.empty()&&decision.cleared&&!decision.fit,"wrapped ink lost beyond widget");
        if(test==Flat||test==Unreadable){
            const auto log=decisions.Json();
            const auto latest=log.substr(log.rfind("{\"visit\":"));
            check(latest.find(test==Flat?"\"readable\":1,\"valid\":0,\"bounds\":[2183,677,3723,677]":
                "\"readable\":0,\"valid\":0,\"bounds\":null")!=std::string::npos,"invalid bounds lost");
        }
        missingDescription=unreadableDescription=changeRun=showModifiers=lookupFault=dropWrite=false;
        nodes[15].box.right=3720;nodes[13].box=nodes[2].box;nodes[3].box.left=2183;
        nodes[5].box={2183,677,3723,1327};stockInk={1,4,1445,55};
        const auto previousMeasure=measured,previousStock=stockReads;
        // Same shape identifier and zero bounds after clearing the clipped label.
        ink={};decisions.signal=true;PanelFrame(start+3);
        check(literal.empty()&&labelVisit.withheld,"same visit recovered");
        const auto afterClear=writes;
        for(int i=4;i<10;++i)PanelFrame(start+i);
        ink={10,10,400,260};shaped(2);PanelFrame(start+10);
        check(literal.empty()&&writes==afterClear&&measured==previousMeasure&&stockReads==previousStock&&
              labelVisit.withheld&&!decision.revealed,"latched visit measured or rewrote text");
        away=true;PanelFrame(start+11);away=false;
        PanelFrame(start+12);check(!alpha&&!literal.empty(),"revisit did not stage hidden words");
        shaped(3);PanelFrame(start+13);
        check(decision.fit&&alpha==1&&spawned==1&&!labelVisit.withheld,"real revisit failed");
        away=true;PanelFrame(start+14);away=false;
        if(test==Unreadable||test==Intermediate||test==Write)std::puts(decisions.Json().c_str());
    }
    reset();ledger.Forget();ledger.Begin(d.room,Seat::Host,19,0,41);
    check(ledger.Receive({Kind::Offer,Seat::Guest,d.room,1}),"untraced visit pair");
    ledger.End(d.room);decisions.enabled=false;missingDescription=true;PanelFrame(2000);
    missingDescription=false;PanelFrame(2001);
    check(labelVisit.withheld&&!spawned,"disabled tracing bypassed visit hold");
    away=true;PanelFrame(2002);away=false;decisions.enabled=true;
    ledger.Forget();
    std::puts("PASS both seats show a normal Statistics visit and recover missing description only on a real revisit");
    std::puts("PASS clipped empty text with unchanged run, duplicate signals and restored space cause no further text measurements or text writes after cleanup while held");
    std::puts("PASS finite zero-height description coordinates and unreadable bounds are distinct on both seats");
    std::puts("PASS empty text, empty ink, changing runs, bad clips, modifiers, lookup and write failures hold through the visit");
}
void StockLayout(){
    using namespace standalone::scoreboard;
    for(auto seat:{Seat::Host,Seat::Guest}){
        reset();ledger.Forget();ledger.Begin(d.room,seat,19,0,41);
        check(ledger.Receive({Kind::Offer,Other(seat),d.room,1}),"layout pairing");
        ledger.End(d.room);
        make(1,0,{0,0,3840,2160});make(2,1,{100,220,3800,1890});
        make(3,2,{2183,548,3723,1659});make(4,3,{2183,548,3723,635});
        make(5,3,{2183,670,3723,750});put(obj(5)+0x600,Shape{11,1});
        stockInk={1,10,1445,62};PanelFrame(100);
        check(decision.layout.edges==Box{2183,782,3723,1647}&&decision.space==Box{2183,782,3723,1647}
              &&spawned==1&&!alpha,"one-line description widget floor");
        shaped(1);PanelFrame(101);check(alpha==1&&decision.fit,"single line reveal");
        stockInk.bottom=234;PanelFrame(102);check(alpha==1&&nodes[current].box.top==936,"wrapped overlap");
        showModifiers=true;make(6,2,{2183,930,3723,1120});PanelFrame(103);
        check(alpha==1&&decision.space.top==1152,"visible modifiers");
        nodes[6].box.bottom=1620;PanelFrame(104);
        check(literal.empty()&&!decision.space.Valid(),"full modifiers");
        showModifiers=false;stockInk.bottom=62;
        for(int i=105;i<=108;++i)PanelFrame(i);
        check(labelVisit.withheld&&literal.empty(),"full panel did not hold");
        const auto log=decisions.Json();
        const auto latest=log.substr(log.rfind("{\"visit\":"));
        check(latest.find(seat==Seat::Host?"\"host\":1,":"\"host\":0,")!=std::string::npos&&
              latest.find("\"cleared\":1,\"lastClear\":104,")!=std::string::npos&&
              latest.find("\"firstLayoutFailure\":{\"tick\":104,\"reason\":\"modifiers consume gap\"")!=std::string::npos,
              "wrong seat, first rejection or confirmed clear");
        standalone::failed_board::return_ui::away=true;PanelFrame(109);standalone::failed_board::return_ui::away=false;
        ledger.Forget();
    }
    std::puts(decisions.Json().c_str());
    std::puts("PASS both seats measured one-line and wrapped Statistics text in the recorded group, visible modifiers and full panel");
    std::puts("PASS confirmed current-group clear at tick 104 on each seat, retained through repeated empty frames");

}
void RecordedColumns(){
    using namespace standalone::scoreboard;
    using standalone::failed_board::return_ui::away;
    struct Sample {Seat seat;float titleBottom,descriptionBottom;};
    // First eligible bounds on failure, completion and repeat visits.
    for(auto sample:{Sample{Seat::Guest,605,995},Sample{Seat::Guest,605,734},
                     Sample{Seat::Guest,605,1082},Sample{Seat::Host,608,1097},Sample{Seat::Host,608,737}}){
        reset();ledger.Forget();ledger.Begin(d.room,sample.seat,19,0,41);
        check(ledger.Receive({Kind::Offer,Other(sample.seat),d.room,1}),"recorded column pairing");
        ledger.End(d.room);
        make(1,0,{0,0,3840,2160});make(15,1,{120,120,3720,2020});
        make(14,15,{120,260,2040,2020});make(2,14,{120,390,2040,2020});
        make(13,2,nodes[2].box);make(3,13,{2183,548,3723,1659});
        make(4,3,{2183,548,2796,sample.titleBottom});
        make(5,3,{2183,677,3723,sample.descriptionBottom});put(obj(5)+0x600,Shape{14,1});
        make(6,3,{2183,1407,3723,1659});
        stockInk={1,4,1445,sample.descriptionBottom-677};
        PanelFrame(3000);
        const Box space{2183,sample.descriptionBottom+32,3723,1647};
        check(decision.space==space&&spawned==1&&!alpha&&decision.written,"zero-origin column suppressed");
        shaped(1);PanelFrame(3001);
        check(decision.fit&&decision.revealed&&alpha==1&&nodes[current].box==space,"recorded column fit");
        // A nonzero origin cannot make a zero local width usable.
        put(obj(5)+0x1d0,std::array{3.f,5.f,0.f,57.f});PanelFrame(3002);
        check(labelVisit.withheld&&decision.cleared&&literal.empty()&&!decision.fit,"invalid local width accepted");
        away=true;PanelFrame(3003);away=false;
        ledger.Forget();
    }
    std::puts("PASS Statistics uses local dimensions on both seats for failed, completed and revisited columns and rejects zero width");
}
void run(){
    Interrupted();StockLayout();VisitFailures();RecordedColumns();
    Readback();Measurements();Faults();Groups();
    reset();visible();auto currentWords=literal;
    literal="changed outside panel";step();check(literal==currentWords&&alpha==0,"readback not compared");shaped(2);step();
    lookupFault=true;d.retired=true;d.capable=false;step();
    check(alpha==0&&literal==currentWords&&attached==1&&!changes[5],"fallback must suppress only the named label");
    lookupFault=false;writeFault=true;step();check(literal==currentWords&&alpha==0,"write failure not suppressed");
    writeFault=false;step();check(literal.empty()&&attached==1&&spawned==1,"retirement failed to retry");
    literal=currentWords;step();check(literal.empty(),"empty target forgotten");
    nodes[3].weak[1]=0;step();check(panel.sites.empty(),"dead group retained");
    reset();visible();nodes[5].box.bottom=1100;lookupFault=true;step();
    check(!literal.empty()&&alpha==0,"failed lookup did not suppress the verified label");
    lookupFault=false;step();check(literal.empty()&&spawned==1,"overflow lookup not retried");
    reset();visible();readable=false;d.retired=true;step();
    check(!literal.empty()&&!panel.sites.empty(),"unreadable group forgotten");
    readable=true;step();check(literal.empty(),"group read did not retry");
    std::puts("PASS adapter retries missed retirement and overflow, verifies actual text and retains no destroyed group");
    for(int retired:{7,9,10}){
        reset();nested=true;visible();put(obj(retired)+0xc,std::uint8_t{1});
        changes[retired]=0;eligible[retired]=true;put(obj(retired)+0x22a,std::uint8_t{1});
        d.ready=true;step();d.retired=true;step();step();
        check(!changes[retired]&&spawned==1,"setter ran on retiring root, intermediate or text");
    }
    reset();nested=true;visible();nodes[3].parent=0;auto priorChanges=changes[10];d.retired=true;step();
    check(changes[10]==priorChanges,"wrote through a group detached from its page");
    std::puts("PASS adapter counts zero writes to retiring roots, intermediate nodes, leaves or a detached group");
    reset();nested=true;visible();prepFault=true;auto previousFaults=faults;auto hides=hidden;
    step();step();check(faults==previousFaults+2&&hidden==hides+2&&alpha==0&&passive()&&!literal.empty(),"traversal exceptions bypassed fallback");
    prepFault=false;step();check(alpha==1&&spawned==1,"existing nested layout failed to recover");
    prepFault=true;d.retired=true;step();check(alpha==0,"failed departure traversal not suppressed");
    prepFault=false;step();check(literal.empty(),"nested empty retry failed");
    std::puts("PASS adapter contains nested traversal exceptions and suppresses the live wrapper until a successful retry");
    reset();visible();currentWords=literal;nodes[1].box.right=470;step();
    check(literal.empty(),"temporary page clipping ignored");
    panel.Frame(native,d,41,true,Page{});check(literal.empty(),"repeated clip did not stay empty");
    nodes[1].box.right=1000;step();shaped(2);step();
    check(literal==currentWords&&alpha==1&&spawned==1,"restored ancestor did not recover");
    std::puts("PASS adapter reuses the cleared child with a fresh shape after an ancestor clip");
    reset();visible();currentWords=literal;nodes[3].box.right-=10;auto countBefore=writes;
    for(int i=0;i<20;++i)step();
    check(literal==currentWords&&alpha==0&&writes==countBefore,"identical width-only request rewrote text");
    d.ready=true;step();check(literal==currentWords&&alpha==0&&writes==countBefore,"overlapping final submission");
    shaped(2);step();
    check(literal!=currentWords&&alpha==0&&writes==countBefore+1,"partial reflow used as final");
    for(int i=0;i<20;++i)step();check(alpha==0,"old shape revealed different final words");
    shaped(3);step();check(alpha==1&&spawned==1,"fresh final not shown");
    reset();visible();currentWords=literal;nodes[3].box.right-=10;d.ready=true;step();
    check(alpha==0&&literal==currentWords,"resize and final overlapped");
    nodes[3].box.right-=10;step();check(alpha==0&&literal==currentWords,"second reflow overlapped");
    shaped(2);step();check(alpha==0&&literal==currentWords,"first reflow exposed totals");
    shaped(3);step();check(alpha==0&&literal!=currentWords,"second reflow exposed totals");
    shaped(4);step();check(alpha==1,"final stayed hidden after both reflows");
    reset();visible();currentWords=literal;dropWrite=true;d.ready=true;step();check(literal==currentWords,"fake write should be ignored");
    dropWrite=false;step();check(literal!=currentWords&&alpha==0,"lost successful setter did not retry");
    shaped(2);step();check(alpha==1,"retried write did not display");
    std::puts("PASS adapter waits for partial reflow before submitting late totals, checks the final shape and retries an ignored write");
    reset();lookupFault=true;step();check(!attached&&!spawned,"unknown lookup admitted spawn");
    for(bool moved:{true,false}){
        reset();capture=false;step();
        check(attached==1&&literal=="resource default"&&eligible[current],"wrote before capture");
        if(moved){
            nodes[8]=nodes[7];nodes[8].weak[1]=obj(8);nodes[7].weak[1]=0;current=8;
        }else{nodes[7].weak[1]=0;attached=0;}
        lookupFault=true;step();step();check(spawned==1,"failed lookup duplicated label");
        capture=true;lookupFault=false;visible();
        check(spawned==(moved?1u:2u)&&attached==1,"incorrect handling of move or removal");
        ++d.token;d.board.kills[0]=4;panel.Frame(native,d,d.token,true,Observe(200));
        shaped(2);panel.Frame(native,d,d.token,true,Observe(201));
        check(literal.find("Kills   4 /")!=std::string::npos&&alpha==1,"new board blocked");
    }
    std::puts("PASS adapter re-finds a moved child, distinguishes failed lookup and independent removal, admits the next board");
    for(int fault=0;fault<2;++fault){
        reset();opacityFault=fault==0;prepFault=fault==1;step();step();
        check((fault?alpha==0:alpha==1&&literal.empty())&&passive()&&attached==1&&spawned==1,"opaque failed setup is not empty and passive");
        opacityFault=prepFault=false;visible();
        opacityFault=true;ink={20,10,610,200};step();step();
        check(alpha==1&&literal.empty()&&passive()&&attached==1,"failed hide retained clipped words or focus");
    }
    std::puts("PASS adapter clears opaque failures and suppresses failed traversal");
    reset();visible();auto old=literal;auto oldWrites=writes;
    nodes[5].box.bottom+=15;step();
    check(literal==old&&alpha==1&&writes==oldWrites,"position only triggered shaping");
    nodes[3].box.right-=10;step();
    check(alpha==0&&literal==old&&writes==oldWrites,"width change with identical words ignored");
    auto count=measured;
    for(int i=0;i<20;++i)step();
    check(alpha==0&&measured==count,"stale measurements used for changed width");
    shaped(2);ink={5,10,380,690};step();panel.Frame(native,d,41,true,Page{});
    check(literal.empty(),"new taller wrapping overflow retained");
    nodes[3].box.right=420;step();check(literal.find("Headshots<br>")!=std::string::npos,"breaks not updated");
    ink={5,10,290,450};shaped(3);step();check(alpha==1&&!literal.empty(),"fitting layout did not recover");
    std::puts("PASS adapter rejects delayed same-text reflow, clears taller ink, and accepts position-only movement");
    reset();visible();d.ready=true;step();for(int i=0;i<20;++i)step();
    check(alpha==0,"late totals used an old shape");
    nodes[1].box.right=470;shaped(2);step();check(literal.empty(),"ancestor clipping ignored");
    reset();visible();put(obj(5)+0xc,std::uint8_t{1});step();step();
    check(literal.empty()&&spawned==1,"retiring description permits text or churn");
    reset();visible();delayRect=true;nodes[3].box.right=630;step();
    check(alpha==0,"old widget width accepted before placement");
    delayRect=false;step();shaped(2);step();check(!literal.empty()&&alpha==1,"placement did not recover");
    d.retired=true;step();check(literal.empty()&&attached==1,"retirement left stale words");
    std::puts("PASS adapter checks late totals, ancestor clipping, retirement and delayed widget placement");
}
}
int main(){std::setvbuf(stdout,nullptr,_IONBF,0);fake::run();}
