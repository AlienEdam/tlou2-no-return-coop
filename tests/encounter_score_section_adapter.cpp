// Isolated MSVC fixture. Exercise the actual GameFrame adapter with a local
// Menu2 tree. All stock edits except list top and contents bottom are fatal.
#include <windows.h>
#include <chrono>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include "encounter_score_trace.hpp"
#include "encounter_score_section.hpp"
namespace fake {
using namespace standalone::scoreboard;
using namespace standalone::scoreboard::section;
void check(bool ok,int line){if(!ok){std::printf("failed line %d\n",line);std::exit(1);}}
#define CHECK(x) check((x),__LINE__)
struct Pin {Id rva;};
struct Node {
    unsigned char bytes[0x600]{};
    const char* name{};Id parent{};
    Box box{};
    std::string text;
    bool visible{true},component{},textField{};
    float alpha{1};
    Id slot[2]{};
};
inline Node nodes[60];
Id id(int n){return reinterpret_cast<Id>(&nodes[n]);}
Node& node(Id p){return *reinterpret_cast<Node*>(p);}
int used{};
unsigned created{},writes{},moves{};
float listTop{},contentTop{},contentBottom=-550;
bool breakMask{},dropText{},fault{},away{},wrong{},waiting{},failList{};
void bounds(Id p,Box b){
    node(p).box=b;
    const float h=b.Height();
    std::memcpy(node(p).bytes+0x1dc,&h,sizeof(h));
}
void layout(){
    bounds(id(4),{0,listTop,1220,1450});
    bounds(id(5),{22,listTop+contentTop,1220,1450-contentBottom});
    bounds(id(6),{0,breakMask?0:listTop,1220,1450});
    bounds(id(7),{0,listTop+30,1220,1420});
    bounds(id(8),{1235,listTop+64,1245,1386});
}
Id add(Id parent,const char* name){
    CHECK(used<59);
    const auto p=id(++used);auto& n=node(p);
    n.parent=parent;n.name=name;n.slot[1]=p;n.bytes[0x94]=1;
    return p;
}
void init(){
    add(0,"page");add(id(1),"tab");add(id(2),"stats-group");
    add(id(3),"stats-list-view");add(id(4),"contents");add(id(4),"mask");add(id(4),"view");add(id(4),"vscroll");
    add(id(5),"stock-selection");add(id(2),"detailsContainer");add(id(2),"total-group");
    bounds(id(3),{0,0,1200,1450});layout();
}
Id find(Id p,const char* name,bool=false){
    for(int i=1;i<=used;++i)if(nodes[i].parent==p&&!std::strcmp(nodes[i].name,name))return id(i);
    return 0;
}
Id spawn(Id p,const char* resource,const char* name,bool,Id,const void*,Id,Id){
    CHECK(!std::strcmp(resource,"t2r-menu-post/score-encounter-statistics-heading"));
    CHECK(p==id(3)||p==id(12));CHECK(!find(p,name));
    ++created;
    const auto n=add(p,name);node(n).component=true;node(n).bytes[0x4e0]=1;
    for(const auto field:{"name","scoreItemStat","scoreItemScore"}){auto& f=node(add(n,field));f.textField=true;f.visible=false;}
    for(const auto field:{"encounter-heading","rank-heading","score-heading"})node(add(n,field)).textField=true;
    add(n,"line");return n;
}
void visible(Id n,bool value){CHECK(n>=id(12));node(n).visible=value;}
void alpha(Id n,float value){CHECK(n==id(12));node(n).alpha=value;}
void focus(Id n,bool value){CHECK(n>=id(12)&&!value);node(n).bytes[0x4e0]=1;}
void scroll(float y){contentTop-=y;contentBottom+=y;layout();}
}
namespace native_join {
namespace address_editor {using Bounds=standalone::scoreboard::section::Box;}
namespace ui {
inline unsigned calls{};
inline bool lookupFault{};
const char* localize(void* table,fake::Id key,bool* found){
    using namespace fake;
    CHECK(table==reinterpret_cast<void*>(1234));
    ++calls;
    if(lookupFault)RaiseException(0xe0123403,0,0,nullptr);
    *found=true;
    if(key==menu::Sid("PLAYER_SELECT_NAME_ELLIE"))return "ЭЛЛИ";
    if(key==menu::Sid("PLAYER_SELECT_NAME_JOEL"))return "JOEL";
    if(key==menu::Sid("PLAYER_SELECT_NAME_LEV"))return "\xc3\x28";
    if(key==menu::Sid("PLAYER_SELECT_NAME_DINA"))return "<br>";
    *found=false;return "#missing";
}
inline auto originalLocalize=&localize;
}
namespace pin {
inline fake::Pin WidgetVisible{(fake::Id)fake::visible},SpawnWidget{(fake::Id)fake::spawn};
}
namespace native_address {
using namespace fake;
inline Pin SetAlpha{(Id)alpha};
struct Weak {
    Id slot{};unsigned generation{};
    static Weak Capture(Id p){return p?Weak{(Id)node(p).slot,1}:Weak{};}
    Id Get()const{
        if(!slot)return 0;
        const auto p=reinterpret_cast<Id*>(slot)[1];
        return p&&node(p).bytes[0x94]==generation?p:0;
    }
};
bool ReadScreenBounds(Id p,Box& b){b=node(p).box;return true;}
void Rect(Id p,const std::array<float,4>& m,unsigned mask,const float* a=nullptr){
    if(p==id(4)){
        CHECK(mask==2&&!a);listTop=m[1];layout();++moves;
        if(failList&&listTop)RaiseException(0xe0123401,0,0,nullptr);
    }else if(p==id(5)){CHECK(mask==8&&!a);contentBottom=m[3];layout();++moves;}
    else{
        CHECK(p>=id(12)&&mask==15&&a);
        const auto b=node(node(p).parent).box;
        bounds(p,{b.left+a[0]*b.Width(),b.top+a[1]*b.Height(),b.left+a[2]*b.Width(),b.top+a[3]*b.Height()});
    }
}
const char* WidgetTextSource(Id p){return node(p).text.c_str();}
bool SetText(Id p,const char* value){
    CHECK(p>=id(12)&&node(p).textField);
    if(fault)RaiseException(0xe0123402,0,0,nullptr);
    if(!dropText)node(p).text=value;
    ++writes;return true;
}
}
}
namespace standalone {
namespace retail::scoreboard {
using fake::Pin;
inline constexpr fake::Id NameTable=1234;
inline Pin CheckedFind{(fake::Id)fake::find},ComponentCast{1},TextCast{2},DisableFocus{(fake::Id)fake::focus};
}
namespace encounter_outcome {
struct Journal {fake::Id ScoreToken(unsigned){return 41;}bool AwaitingScore(fake::Id){return true;}}journal;
}
namespace failed_board {
inline bool returnSupported=true;
enum class Foreground {Scores};
namespace return_ui {
using namespace fake;
struct ScoreTab {int boardIndex{-1};Id page{},selected{};bool closed{};const char* reason{};};
Foreground Read(Id,Id,ScoreTab* out){
    if(away)out->reason="score info";
    else if(waiting)out->reason="scores animating";
    else *out={wrong?5:3,id(1),id(2)};
    return Foreground::Scores;
}
struct Navigation {static bool Eligible(Id p){return !node(p).bytes[0x4e0];}};
Id Object(Pin pin,Id w){return (pin.rva==1?node(w).component:node(w).textField)?w:0;}
}
}
namespace scoreboard {
inline bool installed=true,sectionSupported=true,nameTableSupported=true;
struct Window {};
Window GetForegroundWindow(){return {};}
DWORD GetCurrentProcessId(){return 42;}
DWORD GetWindowThreadProcessId(Window,DWORD* pid){*pid=42;return 0;}
namespace mem {
inline Id game{};
template<class T> bool Read(Id a,T& v){std::memcpy(&v,reinterpret_cast<void*>(a),sizeof(v));return true;}
Id WidgetParent(Id w){return w?fake::node(w).parent:0;}
bool WidgetWithin(Id p,Id a){for(;p;p=WidgetParent(p))if(p==a)return true;return false;}
Id WidgetFind(Id p,const char* name){return fake::find(p,name);}
}
}
#include "encounter_score_ui.inl"
}
int main(){
    using namespace fake;
    score_section_tests::Run();
    using native_join::menu::Sid;
    Board sample{};
    sample.player[0].look=Sid("ellie-default");sample.player[1].look=Sid("ellie-astro");
    auto names=ResolveHeaders(sample,Seat::Guest,LocalizedName);
    CHECK(std::string_view(names[0].text.data())=="ЭЛЛИ (YOU)"&&std::string_view(names[1].text.data())=="ЭЛЛИ");
    CHECK(native_join::ui::calls==1&&!names[0].fallback);
    sample.player[0].look=Sid("abby-default");sample.player[1].look=0;
    names=ResolveHeaders(sample,Seat::Host,LocalizedName);
    CHECK(std::string_view(names[0].text.data())=="ABBY"&&std::string_view(names[0].fallback)=="name translation missing");
    CHECK(std::string_view(names[1].text.data())=="PARTNER"&&names[1].fallback);
    Trace capture;Event e{};e.headers=names;capture.Record(e);
    CHECK(capture.Json().find("missing selected look")!=std::string::npos);
    sample.player[0].look=Sid("lev-player");sample.player[1].look=Sid("dina-player");
    names=ResolveHeaders(sample,Seat::Host,LocalizedName);
    CHECK(std::string_view(names[0].text.data())=="LEV"&&std::string_view(names[1].text.data())=="DINA");
    CHECK(std::string_view(names[0].fallback)=="invalid name encoding"&&std::string_view(names[1].fallback)=="invalid name text");
    native_join::ui::lookupFault=true;names=ResolveHeaders(sample,Seat::Host,LocalizedName);native_join::ui::lookupFault=false;
    CHECK(std::string_view(names[0].fallback)=="name lookup fault");
    standalone::scoreboard::nameTableSupported=false;
    names=ResolveHeaders(sample,Seat::Guest,LocalizedName);
    CHECK(std::string_view(names[0].fallback)=="name lookup unavailable");
    standalone::scoreboard::nameTableSupported=true;
    init();
    const Room room{1,2,3,4};
    ledger.Begin(room,Seat::Host,3,Sid("ellie-astro"),41);
    ledger.Shot(room,true,false);ledger.Shot(room,false,true);
    ledger.Enemy(room,{5,6,7},Seat::Host,true);
    PanelFrame(1);CHECK(!created&&!moves);
    Packet p{Kind::Personal,Seat::Guest,room,1};
    p.board.player[1]={Sid("joel-player-t1-hero"),4,3,2,1};
    CHECK(ledger.Receive(p));enabled=false;PanelFrame(2);
    CHECK(!created&&!moves&&ledger.View().ending);
    enabled=true;PanelFrame(3);CHECK(!created);
    p.ended=true;++p.seq;CHECK(ledger.Receive(p));
    const auto final=ledger.View();CHECK(final.ready);
    waiting=true;PanelFrame(4);waiting=false;wrong=true;PanelFrame(5);wrong=false;
    CHECK(!created&&!moves);
    PanelFrame(6);
    CHECK(visit.shown&&created==5&&writes==15&&moves==2&&listTop==504&&nodes[5].box.Height()==2000);
    const auto root=id(12);
    CHECK(nodes[12].alpha==1&&nodes[12].visible&&node(find(root,"encounter-heading")).text=="CO-OP");
    const auto kills=find(root,"nrKills"),accuracy=find(root,"nrAccuracy");
    CHECK(node(find(kills,"scoreItemStat")).text=="1"&&node(find(accuracy,"scoreItemScore")).text=="75.0%");
    CHECK(!node(find(kills,"score-heading")).visible&&node(find(kills,"name")).visible);
    CHECK(node(find(root,"rank-heading")).text=="ЭЛЛИ"&&node(find(root,"score-heading")).text=="JOEL");
    CHECK(nodes[9].parent==id(5)&&nodes[10].parent==id(2)&&nodes[11].parent==id(2));
    scroll(203);PanelFrame(7);
    CHECK(writes==15&&moves==2&&nodes[12].box.top==0&&nodes[5].box.top==301);
    away=true;PanelFrame(8);away=false;
    CHECK(!nodes[12].visible&&!listTop&&contentTop==-203&&contentBottom==-347&&nodes[5].box.Height()==2000);
    PanelFrame(9);CHECK(visit.shown&&created==5&&ledger.View().board==final.board);
    wrong=true;PanelFrame(10);wrong=false;
    CHECK(!visit.shown&&!listTop&&contentBottom==-347);
    for(bool* problem:{&dropText,&fault,&breakMask,&failList}){
        node(find(kills,"scoreItemStat")).text="stale";
        *problem=true;PanelFrame(11);*problem=false;
        CHECK(!visit.shown&&!nodes[12].visible&&!listTop&&contentBottom==-347);
        const auto before=moves;PanelFrame(12);CHECK(moves==before&&!visit.shown);
        away=true;PanelFrame(13);away=false;
    }
    ledger.Forget();ledger.Begin(room,Seat::Guest,3,Sid("joel-player-t1-hero"),41);
    ledger.Shot(room,true,false);
    Packet board{Kind::Board,Seat::Host,room,1,final.board,true};
    ledger.End(room);board.board.player[1]=ledger.View().board.player[1];
    CHECK(ledger.Receive(board));PanelFrame(14);
    CHECK(visit.shown&&created==5&&node(find(kills,"scoreItemScore")).text=="1");
    CHECK(node(find(kills,"scoreItemStat")).text=="0"&&node(find(accuracy,"scoreItemStat")).text=="0.0%");
    CHECK(node(find(root,"rank-heading")).text=="JOEL"&&node(find(root,"score-heading")).text=="ЭЛЛИ");
    const auto lookups=native_join::ui::calls;
    const auto begin=std::chrono::steady_clock::now();
    for(unsigned i=0;i<100000;++i)PanelFrame(15+i);
    const auto elapsed=std::chrono::steady_clock::now()-begin;
    std::printf("Stable simulated frame with tracing %.1f ns\n",std::chrono::duration<double,std::nano>(elapsed).count()/100000);
    CHECK(lookups==native_join::ui::calls);
    ledger.Retire(room);PanelFrame(100020);
    CHECK(!visit.shown&&!listTop&&contentBottom==-347&&trace.Json().find("result retired")!=std::string::npos);
    std::puts(trace.Json().c_str());
    std::puts("PASS Statistics section native adapter, late final, seat reversal, scrolling, restoration and faults");
}
