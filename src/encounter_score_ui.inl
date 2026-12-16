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
inline bool Dead(Life ref){
    Id body{};unsigned generation{};std::uint8_t flags{};
    if(!ref||!mem::Read(ref.slot+8,body))return false;
    if(!body)return true;
    return (mem::Read(body+0x94,generation)&&generation!=ref.generation)||
           (mem::Read(body+0xc,flags)&&(flags&1));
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
    if(!page.tree)return page;
    bool visible{};
    for(auto widget:{group,title,description})
        if(!menu::Navigation::Visible(widget,visible)||!visible)return page;
    if(!menu::Navigation::Visible(modifiers,visible))return page;
    const auto extra=visible?Bounds(modifiers):Box{};
    if(visible&&!extra.Valid())return page;
    page.anchor=Bounds(title);
    page.space=Space(Bounds(tab),Bounds(group),page.anchor,Bounds(description),extra);
    return page;
}
inline void Alpha(Id widget,float alpha){
    reinterpret_cast<void(__fastcall*)(Id,float)>(mem::game+address::SetAlpha.rva)(widget,alpha);
}
inline void Destroy(Id widget){
    Alpha(widget,0);
    reinterpret_cast<void(__fastcall*)(Id)>(mem::game+pins::KillWidget.rva)(widget);
}
inline bool Measured(Id text,Box space){
    // gui2-get-widget-text-bounding-box reads the two XY corners at 0 and 16.
    alignas(32) float result[40]{};
    reinterpret_cast<void(__fastcall*)(Id,float*)>(mem::game+pins::TextBounds.rva)(text,result);
    return Fits(space,Bounds(text),result[4]-result[0],result[5]-result[1]);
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
    // Attach below the explanation through the title's transform. This keeps
    // the label out of the details group's stock sequence of flowing children.
    const float fill[]{0,0,1,1};
    address::Rect(root,Margins(a,b),15,fill);
    if(text!=root)address::Rect(text,{0,0,0,0},15,fill);
}
inline std::atomic<Id> speechEpoch{};
struct Narration {Id epoch{};std::wstring words;};
inline DWORD WINAPI Narrate(void* arg){
    std::unique_ptr<Narration> request(static_cast<Narration*>(arg));
    if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)))return 0;
    ISpVoice* voice{};
    if(SUCCEEDED(CoCreateInstance(__uuidof(SpVoice),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&voice)))){
        if(request->epoch==speechEpoch.load()&&SUCCEEDED(voice->Speak(request->words.c_str(),SPF_ASYNC|SPF_IS_NOT_XML,nullptr))){
            while(voice->WaitUntilDone(75)==S_FALSE){
                if(request->epoch!=speechEpoch.load()){
                    voice->Speak(nullptr,SPF_ASYNC|SPF_PURGEBEFORESPEAK,nullptr);
                    break;
                }
            }
        }
        voice->Release();
    }
    CoUninitialize();
    return 0;
}

struct Native {
    Life leaf{};
    Box lastSpace{},lastAnchor{};
    Board lastBoard{};
    bool final{},written{},visible{};
    unsigned settling{};
    void End(Room room){ledger.End(room);}
    bool Gone(const Tree& t,Life label)const{
        return Dead(label)||Dead(leaf)||Dead(t.page)||Dead(t.tab)||Dead(t.group)||Dead(t.title)||
               Dead(t.description)||Dead(t.modifiers);
    }
    void Hide(Life label){
        if(visible){
            if(const auto root=Resolve(label))Alpha(root,0);
            else if(!Dead(label))return;
            visible=false;++speechEpoch;
        }
    }
    bool Remove(Life label){
        Hide(label);
        if(const auto root=Resolve(label))Destroy(root);
        if(!Dead(label))return false;
        *this={};return true;
    }
    Life Create(const Tree& t){
        const auto parent=Resolve(t.title);
        constexpr auto name="nrEncounterSummary";
        if(!parent||mem::WidgetFind(parent,name))return {};
        using Spawn=Id(__fastcall*)(Id,const char*,const char*,bool,Id,const void*,Id,Id);
        const std::array<Id,3> overrides{};
        const auto root=reinterpret_cast<Spawn>(mem::game+native_join::pin::SpawnWidget.rva)
            (parent,"menu/components/label-multiline",name,true,0,overrides.data(),0,0);
        if(!root)return {};
        Alpha(root,0);
        if(mem::WidgetParent(root)!=parent){Destroy(root);return {};}
        const auto label=Capture(root);
        Id text{};unsigned remaining=24;
        if(!label||!Prepare(root,text,remaining)||!text||!(leaf=Capture(text))){
            Destroy(root);return {};
        }
        return label;
    }
    bool Paint(Life label,const Page& page,const Display& d){
        const auto root=Resolve(label),text=Resolve(leaf),title=Resolve(page.tree.title);
        if(!root||!text||!title||mem::WidgetParent(root)!=title||!mem::WidgetWithin(text,root))return false;
        const bool change=!written||final!=d.ready||lastBoard!=d.board;
        if(change||page.space!=lastSpace||page.anchor!=lastAnchor){
            Hide(label);
            Place(root,text,page.anchor,page.space);
            if(change&&!address::SetText(text,Values(d).Label().c_str()))return false;
            written=true;lastBoard=d.board;final=d.ready;lastSpace=page.space;lastAnchor=page.anchor;
            settling=2;
        }
        // Wait for native shaping. Recheck actual bounds every visible frame,
        // including after font scale, focus, localization and modifier changes.
        if(settling){--settling;return false;}
        if(!Measured(text,page.space))return false;
        if(!visible){Alpha(root,1);visible=true;}
        return true;
    }
    bool Speak(const Summary& summary){
        const auto service=reinterpret_cast<Id(__fastcall*)(unsigned,unsigned)>(
            mem::game+enemy_ping_stock::retail::Service)(22,0);
        if(!service||!reinterpret_cast<bool(__fastcall*)(Id)>(mem::game+pins::SpeechEnabled.rva)(service)||
           reinterpret_cast<bool(__fastcall*)(Id,unsigned)>(mem::game+pins::SpeechBusy.rva)(service,7))return false;
        // The stock page speaks predefined ciphers. Use a private voice for
        // literal names and numbers, without stopping or editing stock tracks.
        const auto speech=summary.Speech();
        auto request=std::make_unique<Narration>(Narration{++speechEpoch,{speech.begin(),speech.end()}});
        const auto worker=CreateThread(nullptr,0,Narrate,request.get(),0,nullptr);
        if(!worker)return false;
        request.release();CloseHandle(worker);
        return true;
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
        __try{details::native.Hide(details::owner.label);}
        __except(EXCEPTION_EXECUTE_HANDLER){}
    }
}
}
