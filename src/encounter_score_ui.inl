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
inline Health Inspect(Life ref){
    Id body{},again{};unsigned generation{};std::uint8_t flags{};
    if(!ref||!mem::Read(ref.slot+8,body))return Health::Unknown;
    if(!body)return Health::Gone;
    if(!mem::Read(body+0x94,generation)||!mem::Read(body+0xc,flags)||
       !mem::Read(ref.slot+8,again)||again!=body)return Health::Unknown;
    if(!generation)return Health::Retired;
    if(generation!=ref.generation)return Health::Gone;
    return flags&1?Health::Retired:Health::Live;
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
inline constexpr char LabelName[]="nrEncounterSummary";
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
inline void Alpha(Id widget,float alpha){
    reinterpret_cast<void(__fastcall*)(Id,float)>(mem::game+address::SetAlpha.rva)(widget,alpha);
}
inline bool TryHide(Id root){
    __try{Alpha(root,0);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool ReadShape(Id text,Shape& shape){
    return text&&mem::Read(text+0x600,shape);
}
inline bool Measured(Id text,const Page& page,Measurement& measurement){
    // The local-rect binding and ScreenQuad use the transform's XY size.
    // The shaped text handle names the same run on both sides of the query.
    Shape before{},after{};
    std::array<float,2> size{};
    if(!ReadShape(text,before)||!before.slot||!before.generation||
       !mem::Read(text+0x188+0x48,size))return false;
    alignas(32) float result[40]{};
    reinterpret_cast<void(__fastcall*)(Id,float*)>(mem::game+pins::TextBounds.rva)(text,result);
    if(!ReadShape(text,after)||!measurement.Fresh(before,after))return false;
    const auto widget=Bounds(text);
    const auto ink=Project(widget,size[0],size[1],{result[0],result[1],result[4],result[5]});
    // Conservatively treat every enclosing widget as a possible clip. The
    // title isn't an ancestor. The label is a direct child of the group.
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
    if(!mem::Read(widget+0x22a,hover)||!mem::Write(widget+0x22a,std::uint8_t(hover&0xfe)))return false;
    if(menu::Object(pins::ComponentCast,widget)){
        reinterpret_cast<void(__fastcall*)(Id,bool)>(mem::game+pins::DisableFocus.rva)(widget,true);
        if(menu::Navigation::Eligible(widget))return false;
    }
    return true;
}
inline bool Prepare(Id widget,Id& text,unsigned& remaining){
    if(!remaining||!Passive(widget))return false;
    --remaining;
    if(menu::Object(pins::TextCast,widget)){
        if(text)return false;
        text=widget;
    }
    using Get=Id(__fastcall*)(Id);
    const auto child=reinterpret_cast<Get>(mem::game+native_join::pin::TopPage.rva);
    const auto next=reinterpret_cast<Get>(mem::game+native_join::pin::NextPage.rva);
    for(auto item=child(widget);item;item=next(item))
        if(mem::WidgetParent(item)!=widget||!Prepare(item,text,remaining))return false;
    return true;
}
inline void Place(Id root,Id text,Box a,Box b){
    const float fill[]{0,0,1,1};
    address::Rect(root,Margins(a,b),15,fill);
    if(text!=root)address::Rect(text,{0,0,0,0},15,fill);
}
inline void Play(ISpVoice& voice,Reading& reading){
    const std::wstring words(reading.words.begin(),reading.words.end());
    // A worker delayed in COM setup cannot claim a superseded request.
    if(!reading.Begin())return;
    if(reading.stop.load()){reading.CancelQueued();return;}
    if(reading.phase.load()!=Phase::Starting)return;
    if(voice.Speak(words.c_str(),SPF_ASYNC|SPF_IS_NOT_XML,nullptr)!=S_OK){
        reading.FailSetup();return;
    }
    if(!reading.Accepted()){
        voice.Speak(nullptr,SPF_ASYNC|SPF_PURGEBEFORESPEAK,nullptr);
        return;
    }
    for(;;){
        if(reading.stop.load()){
            voice.Speak(nullptr,SPF_ASYNC|SPF_PURGEBEFORESPEAK,nullptr);
            reading.phase=Phase::Interrupted;return;
        }
        const auto done=voice.WaitUntilDone(50);
        if(done==S_FALSE)continue;
        reading.phase=done==S_OK?Phase::Completed:Phase::Failed;
        return;
    }
}
inline DWORD WINAPI Narrate(void* arg){
    std::unique_ptr<Request> ticket(static_cast<Request*>(arg));
    auto& reading=**ticket;
    if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))){
        reading.FailSetup();return 0;
    }
    ISpVoice* voice{};
    if(SUCCEEDED(CoCreateInstance(__uuidof(SpVoice),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&voice)))&&voice){
        try{Play(*voice,reading);}catch(...){reading.phase=Phase::Failed;}
        voice->Release();
    }else reading.FailSetup();
    CoUninitialize();
    return 0;
}

struct Native {
    Life leaf{};
    Box lastSpace{},lastAnchor{};
    Board lastBoard{};
    Measurement measurement{};
    std::string literal;
    bool final{},written{},visible{};
    Id nextKill{};
    void End(Room room){ledger.End(room);}
    bool Live(const Tree& t)const{return Intact(t);}
    Health Check(const Tree& t,const Child& label)const{
        for(const auto& ref:{t.page,t.tab,t.group,t.title,t.description,t.modifiers,label.handle,leaf}){
            const auto health=Inspect(ref);
            if(health!=Health::Live)return health;
        }
        const auto root=Resolve(label.handle),text=Resolve(leaf),group=Resolve(t.group);
        if(!root||!text||!group||!Intact(t)||mem::WidgetParent(root)!=group||
           !mem::WidgetWithin(text,root))return Health::Unknown;
        return Health::Live;
    }
    void Hide(const Child& label){
        if(const auto root=Resolve(label.handle)){
            if(TryHide(root))visible=false;
        }
    }
    bool Remove(Child& label,Life parent){
        const auto clear=[&]{*this={};return true;};
        if(!label.handle){
            // Initial capture failed. Do not dereference a saved raw address.
            // Recover only the same named child under the same live parent.
            if(Inspect(parent)==Health::Gone)return clear();
            const auto group=Resolve(parent);
            Id found{};
            if(!group||!FindOwned(group,found)||found!=label.raw||mem::WidgetParent(found)!=group)return false;
            label.handle=Capture(found);
            if(!label.handle){
                TryHide(found);
                return false;
            }
        }
        if(Inspect(label.handle)==Health::Gone)return clear();
        const auto root=Resolve(label.handle);
        if(!root)return false;
        TryHide(root); // A failing opacity setter must not prevent destruction.
        const auto now=GetTickCount64();
        if(now>=nextKill){
            nextKill=now+1000;
            reinterpret_cast<void(__fastcall*)(Id)>(mem::game+pins::KillWidget.rva)(root);
        }
        return Inspect(label.handle)==Health::Gone&&clear();
    }
    void Spawn(Child& label,const Tree& t){
        const auto group=Resolve(t.group);
        Id existing{};
        if(!group||!FindOwned(group,existing)||existing||!Intact(t))return;
        using SpawnFn=Id(__fastcall*)(Id,const char*,const char*,bool,Id,const void*,Id,Id);
        const std::array<Id,3> overrides{};
        label.raw=reinterpret_cast<SpawnFn>(mem::game+native_join::pin::SpawnWidget.rva)
            (group,"menu/components/label-multiline",LabelName,true,0,overrides.data(),0,0);
    }
    bool Setup(Child& label,const Tree& t){
        // The fresh return is already owned. Hide even if weak capture fails.
        const bool hidden=TryHide(label.raw);
        label.handle=Capture(label.raw);
        if(!hidden||!label.handle)return false;
        const auto root=Resolve(label.handle);
        if(!root||root!=label.raw)return false;
        const auto group=Resolve(t.group);
        if(!group||mem::WidgetParent(root)!=group||!Intact(t))return false;
        Id text{};unsigned remaining=24;
        if(!Prepare(root,text,remaining)||!text)return false;
        leaf=Capture(text);
        return leaf&&Resolve(leaf)==text;
    }
    bool Changing(const Page& page,const Display& d)const{
        return !written||final!=d.ready||lastBoard!=d.board||page.space!=lastSpace||page.anchor!=lastAnchor;
    }
    bool Paint(const Child& label,const Page& page,const Display& d){
        const auto root=Resolve(label.handle),text=Resolve(leaf);
        if(!root||!text)return false;
        if(Changing(page,d)){
            if(!TryHide(root))return false;
            visible=false;
            const auto value=Values(d).Label();
            Shape prior{};
            if(value!=literal){
                if(!ReadShape(text,prior))return false;
                // Do not mistake a delayed shape from a prior write for this one.
                if(measurement.waiting&&!measurement.Fresh(prior,prior))return false;
            }
            Place(root,text,page.anchor,page.space);
            if(value!=literal){
                if(!address::SetText(text,value.c_str()))return false;
                measurement.Changed(prior);
                literal=value;
            }
            written=true;lastBoard=d.board;final=d.ready;lastSpace=page.space;lastAnchor=page.anchor;
            return false;
        }
        if(!Measured(text,page,measurement)||Check(page.tree,label)!=Health::Live)return false;
        if(!visible){Alpha(root,1);visible=true;}
        return true;
    }
    bool VoiceReady()const{
        const auto service=reinterpret_cast<Id(__fastcall*)(unsigned,unsigned)>(
            mem::game+enemy_ping_stock::retail::Service)(22,0);
        return service&&reinterpret_cast<bool(__fastcall*)(Id)>(mem::game+pins::SpeechEnabled.rva)(service)&&
            !reinterpret_cast<bool(__fastcall*)(Id,unsigned)>(mem::game+pins::SpeechBusy.rva)(service,7);
    }
    bool Launch(const Request& request)const{
        auto* copy=new Request(request);
        const auto worker=CreateThread(nullptr,0,Narrate,copy,0,nullptr);
        if(!worker){delete copy;return false;}
        CloseHandle(worker);return true;
    }
};
inline Owner owner;
inline Native native;
inline void Tick(Id now){
    const auto d=ledger.View();
    if(!d.capable&&!owner.label)return;
    const auto token=encounter_outcome::journal.ScoreToken(d.room.start);
    const bool awaiting=encounter_outcome::journal.AwaitingScore(d.token);
    Page page{};
    if(d.capable&&!d.retired&&token&&token==d.token&&(awaiting||d.ending||d.ready)){
        DWORD pid{};
        GetWindowThreadProcessId(GetForegroundWindow(),&pid);
        if(pid==GetCurrentProcessId())page=Observe(now);
    }
    // A worker can retire or replace a result during native page traversal.
    // Recheck before publishing and never rebind a saved snapshot on cleanup.
    const auto current=ledger.View();
    if(d.room!=current.room||d.token!=current.token||d.boardIndex!=current.boardIndex)page={};
    owner.Frame(native,current,encounter_outcome::journal.ScoreToken(current.room.start),awaiting,page,now);
}
}
namespace scoreboard {
inline void PanelFrame(Id now){
    if(!installed||!detailsSupported||!failed_board::returnSupported)return;
    __try{details::Tick(now);}
    __except(EXCEPTION_EXECUTE_HANDLER){
        __try{details::owner.Fault(details::native);}
        __except(EXCEPTION_EXECUTE_HANDLER){}
    }
}
}
