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
inline Node nodes[192];
int offset{};
Id id(int n){return reinterpret_cast<Id>(&nodes[n==1?1:offset+n]);}
Node& node(Id p){return *reinterpret_cast<Node*>(p);}
int used{};
unsigned created{},writes{},moves{};
float listTop{},contentTop{},contentBottom=-550;
Id unreadable{},badParent{},selected{},retireDuringAlpha{};
Id retireOnGet{},faultBounds{};
bool tutorial{},unclear{},closed{},obscured{},missList{},missBody{};
unsigned setters{},blocked{},explanation{19};
void writeTarget(Id p){
    ++setters;
    for(Id q=p;q;q=node(q).parent){
        if(q==unreadable||node(q).bytes[0x0c]||node(q).slot[1]!=q){++blocked;CHECK(false);}
        if(q==id(1))return;
    }
    CHECK(false);
}
bool breakMask{},dropText{},fault{},away{},wrong{},waiting{},failList{};
void bounds(Id p,Box b){
    node(p).box=b;
    const float h=b.Height();
    std::memcpy(node(p).bytes+0x1dc,&h,sizeof(h));
}
void layout(){
    bounds(id(9),{22,listTop+contentTop+1171,1220,listTop+contentTop+1271});
    bounds(id(4),{0,listTop,1220,1450});
    bounds(id(5),{22,listTop+contentTop,1220,1450-contentBottom});
    bounds(id(6),{0,breakMask?0:listTop,1220,1450});
    bounds(id(7),{0,listTop+30,1220,1420});
    bounds(id(8),{1235,listTop+64,1245,1386});
}
Id add(Id parent,const char* name){
    CHECK(used<95);
    const auto p=id(++used);auto& n=node(p);
    n.parent=parent;n.name=name;n.slot[1]=p;n.bytes[0x94]=1;
    return p;
}
void init(){
    if(!offset)add(0,"page");else used=1;
    add(id(1),"tab");add(id(2),"stats-group");
    add(id(3),"stats-list-view");add(id(4),"contents");add(id(4),"mask");add(id(4),"view");add(id(4),"vscroll");
    add(id(5),"stock-selection");add(id(2),"detailsContainer");add(id(2),"total-group");
    bounds(id(3),{0,0,1200,1450});layout();
}
Id find(Id p,const char* name,bool=false){
    // Model an empty lookup cache. Menu2 checks the starting name, then
    // dotted descendant paths, with a suffix comparison in both cases.
    const std::string_view start=node(p).name;
    if(start.ends_with(name))return p;
    for(int i=1;i<=used;++i)if(node(id(i)).parent==p){
        if((std::string(start)+"."+node(id(i)).name).ends_with(name))return id(i);
    }
    return 0;
}
Id spawn(Id p,const char* resource,const char* name,bool,Id,const void*,Id,Id){
    CHECK(!std::strcmp(resource,"t2r-menu-post/score-encounter-statistics-heading"));
    CHECK(p==id(3)||p==id(12));CHECK(!find(p,name));
    writeTarget(p);++created;
    const auto n=add(p,name);node(n).component=true;node(n).bytes[0x4e0]=1;
    for(const auto field:{"name","scoreItemStat","scoreItemScore"}){auto& f=node(add(n,field));f.textField=true;f.visible=false;}
    for(const auto field:{"encounter-heading","rank-heading","score-heading"})node(add(n,field)).textField=true;
    add(n,"line");return n;
}
void visible(Id n,bool value){writeTarget(n);CHECK(n>=id(12));node(n).visible=value;}
void alpha(Id n,float value){
    writeTarget(n);CHECK(n==id(12));node(n).alpha=value;
    if(retireDuringAlpha){node(retireDuringAlpha).bytes[0xc]=1;retireDuringAlpha=0;}
}
void focus(Id n,bool value){writeTarget(n);CHECK(n>=id(12)&&!value);node(n).bytes[0x4e0]=1;}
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
bool ReadScreenBounds(Id p,Box& b){
    for(auto q=p;q;q=node(q).parent)CHECK(!node(q).bytes[0xc]);
    if(p==faultBounds)RaiseException(0xe0123404,0,0,nullptr);
    b=node(p).box;return true;
}
// Recorded row and label bounds use normalized origin plus size, clipped
// within the parent. Keep this model independent of the production Fill.
Box placed(Box b,const float* a){
    return {b.left+a[0]*b.Width(),b.top+a[1]*b.Height(),
            b.left+(std::min)(1.f,a[0]+a[2])*b.Width(),b.top+(std::min)(1.f,a[1]+a[3])*b.Height()};
}
template<class Live>
bool CheckedRect(Live live,Id p,const std::array<float,4>& m,unsigned mask,const float* a){
    if(!live())return false;
    writeTarget(p);
    if(p==id(4)&&!m[1]&&missList){missList=false;return true;}
    if(p==id(5)&&missBody){missBody=false;return true;}
    if(p==id(4)){
        CHECK(mask==2&&!a);listTop=m[1];layout();++moves;
        if(failList&&listTop)RaiseException(0xe0123401,0,0,nullptr);
    }else if(p==id(5)){CHECK(mask==8&&!a);contentBottom=m[3];layout();++moves;}
    else{
        CHECK(p>=id(12)&&mask==15&&a);
        const auto b=node(node(p).parent).box;
        bounds(p,placed(b,a));
    }
    return true;
}
const char* WidgetTextSource(Id p){
    if(p==retireOnGet){node(node(p).parent).bytes[0xc]=1;retireOnGet=0;}
    return node(p).text.c_str();
}
bool SetText(Id p,const char* value){
    writeTarget(p);CHECK(p>=id(12)&&node(p).textField);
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
enum class Foreground {Scores,Stranded,Unreadable,Tutorial};
namespace return_ui {
using namespace fake;
struct ScoreTab {int boardIndex{-1};Id page{},selected{};bool closed{},found{};const char* reason{};bool left{};};
Foreground Read(Id,Id,ScoreTab* out){
    if(closed){out->closed=true;return Foreground::Scores;}
    if(obscured){out->reason="dialog open";return Foreground::Scores;}
    out->page=id(1);out->found=true;
    if(unclear)return Foreground::Unreadable;
    if(tutorial)return Foreground::Tutorial;
    if(away){out->reason="run tab";out->left=true;return Foreground::Stranded;}
    else if(waiting)out->reason="scores animating";
    else *out={wrong?5:3,id(1),id(2),false,true};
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
template<class T> bool Read(Id a,T& v){if(fake::unreadable&&a==(Id)fake::node(fake::unreadable).slot+8)return false;std::memcpy(&v,reinterpret_cast<void*>(a),sizeof(v));return true;}
struct Handle {Id slot;unsigned generation;};
Id Resolve(Handle h){
    Id p{},again{};
    return Read(h.slot+8,p)&&p&&fake::node(p).bytes[0x94]==h.generation&&
        !(fake::node(p).bytes[0xc]&1)&&Read(h.slot+8,again)&&again==p?p:0;
}
bool focusFault{};
bool TryFocusedWidget(Id& row){row=focusFault?0:fake::selected;return !focusFault;}
Id WidgetParent(Id w){
    if(w&&w==fake::badParent){fake::badParent=0;return 0;}
    return w?fake::node(w).parent:0;
}
bool WidgetWithin(Id p,Id a){for(;p;p=WidgetParent(p))if(p==a)return true;return false;}
Id WidgetFind(Id p,const char* name){return fake::find(p,name);}
}
}
#include "encounter_score_ui.inl"
}
void checkGeometry(fake::Id root){
    using namespace fake;
    const auto box=[](Id p,const char* name){
        const auto child=find(p,name);
        CHECK(child&&node(child).visible);
        return node(child).box;
    };
    const auto close=[](float a,float b){return std::fabs(a-b)<.001f;};
    const auto localHead=box(root,"rank-heading"),peerHead=box(root,"score-heading");
    CHECK(close(localHead.right,972)&&close(peerHead.right,1200)&&localHead.right<peerHead.left);
    CHECK(close(localHead.top,18)&&close(localHead.bottom,81)&&close(peerHead.bottom,81));
    CHECK(close(box(root,"line").top,98)&&close(box(root,"line").bottom,100));
    constexpr float recordedRows[]{571,772,672,974,773,974,874,974};
    constexpr float recordedLabels[]{628.285f,772,758.07f,974,830.285f,974,902.5f,974};
    for(unsigned i=0;i<4;++i){
        const float top=101.f*(i+1);
        const float oldRow[]{0,top/504,1,(top+100)/504},oldLabel[]{0,.285f,.41f,.715f};
        const auto before=native_join::native_address::placed({0,470,1200,974},oldRow);
        const auto labelBefore=native_join::native_address::placed(before,oldLabel);
        CHECK(close(before.top,recordedRows[i*2])&&close(before.bottom,recordedRows[i*2+1]));
        CHECK(close(labelBefore.top,recordedLabels[i*2])&&close(labelBefore.bottom,recordedLabels[i*2+1]));
        const auto row=find(root,RowNames[i]),local=find(root,LocalNames[i]);
        CHECK(row&&local&&node(row).visible&&node(local).visible);
        const auto label=box(row,"name"),self=box(local,"scoreItemScore"),peer=box(row,"scoreItemScore");
        CHECK(close(self.right,localHead.right)&&close(peer.right,peerHead.right));
        CHECK(label.right<self.left&&self.right<peer.left&&!node(find(local,"name")).visible);
        for(auto p:{row,local}){
            CHECK(close(node(p).box.top,top)&&close(node(p).box.bottom,top+100));
            CHECK(!node(find(p,"scoreItemStat")).visible&&!node(find(p,"line")).visible);
            for(auto name:Heading)CHECK(!node(find(p,name)).visible);
        }
        for(auto b:{label,self,peer})CHECK(close(b.top,top+28.5f)&&close(b.bottom,top+71.5f));
        CHECK(close(event.rowBox[2*i],top)&&close(event.rowBox[2*i+1],top+100));
        CHECK(close(event.labelBox[2*i],label.top)&&close(event.labelBox[2*i+1],label.bottom));
    }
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
    Path listPath{};
    CHECK(listPath.Push(id(3))&&listPath.Push(id(4)));
    CHECK(find(id(4),"view")==id(4)&&!Child(listPath,"view").count);
    CHECK(event.skipped&&std::string_view(event.skipped)=="retiring or detached widget");
    event={};
    Tree stock{};
    CHECK(stock.Read(id(1),id(2))&&stock.view==id(7)&&!event.skipped&&!setters);
    std::puts("PASS Statistics qualified view avoids list self-match with parent checks intact");
    const Room room{1,2,3,4};
    ledger.Begin(room,Seat::Host,3,Sid("ellie-astro"),41);
    ledger.Shot(room,true,false);ledger.Shot(room,false,true);
    ledger.Enemy(room,{5,6,7},Seat::Host,true);
    PanelFrame(1);CHECK(!created&&!moves);
    Packet p{Kind::Personal,Seat::Guest,room,1};
    p.board.player[1]={Sid("joel-player-t1-hero"),4,3,2,1};
    CHECK(ledger.Receive(p));enabled=false;PanelFrame(2);
    CHECK(!created&&!moves&&ledger.View().ending);
    enabled=true;
    waiting=true;PanelFrame(3);waiting=false;wrong=true;PanelFrame(4);wrong=false;
    CHECK(!created&&!moves);
    // If initial eligibility itself is late, do not clip a low focused row.
    selected=id(9);standalone::scoreboard::mem::focusFault=true;PanelFrame(5);
    CHECK(!created&&!moves&&nodes[9].box.bottom==1271);
    standalone::scoreboard::mem::focusFault=false;
    std::puts("PASS r588 Statistics defers reservation on a failed focus query");
    selected=badParent=id(9);PanelFrame(5);CHECK(!badParent&&!moves&&!created);PanelFrame(5);CHECK(!created&&!moves&&nodes[9].box.bottom==1271);
    selected=0;PanelFrame(6);CHECK(!created&&moves==2&&listTop==504&&visit.reserved);
    // Stock navigation now selects Difficulty before the paired final.
    scroll(400);selected=id(9);
    const auto low=nodes[9].box;
    CHECK(low.top>=nodes[6].box.top&&low.bottom<=nodes[6].box.bottom);
    p.ended=true;++p.seq;CHECK(ledger.Receive(p));
    const auto final=ledger.View();CHECK(final.ready);
    PanelFrame(7);
    CHECK(selected==id(9)&&explanation==19&&nodes[9].box.top==low.top&&nodes[9].box.bottom==low.bottom);
    CHECK(moves==2&&nodes[9].box.bottom<=nodes[6].box.bottom);
    selected=0;scroll(-400);
    CHECK(visit.shown&&created==9&&writes==15&&moves==2&&listTop==504&&nodes[5].box.Height()==2000);
    const auto root=id(12);
    CHECK(nodes[12].alpha==1&&nodes[12].visible&&node(find(root,"encounter-heading")).text=="CO-OP");
    const auto kills=find(root,"nrKills"),accuracy=find(root,"nrAccuracy");
    const auto localKills=find(root,"nrLocalKills"),localAccuracy=find(root,"nrLocalAccuracy");
    checkGeometry(root);
    CHECK(node(find(localKills,"scoreItemScore")).text=="1"&&node(find(accuracy,"scoreItemScore")).text=="75.0%");
    CHECK(!node(find(kills,"score-heading")).visible&&node(find(kills,"name")).visible);
    CHECK(node(find(root,"rank-heading")).text=="ЭЛЛИ"&&node(find(root,"score-heading")).text=="JOEL");
    CHECK(nodes[9].parent==id(5)&&nodes[10].parent==id(2)&&nodes[11].parent==id(2));
    scroll(203);PanelFrame(7);
    CHECK(writes==15&&moves==2&&nodes[12].box.top==0&&nodes[5].box.top==301);
    away=true;PanelFrame(8);away=false;
    CHECK(!nodes[12].visible&&!listTop&&contentTop==-203&&contentBottom==-347&&nodes[5].box.Height()==2000);
    PanelFrame(9);CHECK(visit.shown&&created==9&&ledger.View().board==final.board);
    wrong=true;PanelFrame(10);wrong=false;
    CHECK(!visit.shown&&!listTop&&contentBottom==-347);
    const auto revives=find(root,"nrRevives");
    retireOnGet=find(revives,"scoreItemScore");PanelFrame(10);
    CHECK(!retireOnGet&&node(revives).bytes[0xc]&&visit.shown&&!event.skipped&&
          !event.rowBox[6]&&!event.rowBox[7]&&!event.labelBox[6]&&!event.labelBox[7]&&event.rowBox[5]>0);
    node(revives).bytes[0xc]=0;away=true;PanelFrame(10);away=false;
    for(auto target:{kills,find(kills,"name"),root}){
        faultBounds=target;PanelFrame(10);CHECK(visit.shown&&!event.skipped);
        if(target==kills)CHECK(!event.rowBox[0]&&!event.rowBox[1]&&event.labelBox[1]>0);
        if(target==find(kills,"name"))CHECK(!event.labelBox[0]&&!event.labelBox[1]&&event.rowBox[1]>0);
        PanelFrame(10);CHECK(visit.shown);faultBounds=0;
        away=true;PanelFrame(10);away=false;
    }
    std::puts("PASS r594 Statistics last getter retirement and bounds faults keep the board visible");
    for(bool* problem:{&dropText,&fault,&breakMask,&failList}){
        node(find(localKills,"scoreItemScore")).text="stale";
        *problem=true;PanelFrame(11);*problem=false;
        CHECK(!visit.shown&&!nodes[12].visible&&!listTop&&contentBottom==-347);
        const auto before=moves;PanelFrame(12);CHECK(moves==before&&!visit.shown);
        away=true;PanelFrame(13);away=false;
    }
    // One bad parent read is an error, including for an existing nested row.
    for(auto target:{root,kills,localKills}){
        badParent=target;PanelFrame(20);
        CHECK(!badParent&&!visit.shown&&created==9&&!listTop&&event.skipped);
        away=true;PanelFrame(21);away=false;
    }
    for(auto target:{root,kills,localKills,find(localKills,"scoreItemScore"),find(kills,"name"),id(4),id(5)}){
        node(target).bytes[0xc]=1;PanelFrame(22);
        CHECK(!visit.shown&&!listTop&&event.skipped&&!blocked&&created==9);
        node(target).bytes[0xc]=0;away=true;PanelFrame(23);away=false;
    }
    retireDuringAlpha=root;PanelFrame(24);CHECK(!visit.shown&&!blocked&&event.skipped&&!listTop);
    node(root).bytes[0xc]=0;away=true;PanelFrame(25);away=false;
    PanelFrame(26);CHECK(visit.shown);
    obscured=true;const auto overlayWrites=setters;PanelFrame(27);
    CHECK(setters==overlayWrites&&event.skipped);obscured=false;
    for(auto flag:{&unclear,&tutorial}){
        *flag=true;away=true;PanelFrame(27);away=false;*flag=false;
        CHECK(setters==overlayWrites&&visit.shown&&event.skipped);
    }
    // A detached ancestor invalidates every write in this tree.
    nodes[3].parent=id(1);away=true;PanelFrame(28);away=false;
    CHECK(setters==overlayWrites&&!visit.token&&event.skipped);
    nodes[3].parent=id(2);listTop=0;contentBottom=-347;layout();
    for(auto target:{root,id(5),id(4)}){
        PanelFrame(29);CHECK(visit.shown);
        node(target).bytes[0xc]=1;away=true;PanelFrame(30);away=false;
        CHECK(!blocked&&event.skipped&&!visit.token);
        if(target!=id(4))CHECK(!listTop&&event.restored);
        node(target).bytes[0xc]=0;listTop=0;contentBottom=-347;layout();
    }
    PanelFrame(31);CHECK(visit.shown);
    away=true;missList=true;PanelFrame(32);
    CHECK(!event.restored&&event.pending&&listTop==504&&contentBottom==-347);
    for(auto flag:{&unclear,&tutorial}){
        const auto before=setters;*flag=true;PanelFrame(32);*flag=false;
        CHECK(event.pending&&setters==before&&listTop==504);
    }
    PanelFrame(33);CHECK(event.restored&&!event.pending&&!listTop&&contentBottom==-347);
    away=false;PanelFrame(34);CHECK(visit.shown);
    away=true;missBody=true;PanelFrame(35);
    CHECK(!listTop&&event.pending&&contentBottom==-851);
    scroll(30);PanelFrame(36);CHECK(!event.pending&&contentBottom==-317);
    scroll(-30);away=false;PanelFrame(37);CHECK(visit.shown);
    // The original contents disappear. Their replacement must never be resized.
    const auto replacement=add(id(4),"contents");
    nodes[5].slot[1]=replacement;
    const auto beforeRemoval=moves;away=true;PanelFrame(38);away=false;
    CHECK(event.restored&&!event.pending&&!listTop&&moves==beforeRemoval+1&&!blocked);
    nodes[5].slot[1]=id(5);contentBottom=-347;layout();
    PanelFrame(39);CHECK(visit.shown);
    nodes[5].name="detached";nodes[5].parent=0;
    away=true;PanelFrame(40);away=false;
    CHECK(event.restored&&!event.pending&&!listTop&&!blocked);
    nodes[5].name="contents";nodes[5].parent=id(4);contentBottom=-347;layout();
    PanelFrame(39);CHECK(visit.shown);
    unreadable=id(5);away=true;PanelFrame(40);away=false;
    CHECK(!listTop&&event.pending&&event.restored&&!blocked);
    unreadable=0;away=true;PanelFrame(41);away=false;
    CHECK(!event.pending&&contentBottom==-347);
    PanelFrame(42);CHECK(visit.shown);
    const auto exitWrites=setters;closed=true;PanelFrame(43);closed=false;
    CHECK(setters==exitWrites&&!visit.token&&!event.pending&&event.skipped);
    listTop=0;contentBottom=-347;layout();
    std::puts("PASS Statistics retiring and detached targets, independent restore readback, duplicate prevention and late focus");
    ledger.Forget();ledger.Begin(room,Seat::Guest,3,Sid("joel-player-t1-hero"),41);
    ledger.Shot(room,true,false);
    Packet board{Kind::Board,Seat::Host,room,1,final.board,true};
    ledger.End(room);board.board.player[1]=ledger.View().board.player[1];
    CHECK(ledger.Receive(board));PanelFrame(14);
    CHECK(visit.shown&&created==9&&node(find(kills,"scoreItemScore")).text=="1");
    CHECK(node(find(localKills,"scoreItemScore")).text=="0"&&node(find(localAccuracy,"scoreItemScore")).text=="0.0%");
    checkGeometry(root);
    std::puts("PASS r672 Statistics recorded extents, even rows and right-aligned values on both seats");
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
    ledger.Forget();ledger.Begin(room,Seat::Host,3,Sid("ellie"),41);
    CHECK(ledger.Receive(p));ledger.End(room);PanelFrame(100021);CHECK(visit.shown);
    unreadable=id(3);away=true;PanelFrame(100022);away=false;
    CHECK(event.pending&&!blocked);
    offset=96;listTop=contentTop=0;contentBottom=-550;init();
    badParent=id(12);PanelFrame(100023);
    CHECK(!badParent&&!visit.shown&&!node(id(12)).visible&&node(id(12)).alpha==0&&created==10&&!blocked);
    away=true;PanelFrame(100023);away=false;
    std::puts("PASS r576 Statistics failed focus walk, known unreadable page, tutorial, Run tab and first heading recovery");
    PanelFrame(100023);CHECK(visit.shown&&event.pending&&created==18&&!blocked);
    closed=true;PanelFrame(100024);CHECK(!visit.token&&!HasPending()&&!blocked);
    std::puts("PASS Statistics a fresh group opens while old handles are unreadable");
    std::puts("PASS Statistics section native adapter, late final, seat reversal, scrolling, restoration and faults");
}
