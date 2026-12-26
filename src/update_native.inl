// SPDX-License-Identifier: GPL-3.0-only
// Included inside standalone, after crash_native.inl. Offers a newer version on
// the No Return page with the game's own message boxes. The join UI still owns
// the page stack, text lookup and the retirement of a closed box.
namespace update {
enum class Panel {None,Offer,Progress,Done,Problem};
inline constexpr auto BodyId=nj::menu::Sid("NR_UPDATE_BODY"),TitleId=nj::menu::Sid("NR_UPDATE_TITLE"),
    AcceptId=nj::menu::Sid("NR_UPDATE_ACCEPT"),BackId=nj::menu::Sid("NR_UPDATE_BACK");
// A press meant for the page must not start a download in a box that just opened.
inline constexpr std::uint64_t SettleFrames=20;
struct Menu {
    Panel visible{},labels{};
    nj::native_address::Weak life;
    bool withdrawn{};      // closed by us, not by the player
    bool later{},told{};
    unsigned percent{};
};
inline Menu menu;
// The game may look text up from another thread than the one that opens boxes.
inline std::atomic<std::shared_ptr<const std::string>> bodyText;
inline std::atomic<const char*> gate{"none"};
inline const char* BoxName(Panel panel){return panel==Panel::Offer?nj::native_address::PageName:"menu/message-box-ok";}
inline Panel Wanted(Stage stage){
    switch(stage){
    case Stage::Offer:return menu.later||service.accepted?Panel::None:Panel::Offer;
    case Stage::Downloading:case Stage::Installing:return service.cancelled?Panel::None:Panel::Progress;
    case Stage::Installed:return menu.told?Panel::None:Panel::Done;
    // Only a failed download or install is worth a message, never a failed check.
    case Stage::Failed:return menu.told||!service.accepted?Panel::None:Panel::Problem;
    default:return Panel::None;
    }
}
inline std::string Body(Panel panel){
    const auto release=service.release.load();
    const std::string name=release?release->name:"";
    switch(panel){
    case Panel::Offer:return "Version "+name+" is ready to download.<br>Both players need the same version.";
    case Panel::Progress:return "Downloading "+name+": "+std::to_string(service.percent.load())+" percent";
    case Panel::Done:return "Version "+name+" is installed.<br>Restart the game to use it.";
    case Panel::Problem:return "The update could not be installed. Your current version still works.<br>"
        "You can also download it from GitHub or Nexus Mods.";
    default:return {};
    }
}
inline const char* Label(std::uint64_t id){
    if(id==TitleId)return "CO-OP UPDATE";
    if(id==BodyId){
        thread_local std::shared_ptr<const std::string> keep;
        keep=bodyText.load();return keep?keep->c_str():"";
    }
    if(id==AcceptId)return menu.labels==Panel::Offer?"UPDATE":menu.labels==Panel::Progress?"CANCEL":"OK";
    if(id==BackId)return "LATER";
    return nullptr;
}
// The player closed a box. Back and OK mean the same everywhere except on the offer.
inline void Closed(Panel panel){
    if(panel==Panel::Offer)menu.later=true;
    else if(panel==Panel::Progress)service.cancelled=true;
    else if(panel!=Panel::None)menu.told=true;
}
inline bool Dispatch(void* page,const void* message){
    auto& modal=nj::ui::modal;
    const auto box=reinterpret_cast<std::uintptr_t>(page);
    if(menu.visible==Panel::None||!box||modal.page!=page||menu.life.Get()!=box)return false;
    std::uint64_t id{};
    if(!nj::native::Read(reinterpret_cast<std::uintptr_t>(message),id))return false;
    const bool ok=id==nj::menu::Sid("messageBoxOk");
    if((!ok&&id!=nj::menu::Sid("messageBoxCancel"))||!nj::native_address::MessageFor(box,message))return false;
    if(modal.closing)return true;
    if(menu.visible==Panel::Offer&&ok){
        if(nj::shared.frames.load()<modal.created+SettleFrames)return true;
        service.Accept();
    }else Closed(menu.visible);
    menu.visible=Panel::None;
    modal.closing=true;
    return false; // stock closes its own box
}
// True only while the No Return page itself is in front, never on the pages
// for a new run, a character or the settings that open on top of it.
// The game's own foreground query is needed here: the first entry of the stack
// can be a widget that is not a page. It also waits for a changing stack.
inline std::uintptr_t Front(){
    __try {
        const auto front=nj::ui::Foreground(nj::ui::Stack());
        return front.blocked?0:front.page;
    }__except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
inline bool PageInFront(){
    const auto page=Front();
    std::uintptr_t table{};
    return page&&nj::native::Read(page,table)&&table==nj::native::game+0x2d5eb60;
}
inline void* Create(Panel panel,void*& stack){
    __try {
        stack=nj::ui::Stack();
        auto* box=stack?nj::ui::originalBox(stack,BoxName(panel),BodyId,BodyId,&nj::ui::ModalCallback,2):nullptr;
        if(!box)return nullptr;
        reinterpret_cast<void(__fastcall*)(void*,std::uint64_t)>(nj::native::game+nj::pin::MessageTitle.rva)(box,TitleId);
        using Set=void(__fastcall*)(void*,int,std::uint64_t,std::uint64_t);
        const auto set=reinterpret_cast<Set>(nj::native::game+nj::pin::MessageButton.rva);
        set(box,0,0,AcceptId);
        if(panel==Panel::Offer)set(box,1,0,BackId);
        return box;
    }__except(EXCEPTION_EXECUTE_HANDLER){return nullptr;}
}
inline void Withdraw(){
    auto& modal=nj::ui::modal;
    // A pop goes by name, so it must wait until our own box is settled in front.
    // Otherwise it could be lost, or close a stock box of the same kind.
    if(modal.closing||menu.withdrawn||Front()!=reinterpret_cast<std::uintptr_t>(modal.page))return;
    modal.closing=true;menu.withdrawn=true;
    __try {
        reinterpret_cast<void(__fastcall*)(void*,std::uint64_t)>(nj::native::game+nj::pin::PopPage.rva)
            (modal.stack,nj::menu::Sid(BoxName(menu.visible)));
    }__except(EXCEPTION_EXECUTE_HANDLER){
        // It may have taken effect. Never ask twice, but leave the button usable.
        modal.closing=false;
    }
}
inline void NativeFrame(){
    const auto stage=service.stage.load();
    if(stage<Stage::Offer&&menu.visible==Panel::None)return;
    // A failed join because of different versions brings the offer back once.
    static bool mismatch{};
    const bool differs=nj::shared.displayedError.load()==nj::Failure::UpdateNeeded;
    if(differs&&!mismatch)menu.later=false;
    mismatch=differs;
    auto& modal=nj::ui::modal;
    const auto wanted=Wanted(stage);
    if(menu.visible!=Panel::None){
        if(!modal.page||modal.page!=reinterpret_cast<void*>(menu.life.Get())){
            // The box is gone without an answer that reached us, such as a plain Back.
            if(!std::exchange(menu.withdrawn,false))Closed(menu.visible);
            menu.visible=Panel::None;
        }else if(wanted!=menu.visible)Withdraw();
        else if(wanted==Panel::Progress&&service.percent!=menu.percent&&!modal.closing){
            menu.percent=service.percent;
            nj::native_address::SetText(nj::native_address::Member(menu.life.Get(),0x950),Body(wanted).c_str());
        }
        return;
    }
    if(wanted==Panel::None){gate="none";return;}
    bool solo{};
    {
        std::lock_guard lock(nj::shared.mutex);
        const auto flow=nj::shared.flow.State();
        solo=(flow==nj::Stage::Solo||flow==nj::Stage::Failed)&&!nj::shared.failurePending&&!nj::shared.selectPending;
    }
    if(!solo||modal.page||nj::ui::stockBox.Get()||nj::native_address::prompt.page){gate="busy";return;}
    if(nj::native::CurrentScene()!=nj::Scene::Menu||!PageInFront()){gate="page";return;}
    menu.percent=service.percent;menu.visible=menu.labels=wanted;menu.withdrawn=false;
    bodyText=std::make_shared<const std::string>(Body(wanted));
    void* stack{};
    auto* box=Create(wanted,stack);
    if(!box){menu.visible=Panel::None;Closed(wanted);gate="box";return;}
    modal={};modal.stack=stack;modal.page=box;modal.created=nj::shared.frames.load();
    nj::shared.modalOpen=true;
    menu.life=nj::native_address::Weak::Capture(reinterpret_cast<std::uintptr_t>(box));
    gate="shown";
}
inline std::string Status(){
    return std::string("{\"stage\":\"")+StageNames[static_cast<unsigned>(service.stage.load())]+
        "\",\"menu\":\""+gate.load()+"\"}";
}
}
