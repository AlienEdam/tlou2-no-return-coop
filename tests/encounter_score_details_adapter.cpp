// Isolated Windows fixture. Build by itself with MSVC /std:c++20 /EHsc /I src.
// The production adapter below sees only local memory and stub menu calls.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include "encounter_score_layout.hpp"

namespace fake {
using Id=std::uint64_t;
using namespace standalone::scoreboard::details;
struct Pin {Id rva;};
struct Node {alignas(16) unsigned char data[0x700]{}; Id weak[2]{},parent{}; Box box{};};
Node nodes[11];
bool nested{},writeFault{},dropWrite{};
unsigned changes[11]{},faults{},hidden{};
int indexOf(Id p){return int(reinterpret_cast<Node*>(p)-nodes);}
bool capture=true,opacityFault{},lookupFault{},prepFault{},readable=true;
unsigned spawned{},attached{};
float alpha{};
Box ink{10,10,400,260};
Id obj(int i){return reinterpret_cast<Id>(&nodes[i]);}
Id slot(int i){return reinterpret_cast<Id>(nodes[i].weak);}
template<class T> void put(Id a,T value){std::memcpy(reinterpret_cast<void*>(a),&value,sizeof(value));}
void make(int i,int parent,Box b){
    auto& n=nodes[i];n={};n.weak[1]=obj(i);n.parent=parent?obj(parent):0;n.box=b;
    put(obj(i)+0x94,1u);put(obj(i)+0x1d0,std::array{b.Width(),b.Height()});
}
void init(){
    make(1,0,{0,0,1000,1800});make(2,1,{0,0,1000,1700});make(3,2,{100,100,700,1000});
    make(4,3,{100,100,700,180});make(5,3,{100,180,700,268});make(6,3,{100,188,700,268});
    capture=readable=true;opacityFault=lookupFault=prepFault=false;
    spawned=attached=0;alpha=0;ink={10,10,400,260};
}
int current=7;
int leaf(){return nested?10:current;}
bool eligible[11]{};
std::string literal;
unsigned writes{},lookups{},measured{};
bool delayRect{};
Id find(Id p,const char* name,bool){
    ++lookups;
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
void disable(Id p,bool off){++changes[indexOf(p)];eligible[indexOf(p)]=!off;}
void opacity(Id p,float a){if(p!=obj(current))std::abort();++changes[indexOf(p)];if(a==0)++hidden;if(opacityFault)RaiseException(0xe0123402,0,0,nullptr);alpha=a;}
void place(Id p,const std::array<float,4>& m){
    ++changes[indexOf(p)];if(nested&&p==obj(10)){nodes[10].box=nodes[current].box;return;}
    if(p!=obj(current))std::abort();
    if(delayRect)return;
    auto g=nodes[3].box;
    auto b=Box{g.left+m[0],g.top+m[1],g.right-m[2],g.bottom-m[3]};
    nodes[current].box=b;
    put(p+0x1d0,std::array{b.Width(),b.Height()});
}
Id child(Id p){if(prepFault){++faults;RaiseException(0xe0123403,0,0,nullptr);}return nested?(p==obj(current)?obj(9):p==obj(9)?obj(10):0):0;}
Id next(Id){return 0;}
void bounds(Id,float* a){++measured;a[0]=ink.left;a[1]=ink.top;a[4]=ink.right;a[5]=ink.bottom;}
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
bool ScreenBounds(Id w,address_editor::Bounds& box){if(!w)return false;box=reinterpret_cast<fake::Node*>(w)->box;return true;}
void Rect(Id p,const std::array<float,4>& m,unsigned,const float*){fake::place(p,m);}
const char* WidgetTextSource(Id p){if(p!=fake::obj(fake::leaf()))std::abort();return fake::literal.c_str();}
bool SetText(Id p,const char* value){if(p!=fake::obj(fake::leaf()))std::abort();++fake::changes[fake::leaf()];if(fake::writeFault)return false;if(!fake::dropWrite)fake::literal=value;++fake::writes;return true;}
}
}
namespace standalone {
namespace retail::scoreboard {
using fake::Id;
inline fake::Pin CheckedFind{(Id)fake::find},TextBounds{(Id)fake::bounds};
inline fake::Pin ComponentCast{1},TextCast{2},DisableFocus{(Id)fake::disable};
}
namespace encounter_outcome {struct Journal {fake::Id ScoreToken(unsigned){return 41;}bool AwaitingScore(fake::Id){return true;}}journal;}
namespace failed_board {
inline bool returnSupported=true;
enum class Foreground {Scores};
namespace return_ui {
using fake::Id;
struct ScoreTab{int boardIndex{};Id page{},selected{};bool closed{};};
Foreground Read(Id,Id,ScoreTab* out){*out={19,fake::obj(1),fake::obj(2),false};return Foreground::Scores;}
struct Navigation{
    static bool Visible(Id w,bool& b){b=w!=fake::obj(6);return true;}
    static bool Eligible(Id p){return fake::eligible[fake::indexOf(p)];}
};
Id Object(fake::Pin pin,Id w){return pin.rva==1||(pin.rva==2&&w==fake::obj(fake::leaf()))?w:0;}
}
}
namespace scoreboard {
inline bool installed=true,detailsSupported=true;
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
void step(){panel.Frame(native,d,41,true,d.retired?Page{}:Observe(100));}
void reset(){
    nested=writeFault=dropWrite=false;
    init();current=7;panel={};d={{51,52,4,2},19,{},false,true,true,41};
    std::fill_n(eligible,11,false);delayRect=false;literal.clear();writes=lookups=measured=0;
}
void shaped(unsigned gen){put(obj(leaf())+0x600,Shape{11,gen});}
bool passive(){return !eligible[current]&&(!nested||(!eligible[9]&&!eligible[10]))&&!(nodes[current].data[0x22a]&1);}
void visible(){
    step();check(!literal.empty()&&alpha==0,"stage original words");
    shaped(1);step();check(alpha==1&&passive()&&!literal.empty(),"original measurements");
}
void run(){
    reset();visible();auto currentWords=literal;
    literal="changed outside panel";step();check(literal==currentWords&&alpha==0,"readback not compared");shaped(2);step();
    lookupFault=true;d.retired=true;d.capable=false;step();
    check(alpha==1&&literal==currentWords&&attached==1,"unexpected write during failed departure lookup");
    lookupFault=false;writeFault=true;step();check(literal==currentWords&&alpha==0,"write failure not suppressed");
    writeFault=false;step();check(literal.empty()&&attached==1&&spawned==1,"retirement failed to retry");
    literal=currentWords;step();check(literal.empty(),"empty target forgotten");
    nodes[3].weak[1]=0;step();check(panel.sites.empty(),"dead group retained");
    reset();visible();nodes[5].box.bottom=1100;lookupFault=true;step();
    check(!literal.empty()&&alpha==1,"lookup failure was treated as removal");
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
    reset();nested=true;visible();nodes[3].parent=0;auto previous=changes[10];d.retired=true;step();
    check(changes[10]==previous,"wrote through a group detached from its page");
    std::puts("PASS adapter counts zero writes to retiring roots, intermediate nodes, leaves or a detached group");
    reset();nested=true;visible();prepFault=true;auto previousFaults=faults;auto hides=hidden;
    step();step();check(faults==previousFaults+2&&hidden==hides+2&&alpha==0&&passive()&&!literal.empty(),"traversal exceptions bypassed fallback");
    prepFault=false;step();check(alpha==1&&spawned==1,"existing nested layout failed to recover");
    prepFault=true;d.retired=true;step();check(alpha==0,"failed departure traversal not suppressed");
    prepFault=false;step();check(literal.empty(),"nested empty retry failed");
    std::puts("PASS adapter contains nested traversal exceptions and suppresses the live wrapper until a successful retry");
    reset();visible();currentWords=literal;nodes[1].box.right=470;step();
    check(literal.empty(),"temporary page clipping ignored");
    step();check(literal.empty(),"repeated clip did not stay empty");
    nodes[1].box.right=1000;step();step();
    check(literal==currentWords&&alpha==1&&spawned==1,"restored ancestor did not recover");
    std::puts("PASS adapter recovers on the same child after an ancestor-only clip with an unchanged shaped run");
    reset();visible();currentWords=literal;nodes[3].box.right-=10;auto countBefore=writes;
    for(int i=0;i<20;++i)step();
    check(literal==currentWords&&alpha==0&&writes==countBefore,"identical width-only request rewrote text");
    d.ready=true;step();check(literal!=currentWords&&alpha==0&&writes==countBefore+1,"pending shape blocked later final");
    for(int i=0;i<20;++i)step();check(alpha==0,"old shape revealed different final words");
    shaped(2);step();check(alpha==1&&spawned==1,"fresh final not shown");
    reset();visible();currentWords=literal;dropWrite=true;d.ready=true;step();check(literal==currentWords,"fake write should be ignored");
    dropWrite=false;step();check(literal!=currentWords&&alpha==0,"lost successful setter did not retry");
    shaped(2);step();check(alpha==1,"retried write did not display");
    std::puts("PASS adapter replaces a stalled reflow with late totals, checks the final shape and retries an ignored write");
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
    check(alpha==0&&measured>count,"stale measurements used for changed width");
    shaped(2);ink={5,10,380,690};step();step();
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
    check(literal.empty(),"old widget width accepted before placement");
    delayRect=false;step();shaped(2);step();check(!literal.empty()&&alpha==1,"placement did not recover");
    d.retired=true;step();check(literal.empty()&&attached==1,"retirement left stale words");
    std::puts("PASS adapter checks late totals, ancestor clipping, retirement and delayed widget placement");
}
}
int main(){fake::run();}
