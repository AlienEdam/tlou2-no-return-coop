// GameFrame is the only owner of Menu2 objects. No stock text or list edits.
namespace scoreboard::details {
namespace menu=failed_board::return_ui;
namespace address=native_join::native_address;
namespace pins=standalone::retail::scoreboard;
inline Id Resolve(Life ref){return ref?mem::Resolve({ref.slot,ref.generation}):0;}
inline Life Capture(Id widget){
    const auto ref=address::Weak::Capture(widget);
    return {ref.slot,ref.generation};
}
inline bool Intact(const Tree& t){
    const auto page=Resolve(t.page),tab=Resolve(t.tab),group=Resolve(t.group);
    const auto title=Resolve(t.title),description=Resolve(t.description),modifiers=Resolve(t.modifiers);
    return page&&tab&&group&&title&&description&&modifiers&&
        mem::WidgetWithin(tab,page)&&mem::WidgetWithin(group,tab)&&
        mem::WidgetWithin(title,group)&&mem::WidgetWithin(description,group)&&mem::WidgetWithin(modifiers,tab)&&
        mem::WidgetFind(tab,"detailsContainer")==group&&mem::WidgetFind(tab,"focusedTitle")==title&&
        mem::WidgetFind(tab,"focusedDescription")==description&&mem::WidgetFind(tab,"modifiersDetailsGroup")==modifiers;
}
// WidgetFind normally folds an access failure into "not found". Only a
// completed lookup may establish absence before spawning an owned widget.
inline constexpr char LabelName[]="nrPairedEncounterStatistics";
inline bool FindOwned(Id group,Id& found){
    if(!group)return false;
    __try{
        found=reinterpret_cast<Id(__fastcall*)(Id,const char*,bool)>(mem::game+pins::CheckedFind.rva)
            (group,LabelName,false);
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline Box Bounds(Id widget,const char* field){
    native_join::address_editor::Bounds b{};
    const bool read=address::ReadScreenBounds(widget,b);
    const Box box=read?Box{b.left,b.top,b.right,b.bottom}:Box{NAN,NAN,NAN,NAN};
    if(!box.Valid()&&!decision.invalid.field)decision.invalid={field,box,read};
    return box;
}
// ScreenQuad takes the transform's local rectangle as x, y, width, height.
// The first pair is a pivot-relative origin and can be zero or negative.
inline bool LocalSize(Id widget,std::array<float,2>& size){
    return mem::Read(widget+0x188+0x48+2*sizeof(float),size)&&
           std::isfinite(size[0])&&std::isfinite(size[1])&&size[0]>0&&size[1]>0;
}
// Project a stable run into page coordinates, including any lines below its widget.
inline Box StockInk(Id widget,Box box){
    __try{
        Shape before{},after{};
        std::array<float,2> size{};
        if(!menu::Object(pins::TextCast,widget)||!mem::Read(widget+0x600,before)||
           !before.slot||!before.generation||!LocalSize(widget,size))return {};
        alignas(32) float result[40]{};
        reinterpret_cast<void(__fastcall*)(Id,float*)>(mem::game+pins::TextBounds.rva)(widget,result);
        if(!mem::Read(widget+0x600,after)||before!=after||Bounds(widget,"measured widget")!=box)return {};
        return Project(box,size[0],size[1],{result[0],result[1],result[4],result[5]});
    }__except(EXCEPTION_EXECUTE_HANDLER){return {};}
}
// score-encounter-tab anchors its non-clipping details group to the
// centre of the list column + 1103. The tab is a placement frame, not a
// horizontal mask for this sibling of the scroll list.
inline bool StockColumns(Box tab,Box group){
    return tab.Valid()&&group.Valid()&&group.left>tab.right&&
        std::fabs(group.left-(tab.left+tab.Width()*.5f+1103.f))<=1.f&&
        std::fabs(group.top-tab.top-158.f)<=1.f&&
        std::fabs(group.Width()-1540.f)<=1.f&&std::fabs(group.Height()-1111.f)<=1.f;
}
inline Box MeasuredSpace(Clearance& c,Id title){
    if(!c.tab.Valid()||!c.group.Valid()||!c.title.Valid()||!c.description.Valid()||
       (c.visible&&!c.modifiers.Valid()))return {};
    auto limits=c.tab,heading=c.title,words=c.description;
    const bool side=StockColumns(c.tab,c.group);
    if(side){
        limits.left=c.group.left;limits.right=c.group.right;
        if(!c.group.Contains(heading)||words.left>=limits.right||words.right<=limits.left){
            c.measurement="text outside details column";return {};
        }
    }else if(c.edges.left>=c.edges.right)return {};
    if(c.visible&&c.modifiers.bottom+32.f>=c.edges.bottom){
        c.measurement="modifiers consume gap";return {};
    }
    if(heading.bottom+32.f>=c.edges.bottom){
        c.titleInk=StockInk(title,heading);
        if(!heading.Contains(c.titleInk)){c.measurement="title ink unavailable";return {};}
        heading.bottom=c.titleInk.bottom;
    }
    words.bottom=(std::max)(words.bottom,c.descriptionInk.bottom);
    c.recovered=Space(limits,c.group,heading,words,c.modifiers);
    c.measurement=!c.recovered.Valid()?"rendered text consumes gap":
        side?"stock details column":"measured clearance";
    return c.recovered;
}
// GameFrame owns this visit state, independently of diagnostic recording.
struct LabelVisit {
    Id token{};
    Site site{};
    bool withheld{};
};
inline LabelVisit labelVisit{};
inline Page Observe(Id now){
    menu::ScoreTab score{};
    Page page{};
    const auto state=menu::Read(0,now,&score);
    page.closed=score.closed;
    decision.found=score.found;decision.selected=score.boardIndex;
    decision.left=score.left||score.closed;
    if(decision.left||state!=failed_board::Foreground::Scores||score.boardIndex<0){
        decision.Fail(score.reason?score.reason:"scores not foreground");return page;
    }
    if(unsigned(score.boardIndex)!=decision.board){
        decision.left=true;decision.Fail("different encounter tab");return page;
    }else decision.eligible=true;
    page.index=score.boardIndex;
    if(labelVisit.withheld)return page;
    const auto tab=score.selected;
    const auto group=mem::WidgetFind(tab,"detailsContainer");
    const auto title=mem::WidgetFind(tab,"focusedTitle");
    const auto description=mem::WidgetFind(tab,"focusedDescription");
    const auto modifiers=mem::WidgetFind(tab,"modifiersDetailsGroup");
    if(!mem::WidgetWithin(group,tab)||!mem::WidgetWithin(title,group)||
       !mem::WidgetWithin(description,group)||!mem::WidgetWithin(modifiers,tab)){decision.Fail("details hierarchy missing");return page;}
    page.tree={Capture(score.page),Capture(tab),Capture(group),Capture(title),Capture(description),Capture(modifiers)};
    if(!page.tree||!Intact(page.tree)){decision.Fail("details identity unavailable");return page;}
    labelVisit.site={page.tree.page,page.tree.tab,page.tree.group};
    bool visible{};
    for(auto widget:{group,title,description})
        if(!menu::Navigation::Visible(widget,visible)||!visible){decision.Fail("details hidden");return page;}
    if(!menu::Navigation::Visible(modifiers,visible)){decision.Fail("modifiers visibility unreadable");return page;}
    auto& input=decision.layout;
    input={Bounds(tab,"tab"),Bounds(group,"group"),Bounds(title,"title"),
           Bounds(description,"description"),visible?Bounds(modifiers,"modifiers"):Box{},{},visible};
    page.anchor=input.group;
    input.Check();
    if(input.description.Valid())input.descriptionInk=StockInk(description,input.description);
    if(!input.descriptionInk.Valid())
        input.measurement=input.description.Valid()?"description ink unavailable":"invalid description";
    else page.space=MeasuredSpace(input,title);
    if(!page.space.Valid()&&!input.rejection)input.rejection=input.measurement;
    decision.group=page.anchor;decision.space=page.space;
    if(!page.space.Valid())decision.Fail(input.measurement?input.measurement:input.rejection);
    return page;
}
inline bool Opacity(Id root,float value){
    __try{
        reinterpret_cast<void(__fastcall*)(Id,float)>(mem::game+address::SetAlpha.rva)(root,value);
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool ReadShape(Id text,Shape& shape){
    return text&&mem::Read(text+0x600,shape);
}
inline bool ReadFit(Id text,const Page& page,Box widget,Box ink,bool& fits){
    const auto top=Resolve(page.tree.page);
    const auto group=Resolve(page.tree.group),tab=Resolve(page.tree.tab);
    if(!top||!group||!tab)return false;
    const auto frame=Bounds(tab,"tab");
    if(!frame.Valid())return false;
    const bool side=StockColumns(frame,page.anchor);
    bool aboveGroup=false,throughTab=false;
    fits=ink.Valid();
    auto parent=text;
    for(unsigned depth=0;depth<24;++depth){
        parent=mem::WidgetParent(parent);
        if(!parent)return false;
        auto clip=Bounds(parent,"ancestor");
        if(!clip.Valid())return false;
        // Only the stock list-width ancestors above detailsContainer are
        // non-clipping. Preserve vertical limits and all other ancestor checks.
        if(side&&aboveGroup&&parent!=top&&std::fabs(clip.left-frame.left)<=1.f&&
           std::fabs(clip.right-frame.right)<=1.f&&clip.top<=frame.top+1.f&&clip.bottom>=frame.bottom-1.f){
            clip.left=page.anchor.left;clip.right=page.anchor.right;
        }
        fits=fits&&Fits(page.space,widget,ink,clip);
        if(parent==group)aboveGroup=true;
        if(parent==tab&&aboveGroup)throughTab=true;
        if(parent==top)return throughTab;
    }
    return false;
}
// Frame-local identities, including the intermediate nodes of a wrapped
// label. Never carry a widget address into the next callback.
struct Widget {
    Id body{};
    Life ref{};
    bool Live()const{return body&&Resolve(ref)==body;}
};
inline bool Gone(Life ref){
    Id body{},again{};unsigned generation{};
    if(!mem::Read(ref.slot+8,body))return false;
    if(!body)return true;
    return mem::Read(body+0x94,generation)&&generation&&generation!=ref.generation&&
           mem::Read(ref.slot+8,again)&&again==body;
}
inline Id Group(Site site){
    const auto page=Resolve(site.page),tab=Resolve(site.tab),group=Resolve(site.group);
    return page&&tab&&group&&mem::WidgetWithin(tab,page)&&mem::WidgetWithin(group,tab)?group:0;
}
struct Label {
    Site site;
    Widget root,text{};
    bool Live(Widget w)const{
        const auto group=Group(site);
        if(!group||!root.Live()||mem::WidgetParent(root.body)!=group||!w.Live())return false;
        auto node=w.body;
        for(unsigned depth=0;depth<24;++depth){
            if(node==root.body)return true;
            node=mem::WidgetParent(node);
            if(!node||Resolve(Capture(node))!=node)return false;
        }
        return false;
    }
    bool Alpha(float value)const{return Live(root)&&Opacity(root.body,value);}
    bool Prepare(Widget w,unsigned& remaining){
        if(!remaining||!Live(w))return false;
        --remaining;
        const Id body=w.body;
        std::uint8_t hover{};
        if(!mem::Read(body+0x22a,hover))return false;
        if((hover&1)&&(!Live(w)||!mem::Write(body+0x22a,std::uint8_t(hover&0xfe))))return false;
        if(menu::Object(pins::ComponentCast,body)){
            // This setter takes enabled. Disable the wrapper itself before
            // touching any child, even when a parent already prevents focus.
            std::uint8_t flags{};
            if(!mem::Read(body+0x4e0,flags))return false;
            if(!(flags&1)){
                if(!Live(w))return false;
                reinterpret_cast<void(__fastcall*)(Id,bool)>(mem::game+pins::DisableFocus.rva)(body,false);
                if(!mem::Read(body+0x4e0,flags)||!(flags&1))return false;
            }
            if(menu::Navigation::Eligible(body))return false;
        }
        if(menu::Object(pins::TextCast,body)){
            if(text.body)return false;
            text=w;
        }
        using Get=Id(__fastcall*)(Id);
        const auto child=reinterpret_cast<Get>(mem::game+native_join::pin::TopPage.rva);
        const auto next=reinterpret_cast<Get>(mem::game+native_join::pin::NextPage.rva);
        for(auto item=child(body);item;item=next(item)){
            if(mem::WidgetParent(item)!=body||!Prepare({item,Capture(item)},remaining))return false;
        }
        return true;
    }
    bool Place(const Page& p)const{
        const float fill[]{0,0,1,1};
        if(!Live(root))return false;
        address::Rect(root.body,Margins(p.anchor,p.space),15,fill);
        if(text.body!=root.body){
            if(!Live(text))return false;
            address::Rect(text.body,{0,0,0,0},15,fill);
        }
        return true;
    }
    bool Matches(const char* wanted,bool& equal)const{
        __try{
            if(!Live(text))return false;
            const auto* value=address::WidgetTextSource(text.body);
            if(!value)return false;
            equal=std::strcmp(value,wanted)==0;
            return true;
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    bool Write(const char* wanted)const{
        if(!Live(text))return false;
        const bool returned=address::SetText(text.body,wanted);
        bool equal{};
        const bool read=Matches(wanted,equal);
        if(!read||!equal||!returned)return decision.Fail(*wanted?"text write unconfirmed":"clear unconfirmed");
        if(*wanted)decision.written=true;
        else decision.cleared=true;
        return true;
    }
    bool Empty(Layout& layout)const{
        bool empty{};
        if(!Matches("",empty))return decision.Fail("empty check unreadable");
        layout.clearing=true;
        if(!empty&&!Write(""))return false;
        // A confirmed clear supersedes any queued reflow. Empty text may
        // never produce ink. Restoring words will capture a new prior run.
        layout={};
        return true;
    }
    static bool Placed(Box actual,Box target){
        return target.Contains(actual)&&std::fabs(actual.left-target.left)<=1.f&&std::fabs(actual.top-target.top)<=1.f&&
               std::fabs(actual.right-target.right)<=1.f&&std::fabs(actual.bottom-target.bottom)<=1.f;
    }
    bool Position(const Page& p,Box& widget,bool initial)const{
        if(initial&&!Place(p))return false;
        auto outer=Bounds(root.body,"label root");
        widget=text.body==root.body?outer:Bounds(text.body,"label text");
        if(!outer.Valid()||!widget.Valid())return false;
        if(Placed(outer,p.space)&&Placed(widget,p.space))return true;
        if(initial||!Place(p))return false;
        outer=Bounds(root.body,"label root");
        widget=text.body==root.body?outer:Bounds(text.body,"label text");
        return Placed(outer,p.space)&&Placed(widget,p.space);
    }
    bool Measure(Box widget,const std::array<float,2>& size,Shape before,const Layout& layout,Box& ink)const{
        __try{
            if(!Live(text))return false;
            alignas(32) float result[40]{};
            reinterpret_cast<void(__fastcall*)(Id,float*)>(mem::game+pins::TextBounds.rva)(text.body,result);
            Shape after{};
            if(!ReadShape(text.body,after))return decision.Fail("shape unreadable");
            if(!layout.Fresh(before,after))return decision.Fail("unstable text measurement");
            const Box local{result[0],result[1],result[4],result[5]};
            if(!local.Valid())return decision.Fail("empty or invalid ink");
            decision.measured=true;
            ink=Project(widget,size[0],size[1],local);
            return true;
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    bool Reconcile(const Page& p,Layout& layout,Box widget,const std::array<float,2>& size,
                   Shape before,const std::string& words)const{
        bool equal{};
        if(!Matches(words.c_str(),equal))return decision.Fail("label text unreadable");
        const bool resized=layout.width&&layout.Resized(p,size[0]);
        if(!equal&&layout.width){
            bool empty{};
            if(!Matches("",empty)||empty)return decision.Fail("label text empty or unreadable");
        }
        // Serialize text changes behind an outstanding reflow. The getter can
        // already show new words while the previous request is still shaping.
        if(!equal&&layout.measuring){
            Box priorInk{};
            if(!Measure(widget,size,before,layout,priorInk))return false;
            layout.measuring=false;
        }
        if(resized||!equal){
            if(!Alpha(0))return decision.Fail("hide failed");
            // Save the old run even if the setter or its readback faults.
            layout.screenWidth=p.space.Width();layout.width=size[0];layout.prior=before;
            layout.pending=true;
            // A new rectangle also schedules a layout for the old words.
            // Consume it before writing a simultaneous change to the score.
            const bool submitted=equal||resized||Write(words.c_str());
            layout.measuring=submitted;
            return submitted;
        }
        layout.screenWidth=p.space.Width();layout.width=size[0];
        Box ink{};
        if(!Measure(widget,size,before,layout,ink))return false;
        layout.measuring=false;
        bool fits{};
        if(!ReadFit(text.body,p,widget,ink,fits))return decision.Fail("ancestor bounds unavailable");
        if(!fits){
            decision.Fail("ink or widget clipped");
            return Empty(layout);
        }
        decision.fit=true;
        if(!Intact(p.tree)||!Live(text))return decision.Fail("label identity changed");
        if(!Matches(words.c_str(),equal)||!equal)return decision.Fail("final text mismatch");
        if(layout.pending){
            if(!Alpha(1))return decision.Fail("reveal failed");
            decision.revealed=true;
        }
        layout.pending=false;
        return true;
    }
    // No native exception may cross the lifetime of the formatted string
    // owned by Paint. This guard also covers native calls during final checks.
    bool Guarded(const Page& p,Layout& layout,Box widget,const std::array<float,2>& size,
                 Shape before,const std::string& words)const{
        __try{return Reconcile(p,layout,widget,size,before,words);}
        __except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    bool Paint(const Page& p,const Display& d,Layout& layout)const{
        Shape before{};
        if(layout.clearing&&!Empty(layout))return false;
        if(!Live(text)||!ReadShape(text.body,before))return decision.Fail("initial shape unreadable");
        Box widget{};
        // A submitted, hidden label can still be waiting for its first run.
        // Do not measure a previous run or accept an unexpected empty string.
        if(layout.measuring&&(!before.slot||!before.generation||before==layout.prior)){
            bool empty{};
            return (Matches("",empty)&&!empty)||decision.Fail("pending label empty or unreadable");
        }
        if(!Position(p,widget,!layout.width))return decision.Fail("label placement pending");
        std::array<float,2> size{};
        if(!LocalSize(text.body,size))return decision.Fail("label size invalid");
        const auto words=Values(d).Label(size[0]);
        return Guarded(p,layout,widget,size,before,words);
    }
    bool Update(const Page* p,const Display* d,Layout* layout){
        // Keep the fallback outside traversal. A fault before the text leaf
        // must not throw through a second walk and bypass suppression.
        __try{
            unsigned remaining=24;
            if(!Prepare(root,remaining)||!text.body)return decision.Fail("label preparation failed");
            return p?Paint(*p,*d,*layout):Empty(*layout);
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
};
struct Native {
    void End(Room room){ledger.End(room);}
    bool Live(const Tree& t)const{return Intact(t)||decision.Fail("details tree changed");}
    bool Gone(Site site)const{
        return details::Gone(site.page)||details::Gone(site.tab)||details::Gone(site.group);
    }
    bool Find(Site site,Id& root)const{
        const auto group=Group(site);
        return (group&&FindOwned(group,root)&&(!root||mem::WidgetParent(root)==group))||
               decision.Fail("owned label lookup failed");
    }
    Id Spawn(const Tree& t)const{
        const auto group=Resolve(t.group);
        if(!group||!Live(t)){decision.Fail("group lost before creation");return 0;}
        using SpawnFn=Id(__fastcall*)(Id,const char*,const char*,bool,Id,const void*,Id,Id);
        const std::array<Id,3> overrides{};
        const auto root=reinterpret_cast<SpawnFn>(mem::game+native_join::pin::SpawnWidget.rva)
            (group,"menu/components/label-multiline",LabelName,true,0,overrides.data(),0,0);
        if(root)decision.created=true;
        else decision.Fail("label creation failed");
        return root;
    }
    // A failed named lookup cannot authorize creation. For suppression only,
    // walk direct children as the stock search does and match the exact name.
    Id DirectChild(Site site)const{
        const auto group=Group(site);
        if(!group)return 0;
        using Get=Id(__fastcall*)(Id);
        const auto first=reinterpret_cast<Get>(mem::game+native_join::pin::TopPage.rva);
        const auto next=reinterpret_cast<Get>(mem::game+native_join::pin::NextPage.rva);
        unsigned remaining=24;
        for(auto item=first(group);item&&remaining;item=next(item),--remaining){
            Id name{};
            if(mem::WidgetParent(item)!=group||Resolve(Capture(item))!=item||
               !menu::Navigation::Slot(item,0x28,name))return 0;
            const auto* value=reinterpret_cast<const char*(__fastcall*)(Id)>(name)(item);
            if(value&&!std::strcmp(value,LabelName))return item;
        }
        return 0;
    }
    void Suppress(Site site)const{
        __try{
            Id root{};
            if(!Find(site,root))root=DirectChild(site);
            if(root)Label{site,{root,Capture(root)}}.Alpha(0);
        }__except(EXCEPTION_EXECUTE_HANDLER){}
    }
    void Blank(Site site,Layout& layout)const{
        // Cleanup of a previous group cannot veto the current label.
        const auto active=decision;
        Clear(site,layout);
        if(site!=labelVisit.site)decision=active;
    }
    void Clear(Site site,Layout& layout)const{
        Id root{};
        if(!Find(site,root)){Suppress(site);return;}
        if(!root)return;
        Label label{site,{root,Capture(root)}};
        if(!label.Update(nullptr,nullptr,&layout))label.Alpha(0);
    }
    void Paint(Id root,const Page& p,const Display& d,Layout& layout)const{
        Label label{{p.tree.page,p.tree.tab,p.tree.group},{root,Capture(root)}};
        decision.reused=!decision.created;
        if(!label.Update(&p,&d,&layout)){
            decision.Fail("label update fault");
            layout.pending=true;
            if(!label.Alpha(0)&&label.text.body)label.Empty(layout);
        }
    }
};
inline Panel panel;
inline Native native;
inline void SuppressAll(){
    for(auto& entry:panel.sites){
        entry.layout.pending=true;
        native.Suppress(entry.site);
    }
}
inline void Tick(Id now){
    if(!installed||!detailsSupported||!failed_board::returnSupported){
        decision.Fail(!installed?"scoreboard unavailable":!detailsSupported?"label unsupported":"page reader unsupported");
        decision.finished=true;return;
    }
    const auto d=ledger.View();
    decision.token=d.token;decision.board=d.boardIndex;decision.host=d.local==Seat::Host;
    if(labelVisit.token!=d.token)labelVisit={d.token};
    decision.start=d.room.start;decision.encounter=d.room.encounter;
    decision.paired=d.capable;decision.final=d.ready;
    if(!d.capable&&panel.sites.empty()){
        decision.Fail(d.room?"peer capability absent":"no paired room");decision.finished=true;return;
    }
    const auto token=encounter_outcome::journal.ScoreToken(d.room.start);
    const bool awaiting=encounter_outcome::journal.AwaitingScore(d.token);
    decision.matching=token&&token==d.token;
    Page page{};
    if(!d.capable||d.retired||!decision.matching||!(awaiting||d.ending||d.ready)){
        decision.finished=true;
        decision.Fail(!d.capable?"peer capability absent":d.retired?"result retired":
                      !decision.matching?"result token mismatch":"score not pending");
    }else{
        DWORD pid{};
        GetWindowThreadProcessId(GetForegroundWindow(),&pid);
        if(pid==GetCurrentProcessId())page=Observe(now);
        else{decision.left=true;decision.Fail("window inactive");}
    }
    // The session can retire or replace a result during native page traversal.
    // Recheck before publishing and never rebind a saved snapshot on cleanup.
    const auto current=ledger.View();
    if(d.room!=current.room||d.token!=current.token||d.boardIndex!=current.boardIndex){
        decision.finished=true;decision.Fail("result changed during read");page={};
    }
    const auto currentToken=encounter_outcome::journal.ScoreToken(current.room.start);
    if(decision.eligible){
        if(current.retired||currentToken!=current.token)decision.Fail("result expired during read");
        decision.final=current.ready;
    }
    panel.Frame(native,current,currentToken,awaiting,page);
}
}
namespace scoreboard {
inline void PanelFrame(Id now){
    details::decisions.Begin(now);
    __try{details::Tick(now);}
    __except(EXCEPTION_EXECUTE_HANDLER){
        details::decision.Fail("native page or label fault");
        details::SuppressAll();
    }
    // Only a real departure or a different result starts another attempt.
    // Menu animation before the encounter tab becomes eligible is unrelated.
    const auto& frame=details::decision;
    if(frame.left||frame.finished)details::labelVisit={};
    else if(frame.reason&&(frame.eligible||details::labelVisit.site.group))details::labelVisit.withheld=true;
    details::decisions.Finish();
}
}
