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

inline Id Child(Id parent,const char* name){
    // A fault must not be mistaken for permission to create another widget.
    const auto found=reinterpret_cast<Id(__fastcall*)(Id,const char*,bool)>(mem::game+pins::CheckedFind.rva)
        (parent,name,false);
    return found&&mem::WidgetParent(found)==parent?found:0;
}
inline Id Owned(Id parent,const char* name,bool& created){
    auto node=Child(parent,name);
    if(!node){
        using Spawn=Id(__fastcall*)(Id,const char*,const char*,bool,Id,const void*,Id,Id);
        const std::array<Id,3> overrides{};
        node=reinterpret_cast<Spawn>(mem::game+native_join::pin::SpawnWidget.rva)
            (parent,Resource,name,true,0,overrides.data(),0,0);
        if(!node||mem::WidgetParent(node)!=parent)return 0;
        created=true;
    }
    return node;
}
inline void Alpha(Id node,float alpha){
    reinterpret_cast<void(__fastcall*)(Id,float)>(mem::game+address::SetAlpha.rva)(node,alpha);
}
inline void Visible(Id node,bool show){
    reinterpret_cast<void(__fastcall*)(Id,bool)>(mem::game+native_join::pin::WidgetVisible.rva)(node,show);
}
inline bool Passive(Id node){
    std::uint8_t hover{};
    return node&&mem::Read(node+0x22a,hover)&&!(hover&1);
}
inline bool Text(Id widget,const char* value){
    // Join's address reader intentionally rejects non-ASCII. Compare the
    // owned UTF-8 bytes under Draw's native guard without changing that reader.
    if(!address::SetText(widget,value))return false;
    const auto* check=address::WidgetTextSource(widget);
    return check&&!std::strncmp(check,value,std::strlen(value)+1);
}
inline void Fill(Id widget,float l,float t,float r,float b){
    const float anchors[]{l,t,r,b};
    address::Rect(widget,{0,0,0,0},15,anchors);
}
// The statistics heading already has three caption widgets, a line and
// three hidden stock data cells. Use the latter instead of focusable items.
inline bool Row(Id node,bool header,const char* label,const char* you,const char* partner){
    if(!Passive(node)||!menu::Object(pins::ComponentCast,node))return false;
    std::uint8_t flags{};
    if(!mem::Read(node+0x4e0,flags))return false;
    if(!(flags&1)){
        reinterpret_cast<void(__fastcall*)(Id,bool)>(mem::game+pins::DisableFocus.rva)(node,false);
        if(!mem::Read(node+0x4e0,flags)||!(flags&1))return false;
    }
    if(menu::Navigation::Eligible(node))return false;
    const auto line=Child(node,"line");
    if(!Passive(line))return false;
    Visible(line,header);
    if(header)Fill(line,0,98.f/Height,1,100.f/Height);
    const char* const values[]{label,you,partner};
    const float top=header?18.f/Height:.285f,bottom=header?81.f/Height:.715f;
    for(unsigned col=0;col<3;++col){
        const auto caption=Child(node,Heading[col]),field=Child(node,Fields[col]);
        if(!Passive(caption)||!Passive(field)||!menu::Object(pins::TextCast,caption)||
           !menu::Object(pins::TextCast,field))return false;
        Visible(caption,header);Visible(field,!header);
        const auto cell=header?caption:field;
        // The stock middle value is centered, while its heading aligns right.
        // Give the middle caption room for a duplicated character's suffix.
        constexpr float headingEdges[][2]={{0,.18f},{.20f,.61f},{.63f,1}};
        constexpr float valueEdges[][2]={{0,.41f},{.43f,.69f},{.715f,1}};
        const auto& edges=header?headingEdges[col]:valueEdges[col];
        Fill(cell,edges[0],top,edges[1],bottom);
        if(!Text(cell,values[col]))return false;
    }
    return true;
}
inline Box Bounds(Id widget){
    native_join::address_editor::Bounds b{};
    if(!widget||!address::ReadScreenBounds(widget,b))return {};
    return {b.left,b.top,b.right,b.bottom};
}
struct Tree {
    Id group{},list{},contents{},mask{},view{},bar{};
    bool Read(Id tab){
        group=mem::WidgetFind(tab,"stats-group");
        if(!group||!mem::WidgetWithin(group,tab))return false;
        list=Child(group,"stats-list-view");
        if(!list)return false;
        contents=Child(list,"contents");mask=Child(list,"mask");
        view=Child(list,"view");bar=Child(list,"vscroll");
        return contents&&mask&&view&&bar;
    }
    Layout Measure()const{
        Layout l{Bounds(group),Bounds(list),Bounds(mask),Bounds(view),Bounds(bar),Bounds(contents)};
        float height{};
        if(mem::Read(group+0x188+0x54,height)&&height>0)l.scale=l.group.Height()/height;
        return l;
    }
};
inline bool Gone(Weak ref){
    Id body{};unsigned generation{};
    return ref.slot&&mem::Read(ref.slot+8,body)&&(!body||
           (mem::Read(body+0x94,generation)&&generation&&generation!=ref.generation));
}
struct Visit {
    Weak group,list,contents,root;
    Id token{};
    bool reserved{},adjusted{},shown{},retiring{};
    float originalBottom{};
    Headers headers{};
    bool Matches(const Tree& tree,Id result)const{
        return token==result&&group.Get()==tree.group&&list.Get()==tree.list&&
               contents.Get()==tree.contents&&root.Get()&&mem::WidgetParent(root.Get())==tree.group;
    }
};
inline Visit visit;
inline Event event;
inline bool Restore(){
    if(!visit.token)return true;
    visit.retiring=true;
    const auto root=visit.root.Get();
    if(root){Alpha(root,0);Visible(root,false);}
    else if(visit.root.slot&&!Gone(visit.root))return false;
    const auto list=visit.list.Get(),contents=visit.contents.Get(),group=visit.group.Get();
    if((visit.reserved||visit.adjusted)&&!Gone(visit.list)){
        if(!list||!group||mem::WidgetParent(list)!=group)return false;
        if(visit.adjusted){
            if(!contents||mem::WidgetParent(contents)!=list)return false;
            float bottom=visit.originalBottom;
            if(visit.reserved&&visit.shown){
                // Scrolling changes both content offsets. Undo only our delta,
                // never replay the scroll position from entry.
                const auto box=Bounds(list),body=Bounds(contents);
                float height{};
                if(!box.Valid()||!body.Valid()||!mem::Read(list+0x188+0x54,height)||!(height>0))return false;
                bottom=(box.bottom-body.bottom)*height/box.Height()+Height;
            }
            address::Rect(contents,{0,0,0,bottom},8);
            visit.adjusted=false;
        }
        if(visit.reserved)address::Rect(list,{0,0,0,0},2);
        event.restored=true;
    }
    visit={};return true;
}
inline const char* Present(const Tree& tree,const Display& d,const Grid& values){
    if(visit.token&&!Restore())return "previous layout still pending";
    const auto l=tree.Measure();
    if(l.list.Valid()&&l.view.Valid()){
        event.listHeight=l.list.Height();event.viewHeight=l.view.Height();
    }
    if(!l.Fits(0))return "unexpected stock viewport";

    const auto root=Owned(tree.group,Name,event.created);
    if(!root)return "section creation failed";
    Alpha(root,0);
    visit={Weak::Capture(tree.group),Weak::Capture(tree.list),Weak::Capture(tree.contents),
           Weak::Capture(root),d.token};
    if(!visit.Matches(tree,d.token))return "section identity lost";
    Visible(root,true);
    Fill(root,0,0,1,Height*l.scale/l.group.Height());
    visit.headers=event.headers=ResolveHeaders(d.board,d.local,LocalizedName);
    if(!Row(root,true,"CO-OP",visit.headers[0].text.data(),visit.headers[1].text.data()))
        return "heading unavailable";
    for(unsigned i=0;i<Rows;++i){
        const auto row=Owned(root,RowNames[i],event.created);
        if(!row)return "row creation failed";
        const float top=(i+1)*Pitch;
        Fill(row,0,top/Height,1,(top+100)/Height);
        if(!Row(row,false,Titles[i],values[i][0].c_str(),values[i][1].c_str()))return "row unavailable";
    }
    if(!visit.Matches(tree,d.token))return "layout replaced";
    // Both list and contents stretch vertically. Compensate at the bottom
    // before reducing the list so even short contents retain positive height.
    // The mask, view and scrollbar inherit the new viewport automatically.
    visit.originalBottom=l.BottomInset();
    visit.adjusted=true;
    address::Rect(tree.contents,{0,0,0,visit.originalBottom-Height},8);
    visit.reserved=true;
    address::Rect(tree.list,{0,Height,0,0},2);
    const auto after=tree.Measure();
    const auto band=Bounds(root);
    if(!after.Fits(Height)||!band.Valid()||!Near(band.top,after.group.top)||!Near(band.bottom,after.list.top)||
       !Near(band.left,after.group.left)||!Near(band.right,after.group.right)||
       !Near(after.contents.Height(),l.contents.Height())||
       !Near(after.contents.top-after.list.top,l.contents.top-l.list.top))return "viewport readback failed";
    event.listHeight=after.list.Height();event.viewHeight=after.view.Height();
    if(!visit.Matches(tree,d.token)||!SameResult(d,ledger.View(),encounter_outcome::journal.ScoreToken(d.room.start)))
        return "result changed during layout";
    Alpha(root,1);visit.shown=true;
    return nullptr;
}
// Keep formatting and C++ destructors outside the native exception boundary.
inline const char* Draw(const Tree& tree,const Display& d,const Grid& values){
    __try{return Present(tree,d,values);}
    __except(EXCEPTION_EXECUTE_HANDLER){return "native section fault";}
}
struct Rejection {Weak group;Id token{};const char* why{};};
inline Rejection rejected;
inline const char* Tick(const Display& d){
    if(!installed||!failed_board::returnSupported)return "page reader unsupported";
    if(!d.room||!d.capable||d.retired)return d.retired?"result retired":"no paired board";
    if(!SameResult(d,d,encounter_outcome::journal.ScoreToken(d.room.start)))return "result token mismatch";
    const bool awaiting=encounter_outcome::journal.AwaitingScore(d.token);
    if(!(awaiting||d.ending||d.ready))return "score not pending";
    DWORD pid{};GetWindowThreadProcessId(GetForegroundWindow(),&pid);
    if(pid!=GetCurrentProcessId())return "window inactive";
    menu::ScoreTab score{};
    if(menu::Read(0,event.tick,&score)!=failed_board::Foreground::Scores||score.closed||score.boardIndex<0)
        return score.reason?score.reason:"scores not foreground";
    if(unsigned(score.boardIndex)!=d.boardIndex)return "different encounter tab";
    const auto current=ledger.View();
    if(!SameResult(d,current,encounter_outcome::journal.ScoreToken(d.room.start)))return "result changed during read";
    // Existing finalization fallback is independent of the display switch.
    if(awaiting&&!current.ending&&!current.ready)ledger.End(current.room);
    if(!enabled)return "section disabled";
    if(!sectionSupported)return "section unsupported";
    if(!current.ready)return "awaiting paired final";
    Tree tree{};
    if(!mem::WidgetWithin(score.selected,score.page)||!tree.Read(score.selected))return "stock list missing";
    event.values=current.board;
    if(visit.shown&&visit.Matches(tree,current.token)&&!visit.retiring){
        event.headers=visit.headers;
        const auto l=tree.Measure();
        if(!l.Fits(Height)||!Near(Bounds(visit.root.Get()).bottom,l.list.top))return "viewport changed";
        event.listHeight=l.list.Height();event.viewHeight=l.view.Height();
        return nullptr;
    }
    if(rejected.token==current.token&&rejected.group.Get()==tree.group)return rejected.why;
    const auto reason=Draw(tree,current,Values(current.board,current.local));
    if(reason)rejected={Weak::Capture(tree.group),current.token,reason};
    return reason;
}
inline void Frame(Id now){
    const auto d=ledger.View();
    event={now,d.token,d.boardIndex,d.local};
    __try{event.reason=Tick(d);}
    __except(EXCEPTION_EXECUTE_HANDLER){event.reason="native page fault";}
    if(event.reason!=rejected.why)rejected={};
    if(event.reason){
        __try{if(!Restore())event.reason="restore pending";}
        __except(EXCEPTION_EXECUTE_HANDLER){event.reason="native restore fault";}
    }
    event.shown=visit.shown&&!event.reason;
    trace.Record(event);
}
}
namespace scoreboard {
inline void PanelFrame(Id now){section::Frame(now);}
}
