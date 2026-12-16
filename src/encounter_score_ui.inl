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
inline Box Bounds(Id widget){
    native_join::address_editor::Bounds b{};
    if(!address::ScreenBounds(widget,b))return {};
    return {b.left,b.top,b.right,b.bottom};
}
inline Page Observe(Id now){
    menu::ScoreTab score{};
    Page page{};
    const auto state=menu::Read(0,now,&score);
    page.closed=score.closed;
    if(state!=failed_board::Foreground::Scores||score.boardIndex<0)return page;
    page.index=score.boardIndex;
    const auto tab=score.selected;
    const auto group=mem::WidgetFind(tab,"detailsContainer");
    const auto title=mem::WidgetFind(tab,"focusedTitle");
    const auto description=mem::WidgetFind(tab,"focusedDescription");
    const auto modifiers=mem::WidgetFind(tab,"modifiersDetailsGroup");
    if(!mem::WidgetWithin(group,tab)||!mem::WidgetWithin(title,group)||
       !mem::WidgetWithin(description,group)||!mem::WidgetWithin(modifiers,tab))return page;
    page.tree={Capture(score.page),Capture(tab),Capture(group),Capture(title),Capture(description),Capture(modifiers)};
    if(!page.tree||!Intact(page.tree))return page;
    bool visible{};
    for(auto widget:{group,title,description})
        if(!menu::Navigation::Visible(widget,visible)||!visible)return page;
    if(!menu::Navigation::Visible(modifiers,visible))return page;
    const auto extra=visible?Bounds(modifiers):Box{};
    if(visible&&!extra.Valid())return page;
    page.anchor=Bounds(group);
    page.space=Space(Bounds(tab),page.anchor,Bounds(title),Bounds(description),extra);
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
inline bool Inside(Id text,const Page& page,Box widget,Box ink){
    const auto top=Resolve(page.tree.page);
    if(!top||!ink.Valid())return false;
    auto parent=text;
    for(unsigned depth=0;depth<24;++depth){
        parent=mem::WidgetParent(parent);
        if(!parent||!Fits(page.space,widget,ink,Bounds(parent)))return false;
        if(parent==top)return true;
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
        if(menu::Object(pins::ComponentCast,body)&&menu::Navigation::Eligible(body)){
            if(!Live(w))return false;
            reinterpret_cast<void(__fastcall*)(Id,bool)>(mem::game+pins::DisableFocus.rva)(body,true);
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
        if(!Live(text))return false;
        const auto* value=address::WidgetTextSource(text.body);
        if(!value)return false;
        equal=std::strcmp(value,wanted)==0;
        return true;
    }
    bool Empty()const{
        bool empty{};
        return Matches("",empty)&&(empty||(Live(text)&&address::SetText(text.body,"")));
    }
    bool Paint(const Page& p,const Display& d,Layout& layout)const{
        Shape before{};
        if(!Live(text)||!ReadShape(text.body,before))return false;
        const bool alreadyPlaced=!layout.width&&Bounds(text.body).Width()==p.space.Width();
        if((layout.space!=p.space||layout.anchor!=p.anchor)&&!Place(p))return false;
        const auto widget=Bounds(text.body);
        std::array<float,2> size{};
        if(!widget.Valid()||!mem::Read(text.body+0x188+0x48,size)||!std::isfinite(size[0])||
           !std::isfinite(size[1])||size[0]<=0||size[1]<=0||
           std::fabs(widget.Width()-p.space.Width())>1.f)return Empty();

        const auto words=Values(d).Label(size[0]);
        bool equal{};
        if(!Matches(words.c_str(),equal))return false;
        // Only reuse a still-identical shaped run for the same words and width.
        // Recheck its ink and every ancestor, even while the label is empty.
        const bool resized=!alreadyPlaced&&layout.Resized(p,size[0]);
        const bool retryClip=!resized&&layout.clipped==before&&layout.clippedWords==words;
        if(resized||(!equal&&!retryClip)){
            if(!Alpha(0))return Empty();
            // A final can replace a pending width-only request immediately.
            if(!equal&&(!Live(text)||!address::SetText(text.body,words.c_str())))return false;
            layout={p.space,p.anchor,size[0],before,true};
            return true;
        }
        if(!layout.width)layout.pending=true;
        layout.space=p.space;layout.anchor=p.anchor;layout.width=size[0];
        alignas(32) float result[40]{};
        reinterpret_cast<void(__fastcall*)(Id,float*)>(mem::game+pins::TextBounds.rva)(text.body,result);
        Shape after{};
        if(!ReadShape(text.body,after))return false;
        if(!layout.Fresh(before,after))return false;
        const auto ink=Project(widget,size[0],size[1],{result[0],result[1],result[4],result[5]});
        if(!Inside(text.body,p,widget,ink)){
            layout.clipped=before;layout.clippedWords=words;
            return Empty();
        }
        if(!Intact(p.tree)||!Live(text))return false;
        if(!equal){
            if(!Alpha(0)||!Live(text)||!address::SetText(text.body,words.c_str()))return false;
            layout.pending=true;
            return true;
        }
        if(layout.pending&&!Alpha(1))return false;
        layout.pending=false;
        layout.clipped={};layout.clippedWords.clear();
        return true;
    }
    bool Update(const Page* p,const Display* d,Layout* layout){
        // Keep the fallback outside traversal. A fault before the text leaf
        // must not throw through a second walk and bypass suppression.
        __try{
            unsigned remaining=24;
            if(!Prepare(root,remaining)||!text.body)return false;
            return p?Paint(*p,*d,*layout):Empty();
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
};
struct Native {
    void End(Room room){ledger.End(room);}
    bool Live(const Tree& t)const{return Intact(t);}
    bool Gone(Site site)const{
        return details::Gone(site.page)||details::Gone(site.tab)||details::Gone(site.group);
    }
    bool Find(Site site,Id& root)const{
        const auto group=Group(site);
        return group&&FindOwned(group,root)&&(!root||mem::WidgetParent(root)==group);
    }
    Id Spawn(const Tree& t)const{
        const auto group=Resolve(t.group);
        if(!group||!Live(t))return 0;
        using SpawnFn=Id(__fastcall*)(Id,const char*,const char*,bool,Id,const void*,Id,Id);
        const std::array<Id,3> overrides{};
        return reinterpret_cast<SpawnFn>(mem::game+native_join::pin::SpawnWidget.rva)
            (group,"menu/components/label-multiline",LabelName,true,0,overrides.data(),0,0);
    }
    void Blank(Site site)const{
        Id root{};
        if(!Find(site,root)||!root)return;
        Label label{site,{root,Capture(root)}};
        if(!label.Update(nullptr,nullptr,nullptr))label.Alpha(0);
    }
    void Paint(Id root,const Page& p,const Display& d,Layout& layout)const{
        Label label{{p.tree.page,p.tree.tab,p.tree.group},{root,Capture(root)}};
        if(!label.Update(&p,&d,&layout)){
            layout.pending=true;
            label.Alpha(0);
        }
    }
};
inline Panel panel;
inline Native native;
inline void Tick(Id now){
    const auto d=ledger.View();
    if(!d.capable&&panel.sites.empty())return;
    const auto token=encounter_outcome::journal.ScoreToken(d.room.start);
    const bool awaiting=encounter_outcome::journal.AwaitingScore(d.token);
    Page page{};
    if(d.capable&&!d.retired&&token&&token==d.token&&(awaiting||d.ending||d.ready)){
        DWORD pid{};
        GetWindowThreadProcessId(GetForegroundWindow(),&pid);
        if(pid==GetCurrentProcessId())page=Observe(now);
    }
    // The session can retire or replace a result during native page traversal.
    // Recheck before publishing and never rebind a saved snapshot on cleanup.
    const auto current=ledger.View();
    if(d.room!=current.room||d.token!=current.token||d.boardIndex!=current.boardIndex)page={};
    panel.Frame(native,current,encounter_outcome::journal.ScoreToken(current.room.start),awaiting,page);
}
}
namespace scoreboard {
inline void PanelFrame(Id now){
    if(!installed||!detailsSupported||!failed_board::returnSupported)return;
    __try{details::Tick(now);}
    __except(EXCEPTION_EXECUTE_HANDLER){}
}
}
