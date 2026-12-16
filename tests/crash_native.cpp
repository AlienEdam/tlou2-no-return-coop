// SPDX-License-Identifier: GPL-3.0-only
// Compile the real menu adapter against a process-local two-button stack.
// There is no desktop window, renderer, game image or controller dependency.
#include "../src/crash_menu.hpp"
#include "../src/lib/join-run/menu_document.hpp"
#include <cstdio>
#include <mutex>

namespace standalone {
namespace nj {
namespace menu=native_join::menu;
enum class Stage {Solo,Busy};
enum class Scene {Menu,Other};
struct Shared {
    std::mutex mutex;
    struct Flow {Stage stage{};Stage State()const{return stage;}} flow;
    std::atomic<unsigned> frames{10};
    bool failurePending{},selectPending{},modalOpen{};
} shared;
inline unsigned char stack[0x1700]{},box[0xa00]{};
inline void* top{};
inline auto address=reinterpret_cast<std::uintptr_t>(box);
inline std::uintptr_t focus{};
inline std::uint8_t active{};
inline Scene scene{};
inline unsigned popped{};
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
inline void ModalCallback(void*,const void*){}
inline void* originalBox(void*,const char* name,std::uint64_t body,std::uint64_t context,
                         decltype(&ModalCallback),int flags){
    if(std::strcmp(name,native_address::PageName)||body!=context||flags!=2)return nullptr;
    box[0x9c0]=2;top=box;return box;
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
#undef IsIconic
#undef GetAncestor
#undef IsWindowVisible
}

int main(){
    using namespace standalone;
    using namespace standalone::reports;
    const auto check=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
    try {
        check(startup.Begin(),"start");observing=true;
        const auto ok=nj::menu::Sid("messageBoxOk"),back=nj::menu::Sid("messageBoxCancel");
        prompts.Show(Panel::Question,"question");
        nj::foreground=false;NativeFrame();check(!(nj::ui::modal.page!=nullptr),"wait for focus");
        nj::foreground=true;minimized=true;NativeFrame();check(!nj::ui::modal.page,"hidden owner");
        minimized=false;nj::ui::stockBox={1,1};NativeFrame();check(!(nj::ui::modal.page!=nullptr),"wait for stock modal");
        nj::ui::stockBox={};nj::shared.flow.stage=nj::Stage::Busy;NativeFrame();check(!(nj::ui::modal.page!=nullptr),"join takes priority");
        nj::shared.flow.stage=nj::Stage::Solo;NativeFrame();
        check((nj::ui::modal.page!=nullptr)&&Dispatch(nj::box,&ok)&&prompts.choice==Choice::None,"ignore premature accept");
        NativeFrame();
        check(armed&&nj::focus==nj::address+1&&std::string(Label(nj::buttons[1]))=="No","negative default");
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
        std::puts("PASS native report stack, modal priority, focus loss, default No, controller actions and withdrawal");
        const auto restart=[]{
            ResetEvent(startup.cancelled);startup.phase=Startup::Waiting;startup.tick=0;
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
        return 0;
    }catch(const std::exception& e){std::puts(e.what());return 1;}
}
