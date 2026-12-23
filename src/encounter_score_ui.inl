#include "encounter_accuracy.inl"

// Only GameFrame accesses Menu2. All five rows belong to a single private
// subtree of stats-group, outside the stock list, its data source and focus walk.
namespace scoreboard::section {
namespace menu=failed_board::return_ui;
namespace address=native_join::native_address;
namespace pins=standalone::retail::scoreboard;
using Weak=address::Weak;
inline constexpr char Name[]="nrEncounterCoop";
inline constexpr char Resource[]="t2r-menu-post/score-encounter-statistics-heading";
inline constexpr const char* RowNames[]{"nrKills","nrHeadshots","nrAccuracy","nrRevives"};
inline constexpr const char* LocalNames[]{"nrLocalKills","nrLocalHeadshots","nrLocalAccuracy","nrLocalRevives"};
inline constexpr const char* Heading[]{"encounter-heading","rank-heading","score-heading"};
inline constexpr const char* Fields[]{"name","scoreItemStat","scoreItemScore"};
// Use the existing pinned localization trampoline on GameFrame. Copy the
// borrowed result immediately. A missing translation never hides Statistics.
inline const char* LocalizedName(Id key,NameText& text){
    if(!nameTableSupported||!native_join::ui::originalLocalize)return "name lookup unavailable";
    __try{
        bool found{};
        const auto* value=native_join::ui::originalLocalize(
            reinterpret_cast<void*>(mem::game+pins::NameTable),key,&found);
        if(!found||!value||!*value)return "name translation missing";
        const auto size=strnlen_s(value,65);
        if(size>64)return "name translation too long";
        if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value,int(size),nullptr,0))
            return "invalid name encoding";
        for(std::size_t i=0;i<size;++i){
            if(static_cast<unsigned char>(value[i])<32||value[i]=='<'||value[i]=='>')
                return "invalid name text";
        }
        std::memcpy(text.data(),value,size+1);
        return nullptr;
    }__except(EXCEPTION_EXECUTE_HANDLER){return "name lookup fault";}
}

inline Event event;
inline bool Skip(const char* why){
    if(!event.skipped)event.skipped=why;
    return false;
}
enum class State {Live,Lost,Unknown};
struct Ref {
    Id body{};
    Weak handle{};
    Id Get()const{
        if(!body||!handle.slot)return 0;
        return mem::Resolve({handle.slot,handle.generation})==body?body:0;
    }
    State Check()const{
        if(Get())return State::Live;
        // Only a stable removal, replacement or retirement ends the obligation.
        // A failed read leaves this edit outstanding.
        Id obj{},again{};unsigned generation{};std::uint8_t flags{};
        if(!handle.slot||!mem::Read(handle.slot+8,obj))return State::Unknown;
        if(obj==body&&(!mem::Read(obj+0x94,generation)||!mem::Read(obj+0xc,flags)))return State::Unknown;
        if(!mem::Read(handle.slot+8,again)||again!=obj)return State::Unknown;
        return obj!=body||(generation&&generation!=handle.generation)||(flags&1)?State::Lost:State::Unknown;
    }
};
// Capture the whole chain once. A native call can retire any member, even
// when the next operation targets a different child with the same address.
struct Path {
    std::array<Ref,16> nodes{};
    unsigned count{};
    Id Body()const{return count?nodes[count-1].body:0;}
    Id Page()const{return count?nodes[0].body:0;}
    bool Push(Id child){
        if(!child||count==nodes.size())return false;
        Ref ref{child,Weak::Capture(child)};
        if(!ref.Get())return false;
        nodes[count++]=ref;return true;
    }
    bool Descend(Id leaf){
        std::array<Id,16> chain{};
        unsigned n{};
        for(auto p=leaf;p!=Body();p=mem::WidgetParent(p)){
            if(!p||n==chain.size())return false;
            chain[n++]=p;
        }
        while(n)if(!Push(chain[--n]))return false;
        return true;
    }
    State Check()const{
        if(!count)return State::Lost;
        for(unsigned i=0;i<count;++i){
            const auto state=nodes[i].Check();
            if(state!=State::Live)return state;
            if(i){
                const auto parent=mem::WidgetParent(nodes[i].body);
                if(!parent)return State::Unknown;
                if(parent!=nodes[i-1].body)return State::Lost;
            }
        }
        return nodes[count-1].Get()?State::Live:State::Unknown;
    }
    bool Live()const{
        const auto state=Check();
        return state==State::Live||Skip(state==State::Lost?"retiring or detached widget":"widget lifetime or parent unreadable");
    }
    bool Rect(const std::array<float,4>& offsets,unsigned mask,const float* anchors=nullptr)const{
        return address::CheckedRect([&]{return Live();},Body(),offsets,mask,anchors);
    }
    bool Fill(float l,float t,float r,float b)const{
        // Menu2 takes origin and extent. An absolute end here adds the
        // origin twice, then clips the far edge to the parent.
        const float anchors[]{l,t,r-l,b-t};
        return Rect({0,0,0,0},15,anchors);
    }
    bool Alpha(float value)const{
        if(!Live())return false;
        reinterpret_cast<void(__fastcall*)(Id,float)>(mem::game+address::SetAlpha.rva)(Body(),value);
        return true;
    }
    bool Visible(bool show)const{
        if(!Live())return false;
        reinterpret_cast<void(__fastcall*)(Id,bool)>(mem::game+native_join::pin::WidgetVisible.rva)(Body(),show);
        return true;
    }
    bool Text(const char* value)const{
        if(!Live()||!address::SetText(Body(),value)||!Live())return false;
        const auto* check=address::WidgetTextSource(Body());
        return check&&!std::strncmp(check,value,std::strlen(value)+1);
    }
};
inline Path Child(const Path& parent,const char* name,bool create=false,Ref* spawned=nullptr){
    if(!parent.Live())return {};
    // Only a completed, empty search authorizes creation. A found but
    // unverifiable child is never permission to spawn another copy.
    auto node=reinterpret_cast<Id(__fastcall*)(Id,const char*,bool)>(mem::game+pins::CheckedFind.rva)
        (parent.Body(),name,false);
    if(!node&&create){
        using Spawn=Id(__fastcall*)(Id,const char*,const char*,bool,Id,const void*,Id,Id);
        const std::array<Id,3> overrides{};
        if(!parent.Live())return {};
        node=reinterpret_cast<Spawn>(mem::game+native_join::pin::SpawnWidget.rva)
            (parent.Body(),Resource,name,true,0,overrides.data(),0,0);
        if(node){event.created=true;if(spawned)*spawned={node,Weak::Capture(node)};}
    }
    if(!node)return {};
    auto child=parent;
    if(!child.Push(node)){Skip("child retiring or unreadable");return {};}
    return child.Live()?child:Path{};
}
inline bool Passive(const Path& path){
    std::uint8_t hover{};
    return path.Live()&&mem::Read(path.Body()+0x22a,hover)&&!(hover&1);
}
// Keep the observed heading edges. Unlike a stock list item, this passive
// template centers scoreItemStat. Use its right-aligned scoreItemScore once
// per player, hiding all unused cells in each copy.
inline constexpr float LocalRight=.81f,PartnerLeft=.83f;
struct Cell {const char* text{};float left{},right{};};
inline bool Row(const Path& path,bool header,Cell label,Cell stat,Cell score,Path* labelPath=nullptr,Path* scorePath=nullptr){
    const auto node=path.Body();
    if(!Passive(path)||!menu::Object(pins::ComponentCast,node))return false;
    std::uint8_t flags{};
    if(!mem::Read(node+0x4e0,flags))return false;
    if(!(flags&1)){
        if(!path.Live())return false;
        reinterpret_cast<void(__fastcall*)(Id,bool)>(mem::game+pins::DisableFocus.rva)(node,false);
        if(!mem::Read(node+0x4e0,flags)||!(flags&1))return false;
    }
    if(menu::Navigation::Eligible(node))return false;
    const auto line=Child(path,"line");
    if(!Passive(line))return false;
    if(!line.Visible(header))return false;
    if(header&&!line.Fill(0,98.f/Height,1,100.f/Height))return false;
    const Cell cells[]{label,stat,score};
    const float top=header?18.f/Height:.285f,bottom=header?81.f/Height:.715f;
    for(unsigned col=0;col<3;++col){
        const auto caption=Child(path,Heading[col]),field=Child(path,Fields[col]);
        if(!Passive(caption)||!Passive(field)||!menu::Object(pins::TextCast,caption.Body())||
           !menu::Object(pins::TextCast,field.Body()))return false;
        const auto& value=cells[col];
        if(!caption.Visible(header&&value.text)||!field.Visible(!header&&value.text))return false;
        if(!value.text)continue;
        const auto& cell=header?caption:field;
        if(!col&&labelPath)*labelPath=cell;
        if(col==2&&scorePath)*scorePath=cell;
        if(!cell.Fill(value.left,top,value.right,bottom)||!cell.Text(value.text))return false;
    }
    return true;
}
inline Box Bounds(Id widget){
    native_join::address_editor::Bounds b{};
    if(!widget||!address::ReadScreenBounds(widget,b))return {};
    return {b.left,b.top,b.right,b.bottom};
}
// The last native getter can retire a widget. Reuse the captured label
// instead of performing another native lookup just for the trace.
inline Box MeasuredBounds(const Path& path){
    __try{
        if(path.Check()==State::Live)return Bounds(path.Body());
    }__except(EXCEPTION_EXECUTE_HANDLER){}
    return {};
}
struct Tree {
    Path group,list,contents;
    Id mask{},view{},bar{};
    bool Read(Id page,Id tab){
        if(!group.Push(page)||!group.Descend(tab)||!group.Descend(mem::WidgetFind(tab,"stats-group"))||!group.Live())
            return Skip("score hierarchy unavailable");
        list=Child(group,"stats-list-view");
        if(!list.count)return false;
        contents=Child(list,"contents");
        // Menu2 tests the starting widget by suffix before descending. Bare "view"
        // can match the list itself and correctly fail the direct-parent check.
        mask=Child(list,"mask").Body();view=Child(list,"stats-list-view.view").Body();bar=Child(list,"vscroll").Body();
        return contents.count&&mask&&view&&bar;
    }
    Layout Measure()const{
        Layout l{Bounds(group.Body()),Bounds(list.Body()),Bounds(mask),Bounds(view),Bounds(bar),Bounds(contents.Body())};
        float height{};
        if(mem::Read(group.Body()+0x188+0x54,height)&&height>0)l.scale=l.group.Height()/height;
        return l;
    }
};
struct Visit {
    Path group,list,contents,root;
    Id token{};
    bool reserved{},adjusted{},shown{},hide{},confirmed{},targetSet{};
    float gap{};
    Headers headers{};
    Ref spawnedRoot{};
    AccuracyCells accuracy{};
    std::array<Path,2> percentPath{};
    bool Matches(const Tree& tree,Id result)const{
        return token==result&&group.Body()==tree.group.Body()&&list.Body()==tree.list.Body()&&
               contents.Body()==tree.contents.Body()&&contents.Live()&&(!shown||root.Live());
    }
};
inline Visit visit;
// Cleanup runs only while the captured scores page is still on screen.
// A failed read of one group's widgets must not block another tab.
inline std::array<Visit,6> pending;
inline bool HasPending(){
    for(const auto& p:pending)if(p.token)return true;
    return false;
}
inline bool Finished(const Path& path){
    const auto state=path.Check();
    if(state==State::Live)return false;
    Skip(state==State::Lost?"retiring or detached widget":"widget lifetime or parent unreadable");
    return state==State::Lost;
}
inline bool RestoreList(Visit& v){
    __try{
        if(Finished(v.list))return true;
        if(!v.list.Live())return false;
        const auto group=Bounds(v.group.Body());
        auto box=Bounds(v.list.Body());
        if(!group.Valid()||!box.Valid())return false;
        if(!Near(group.top,box.top)){
            if(!v.list.Rect({0,0,0,0},2)||!v.list.Live())return false;
            box=Bounds(v.list.Body());
        }
        if(!box.Valid()||!Near(group.top,box.top)||!Near(group.bottom,box.bottom))return false;
        event.restored=true;
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return Skip("list restore fault");}
}
inline bool RestoreContents(Visit& v){
    __try{
        if(Finished(v.contents))return true;
        if(v.list.Live()){
            const auto attached=Child(v.list,"contents");
            if(attached.count&&attached.Body()!=v.contents.Body()){
                Skip("original contents replaced");return true;
            }
        }
        if(!v.contents.Live())return false;
        const auto list=Bounds(v.list.Body()),body=Bounds(v.contents.Body());
        float height{};
        if(!list.Valid()||!body.Valid()||!mem::Read(v.list.Body()+0x1dc,height)||!(height>0))return false;
        const auto scale=list.Height()/height;
        // Relative height is independent of the user's current scroll offset
        // and of the order in which the two stretched rectangles recover.
        const float current=(list.Height()-body.Height())/scale;
        if(!v.targetSet){
            if(v.confirmed)v.gap=current+Height;
            v.targetSet=true;
        }
        if(Near(current,v.gap))return true;
        const float bottom=(list.bottom-body.bottom)/scale+(v.gap-current);
        if(!v.contents.Rect({0,0,0,bottom},8)||!v.contents.Live())return false;
        const auto after=Bounds(v.contents.Body());
        return after.Valid()&&Near((list.Height()-after.Height())/scale,v.gap);
    }__except(EXCEPTION_EXECUTE_HANDLER){return Skip("contents restore fault");}
}
inline bool Hide(Visit& v){
    __try{
        if(v.spawnedRoot.body){
            // Spawn can return a visible heading before its first parent read succeeds.
            // Find by private name again, but never hide a replacement or detached child.
            if(Finished(v.group))return true;
            const auto found=Child(v.group,Name);
            if(!found.count)return false;
            if(found.Body()!=v.spawnedRoot.body)return true;
            const auto& handle=found.nodes[found.count-1].handle;
            if(v.spawnedRoot.handle.slot&&(v.spawnedRoot.handle.slot!=handle.slot||
                v.spawnedRoot.handle.generation!=handle.generation))return true;
            v.root=found;v.spawnedRoot={};
        }
        if(Finished(v.root))return true;
        return v.root.Alpha(0)&&v.root.Visible(false);
    }__except(EXCEPTION_EXECUTE_HANDLER){return Skip("section hide fault");}
}
inline bool Restore(Visit& v){
    if(v.spawnedRoot.body)v.hide=true;
    if(v.hide&&Hide(v))v.hide=false;
    if(v.reserved&&RestoreList(v))v.reserved=false;
    if(v.adjusted&&RestoreContents(v))v.adjusted=false;
    if(v.hide||v.reserved||v.adjusted){
        Skip("restore readback pending");
        return false;
    }
    v={};return true;
}
inline void Release(){
    if(!visit.token||Restore(visit))return;
    for(auto& p:pending)if(!p.token){p=visit;visit={};return;}
}
inline void Drop(){
    if(visit.token||HasPending())Skip("score page exited");
    visit={};
    for(auto& p:pending)if(p.token)p={};
}
inline bool ReadyFor(const Tree& tree){
    bool space=false;
    for(const auto& p:pending){
        if(!p.token)space=true;
        else if(p.group.Body()==tree.group.Body()||p.list.Body()==tree.list.Body())return false;
    }
    return space;
}
inline bool SelectionFits(const Tree& tree,const Layout& layout){
    // A peer can become capable after navigation has begun. Never move a
    // focused row out of view on that first reservation or on tab re-entry.
    Id row{};
    if(!mem::TryFocusedWidget(row))return false;
    if(!row||row==tree.contents.Body())return true;
    for(unsigned i=0;row&&i<24;++i){
        // A verified ancestor outside the contents proves the selection is unaffected.
        // A broken walk proves nothing, so leave the stock viewport alone.
        if(row==tree.list.Body()||row==tree.group.Body()||row==tree.group.Page())return true;
        const auto parent=mem::WidgetParent(row);
        if(parent==tree.contents.Body()){
            const auto b=Bounds(row);
            return b.Valid()&&b.top>=layout.mask.top-1&&b.bottom+Height*layout.scale<=layout.mask.bottom+1;
        }
        row=parent;
    }
    return false;
}
inline const char* Reserve(const Tree& tree,const Display& d){
    const auto l=tree.Measure();
    if(!l.Fits(0))return "unexpected stock viewport";
    if(!SelectionFits(tree,l))return "waiting for visible selection";
    visit={tree.group,tree.list,tree.contents,{},d.token};
    visit.gap=(l.list.Height()-l.contents.Height())/l.scale;
    visit.adjusted=true;
    if(!visit.contents.Rect({0,0,0,l.BottomInset()-Height},8))return "contents lifetime lost";
    visit.reserved=true;
    if(!visit.list.Rect({0,Height,0,0},2)||!visit.contents.Live())return "list lifetime lost";
    const auto after=tree.Measure();
    if(!after.Fits(Height)||!Near(after.contents.Height(),l.contents.Height())||
       !Near(after.contents.top-after.list.top,l.contents.top-l.list.top))return "viewport readback failed";
    visit.confirmed=true;
    return nullptr;
}
inline const char* TryReserve(const Tree& tree,const Display& d){
    __try{return Reserve(tree,d);}
    __except(EXCEPTION_EXECUTE_HANDLER){return "native reservation fault";}
}
inline const char* Present(const Display& d,const Grid& values,const Layout& l){
    visit.root=Child(visit.group,Name,true,&visit.spawnedRoot);
    const auto& root=visit.root;
    if(!root.count)return "section creation failed";
    visit.hide=true;visit.spawnedRoot={};
    if(!root.Alpha(0)||!root.Visible(true)||!root.Fill(0,0,1,Height*l.scale/l.group.Height()))
        return "section lifetime lost";
    visit.headers=event.headers=ResolveHeaders(d.board,d.local,LocalizedName);
    if(!Row(root,true,{"CO-OP",0,.18f},{visit.headers[0].text.data(),.20f,LocalRight},
            {visit.headers[1].text.data(),PartnerLeft,1}))
        return "heading unavailable";
    for(unsigned i=0;i<Rows;++i){
        const float top=(i+1)*Pitch/Height,bottom=top+100.f/Height;
        const auto local=Child(root,LocalNames[i],true);
        if(!local.count||!local.Fill(.43f,top,LocalRight,bottom)||
           !Row(local,false,{},{},{values[i][0].c_str(),0,1},nullptr,
                i==2?&visit.percentPath[Index(d.local)]:nullptr))return "local value unavailable";
        const auto row=Child(root,RowNames[i],true);
        if(!row.count||!row.Fill(0,top,1,bottom))return "row creation failed";
        Path label{};
        if(!Row(row,false,{Titles[i],0,.41f},{},{values[i][1].c_str(),PartnerLeft,1},&label,
                i==2?&visit.percentPath[Index(Other(d.local))]:nullptr))return "row unavailable";
        const auto rb=MeasuredBounds(row),lb=MeasuredBounds(label);
        event.rowBox[2*i]=rb.top;event.rowBox[2*i+1]=rb.bottom;
        event.labelBox[2*i]=lb.top;event.labelBox[2*i+1]=lb.bottom;
    }
    const auto band=MeasuredBounds(root);
    if(band.Valid()&&(!Near(band.top,l.group.top)||!Near(band.bottom,l.list.top)||
       !Near(band.left,l.group.left)||!Near(band.right,l.group.right)))return "section readback failed";
    if(!visit.contents.Live()||!SameResult(d,ledger.View(),encounter_outcome::journal.ScoreToken(d.room.start)))
        return "result changed during layout";
    if(!root.Alpha(1))return "section lifetime lost";
    visit.shown=true;
    return nullptr;
}
inline const char* Draw(const Display& d,const Grid& values,const Layout& l){
    __try{return Present(d,values,l);}
    __except(EXCEPTION_EXECUTE_HANDLER){return "native section fault";}
}
// Late counts only touch the original, still-attached text cells. Losing a
// field must not release the viewport or recreate the paired result.
inline void Refresh(const Display& d){
    __try{
        for(unsigned seat=0;seat<2;++seat){
            const auto count=d.board.accuracy[seat];
            if(count==UnknownAccuracy||visit.accuracy[seat].count==count)continue;
            const auto cell=accuracy::Format(count);
            const auto& field=visit.percentPath[seat];
            if(!SameResult(d,ledger.View(),encounter_outcome::journal.ScoreToken(d.room.start))||
               !field.Text(cell.text.data())||!field.Live()){Skip("accuracy update refused");continue;}
            visit.accuracy[seat]=cell;
        }
    }__except(EXCEPTION_EXECUTE_HANDLER){Skip("accuracy update fault");}
}
struct Rejection {Ref group;Id token{};const char* why{};};
inline Rejection rejected;
inline bool verifiedPage{},holding{};
inline const char* Tick(const Display& d){
    if(!installed||!failed_board::returnSupported)return "page reader unsupported";
    if(!visit.token&&!HasPending()&&(!d.room||!d.capable||d.retired))return d.retired?"result retired":"no paired board";
    if(!visit.token&&!HasPending()&&!d.ready&&!d.ending&&!encounter_outcome::journal.AwaitingScore(d.token))
        return "score not pending";
    DWORD pid{};GetWindowThreadProcessId(GetForegroundWindow(),&pid);
    if(pid!=GetCurrentProcessId())return "window inactive";
    menu::ScoreTab score{};
    const auto state=menu::Read(0,event.tick,&score);
    if(score.closed){Drop();return "score page closed";}
    if(!score.found||!score.page||
       (state!=failed_board::Foreground::Scores&&!(state==failed_board::Foreground::Stranded&&score.left))){
        if(visit.token||HasPending())Skip("score page not verified");
        return score.reason?score.reason:"scores not foreground";
    }
    if(visit.token&&visit.group.Page()!=score.page){Skip("score page replaced");visit={};}
    for(auto& p:pending)if(p.token){
        if(p.group.Page()!=score.page){Skip("score page replaced");p={};}
        else Restore(p);
    }
    verifiedPage=true;
    if(!d.room||!d.capable||d.retired)return d.retired?"result retired":"no paired board";
    if(state!=failed_board::Foreground::Scores||score.boardIndex<0)return score.reason?score.reason:"scores not foreground";
    if(unsigned(score.boardIndex)!=d.boardIndex)return "different encounter tab";
    const auto current=ledger.View();
    if(!SameResult(d,current,encounter_outcome::journal.ScoreToken(d.room.start)))return "result changed during read";
    const bool awaiting=encounter_outcome::journal.AwaitingScore(d.token);
    if(!(awaiting||current.ending||current.ready))return "score not pending";
    if(awaiting&&!current.ending&&!current.ready)ledger.End(current.room);
    if(!enabled)return "section disabled";
    if(!sectionSupported)return "section unsupported";
    Tree tree{};
    if(!tree.Read(score.page,score.selected))return "stock list missing";
    if(visit.token&&!visit.Matches(tree,current.token))Release();
    if(!ReadyFor(tree))return "restore pending";
    if(rejected.token==current.token&&rejected.group.Get()==tree.group.Body())return rejected.why;
    if(!visit.token){
        const auto why=TryReserve(tree,current);
        if(why){
            if(visit.token)rejected={tree.group.nodes[tree.group.count-1],current.token,why};
            return why;
        }
    }
    const auto l=tree.Measure();
    if(!l.Fits(Height))return "viewport changed";
    event.listHeight=l.list.Height();event.viewHeight=l.view.Height();
    // The first eligible paired frame reserves the full band. A late final
    // only fills the private subtree, without changing focus or list geometry.
    if(!current.ready){holding=true;return "awaiting paired final";}
    event.values=current.board;
    if(visit.shown){
        event.headers=visit.headers;
        const auto band=MeasuredBounds(visit.root);
        if(band.Valid()&&!Near(band.bottom,l.list.top))return "viewport changed";
        Refresh(current);
        return nullptr;
    }
    for(unsigned seat=0;seat<2;++seat)visit.accuracy[seat]=accuracy::Format(current.board.accuracy[seat]);
    const auto reason=Draw(current,Values(current.board,current.local,visit.accuracy),l);
    if(reason)rejected={tree.group.nodes[tree.group.count-1],current.token,reason};
    return reason;
}
inline void Frame(Id now){
    auto d=ledger.View();
    if(d.read.Due(now)&&!d.retired){accuracy::Observe(d,now);d=ledger.View();}
    event={now,d.token,d.boardIndex,d.local};
    event.read=d.read;
    verifiedPage=holding=false;
    __try{event.reason=Tick(d);}
    __except(EXCEPTION_EXECUTE_HANDLER){event.reason="native page fault";}
    if(event.reason!=rejected.why)rejected={};
    if(event.reason&&!holding&&verifiedPage)Release();
    event.pending=HasPending();event.reserved=visit.reserved;
    event.shown=visit.shown&&!event.reason;
    if(event.shown)event.accuracy=visit.accuracy;
    trace.Record(event);
}
}
namespace scoreboard {
inline void PanelFrame(Id now){section::Frame(now);}
}
