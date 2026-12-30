#pragma once
#include "network_activity.hpp"
#include "../../coop_pause.hpp"
#include "../../encounter_card.hpp"
#include "shared.hpp"
#include "lobby_difficulty.hpp"
#include "menu_document.hpp"
#include "lobby_page.hpp"
#include "native_memory.hpp"
#include "native_address.hpp"
#include "internet_join.hpp"
#include "hideout_paste.hpp"
#include "lobby_worker.hpp"
#include "../action-follow/look_catalog.hpp"
#include "../../third_party/minhook/include/MinHook.h"
#include <unordered_map>

namespace native_join::ui {
using Init=void*(__fastcall*)(void*,void*,const char*,menu::Container*,bool);
using Unload=void(__fastcall*)(void*);
using Message=void(__fastcall*)(void*,const void*);
using Destroy=void*(__fastcall*)(void*,unsigned);
using Localize=const char*(__fastcall*)(void*,std::uint64_t,bool*);
using Page=void(__fastcall*)(int);
using Box=void*(__fastcall*)(void*,const char*,std::uint64_t,std::uint64_t,Message,int);
inline Init originalInit{};inline Unload originalUnload{};inline Message originalMessage{};
inline Destroy originalDestroy{};inline Localize originalLocalize{};
inline Page pageFunction{};
inline Box originalBox{};
inline Message originalBoxMessage{};
inline constexpr std::uint64_t CharacterChosen=0x0f268324487ca8fdULL;
inline constexpr auto CharacterPage=menu::Sid("t2r-menu-character-select/t2r-character-select");
inline constexpr auto Dismiss=menu::Sid("nativeJoinDismiss"),Cancel=menu::Sid("nativeJoinCancel");
inline constexpr auto ErrorLabel=menu::Sid("NATIVE_JOIN_ERROR"),HeaderLabel=menu::Sid("NATIVE_JOIN_HEADER");
inline constexpr auto AddressLabel=menu::Sid("NATIVE_JOIN_ADDRESS"),AddressJoinLabel=menu::Sid("NATIVE_JOIN_ADDRESS_JOIN");
inline constexpr auto CopyBody=menu::Sid("NATIVE_COOP_JOIN_CODE_BODY");
inline std::atomic<std::shared_ptr<const std::string>> copyMessage;
enum class DirectDialog {None,Host,Guest,Receipt,SetupHost};
inline DirectDialog directDialog{};
inline HWND hostInviteWindow{};
inline bool displayFull{},fullChordHeld{};
inline lobby::CopyIntent directCopy;
inline std::string displayedCode,directMessage;
inline std::uint64_t dialogTicket{},nextDialogRefresh{},fallbackTicket{};
inline std::mutex documentMutex;
inline std::unordered_map<void*,std::unique_ptr<menu::PagePatch>> documents;
inline std::unordered_map<void*,std::unique_ptr<menu::LobbyPatch>> lobbyDocuments;
struct Modal {
    void* stack{};void* page{};bool closing{};std::uint64_t created{},closeAt{};
    bool setupPopSent{},absentDuringGrace{};
};
inline Modal modal;
inline native_address::Weak stockBox;
inline const char* (*reportLabel)(std::uint64_t){};
inline bool (*reportDispatch)(void*,const void*){};
inline void* Stack();
inline bool LobbyBack(const char* notice=nullptr);
inline const char* LobbyLabel(std::uint64_t id);
inline native_address::Weak rootLife;
inline bool SummaryReady(void* page);
// A temporary progress page can become the stack's remembered focus owner.
// Once it and the selector are gone, return focus to the action that opened
// them. Do this after the native pop/animation settles, never inside dispatch.
struct FocusReturn {
    void* page{};std::uint64_t ticket{},frame{};unsigned stable{},tries{};
    void Request(void* target,std::uint64_t attempt,std::uint64_t now){*this={target,attempt,now,0,0};}
    template<class Ready,class Restore> int Step(std::uint64_t attempt,std::uint64_t now,bool menuScene,bool ended,bool modalBusy,Ready ready,Restore restore) {
        if(!page)return 0;
        if(attempt!=ticket||!menuScene||!ended){*this={};return 0;}
        if(modalBusy||now<=frame||!ready(page)){stable=0;return 0;}
        if(++stable<2)return 0;
        if(restore(page)){*this={};return 1;}
        if(++tries>=8){*this={};return -1;}
        return 0;
    }
};
inline FocusReturn focusReturn;
inline bool RogueReady(void* page) {
    return SummaryReady(page);
}
struct NativeFocusOps {
    std::uintptr_t Find(std::uintptr_t root)const{return native::WidgetFind(root,"buttonJoinRun");}
    bool Within(std::uintptr_t widget,std::uintptr_t root)const{return native::WidgetWithin(widget,root);}
    std::uintptr_t Focused()const{return native::FocusedWidget();}
    void Take(std::uintptr_t widget)const{native::TakeFocus(widget);}
};
template<class Ops> bool RestoreJoinFocusWith(void* page,Ops& ops) {
    const auto root=reinterpret_cast<std::uintptr_t>(page),button=ops.Find(root);
    std::uint64_t name{};
    if(!button||!native::Read(button+0x128,name)||name!=menu::JoinButton||!ops.Within(button,root))return false;
    if(ops.Within(ops.Focused(),button))return true;
    ops.Take(button);
    return ops.Within(ops.Focused(),button);
}
inline bool RestoreJoinFocus(void* page){NativeFocusOps ops;return RestoreJoinFocusWith(page,ops);}
// Progress belongs to our existing native button. A second modal changes the
// native stack/focus owner and can outlive the selector that it was waiting on.
struct JoinStatus {
    native_address::Weak root,label;const char* shown{};
    bool Update(void* page,const char* wanted) {
        if(!page){*this={};return true;}
        const auto at=reinterpret_cast<std::uintptr_t>(page);
        if(root.Get()!=at||!label.Get()){
            *this={};std::uintptr_t table{};std::uint64_t name{};
            if(!native::Read(at,table)||table!=native::game+0x2d5eb60)return false;
            const auto button=native::WidgetFind(at,"buttonJoinRun"),text=native::WidgetFind(button,"label0");
            if(!button||!text||!native::Read(button+0x128,name)||name!=menu::JoinButton||
                !native::WidgetWithin(button,at)||!native::WidgetWithin(text,button))return false;
            root=native_address::Weak::Capture(at);label=native_address::Weak::Capture(text);
            if(!root.Get()||!label.Get())return false;
        }
        if(shown&&std::strcmp(shown,wanted)==0)return true;
        std::array<char,65> current{};
        if(!native_address::ReadWidgetText(label.Get(),current))return false;
        if(std::strcmp(current.data(),wanted)&&!native_address::SetText(label.Get(),wanted))return false;
        shown=wanted;++shared.progressLabelUpdates;return true;
    }
};
inline JoinStatus joinStatus;
inline void AddressFrame(Scene scene);
// Pinned NewRunPage contexts. The native summary can send only 'popped' on
// Back. A Yes/No difficulty option uses Cancel for No and must keep advancing.
inline constexpr std::uint64_t RunSummary=0x86518a23cf2f3225ULL,OverwriteRun=0x87d04aac69c73037ULL;
inline constexpr const char* RunPromptName="menu/message-box-yes-no_newrun";
inline constexpr auto RunPromptPage=menu::Sid(RunPromptName);
struct PromptReturns {
    unsigned accepted{},popped{};
    static unsigned Bit(std::uint64_t context){return context==RunSummary?1u:context==OverwriteRun?2u:0u;}
    void Response(std::uint64_t context){accepted|=Bit(context);}
    void Pop(std::uint64_t context){popped|=Bit(context);}
    bool ConsumeBack(){const bool back=(popped&~accepted)!=0;accepted&=~popped;popped=0;return back;}
};
inline PromptReturns promptReturns;
inline void ResolvePromptReturns(){
    const bool back=promptReturns.ConsumeBack();
    if(back&&((shared.flow.Client()&&shared.flow.State()==Stage::ConfirmingRun)||
       (shared.flow.State()==Stage::HostSetup&&!shared.preRun.link.started))){++shared.promptBacks;if(!LobbyBack())shared.Cancel();}
}
// Only the informational summary is skipped. The native constructor's null
// return exits page 8 after its pending-settings preparation. On a later frame
// the normal messageBoxOk handler performs the native commit and decides whether
// page 9 (saved-run overwrite) is required. Never jump straight to run creation.
struct SummaryAdvance {
    void* page{};std::uint64_t ticket{},frame{},deadline{};
    void Request(void* target,std::uint64_t attempt,std::uint64_t currentFrame,std::uint64_t now){
        *this={target,attempt,currentFrame,now+5000};
    }
    template<class Ready,class Accept> int Step(std::uint64_t attempt,std::uint64_t currentFrame,std::uint64_t now,
        bool active,void* currentPage,bool modalBusy,Ready ready,Accept accept) {
        if(!page)return 0;
        if(!active||attempt!=ticket||currentPage!=page){*this={};return 0;}
        if(now>=deadline){*this={};return -1;}
        if(currentFrame<=frame||modalBusy||!ready(page))return 0;
        auto* target=page;*this={};return accept(target)?1:-1;
    }
};
inline SummaryAdvance summaryAdvance;
inline SummaryAdvance characterAdvance;
// TopPage/NextPage filter inactive widgets (+0xc bit 0), so they cannot prove
// the lifetime of the root behind a selector. Use its native weak generation
// and parent ancestry instead. ActivePage is only a remembered focus owner.
struct SummaryStackOps {
    void* Parent(void* node)const{return reinterpret_cast<void*>(native::WidgetParent(reinterpret_cast<std::uintptr_t>(node)));}
};
template<class Ops> const char* RootBlocker(void* page,void* stack,Ops& ops) {
    std::uintptr_t vtable{};std::int32_t pending{};
    if(!page||!stack)return "missing_root_or_stack";
    if(!native::Read(reinterpret_cast<std::uintptr_t>(page),vtable)||vtable!=native::game+0x2d5eb60)return "wrong_root";
    if(!native::Read(reinterpret_cast<std::uintptr_t>(stack)+0x1640,pending))return "unreadable_stack";
    if(pending)return "stack_changing";
    auto* node=page;
    for(unsigned i=0;node&&i<32;++i){if(node==stack)return nullptr;node=ops.Parent(node);}
    return "detached_root";
}
template<class Ops> bool SummaryReadyWith(void* page,void* stack,Ops& ops) {
    return !RootBlocker(page,stack,ops);
}
inline const char* MenuBlocker(void* page) {
    if(!page||rootLife.Get()!=reinterpret_cast<std::uintptr_t>(page))return "root_lifetime";
    __try {SummaryStackOps ops;return RootBlocker(page,Stack(),ops);}
    __except(NR_FREEZE_FILTER(95, EXCEPTION_EXECUTE_HANDLER)){return "root_fault";}
}
inline bool SummaryReady(void* page) {return !MenuBlocker(page);}
inline bool RunPromptNameMatches(const char* name) {
    __try{return name&&std::strcmp(name,RunPromptName)==0;}
    __except(NR_FREEZE_FILTER(96, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool QueueSummary(const char* name,std::uint64_t context,Message callback,int flags,bool menuScene) {
    if(context!=RunSummary||callback||flags!=1||!menuScene||!RunPromptNameMatches(name))return false;
    std::lock_guard guard(shared.mutex);
    if(!shared.flow.Confirming()||
        !shared.selectionValid||!shared.rogue||shared.hostType<0||shared.hostType>1||modal.page)return false;
    if(summaryAdvance.page==shared.rogue&&summaryAdvance.ticket==shared.flow.Attempt())return true;
    summaryAdvance.Request(shared.rogue,shared.flow.Attempt(),shared.frames,GetTickCount64());
    ++shared.summarySkipped;return true;
}
inline void TrackSetupPage();
inline void* __fastcall BoxHook(void* stack,const char* name,std::uint64_t text,std::uint64_t context,Message callback,int flags) {
    if(context==RunSummary&&QueueSummary(name,context,callback,flags,native::CurrentScene()==Scene::Menu))return nullptr;
    auto* box=originalBox(stack,name,text,context,callback,flags);
    if(box&&setup::enabled&&PromptReturns::Bit(context)&&RunPromptNameMatches(name))TrackSetupPage();
    if(reportDispatch&&box)stockBox=native_address::Weak::Capture(reinterpret_cast<std::uintptr_t>(box));
    return box;
}
inline bool AcceptSummary(void* page) {
    alignas(16) std::array<std::uint8_t,0x130> message{};
    Put(message.data(),menu::Sid("messageBoxOk"),8);Put(message.data()+0x28,RunSummary,8);
    Put(message.data()+0x34,7,2);Put(message.data()+0x128,1,2);
    __try {originalMessage(page,message.data());return true;}
    __except(NR_FREEZE_FILTER(97, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool ApplyHostDifficulty(std::uint64_t ticket);
inline void ContinueSummary(Scene scene) {
    bool active{};void* page{};std::uint64_t ticket{};
    {std::lock_guard guard(shared.mutex);ticket=shared.flow.Attempt();page=shared.rogue;
        active=scene==Scene::Menu&&shared.flow.Confirming();}
    // Retail page 8 folds uniform axes into a preset. Reapply the signed preset
    // immediately before its stock OK handler copies pending values to active settings.
    const auto accept=[ticket](void* root){return ApplyHostDifficulty(ticket)&&AcceptSummary(root);};
    const auto result=summaryAdvance.Step(ticket,shared.frames,GetTickCount64(),active,page,modal.page!=nullptr,&SummaryReady,accept);
    if(result>0)++shared.summaryAccepted;
    else if(result<0){++shared.summaryFailures;std::lock_guard guard(shared.mutex);shared.Apply(shared.flow.Fail(ticket,Failure::NativeRefused));}
}
inline lobby_difficulty::Pending pendingDifficulty;
inline bool (*readJoinDifficulty)(std::uint64_t,lobby_difficulty::Values&){};

inline bool InstallDocument(menu::PagePatch* p,menu::Container* root) {
    __try{return p->Install(root,setup::enabled);}__except(NR_FREEZE_FILTER(98, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool InstallLobby(menu::LobbyPatch* p,menu::Container* root) {
    __try{return p->Install(root);}__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool LobbyName(const char* name) {
    __try{return name&&(std::strcmp(name,menu::LobbyPageName)==0||std::strcmp(name,"menu/page-loadout-select-hands-on.widget")==0);}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool RogueName(const char* name) {
    __try{return name&&(std::strcmp(name,"menu/page-rogue")==0||std::strcmp(name,"menu/page-rogue.widget")==0);}
    __except(NR_FREEZE_FILTER(99, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline void* __fastcall InitHook(void* file,void* result,const char* name,menu::Container* root,bool flag) {
    if(!shared.ports.active&&RogueName(name)) {
        try {
            auto patch=std::make_unique<menu::PagePatch>();
            std::lock_guard guard(documentMutex);
            if(!documents.contains(file)&&InstallDocument(patch.get(),root)) {documents.emplace(file,std::move(patch));++shared.documents;networkActivity.Begin();internet::menuOpen=true;}
            else ++shared.menuFaults;
        }catch(...){++shared.menuFaults;}
    }
    if(setup::lobby&&!shared.ports.active&&LobbyName(name)) {
        try {
            auto patch=std::make_unique<menu::LobbyPatch>();
            std::lock_guard guard(documentMutex);
            if(!lobbyDocuments.contains(file)&&InstallLobby(patch.get(),root))lobbyDocuments.emplace(file,std::move(patch));
            else ++shared.menuFaults;
        }catch(...){++shared.menuFaults;}
    }
    standalone::coop_pause::Page pause{};
    const bool found=standalone::coop_pause::ReadPage(name,root,pause);
    auto* initialized=originalInit(file,result,name,root,flag);
    if(found&&initialized)standalone::coop_pause::pages.Loaded(file,pause);
    return initialized;
}
inline void __fastcall UnloadHook(void* file) {
    std::unique_ptr<menu::PagePatch> keep;
    std::unique_ptr<menu::LobbyPatch> keepLobby;
    {std::lock_guard guard(documentMutex);
     if(const auto it=lobbyDocuments.find(file);it!=lobbyDocuments.end()){keepLobby=std::move(it->second);lobbyDocuments.erase(it);keepLobby->Restore();}
     const auto it=documents.find(file);if(it!=documents.end()){keep=std::move(it->second);documents.erase(it);keep->Restore();internet::menuOpen=!documents.empty();}}
    // Keep the cloned definitions alive through native destruction; the native
    // document descriptor already points back into its own original allocation.
    standalone::coop_pause::pages.Unloaded(file);
    originalUnload(file);
}
#include "setup_dialog.inl"
inline const char* __fastcall LocalizeHook(void* table,std::uint64_t id,bool* found) {
    const char* literal=nullptr;
    if(shared.ports.active&&id==ErrorLabel)literal="UDP port 28772 or 28773 is unavailable. Free both ports and restart to play co-op.";
    else if(shared.ports.active&&id==HeaderLabel)literal="CO-OP UNAVAILABLE";
    else if(setup::enabled&&id==SetupBody)literal=PanelText(setupPanel);
    else if(id==menu::JoinLabel)literal=setup::enabled?"JOIN":"JOIN RUN";
    else if(id==menu::DirectLabel)literal="INVITE";
    else if(setup::enabled&&id==menu::CopyLabel)literal="HOST";
    else if(id==CopyBody){
        thread_local std::shared_ptr<const std::string> text;
        text=copyMessage.load();literal=text?text->c_str():"";
    }
    else if(id==ErrorLabel)literal=FailureText(shared.displayedError.load());
    else if(id==HeaderLabel)literal=FailureTitle(shared.displayedError.load());
    else if(id==AddressLabel)literal=setup::enabled?"Paste a HOST code or type a local IP and port.<br><br><br>Use the address shown on HOST.<br>":native_address::Intro;
    else if(id==AddressJoinLabel)literal="JOIN";
    if(!literal&&setup::lobby)literal=LobbyLabel(id);
    if(!literal&&reportLabel)literal=reportLabel(id);
    if(!literal)return originalLocalize(table,id,found);
    if(found)*found=true;return literal;
}
inline void* Stack() {
    using Manager=void*(__fastcall*)();using GetStack=void*(__fastcall*)(void*);
    return reinterpret_cast<GetStack>(native::game+pin::PageStack.rva)(reinterpret_cast<Manager>(native::game+pin::MenuManager.rva)());
}
using StackPage=void*(__fastcall*)(void*);
inline const char* modalGate="none";
inline bool ModalSettledWith(StackPage first,StackPage cast,StackPage next) {
    if(!modal.page)return true;
    modal.absentDuringGrace=false;
    __try {
        std::int32_t pending{};
        modalGate="stack_unreadable";
        if(!native::Read(reinterpret_cast<std::uintptr_t>(modal.stack)+0x1640,pending)||pending<0||pending>10)return false;
        modalGate="stack_fault";
        auto top=first(modal.stack);
        for(unsigned i=0;top&&i<32;++i){
            if(cast(top)==modal.page){modalGate="on_stack";return false;}
            top=next(top);
        }
        modalGate=top?"stack_limit":pending?"stack_changing":"new_modal";
        if(top||pending)return false;
        if(shared.frames.load()<=modal.created+1){modal.absentDuringGrace=true;return false;}
        modalGate="settled";
        modal={};shared.modalOpen=false;return true;
    }__except(NR_FREEZE_FILTER(100, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool ModalSettled() {
    return ModalSettledWith(reinterpret_cast<StackPage>(native::game+pin::TopPage.rva),
        reinterpret_cast<StackPage>(native::game+pin::PageCast.rva),
        reinterpret_cast<StackPage>(native::game+pin::NextPage.rva));
}
inline void __fastcall ModalCallback(void*,const void* message) {
    std::uint64_t id{};if(!native::Read(reinterpret_cast<std::uintptr_t>(message),id))return;
    // The native message box owns its OK/Cancel actions and pop operation.
    // SetButtonLabel only changes text; it never assigns a custom action ID.
    if(id==menu::Sid("messageBoxOk")||id==menu::Sid("messageBoxCancel")){
        modal.closing=true;modal.closeAt=GetTickCount64();
    }
}
inline bool FailureDialog() {
    if(native::CurrentScene()!=Scene::Menu||modal.page)return false;
    __try {
        auto* stack=Stack();if(!stack)return false;
        auto* box=reinterpret_cast<Box>(native::game+pin::MessageBox.rva)(stack,"menu/message-box-ok",ErrorLabel,ErrorLabel,&ModalCallback,2);
        if(!box)return false;
        reinterpret_cast<void(__fastcall*)(void*,std::uint64_t)>(native::game+pin::MessageTitle.rva)(box,HeaderLabel);
        reinterpret_cast<void(__fastcall*)(void*,int,std::uint64_t,std::uint64_t)>(native::game+pin::MessageButton.rva)
            (box,0,0,menu::Sid("MENU_OK"));
        modal={stack,box,false,shared.frames.load(),0};shared.modalOpen=true;return true;
    }__except(NR_FREEZE_FILTER(102, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool OneButtonCopy(bool copy){return copy&&directDialog!=DirectDialog::Host&&directDialog!=DirectDialog::SetupHost;}
using PopAddress=void(__fastcall*)(void*,std::uint64_t);
inline void CloseAddress() {
    auto& prompt=native_address::prompt;
    if(!prompt.page||prompt.closing||modal.page!=prompt.page)return;
    __try {
        const auto name=OneButtonCopy(prompt.copyCode.has_value())?"menu/message-box-ok":native_address::PageName;
        reinterpret_cast<PopAddress>(native::game+pin::PopPage.rva)(modal.stack,menu::Sid(name));
        prompt.closing=true;modal.closing=true;modal.closeAt=GetTickCount64();++shared.modalPops;
    }__except(NR_FREEZE_FILTER(103, EXCEPTION_EXECUTE_HANDLER)){++shared.menuFaults;}
}
inline const char* HostCopyLabel(bool checking){
    if(displayedCode.empty())return "WAITING...";
    return checking?"COPY (WAITING)":"COPY CODE";
}
inline void CopyHostCode(){
    auto& prompt=native_address::prompt;
    if(displayedCode.empty()||!prompt.copyCode||modal.closing||modal.page!=prompt.page||
       prompt.attempt.ticket!=dialogTicket||!native_address::Active())return;
    unsigned tag{};
    {
        std::lock_guard guard(shared.mutex);
        const auto& s=shared.preRun;
        if(!s.Active()||s.ticket!=dialogTicket||shared.flow.State()!=Stage::Hosting)return;
        tag=s.tag;
    }
    // Read the current widget, never a newly discovered route. Clipboard access
    // runs on the menu thread, outside the session lock.
    std::array<char,65> text{};
    if(!native_address::ReadText(prompt.field.Get(),text)||displayedCode!=text.data())return;
    const bool copied=directCopy.Press(text.data(),native_address::Clipboard{native_address::GameWindow()});
    prompt.copyCode.emplace(displayedCode,copied);
    if(const auto field=prompt.field.Get())
        prompt.copyCode->Shown([&](address_editor::Cursor c){native_address::NativeField{field}.Select(c);});
    nextDialogRefresh=0;
    join_observation::Context(dialogTicket,tag);
    join_observation::Note(join_observation::Menu,copied?"copied":"displayed",0,0,unsigned(displayedCode.size()));
    join_observation::Context(0);
}
inline void __fastcall AddressCallback(void*,const void* message) {
    std::uint64_t id{};if(!native::Read(reinterpret_cast<std::uintptr_t>(message),id))return;
    if(directDialog==DirectDialog::SetupHost&&(id==menu::Sid("messageBoxOk")||id==menu::Sid("messageBoxCancel"))){
        {
            std::lock_guard guard(shared.mutex);
            if(shared.preRun.ticket==dialogTicket&&dialogTicket)
                shared.setupHistory.Current().response=id==menu::Sid("messageBoxOk")?"ok":"cancel";
        }
        // Stock can reach this callback without going through our COPY CODE
        // interception. OK alone does not mean the HOST page has been popped.
        if(id==menu::Sid("messageBoxOk")){
            CopyHostCode();
            return;
        }
    }
    if(id==menu::Sid("messageBoxCancel")){
        if(directDialog==DirectDialog::Host){
            std::lock_guard guard(shared.mutex);
            direct::service.Revoke();
        }else if(directDialog==DirectDialog::SetupHost&&!native_address::prompt.closing){
            std::lock_guard guard(shared.mutex);
            if(shared.preRun.ticket==dialogTicket)shared.Cancel();
        }
        native_address::prompt.attempt.Cancel();
    }
    if(id==menu::Sid("messageBoxOk")||id==menu::Sid("messageBoxCancel")){
        native_address::prompt.closing=true;modal.closing=true;modal.closeAt=GetTickCount64();
    }
}
inline void BoxMessageWith(void* page,const void* message,bool (*matches)(std::uintptr_t,const void*)) {
    if(reportDispatch&&reportDispatch(page,message))return;
    auto& prompt=native_address::prompt;std::uint64_t id{};
    if(setup::enabled&&setupPanel==Panel::WaitHost&&page&&page==modal.page&&
       panelLife.Get()==reinterpret_cast<std::uintptr_t>(page)&&
       native::Read(reinterpret_cast<std::uintptr_t>(message),id)&&id==menu::Sid("messageBoxOk"))return;
    if(prompt.page==page&&prompt.pageLife.Get()==reinterpret_cast<std::uintptr_t>(page)&&
        native::Read(reinterpret_cast<std::uintptr_t>(message),id)&&(id==menu::Sid("messageBoxOk")||id==menu::Sid("messageBoxCancel"))&&
        matches(reinterpret_cast<std::uintptr_t>(page),message)){
        if(shared.ports.active){prompt.attempt.Cancel();CloseAddress();return;}
        if(prompt.closing||prompt.attempt.outcome!=address_entry::Outcome::Editing)return;
        const auto field=prompt.field.Get();
        if(field&&native_address::PointerInput(field)&&!native_address::IndependentButton())return;
        if(directDialog==DirectDialog::SetupHost&&id==menu::Sid("messageBoxOk")){
            CopyHostCode();return;
        }
        if(prompt.copyCode){originalBoxMessage(page,message);return;}
        if(id==menu::Sid("messageBoxCancel")){originalBoxMessage(page,message);return;}
        ++shared.addressSubmitClicks;
        std::uint64_t ticket{};bool current{};
        {std::lock_guard guard(shared.mutex);ticket=shared.flow.Attempt();current=shared.flow.State()==Stage::EnteringAddress&&ticket==prompt.attempt.ticket;}
        if(!current){prompt.attempt.Cancel();CloseAddress();return;}
        std::array<char,65> text{};
        if(!field||!native_address::ReadText(field,text)){
            prompt.attempt.outcome=address_entry::Outcome::Failed;CloseAddress();return;
        }
        const std::string value=text.data();const std::wstring wide(value.begin(),value.end());
        if(!prompt.attempt.Submit(ticket,wide,shared.frames.load())){
            ++shared.addressInvalid;
            shared.addressCheck="invalid_address";
            return;
        }
        shared.addressCheck="submitted";
    }
    originalBoxMessage(page,message);
}
inline void __fastcall BoxMessageHook(void* page,const void* message) {
    BoxMessageWith(page,message,&native_address::MessageFor);
}
inline void* CreateAddressBox(void*& stack,bool copyCode=false) {
    __try {
        stack=Stack();if(!stack)return nullptr;
        const auto text=copyCode?CopyBody:AddressLabel;
        return reinterpret_cast<Box>(native::game+pin::MessageBox.rva)(stack,OneButtonCopy(copyCode)?"menu/message-box-ok":native_address::PageName,text,text,&AddressCallback,2);
    }__except(NR_FREEZE_FILTER(104, EXCEPTION_EXECUTE_HANDLER)){return nullptr;}
}
inline std::uintptr_t FillAddressBox(void* box,const char* initial,bool copyCode=false) {
    __try {
        std::int32_t buttons{};
        if(!native::Read(reinterpret_cast<std::uintptr_t>(box)+0x9c0,buttons)||buttons!=(OneButtonCopy(copyCode)?1:2))return 0;
        reinterpret_cast<void(__fastcall*)(void*,std::uint64_t)>(native::game+pin::MessageTitle.rva)(box,copyCode?(directDialog==DirectDialog::SetupHost?menu::CopyLabel:menu::DirectLabel):menu::JoinLabel);
        using SetButton=void(__fastcall*)(void*,int,std::uint64_t,std::uint64_t);
        const auto set=reinterpret_cast<SetButton>(native::game+pin::MessageButton.rva);
        set(box,0,0,copyCode?menu::Sid("MENU_OK"):AddressJoinLabel);
        if(!OneButtonCopy(copyCode))set(box,1,0,menu::Sid("MENU_CANCEL"));
        return native_address::CreateField(reinterpret_cast<std::uintptr_t>(box),initial,directDialog!=DirectDialog::None);
    }__except(NR_FREEZE_FILTER(105, EXCEPTION_EXECUTE_HANDLER)){return 0;}
}
inline bool OpenAddress(std::uint64_t ticket,std::uint16_t port,const char* initial,
                        std::optional<address_editor::CopyCodeField> copyField=std::nullopt) {
    shared.addressCheck="native_box_create";
    const bool copyCode=copyField.has_value();
    void* stack{};auto* box=CreateAddressBox(stack,copyCode);if(!box)return false;
    modal={stack,box,false,shared.frames.load(),0};shared.modalOpen=true;
    auto& prompt=native_address::prompt;prompt={};prompt.page=box;prompt.copyCode=copyField;
    prompt.pageLife=native_address::Weak::Capture(reinterpret_cast<std::uintptr_t>(box));
    prompt.attempt.ticket=ticket;prompt.attempt.port=port;prompt.created=shared.frames;prompt.openedAt=GetTickCount64();
    prompt.field=native_address::Weak::Capture(FillAddressBox(box,initial,copyCode));
    prompt.pointer.Open(native_address::GameWindow()&&(GetAsyncKeyState(VK_LBUTTON)&0x8000)!=0);
    const auto field=prompt.field.Get();
    if(!prompt.pageLife.Get()||!field){
        prompt.attempt.outcome=address_entry::Outcome::Failed;CloseAddress();
    }else if(prompt.DisplayOnly()){
        native_address::UpdateCaretVisibility(field);
    }
    return true;
}
inline bool OpenDirect(DirectDialog mode,std::uint64_t ticket,const std::string& message,bool copy=false) {
    directCopy={copy};
    displayFull=false;
    fullChordHeld=(GetAsyncKeyState(VK_CONTROL)&0x8000)&&(GetAsyncKeyState('F')&0x8000);
    if(mode==DirectDialog::Host)internet::RequestAddress();
    directDialog=mode;dialogTicket=ticket;nextDialogRefresh=0;displayedCode.clear();directMessage=message;
    copyMessage.store(std::make_shared<const std::string>(address_editor::DirectBody(message)));
    if(OpenAddress(ticket,0,"",address_editor::CopyCodeField{"",false}))return true;
    directDialog=DirectDialog::None;
    return false;
}
inline void RefreshDirect(native_address::Prompt& prompt,std::uintptr_t field) {
    const auto now=GetTickCount64();
    if(directDialog==DirectDialog::Host){
        const bool down=(GetAsyncKeyState(VK_CONTROL)&0x8000)&&(GetAsyncKeyState('F')&0x8000);
        if(down&&!fullChordHeld&&hostInviteWindow&&native_address::GameWindow()==hostInviteWindow&&!IsIconic(hostInviteWindow)){
            displayFull=!displayFull;directCopy.requested=true;nextDialogRefresh=0;
        }
        fullChordHeld=down;
    }
    if(now<nextDialogRefresh||directDialog==DirectDialog::Receipt)return;
    nextDialogRefresh=now+250;
    std::string code,body;std::string_view reach;
    lobby::Phase phase{};
    {
        std::lock_guard guard(shared.mutex);
        auto& svc=direct::service;
        if(directDialog==DirectDialog::Guest&&!svc.path.NeedsReply(now))return;
        phase=svc.lobby.phase;
        if(phase==lobby::Phase::Fallback)svc.lobby.notifyHost=false;
        if(svc.lobby.degraded||svc.lobby.atCapacity){phase=lobby::Phase::Fallback;svc.lobby.notifyHost=false;}
        code=svc.lobby.Display(svc.LocalCode(),displayFull);reach=svc.diag.reach;
        const auto router=internet::Current();
        if(directDialog==DirectDialog::Host)body=internet::InviteAddress(internet::localAddress.load());
        if(!body.empty())body+="  ";
        body+=std::string("UPnP ")+(router.state==internet::State::Unavailable?"off":internet::Name(router.state));
        if(router.port)body+=" "+std::to_string(router.port);
        body+="<br>"+svc.diag.UI()+"<br>";
    }
    if(code!=displayedCode||(directCopy.requested&&!code.empty())){
        if(native_address::SetText(native_address::Member(field,0x880),code.c_str())){
            displayedCode=code;
            const bool copied=directCopy.Show(code,native_address::Clipboard{native_address::GameWindow()});
            prompt.copyCode.emplace(code,copied);
            prompt.copyCode->Shown([&](address_editor::Cursor c){native_address::NativeField{field}.Select(c);});
        }
    }
    if(phase==lobby::Phase::Publishing)body+="Creating a short invite...";
    else if(code.empty())body+=reach=="expired"?"Open a fresh invite to try again.":
        reach=="STUN unavailable"?"Check UDP access or try another host.":"Waiting for a public endpoint.";
    else if(!prompt.copyCode->DisplayOnly())body+="Press Ctrl+C to copy. ";
    if(!code.empty()&&phase==lobby::Phase::Ready)
        body+=displayFull?"Send this full invite. Ctrl+F for short code.<br>Paste any reply with Ctrl+V in the hideout.":
            "Send privately and enter the hideout.<br>Guest uses JOIN RUN. Ctrl+F for full code.";
    else if(!code.empty()&&phase==lobby::Phase::Fallback)
        body+="Only the full code works. Send this code.<br>Paste any reply with Ctrl+V in the hideout.";
    else if(!code.empty())body+=directDialog==DirectDialog::Guest?"Send this reply code to the host.<br>Host: paste with Ctrl+V in the hideout.":
        "Send the invite and enter the hideout.<br>If a reply arrives, paste it there with Ctrl+V.";
    if(body!=directMessage){
        directMessage=body;
        body=address_editor::DirectBody(body);
        copyMessage.store(std::make_shared<const std::string>(body));
        native_address::SetText(native_address::Member(reinterpret_cast<std::uintptr_t>(prompt.page),0x950),body.c_str());
    }
}
inline void AddressFrame(Scene scene) {
    auto& prompt=native_address::prompt;
    if(prompt.copyCode||directDialog==DirectDialog::SetupHost){
        if(modal.page!=prompt.page){
            if(directDialog==DirectDialog::SetupHost){
                std::lock_guard guard(shared.mutex);
                if(shared.preRun.ticket==dialogTicket&&shared.flow.State()==Stage::Hosting){
                    if(prompt.attempt.outcome==address_entry::Outcome::Failed)shared.Fail(Failure::PromptUnavailable);
                    else shared.Cancel();
                }
                copyMessage.store({});
            }
            if(directDialog==DirectDialog::Guest&&prompt.attempt.outcome==address_entry::Outcome::Cancelled){
                std::lock_guard guard(shared.mutex);
                if(shared.flow.Attempt()==dialogTicket&&shared.flow.State()==Stage::CheckingHost)shared.Cancel();
            }
            directDialog=DirectDialog::None;displayedCode.clear();directMessage.clear();prompt={};return;
        }
        if(directDialog==DirectDialog::SetupHost){
            std::lock_guard guard(shared.mutex);
            if(scene!=Scene::Menu||!prompt.copyCode||shared.flow.Attempt()!=dialogTicket||shared.flow.State()!=Stage::Hosting)return;
        }
        if(directDialog==DirectDialog::Guest){
            bool finished{};
            {std::lock_guard guard(shared.mutex);
             finished=shared.flow.Attempt()!=dialogTicket||shared.flow.State()!=Stage::CheckingHost||
                      !direct::service.path.NeedsReply(GetTickCount64());}
            if(finished){CloseAddress();return;}
        }
        if(directDialog==DirectDialog::Host){
            bool paired{};
            {std::lock_guard guard(shared.mutex);paired=shared.flow.Paired();}
            if(paired){CloseAddress();return;}
        }
        if(scene!=Scene::Menu&&!(scene==Scene::Hub&&(directDialog==DirectDialog::Receipt||directDialog==DirectDialog::Host))){CloseAddress();return;}
        const auto field=prompt.field.Get();
        if(!prompt.closing&&field&&shared.frames>prompt.created+1){
            if(directDialog==DirectDialog::Host)
                native_address::ButtonLabels(reinterpret_cast<std::uintptr_t>(prompt.page),"OK","CANCEL INVITE");
            if(directDialog==DirectDialog::SetupHost){
                RefreshHosting(prompt,field);
                native_address::ButtonLabels(reinterpret_cast<std::uintptr_t>(prompt.page),HostCopyLabel(prompt.hostChecking),"CANCEL");
            }else if(directDialog!=DirectDialog::None)RefreshDirect(prompt,field);
            prompt.copyCode->FocusForManualCopy(
                [field]{return native::TakeFocus(field)&&native::FocusedWidget()==field;},
                [field](address_editor::Cursor range){return native_address::NativeField{field}.Select(range);});
            native_address::PointerInput(field);native_address::UpdateCaretVisibility(field);
        }
        return;
    }
    if(prompt.page&&modal.page!=prompt.page){
        // Native pop/animation and focus ownership have settled. Only now may
        // the submitted address advance the attempt and open the next page.
        const auto result=prompt.attempt;prompt={};
        if(result.outcome==address_entry::Outcome::Accepted&&result.invite){
            std::lock_guard guard(shared.mutex);
            if(result.ticket==shared.flow.Attempt()&&shared.flow.State()==Stage::EnteringAddress){
                if(scene!=Scene::Menu||!shared.rogue)shared.Cancel();
                else if(!shared.BeginJoining(result.ticket,*result.invite,GetTickCount64()))shared.Fail(Failure::MenuTransition);
            }
            return;
        }
        if(result.outcome==address_entry::Outcome::Accepted&&result.lobbyCode){
            std::lock_guard guard(shared.mutex);
            if(result.ticket==shared.flow.Attempt()&&shared.flow.State()==Stage::EnteringAddress&&scene==Scene::Menu){
                shared.addressPending=false;
                direct::service.Lookup(*result.lobbyCode,result.ticket,GetTickCount64());
            }
            return;
        }
        if(result.outcome==address_entry::Outcome::Accepted&&result.directCode){
            const auto& code=*result.directCode;bool accepted{};
            {
                std::lock_guard guard(shared.mutex);
                if(result.ticket!=shared.flow.Attempt()||shared.flow.State()!=Stage::EnteringAddress||scene!=Scene::Menu)return;
                if(code.reply){
                    accepted=direct::service.path.Answer(code,GetTickCount64());
                    shared.flow.FinishHostReply(result.ticket);shared.addressPending=false;
                }else{
                    const auto now=GetTickCount64();direct::service.Begin(true,code,result.ticket,now);
                    if(!shared.ConfirmAddress(result.ticket,code.endpoint,{},now,true)){
                        direct::service.Clear();shared.Fail(Failure::MissingAddress);
                    }
                    return;
                }
            }
            if(!OpenDirect(DirectDialog::Receipt,result.ticket,accepted?"Reply accepted. Enter the hideout.":
                "This reply does not match the open invite. Ask the guest to paste the current invite again."))++shared.menuFaults;
            return;
        }
        std::lock_guard guard(shared.mutex);
        if(result.ticket==shared.flow.Attempt()&&shared.flow.State()==Stage::EnteringAddress&&scene==Scene::Menu&&shared.rogue){
            if(result.outcome==address_entry::Outcome::Accepted){
                if(!shared.ConfirmAddress(result.ticket,result.destination,result.text,GetTickCount64()))shared.Fail(Failure::MissingAddress);
            }else if(result.outcome==address_entry::Outcome::Failed){++shared.addressPromptFailures;shared.Fail(Failure::PromptUnavailable);}
            else {shared.addressCheck="cancelled";++shared.addressCancelled;shared.Cancel();}
            if(result.outcome!=address_entry::Outcome::Accepted)focusReturn.Request(shared.rogue,shared.flow.Attempt(),shared.frames);
        }
    }
    bool current{},pending{};void* root{};std::uint64_t ticket{};std::uint16_t port{};std::string initial;
    {std::lock_guard guard(shared.mutex);
        if(shared.flow.State()==Stage::EnteringAddress&&scene!=Scene::Menu)shared.Cancel();
        ticket=shared.flow.Attempt();port=shared.defaultBridgePort;
        current=scene==Scene::Menu&&shared.rogue&&shared.flow.State()==Stage::EnteringAddress;
        root=shared.rogue;
        pending=current&&shared.addressPending;
        if(pending)if(const auto value=address_editor::ClipboardText(shared.lastJoinAddress))initial=*value;}
    if(prompt.page){
        if(!current||ticket!=prompt.attempt.ticket){prompt.attempt.Cancel();CloseAddress();return;}
        if(!prompt.closing&&shared.frames>prompt.created+1){
            if(prompt.pageLife.Get()!=reinterpret_cast<std::uintptr_t>(prompt.page))return;
            // Native button bindings can apply their stock YES/NO text after
            // construction. Set the actual bound labels after activation.
            if(!native_address::ButtonLabels(reinterpret_cast<std::uintptr_t>(prompt.page)))++shared.addressLabelFailures;
            const auto field=prompt.field.Get();
            if(field&&(!prompt.pastedInvite.empty()||prompt.focused)){
                const auto pasted=std::exchange(prompt.pastedInvite,std::string{});
                std::array<char,65> visible{};
                if(native_address::ReadText(field,visible)){
                    const std::string_view text=visible.data();
                    const bool complete=pasted.empty()?(!setup::enabled&&lobby::Typed(text)):pasted==text;
                    if(complete&&prompt.attempt.Submit(ticket,std::wstring(text.begin(),text.end()),shared.frames.load())){
                        CloseAddress();return;
                    }
                }
            }
            if(prompt.attempt.TakeInvalid(ticket,shared.frames.load())&&field){
                const auto hint=std::string(setup::OtherMode())+"<br><br><br><br>";
                native_address::SetText(native_address::Member(reinterpret_cast<std::uintptr_t>(prompt.page),0x950),prompt.attempt.otherMode?hint.c_str():native_address::Invalid);
                if(native::TakeFocus(field)&&native::FocusedWidget()==field)prompt.focused=true;
            }else if(!prompt.focused){
                if(field&&native::TakeFocus(field)&&native::FocusedWidget()==field){prompt.focused=true;shared.addressCheck="editing";}
                else if(GetTickCount64()-prompt.openedAt>5000){prompt.attempt.outcome=address_entry::Outcome::Failed;CloseAddress();}
            }
            if(field&&!prompt.closing){
                native_address::PointerInput(field);
                native_address::UpdateCaretVisibility(field);
            }
        }
        return;
    }
    if(!setup::enabled&&!modal.page&&scene==Scene::Menu&&root&&fallbackTicket!=ticket){
        bool fallback{};
        {std::lock_guard guard(shared.mutex);
         fallback=!direct::service.lobby.Automatic()&&shared.flow.State()==Stage::CheckingHost&&direct::service.guestTicket==ticket&&
             direct::service.path.NeedsReply(GetTickCount64());}
        if(fallback&&RogueReady(root)){
            fallbackTicket=ticket;
            if(!OpenDirect(DirectDialog::Guest,ticket,"Trying the host. Finding your reply code...")){
                std::lock_guard guard(shared.mutex);shared.Fail(Failure::PromptUnavailable);
            }
            return;
        }
    }
    if(!pending||modal.page||!RogueReady(root))return;
    const bool opened=OpenAddress(ticket,port,initial.c_str());
    std::lock_guard guard(shared.mutex);
    if(ticket!=shared.flow.Attempt()||shared.flow.State()!=Stage::EnteringAddress)return;
    shared.addressPending=false;
    if(opened)++shared.addressPrompts;
    else {++shared.addressPromptFailures;shared.Fail(Failure::PromptUnavailable);focusReturn.Request(shared.rogue,shared.flow.Attempt(),shared.frames);}
}
inline std::uintptr_t DifficultyManager() {
    __try{return reinterpret_cast<std::uintptr_t(__fastcall*)(int,int)>(native::game+pin::SettingsManager.rva)(0,0);}
    __except(NR_FREEZE_FILTER(106, EXCEPTION_EXECUTE_HANDLER)){return 0;}
}
inline bool ApplyHostDifficulty(std::uint64_t ticket) {
    lobby_difficulty::Values wanted{};
    if(!readJoinDifficulty||!readJoinDifficulty(ticket,wanted))return false;
    if(!pendingDifficulty.Install(DifficultyManager(),wanted,&native::Read<std::int32_t>,&native::Write<std::int32_t>))return false;
    ++shared.difficultyWrites;
    return true;
}
inline void RestoreDifficulty() {
    if(!pendingDifficulty.manager)return;
    const auto settings=DifficultyManager();
    if(settings&&settings!=pendingDifficulty.manager){
        pendingDifficulty={}; // The engine replaced the old settings object.
        return;
    }
    if(!pendingDifficulty.Restore(settings,&native::Read<std::int32_t>,&native::Write<std::int32_t>))++shared.menuFaults;
}
// The final menu values, read once stock has accepted this host's own start.
inline bool ReadDeparture(setup::Departure& out) {
    const auto manager=DifficultyManager();
    if(!manager||!native::Read(native::game+0x4144614,out.mode))return false;
    for(std::size_t i=0;i<out.difficulty.size();++i)
        if(!native::Read(manager+lobby_difficulty::Offsets[i],out.difficulty[i]))return false;
    if(out.difficulty[0]!=6)for(std::size_t i=1;i<out.difficulty.size();++i)out.difficulty[i]=out.difficulty[0];
    return out.Valid();
}
inline bool CaptureSelection() {
    std::array<std::uint8_t,28> selection{};std::uint32_t character{};std::uint64_t look{};
    if(!native::Read(native::game+0x4162cec,selection))return false;
    std::memcpy(&character,selection.data(),4);std::memcpy(&look,selection.data()+4,8);
    if(character>11)return false;
    shared.selection=selection;shared.selectedCharacter=character;shared.selectedLook=look;shared.selectionValid=true;return true;
}
#include "setup_menu.inl"
#include "lobby.inl"
inline std::uint64_t FirstArgument(const void* message) {
    const auto at=reinterpret_cast<std::uintptr_t>(message);std::uint16_t count{},type{};std::uint64_t value{};
    if(!native::Read(at+0x128,count)||!count||count>16||!native::Read(at+0x34,type)||(type!=4&&type!=5&&type!=7)||!native::Read(at+0x28,value))return 0;
    return value;
}
inline std::uint64_t SecondArgument(const void* message) {
    const auto at=reinterpret_cast<std::uintptr_t>(message);std::uint16_t count{},type{};std::uint64_t value{};
    if(!native::Read(at+0x128,count)||count<2||count>16||!native::Read(at+0x44,type)||(type!=4&&type!=5&&type!=7)||!native::Read(at+0x38,value))return 0;
    return value;
}
inline void __fastcall MessageHook(void* page,const void* message) {
    std::uint64_t id{};if(!native::Read(reinterpret_cast<std::uintptr_t>(message),id)){originalMessage(page,message);return;}
    if(id==menu::Sid("messageBoxOk")||id==menu::Sid("messageBoxCancel")){
        const auto context=FirstArgument(message);
        if(context==menu::Sid("NR_REPORT_BODY")||context==menu::Sid("NR_UPDATE_BODY"))return;
        if(context==AddressLabel||context==CopyBody||(setup::enabled&&context==SetupBody))return; // The native address box owns its response.
        if(context==ErrorLabel){
            modal.closing=true;modal.closeAt=GetTickCount64();return;
        }
        if(id==menu::Sid("messageBoxOk")){
            std::uint64_t ticket{};
            {
                std::lock_guard guard(shared.mutex);
                if(shared.flow.Client()||shared.flow.State()==Stage::HostSetup)promptReturns.Response(context);
                if(PromptReturns::Bit(context)&&shared.flow.Confirming())
                    ticket=shared.flow.Attempt();
            }
            if(ticket&&!ApplyHostDifficulty(ticket)){
                std::lock_guard guard(shared.mutex);shared.Apply(shared.flow.Fail(ticket,Failure::MenuTransition));return;
            }
        }
    }
    if(!setup::enabled&&id==menu::CopyButton)return; // Ignore stale HOST messages in the INVITE menu.
    if(shared.ports.active&&(id==menu::DirectButton||id==menu::JoinButton||id==menu::CopyButton)){
        if(!modal.page)shared.ports.pending=true;
        return;
    }
    if(shared.ports.active){originalMessage(page,message);return;}
    if(setup::enabled&&id==menu::DirectButton)return;
    if(setup::enabled&&id==menu::CopyButton){
        if(modal.page||native::CurrentScene()!=Scene::Menu)return;
        const auto clipboardSequence=GetClipboardSequenceNumber();
        std::uint64_t ticket{};
        {
            std::lock_guard guard(shared.mutex);
            if(shared.unwindSetup||!shared.BeginHosting())return;
            shared.rogue=page;ticket=shared.flow.Attempt();
            rootLife=native_address::Weak::Capture(reinterpret_cast<std::uintptr_t>(page));
            focusReturn={};promptReturns={};characterAdvance={};summaryAdvance={};
        }
        if(setup::lobby){
            lobbyUi.Begin(ticket); // LobbyFrame opens the page, outside this message.
            if(!rootLife.Get()){std::lock_guard guard(shared.mutex);shared.Fail(Failure::PromptUnavailable);}
            return;
        }
        if(!rootLife.Get()||!OpenDirect(DirectDialog::SetupHost,ticket,"Checking internet routes...<br>Press COPY again once a code appears.",true)){
            std::lock_guard guard(shared.mutex);shared.Apply(shared.flow.Fail(ticket,Failure::PromptUnavailable));
        }else native_address::prompt.hostClipboardSequence=clipboardSequence;
        return;
    }
    if(const int button=menu::LobbyButton(id);button>=0){
        if(setup::lobby)LobbyPress(static_cast<unsigned>(button));
        return;
    }
    if(id==menu::DirectButton){
        const auto scene=native::CurrentScene();
        if(modal.page||!shared.ready||!shared.menuHooks||(scene!=Scene::Menu&&scene!=Scene::Hub))return;
        {std::lock_guard guard(shared.mutex);
         auto& svc=direct::service;
         const auto now=GetTickCount64();
         if(!lobby::OpenInvite(svc,shared,now,[&]{svc.Begin(false,{},0,now);},[&]{svc.lobby.Host(now);}))return;}
        hostInviteWindow=native_address::GameWindow();
        if(!OpenDirect(DirectDialog::Host,0,"Finding the public endpoint for your invite...",true)){
            std::lock_guard guard(shared.mutex);direct::service.Clear();++shared.menuFaults;
        }
        return;
    }
    if(id==menu::JoinButton) {
        focusReturn={};
        {std::lock_guard guard(shared.mutex);
            if(setup::enabled&&(shared.unwindSetup||modal.page))return;
            shared.rogue=page;
            if(!shared.ready||!shared.menuHooks){shared.displayedError=Failure::NativeRefused;shared.failurePending=true;return;}
            if(native::CurrentScene()!=Scene::Menu){shared.displayedError=Failure::Unavailable;shared.failurePending=true;return;}
            if(lobby::CancelJoin(direct::service,shared))return;
            if(shared.flow.State()!=Stage::Solo&&shared.flow.State()!=Stage::Failed)return;
            native::Read(native::game+0x4144614,shared.previousType);
            promptReturns={};characterAdvance={};
            rootLife=native_address::Weak::Capture(reinterpret_cast<std::uintptr_t>(page));shared.characterCheck="address";
            shared.Apply(shared.flow.EnterAddress(true));shared.characterPopped=false;shared.selectionValid=false;}
        return;
    }
    if(id==menu::Sid("buttonNewRun")||id==menu::Sid("buttonResumeRun")){
        standalone::encounter_buddy::card.Start(false);
        focusReturn={};rootLife={};characterAdvance={};RestoreDifficulty();
        std::lock_guard guard(shared.mutex);promptReturns={};shared.NewRun();
    }
    if(id==CharacterChosen) {
        std::lock_guard guard(shared.mutex);
        if(LobbyCurrent()){LobbyChose();return;}
        if(shared.flow.State()==Stage::Selecting) {
            // The native selection manager sends character-chosen two script
            // frames after item-clicked. A preceding Back must win that race.
            if(shared.characterPopped)return;
            shared.rogue=page;
            const bool selected=CaptureSelection();
            shared.characterPopped=false;
            if(selected&&shared.preRun.Active()){
                if(!shared.ChooseGuest()){shared.Fail(Failure::NativeRefused);return;}
                ++shared.characterConfirmed;shared.characterCheck="waiting_for_host";return;
            }
            if(selected){++shared.characterConfirmed;shared.characterCheck="connecting";shared.Apply(shared.flow.CharacterConfirmed(GetTickCount64()));}
            else shared.Fail(Failure::NativeRefused);
            return;
        }
        // Never let a repeated confirmation race a pending explicit connection.
        if(shared.flow.State()==Stage::HostSetup&&shared.preRun.hostPage&&shared.rogue==page){
            auto& s=shared.preRun;
            if(s.link.started||s.confirmPending||shared.characterPopped)return;
            if(!CaptureSelection()){shared.Fail(Failure::NativeRefused);return;}
            s.link.Choose(shared.selectedCharacter,shared.selectedLook);
            if(s.link.other.kind!=setup::Kind::Ready){s.confirmPending=true;return;}
        }else if(shared.flow.Client()||rootLife.Get()==reinterpret_cast<std::uintptr_t>(page)&&page)return;
    }
    if(id==Cancel||id==Dismiss) {
        if(id==Cancel){std::lock_guard guard(shared.mutex);shared.Cancel();}
        return;
    }
    if(id==menu::Sid("messageBoxCancel")) {
        std::lock_guard guard(shared.mutex);
        if(PromptReturns::Bit(FirstArgument(message))&&((shared.flow.Client()&&shared.flow.State()==Stage::ConfirmingRun)||
           (shared.flow.State()==Stage::HostSetup&&!shared.preRun.link.started))){++shared.promptBacks;if(!LobbyBack())shared.Cancel();}
    }
    if(id==menu::Sid("popped")) {
        const auto popped=FirstArgument(message),response=SecondArgument(message);
        if((setup::enabled&&response==SetupBody)||response==menu::Sid("NR_UPDATE_BODY"))return;
        if(popped==menu::Sid(native_address::PageName)&&(response==AddressLabel||response==CopyBody))return;
        // A pop's second argument is the page's context ID. Our modal's normal
        // Cancel/pop notifications must never cancel the following native run.
        if(popped==menu::Sid("menu/message-box-ok")&&(response==ErrorLabel||response==CopyBody))return;
        std::lock_guard guard(shared.mutex);
        if(setup::lobby&&popped==menu::Sid(menu::LobbyPageName)){
            if(LobbyCurrent()&&shared.Choosing()&&!shared.InSetupRun())shared.Cancel();
            return;
        }
        // Native summary and overwrite callers both use yes-no_newrun. Their
        // Back action can report only popped; the connection box is unrelated.
        if(popped==RunPromptPage&&(shared.flow.Client()||shared.flow.State()==Stage::HostSetup))promptReturns.Pop(response);
        if(popped==CharacterPage&&!LobbyCurrent()){
            if(shared.flow.State()==Stage::Selecting)CaptureSelection();
            if(shared.flow.Client()&&shared.rogue==page)++shared.characterExits;
            shared.characterPopped=true;
        }
        if(popped==menu::Sid("menu/message-box-ok")&&response==Cancel)shared.Cancel();
        if(response==menu::Sid("messageBoxCancel")&&shared.flow.Client()&&shared.flow.State()==Stage::ConfirmingRun)shared.Cancel();
    }
    originalMessage(page,message);
}
inline void* __fastcall DestroyHook(void* page,unsigned flags) {
    if(focusReturn.page==page)focusReturn={};
    if(summaryAdvance.page==page)summaryAdvance={};
    if(characterAdvance.page==page)characterAdvance={};
    if(rootLife.Get()==reinterpret_cast<std::uintptr_t>(page))rootLife={};
    if(joinStatus.root.Get()==reinterpret_cast<std::uintptr_t>(page))joinStatus={};
    {std::lock_guard guard(shared.mutex);if(shared.rogue==page){shared.rogue=nullptr;
        const auto s=shared.flow.State();
        if(shared.Choosing()){if(!shared.InSetupRun())shared.Cancel();}
        else if(s==Stage::EnteringAddress||s==Stage::CheckingHost||s==Stage::Selecting||s==Stage::Connecting||s==Stage::AwaitingRules||s==Stage::ConfirmingRun)shared.Cancel();}}
    return originalDestroy(page,flags);
}
inline bool Resume(void* page,const std::array<std::uint8_t,28>& selection,int mode,std::uint64_t ticket) {
    if(!page||mode<0||mode>1)return false;
    std::uintptr_t vtable{};
    if(!native::Read(reinterpret_cast<std::uintptr_t>(page),vtable)||vtable!=native::game+0x2d5eb60)return false;
    // Re-enter the exact character-confirmation branch. Native saved-run
    // confirmation pages remain in control; no saved-run prompt is bypassed.
    alignas(16) std::array<std::uint8_t,0x130> message{};std::memcpy(message.data(),&CharacterChosen,8);
    __try {
        if(!ApplyHostDifficulty(ticket)||!native::Write(native::game+0x4144614,static_cast<std::uint32_t>(mode))||
            !native::Write(native::game+0x4162cec,selection))return false;
        originalMessage(page,message.data());return true;
    }__except(NR_FREEZE_FILTER(107, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline void ContinueCharacter(Scene scene) {
    bool active{};void* page{};std::uint64_t ticket{};int mode=-1;std::array<std::uint8_t,28> selection{};
    {std::lock_guard guard(shared.mutex);
        ticket=shared.flow.Attempt();page=shared.rogue;mode=shared.hostType;selection=shared.selection;
        active=scene==Scene::Menu&&shared.flow.Confirming();
        if(shared.continuePending){
            if(active&&shared.continueTicket==ticket&&!characterAdvance.page)
                characterAdvance.Request(page,ticket,shared.frames,GetTickCount64());
            shared.continuePending=false;shared.progressPending=false;
        }
    }
    // Selecting a character sends character-chosen; it does not promise a pop.
    // Replay the normal confirmation after rules arrive, while the selector may
    // still be open. Native new-run pages own the following transition.
    const auto accept=[&](void* root){return Resume(root,selection,mode,ticket);};
    const auto result=characterAdvance.Step(ticket,shared.frames,GetTickCount64(),active,page,modal.page!=nullptr,&SummaryReady,accept);
    if(result>0){++shared.characterResumed;shared.characterCheck="native_character_confirmed";}
    else if(result<0){++shared.characterFailures;shared.characterCheck="menu_transition_failed";
        std::lock_guard guard(shared.mutex);shared.Apply(shared.flow.Fail(ticket,Failure::MenuTransition));}
    else if(characterAdvance.page){++shared.characterWaits;shared.characterCheck="waiting_native_stack";}
}
// A deliberate paste into the foreground hideout is the fallback input. Never
// monitor clipboard contents or steal focus on an ordinary one-code join.
inline void HideoutPaste(Scene scene) {
    static bool held{};
    if(scene!=Scene::Hub||modal.page){held=false;return;}
    const bool down=(GetAsyncKeyState(VK_CONTROL)&0x8000)&&(GetAsyncKeyState('V')&0x8000);
    const bool pressed=down&&!held;held=down;
    if(!pressed)return;
    const auto window=[] {return PasteWindow{hostInviteWindow,GetForegroundWindow(),IsIconic(hostInviteWindow)!=FALSE};};
    native_address::Clipboard clipboard{hostInviteWindow};
    if(HideoutPasteNeedsHint(shared,direct::service,window,clipboard,GetTickCount64())&&
       !OpenDirect(DirectDialog::Receipt,0,"Copy the guest's current DR1 reply code, then paste it here again with Ctrl+V."))++shared.menuFaults;
}
inline void PortFailureFrame(){
    // PublishScene no longer runs after listener failure. ModalSettled still
    // needs a moving frame clock to release the old address page.
    ++shared.frames;
    ModalSettled();
    auto& prompt=native_address::prompt;
    if(prompt.page&&prompt.page!=modal.page){
        prompt={};directDialog=DirectDialog::None;displayedCode.clear();directMessage.clear();
    }
    shared.ports.Service(prompt.page!=nullptr,modal.page!=nullptr,native::CurrentScene()==Scene::Menu,
        [&]{prompt.attempt.Cancel();CloseAddress();},&FailureDialog);
}
inline bool OpenSelector(Scene scene) {
    {std::lock_guard guard(shared.mutex);
     if(setup::enabled){
         if(!shared.preRun.Active()||!shared.preRun.link.verified||!lobby::SelectionReady(shared))return false;
         if(setup::lobby){
             shared.selectPending=shared.progressPending=false;lobbyUi.Begin(shared.flow.Attempt());return true;
         }
         shared.preRun.guestPage=true;setupStack.Request(shared.flow.Attempt());
     }
     shared.selectPending=false;shared.progressPending=false;}
    // Opening the stock selector precedes authentication and uses this guest's own menu difficulty.
    if(scene==Scene::Menu&&native::Write(native::game+0x4144614,std::uint32_t{0}))pageFunction(5);
    else {std::lock_guard guard(shared.mutex);shared.Fail(Failure::NativeRefused);}
    return true;
}
inline void Frame(bool (*mainMenuActive)()) {
    if(shared.ports.active){PortFailureFrame();return;}
    const auto scene=native::CurrentScene();
    {std::lock_guard guard(shared.mutex);
     auto& svc=direct::service;
     const auto now=GetTickCount64();
     if(svc.lobby.phase==lobby::Phase::Publishing&&(lobby::workerUnavailable||now>=svc.lobby.publishBy))
         {lobby::trace::Record(svc.lobby.Trace(),now,"publication",lobby::workerUnavailable?"worker_unavailable":"timeout");svc.lobby.Fallback();}
     if(svc.lobby.phase==lobby::Phase::Lookup&&!svc.lobby.menuTag){
         if(shared.flow.State()!=Stage::EnteringAddress||shared.flow.Attempt()!=svc.lobby.ticket||scene!=Scene::Menu)
             {lobby::trace::Record(svc.lobby.Trace(),now,"lookup","left_or_reset");svc.Clear();}
         else if(lobby::workerUnavailable||svc.lobby.NoOffer(now)){
             lobby::trace::Record(svc.lobby.Trace(),now,"lookup",lobby::workerUnavailable?"worker_unavailable":"timeout");svc.Clear();shared.Fail(lobby::workerUnavailable?Failure::LobbyUnavailable:Failure::NoOffer);}
     }
     if(svc.Hosting()&&!svc.path.paired&&svc.lobby.Expired(now))svc.Clear();
     if(svc.Hosting())svc.HostScene(scene==Scene::Hub||scene==Scene::Encounter,
         svc.HostEnteredRun()&&scene==Scene::Menu&&mainMenuActive());}
    ModalSettled();AddressFrame(scene);
    if(setup::enabled){SetupFrame(scene);LobbyFrame(scene);}else HideoutPaste(scene);
    if(scene==Scene::Hub&&!modal.page&&hostInviteWindow&&native_address::GameWindow()==hostInviteWindow){
        bool notify{};
        {std::lock_guard guard(shared.mutex);
         auto& svc=direct::service;
         if(svc.lobby.notifyHost&&svc.Admits(GetTickCount64())&&shared.flow.CanHost())
             notify=std::exchange(svc.lobby.notifyHost,false);}
        if(notify&&!OpenDirect(DirectDialog::Host,0,"Only the full code works. Send this code."))++shared.menuFaults;
    }
    bool failure=false,select=false,restore=false,ended=false;std::uint32_t previousType{};
    {std::lock_guard guard(shared.mutex);
        ResolvePromptReturns();
        // A selector pop before native run creation is Back, not a requirement
        // for confirmation. It cancels even if a host reply is already queued.
        if(shared.characterPopped){
            const auto s=shared.flow.State();
            if(s==Stage::Selecting||s==Stage::Connecting||s==Stage::WaitingHost||
               ((s==Stage::AwaitingRules||s==Stage::ConfirmingRun)&&!(shared.preRun.Active()&&!shared.flow.Client()))||
               (s==Stage::HostSetup&&!shared.preRun.link.ready))shared.Cancel();
            shared.characterPopped=false;
        }
        // The loader can briefly report Menu before the actual main-menu task is active.
        const bool returning=shared.EntryReturnCurrent();
        failure=shared.failurePending&&!returning&&!shared.unwindSetup;shared.progressPending=false;
        select=lobby::SelectionReady(shared)&&(!shared.preRun.Active()||shared.preRun.link.verified);
        restore=shared.restoreTypePending&&!returning;previousType=shared.previousType;
        const auto s=shared.flow.State();ended=s==Stage::Solo||s==Stage::Failed;
        if(s==Stage::LoadingRun||s==Stage::Joined)pendingDifficulty={};
    }
    if(restore){
        if(scene==Scene::Menu){if(previousType<=2)native::Write(native::game+0x4144614,previousType);RestoreDifficulty();}
        std::lock_guard guard(shared.mutex);shared.restoreTypePending=scene==Scene::Menu&&pendingDifficulty.manager!=0;
        if(ended)focusReturn.Request(shared.rogue,shared.flow.Attempt(),shared.frames);
    }
    // Do not push a front-end message box over an active game: that captures
    // the mouse and brings back the front-end SELECT/EXIT navigation prompts.
    if(failure&&(scene!=Scene::Menu||!modal.page)){
        if(scene==Scene::Menu)FailureDialog();
        else if(scene==Scene::Hub&&shared.displayedError==Failure::InviteFailed&&!modal.page)
            OpenDirect(DirectDialog::Receipt,0,FailureText(Failure::InviteFailed));
        std::lock_guard guard(shared.mutex);shared.failurePending=false;shared.progressPending=false;
    }
    if(select&&!modal.page&&!OpenSelector(scene))return;
    ContinueCharacter(scene);
    ContinueSummary(scene);
    std::uint64_t attempt{};void* root{};const char* buttonText{};
    {std::lock_guard guard(shared.mutex);attempt=shared.flow.Attempt();root=shared.rogue;
     buttonText=setup::enabled?"JOIN":lobby::JoinButtonText(direct::service.lobby,shared.flow.State());}
    if(scene==Scene::Menu&&!joinStatus.Update(root,buttonText))++shared.progressLabelFailures;
    const auto returned=focusReturn.Step(attempt,shared.frames,scene==Scene::Menu,ended,modal.page!=nullptr,&RogueReady,&RestoreJoinFocus);
    if(returned>0)++shared.menuFocusReturns;else if(returned<0)++shared.menuFocusFailures;
}
template<class T> bool Hook(const pin::Pin& p,T callback,T& original) {
    const auto target=reinterpret_cast<void*>(native::game+p.rva);
    return native::Match(p)&&MH_CreateHook(target,reinterpret_cast<void*>(callback),reinterpret_cast<void**>(&original))==MH_OK;
}
inline bool PrepareAddressKeyboard() {
    // The shared getter is also a startup/interaction dependency of Online.
    // Redirect only TextField::FocusedUpdate's exact call, not the getter.
    if(!native::Match(pin::SettingsManager)||!native::Match(pin::EditorKeyboardCall))return false;
    native_address::originalManager=reinterpret_cast<native_address::Manager>(native::game+pin::SettingsManager.rva);
    return MH_CreateCallHook(reinterpret_cast<void*>(native::game+pin::EditorKeyboardCall.rva),
        reinterpret_cast<void*>(native_address::originalManager),
        reinterpret_cast<void*>(&native_address::ManagerHook))==MH_OK;
}
inline bool Prepare() {
    return Hook(pin::WidgetInit,&InitHook,originalInit)&&Hook(pin::WidgetUnload,&UnloadHook,originalUnload)&&
        Hook(pin::Localize,&LocalizeHook,originalLocalize)&&Hook(pin::RogueMessage,&MessageHook,originalMessage)&&
        Hook(pin::RogueDestroy,&DestroyHook,originalDestroy)&&Hook(pin::MessageBox,&BoxHook,originalBox)&&
        Hook(pin::MessageBoxMessage,&BoxMessageHook,originalBoxMessage)&&
        Hook(pin::TextFieldUpdate,&native_address::FieldUpdateHook,native_address::originalFieldUpdate)&&
        Hook(pin::WidgetFocusedUpdate,&native_address::WidgetUpdateHook,native_address::originalWidgetUpdate)&&
        PrepareAddressKeyboard();
}
}
