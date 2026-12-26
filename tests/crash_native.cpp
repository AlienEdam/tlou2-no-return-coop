// SPDX-License-Identifier: GPL-3.0-only
// Compile the real menu adapter against a process-local two-button stack.
// There is no desktop window, renderer, game image or controller dependency.
#include "../src/crash_menu.hpp"
#include "../src/update_service.hpp"
#include "../src/lib/join-run/menu_document.hpp"
#include <cstdio>
#include <mutex>

namespace standalone {
namespace nj {
namespace menu=native_join::menu;
enum class Stage {Solo,Busy,Failed};
enum class Failure {None,UpdateNeeded};
enum class Scene {Menu,Other};
struct Shared {
    std::mutex mutex;
    struct Flow {Stage stage{};Stage State()const{return stage;}} flow;
    std::atomic<unsigned> frames{10};
    bool failurePending{},selectPending{},modalOpen{};
    std::atomic<Failure> displayedError{};
} shared;
inline unsigned char stack[0x1700]{},box[0xa00]{};
inline void* top{};
inline auto address=reinterpret_cast<std::uintptr_t>(box);
inline std::uintptr_t focus{};
inline std::uint8_t active{};
inline Scene scene{};
inline unsigned popped{};
inline const char* boxName="";
alignas(8) inline unsigned char roguePage[0x100]{};
inline bool foreground=true,identity=true,button=true,readback=true,take=true;
inline std::uint64_t buttons[2]{};
namespace native {
inline constexpr std::uintptr_t game=0;
template<class T> bool Read(std::uintptr_t ptr,T& value){
    if(ptr==0x4162d50){value=static_cast<T>(active);return true;}
    std::memcpy(&value,reinterpret_cast<void*>(ptr),sizeof(value));return true;
}
inline Scene CurrentScene(){return scene;}
inline bool WidgetWithin(std::uintptr_t child,std::uintptr_t parent){
    return child==parent||(child==address+1&&parent==address);
}
inline void TakeFocus(std::uintptr_t widget){if(take)focus=widget;}
inline std::uintptr_t FocusedWidget(){return readback?focus:0;}
}
namespace native_address {
inline constexpr auto PageName="menu/message-box-yes-no";
struct Weak {
    std::uintptr_t widget{},generation{};
    std::uintptr_t Get()const{return widget;}
    static Weak Capture(std::uintptr_t value){return {value,1};}
};
inline struct Prompt {void* page{};} prompt;
inline bool MessageFor(std::uintptr_t,const void*){return identity;}
inline std::string shownText;
inline bool SetText(std::uintptr_t,const char* text){shownText=text;return true;}
inline HWND GameWindow(){return foreground?reinterpret_cast<HWND>(stack):nullptr;}
inline std::uintptr_t Member(std::uintptr_t parent,std::size_t at){return button&&at==0x990?parent+1:0;}
}
namespace pin {
struct Pin {std::uintptr_t rva;};
inline void* Top(void*){return top;}
inline void* Cast(void* page){return page;}
inline void Pop(void*,std::uint64_t){++popped;top=nullptr;}
inline void Title(void*,std::uint64_t){}
inline void Set(void*,int index,std::uint64_t,std::uint64_t label){buttons[index]=label;}
inline Pin TopPage{reinterpret_cast<std::uintptr_t>(&Top)},PageCast{reinterpret_cast<std::uintptr_t>(&Cast)},
    PopPage{reinterpret_cast<std::uintptr_t>(&Pop)},MessageTitle{reinterpret_cast<std::uintptr_t>(&Title)},
    MessageButton{reinterpret_cast<std::uintptr_t>(&Set)};
}
namespace ui {
inline native_address::Weak stockBox;
struct Modal {void* stack{};void* page{};bool closing{};std::uint64_t created{},closeAt{};};
inline Modal modal;
inline void* Stack(){return stack;}
struct SetupPage {std::uintptr_t page{};const char* blocked{};};
inline SetupPage Foreground(void* from){
    std::int32_t pending{};std::memcpy(&pending,static_cast<unsigned char*>(from)+0x1640,4);
    if(pending)return {0,"stack_changing"};
    return {reinterpret_cast<std::uintptr_t>(top),nullptr};
}
inline void ModalCallback(void*,const void*){}
inline void* originalBox(void*,const char* name,std::uint64_t body,std::uint64_t context,
                         decltype(&ModalCallback),int flags){
    const bool two=std::strcmp(name,native_address::PageName)==0;
    if((!two&&std::strcmp(name,"menu/message-box-ok"))||body!=context||flags!=2)return nullptr;
    boxName=name;box[0x9c0]=two?2:1;top=box;return box;
}
}
}
inline bool minimized{};
inline bool FixtureMinimized(HWND){return minimized;}
inline bool callbacksReady=true;
namespace failed_board {
inline bool returnSupported=true;
namespace return_ui {inline unsigned task=3;inline unsigned MenuTaskState(){return task;}}
}
inline bool FixtureVisible(HWND){return true;}
inline HWND FixtureOwner(HWND w,UINT){return w;}
#define IsWindowVisible FixtureVisible
#define GetAncestor FixtureOwner
#define IsIconic FixtureMinimized
#include "../src/crash_native.inl"
#include "../src/update_native.inl"
#undef IsIconic
#undef GetAncestor
#undef IsWindowVisible
}

template<class Check> void UpdateCases(Check check){
    using namespace standalone;
    namespace up=standalone::update;
    const auto ok=nj::menu::Sid("messageBoxOk"),back=nj::menu::Sid("messageBoxCancel");
    const std::uintptr_t rogue=0x2d5eb60,other=0x1234;
    auto& s=up::service;auto& modal=nj::ui::modal;
    const auto page=[&](std::uintptr_t table){std::memcpy(nj::roguePage,&table,8);nj::top=nj::roguePage;};
    const auto settle=[&]{modal={};page(rogue);}; // the join UI does this once stock has closed a box
    const auto restart=[&](up::Stage stage){
        s.stage=stage;s.accepted=s.cancelled=false;s.percent=0;up::menu={};nj::shared.frames=10;nj::popped=0;
        nj::shared.flow.stage=nj::Stage::Solo;nj::shared.displayedError=nj::Failure::None;nj::ui::stockBox={};
        nj::identity=true;nj::scene=nj::Scene::Menu;settle();up::NativeFrame();
    };
    const auto open=[&](up::Panel panel){return modal.page==nj::box&&up::menu.visible==panel;};
    const auto body=[]{return std::string(up::Label(up::BodyId));};
    reports::visible=reports::Panel::None;
    s.release=std::make_shared<const up::Release>(up::Release{825,"v0.9.1",10,{}});
    for(const auto stage:{up::Stage::Off,up::Stage::Checking,up::Stage::Unreachable,up::Stage::Current,up::Stage::Failed}){
        restart(stage);check(!modal.page,"a failed or finished check says nothing");
    }
    // Only on the No Return page, and never over something else.
    restart(up::Stage::Current);s.stage=up::Stage::Offer;
    page(other);up::NativeFrame();check(!modal.page,"another page in front");
    page(rogue);nj::stack[0x1640]=1;up::NativeFrame();check(!modal.page,"stack changing");nj::stack[0x1640]=0;
    nj::shared.flow.stage=nj::Stage::Busy;up::NativeFrame();check(!modal.page,"joining");
    nj::shared.flow.stage=nj::Stage::Solo;nj::scene=nj::Scene::Other;up::NativeFrame();check(!modal.page,"in a run");
    nj::scene=nj::Scene::Menu;nj::ui::stockBox={1,1};up::NativeFrame();check(!modal.page,"stock box");
    nj::ui::stockBox={};up::NativeFrame();
    check(open(up::Panel::Offer)&&!std::strcmp(nj::boxName,nj::native_address::PageName)&&
        std::string(up::Label(nj::buttons[0]))=="UPDATE"&&std::string(up::Label(nj::buttons[1]))=="LATER"&&
        body().find("v0.9.1")!=std::string::npos,"offer");
    check(up::Dispatch(nj::box,&ok)&&!s.accepted,"an early press is ignored");
    nj::shared.frames=40;nj::identity=false;check(!up::Dispatch(nj::box,&ok)&&!s.accepted,"message for another box");
    nj::identity=true;check(!up::Dispatch(nj::stack,&ok)&&!s.accepted,"message for another page");
    check(!up::Dispatch(nj::box,&back)&&!s.accepted&&modal.closing,"LATER");
    settle();up::NativeFrame();up::NativeFrame();check(!modal.page,"LATER lasts");
    nj::shared.displayedError=nj::Failure::UpdateNeeded;up::NativeFrame();check(open(up::Panel::Offer),"offered again after a version mismatch");
    settle();up::NativeFrame();up::NativeFrame();check(!modal.page&&!s.accepted,"a plain Back means LATER");
    // Accept, watch, finish.
    restart(up::Stage::Offer);nj::shared.frames=40;
    check(!up::Dispatch(nj::box,&ok)&&s.accepted&&up::Dispatch(nj::box,&ok)==false,"UPDATE");
    up::NativeFrame();check(modal.closing,"wait for the first box to close");
    s.stage=up::Stage::Downloading;settle();up::NativeFrame();
    check(open(up::Panel::Progress)&&!std::strcmp(nj::boxName,"menu/message-box-ok")&&
        std::string(up::Label(nj::buttons[0]))=="CANCEL"&&body().find("0 percent")!=std::string::npos,"progress");
    s.percent=47;up::NativeFrame();check(nj::native_address::shownText.find("47 percent")!=std::string::npos,"progress moves");
    s.stage=up::Stage::Installing;up::NativeFrame();check(open(up::Panel::Progress),"still busy");
    s.stage=up::Stage::Installed;up::NativeFrame();up::NativeFrame();check(nj::popped==1&&modal.closing,"progress closes once");
    settle();up::NativeFrame();up::NativeFrame();
    check(open(up::Panel::Done)&&!s.cancelled&&body().find("Restart")!=std::string::npos,"installed");
    check(!up::Dispatch(nj::box,&ok),"OK");settle();up::NativeFrame();check(!modal.page,"told once");
    // Cancel with the button, and with a plain Back.
    for(const bool button:{true,false}){
        restart(up::Stage::Offer);nj::shared.frames=40;up::Dispatch(nj::box,&ok);settle();
        s.stage=up::Stage::Downloading;up::NativeFrame();up::NativeFrame();check(open(up::Panel::Progress),"progress again");
        if(button)check(!up::Dispatch(nj::box,&ok)&&s.cancelled,"CANCEL");
        settle();up::NativeFrame();up::NativeFrame();check(s.cancelled&&!modal.page,"cancelled");
        s.stage=up::Stage::Cancelled;up::NativeFrame();check(!modal.page,"quiet after cancel");
    }
    restart(up::Stage::Offer);nj::shared.frames=40;up::Dispatch(nj::box,&ok);settle();
    s.stage=up::Stage::Failed;up::NativeFrame();check(open(up::Panel::Problem)&&body().find("still works")!=std::string::npos,"failure is explained");
    // The result can arrive before the progress box has settled, or under another box.
    restart(up::Stage::Offer);nj::shared.frames=40;up::Dispatch(nj::box,&ok);settle();
    s.stage=up::Stage::Downloading;up::NativeFrame();
    nj::stack[0x1640]=1;s.stage=up::Stage::Failed;up::NativeFrame();
    check(!nj::popped&&!modal.closing,"never close a box that is still opening");
    nj::stack[0x1640]=0;nj::top=nj::roguePage;up::NativeFrame();
    check(!nj::popped&&!modal.closing,"never close a covered box by name");
    nj::top=nj::box;up::NativeFrame();up::NativeFrame();check(nj::popped==1&&modal.closing,"close it once it is in front");
    settle();up::NativeFrame();up::NativeFrame();check(open(up::Panel::Problem)&&!s.cancelled,"then explain the failure");
    std::puts("PASS r824 update boxes: only on the No Return page, no accidental start, progress, cancel, result and mismatch");
}
int main(){
    using namespace standalone;
    using namespace standalone::reports;
    const auto check=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
    try {
        observing=true;
        const auto ok=nj::menu::Sid("messageBoxOk"),back=nj::menu::Sid("messageBoxCancel");
        prompts.Show(Panel::GitHub,"issue");
        nj::foreground=false;NativeFrame();check(!(nj::ui::modal.page!=nullptr),"wait for focus");
        nj::foreground=true;minimized=true;NativeFrame();check(!nj::ui::modal.page,"hidden owner");
        minimized=false;nj::ui::stockBox={1,1};NativeFrame();check(!(nj::ui::modal.page!=nullptr),"wait for stock modal");
        nj::ui::stockBox={};nj::shared.flow.stage=nj::Stage::Busy;NativeFrame();check(!(nj::ui::modal.page!=nullptr),"join takes priority");
        nj::shared.flow.stage=nj::Stage::Solo;NativeFrame();
        check((nj::ui::modal.page!=nullptr)&&Dispatch(nj::box,&ok)&&prompts.choice==Choice::None,"ignore premature accept");
        NativeFrame();
        check(armed&&nj::focus==nj::address+1&&std::string(Label(nj::buttons[1]))=="Close","negative default");
        nj::foreground=false;check(Dispatch(nj::box,&ok)&&prompts.choice==Choice::None,"focus lost");
        nj::foreground=true;nj::top=nj::stack;check(Dispatch(nj::box,&ok)&&prompts.choice==Choice::None,"covered");
        nj::top=nj::box;nj::identity=false;check(!Dispatch(nj::box,&ok)&&prompts.choice==Choice::None,"foreign message");
        nj::identity=true;check(!Dispatch(nj::box,&back)&&prompts.choice.exchange(Choice::None)==Choice::Back,"controller declines");
        nj::ui::modal={};prompts.Show(Panel::Folder,"matching.zip");NativeFrame();NativeFrame();
        check(std::string(Label(nj::buttons[0]))=="Open report folder"&&std::string(Label(BodyId))=="matching.zip","matching report");
        check(!Dispatch(nj::box,&ok)&&prompts.choice.exchange(Choice::None)==Choice::Accept,"controller accepts");
        nj::ui::modal={};prompts.Show(Panel::GitHub,"matching.zip");NativeFrame();NativeFrame();
        check(std::string(Label(nj::buttons[0]))=="Report on GitHub","issue option");
        nj::active=1;NativeFrame();
        check(nj::popped==1&&!observing&&!startup.Alive()&&prompts.choice==Choice::None,"leave without acknowledgment");
        std::puts("PASS native report stack, modal priority, focus loss, default Close, controller actions and withdrawal");
        const auto restart=[]{
            startup.tick=0;
            observing=true;nj::active=0;nj::foreground=true;nj::identity=true;nj::focus=0;
            nj::button=true;nj::readback=true;nj::take=true;nj::ui::modal={};nj::top=nullptr;
            visible=Panel::None;armed=false;nj::popped=0;prompts.choice=Choice::None;
            prompts.Show(Panel::Folder,"keep.zip");NativeFrame();
        };
        for(unsigned failure=0;failure<3;++failure){
            restart();
            nj::button=failure!=0;nj::take=failure!=1;nj::readback=failure!=2;
            for(unsigned i=0;i<FocusLimit;++i)NativeFrame();
            check(!armed&&!nj::popped&&observing,"bounded focus grace");
            NativeFrame();
            check(nj::popped==1&&!observing&&prompts.panel==Panel::Folder&&prompts.choice==Choice::None,
                  "focus timeout preserves notice");
        }
        for(unsigned failure=0;failure<3;++failure){
            restart();
            if(failure)NativeFrame();
            if(failure==1)nj::foreground=false;
            if(failure==2)nj::top=nj::stack;
            unsigned stockBack{};
            if(!Dispatch(nj::box,&back)){++stockBack;nj::pin::Pop(nj::stack,back);}
            check(stockBack==1&&nj::popped==1&&!observing&&prompts.panel==Panel::Folder&&
                  prompts.choice==Choice::None,"unarmed, hidden and covered Back always reaches stock");
        }
        std::puts("PASS missing button, failed focus transfer and readback, unarmed Back and notice preservation");
        UpdateCases(check);
        return 0;
    }catch(const std::exception& e){std::puts(e.what());return 1;}
}
