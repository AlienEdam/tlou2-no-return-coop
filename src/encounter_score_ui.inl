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
inline bool Passive(Id widget){
    // Clear only this owned widget's hover bit, as gui2-set-widget-hoverable does.
    std::uint8_t hover{};
    if(!mem::Read(widget+0x22a,hover)||((hover&1)&&!mem::Write(widget+0x22a,std::uint8_t(hover&0xfe))))return false;
    if(menu::Object(pins::ComponentCast,widget)){
        reinterpret_cast<void(__fastcall*)(Id,bool)>(mem::game+pins::DisableFocus.rva)(widget,true);
        if(menu::Navigation::Eligible(widget))return false;
    }
    return true;
}
inline bool Prepare(Id widget,Id& text,unsigned& remaining,bool clear){
    if(!remaining)return false;
    --remaining;
    const bool leaf=menu::Object(pins::TextCast,widget)!=0;
    const bool cleared=!leaf||!clear||address::SetText(widget,"");
    bool ok=Passive(widget)&&cleared;
    if(leaf){
        if(text)ok=false;
        text=widget;
    }
    using Get=Id(__fastcall*)(Id);
    const auto child=reinterpret_cast<Get>(mem::game+native_join::pin::TopPage.rva);
    const auto next=reinterpret_cast<Get>(mem::game+native_join::pin::NextPage.rva);
    for(auto item=child(widget);item;item=next(item)){
        if(!remaining||mem::WidgetParent(item)!=widget)return false;
        if(!Prepare(item,text,remaining,clear))ok=false;
    }
    return ok;
}
inline void Place(Id root,Id text,Box a,Box b){
    const float fill[]{0,0,1,1};
    address::Rect(root,Margins(a,b),15,fill);
    if(text!=root)address::Rect(text,{0,0,0,0},15,fill);
}
struct Native {
    void End(Room room){ledger.End(room);}
    bool Live(const Tree& t)const{return Intact(t);}
    bool Find(Life parent,Id& root)const{
        const auto group=Resolve(parent);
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
    void Empty(Id root)const{
        // Even a partially prepared resource can contain a visible text leaf.
        // Opacity is a last resort if the traversal or empty write fails.
        unsigned remaining=24;
        Id unused{};
        if(!Prepare(root,unused,remaining,true)||!unused)Opacity(root,0);
    }
    void Blank(Life group)const{
        Id root{};
        if(Find(group,root)&&root)Empty(root);
    }
    bool Paint(Id root,const Page& p,const Display& d,Layout& layout)const{
        Id text{};unsigned remaining=24;
        if(mem::WidgetParent(root)!=Resolve(p.tree.group)||!Prepare(root,text,remaining,false)||
           !text||Resolve(Capture(root))!=root||Resolve(Capture(text))!=text||!Live(p.tree))return false;

        const bool moved=layout.space!=p.space||layout.anchor!=p.anchor;
        if(moved)Place(root,text,p.anchor,p.space);
        const auto widget=Bounds(text);
        std::array<float,2> size{};
        if(!widget.Valid()||!mem::Read(text+0x188+0x48,size)||!std::isfinite(size[0])||
           !std::isfinite(size[1])||size[0]<=0||size[1]<=0||
           std::fabs(widget.Width()-p.space.Width())>1.f)return false;

        const auto words=Values(d).Label(size[0]);
        const bool reflow=layout.Changed(p,size[0],words);
        if(!moved&&!reflow&&layout.overflow)return true; // Already empty.
        Shape before{};
        if(!ReadShape(text,before))return false;
        if(reflow||layout.overflow){
            // Opacity is only for staging an unmeasured candidate. A failure
            // here or anywhere in preparation sends empty text to the leaf.
            if(!Opacity(root,0))return false;
            if(layout.pending&&!layout.Fresh(before,before))return true;
            if(!address::SetText(text,words.c_str()))return false;
            layout={p.space,p.anchor,words,size[0],before,true,false};
            return true;
        }
        layout.space=p.space;layout.anchor=p.anchor;
        if(layout.pending&&!layout.Fresh(before,before))return true;
        alignas(32) float result[40]{};
        reinterpret_cast<void(__fastcall*)(Id,float*)>(mem::game+pins::TextBounds.rva)(text,result);
        Shape after{};
        if(!ReadShape(text,after)||!layout.Fresh(before,after))return false;
        const auto ink=Project(widget,size[0],size[1],{result[0],result[1],result[4],result[5]});
        if(!Inside(text,p,widget,ink)){
            if(!address::SetText(text,""))return false;
            layout.overflow=true;layout.pending=false;
            return true;
        }
        if(!Live(p.tree)||mem::WidgetParent(root)!=Resolve(p.tree.group)||!mem::WidgetWithin(text,root))return false;
        if(layout.pending&&!Opacity(root,1))return false;
        layout.pending=false;
        return true;
    }
};
inline Panel panel;
inline Native native;
inline void Tick(Id now){
    const auto d=ledger.View();
    if(!d.capable&&!panel.group)return;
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
    __except(EXCEPTION_EXECUTE_HANDLER){
        __try{details::panel.Clear(details::native);}
        __except(EXCEPTION_EXECUTE_HANDLER){}
    }
}
}
