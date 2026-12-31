#pragma once
#include "voice_wheel_frame.hpp"
#include "audio.hpp"
#include "enemy_ping_voice.hpp"
#include "enemy_ping_stock.hpp"
#include "game_input.hpp"
#include "partner_hud.hpp"
#include "lib/join-run/native_address.hpp"
#include "lib/join-run/shared.hpp"

// Draws the wheel with the game's own radial menu and cursor, both already in the
// stock HUD bundle. Runs on the script update, where stock scripts do the same.
namespace standalone::voice_wheel::native {
namespace mem=native_join::native;
namespace stock=enemy_ping_stock;
using Ptr=std::uintptr_t;
inline constexpr char Resource[]="test/sp-weapon-wheel",Cursor[]="pc/hud-pc/cursor",Name[]="nrCoopVoiceWheel",PointerName[]="voicePointer";
// A widget's id is the hash of its full path.
constexpr Id Path(std::string_view tail,Id from=stock::sid("canvas.hudRoot.nrCoopVoiceWheel")){
    for(char c:tail)from=(from^static_cast<unsigned char>(c))*0x100000001b3ULL;
    return from;
}
static_assert(Path(".radial")==stock::sid("canvas.hudRoot.nrCoopVoiceWheel.radial"));
inline constexpr Id Root=Path(""),Ring=Path(".radial"),Middle=Path(".radial.textBack"),Aim=Path(".radial.textItemDesc"),
    Pointer=Path(".radial.voicePointer"),PointerImage=Path(".radial.voicePointer.cursorImage");
constexpr Id Numbered(std::string_view name,unsigned i){
    const char digit[]{static_cast<char>('0'+i)};
    return Path({digit,1},Path(name));
}
inline std::atomic<bool> available{};
inline std::atomic<Id> opened{},spoken{},refused{},faults{};
inline std::atomic<unsigned> lastSlot{},lastResult{},lastBlock{};
// How often each reason stopped the held key, and which widget had the focus.
inline std::array<std::atomic<Id>,static_cast<unsigned>(Block::Count)> blocks{};
inline std::atomic<Id> focusName{},focusOwner{},hiddenFocus{},emptyFocus{};
inline int key='O';

inline bool Verify(Ptr base){
    if(!base||!stock::retail::Verify(base))return false;
    for(const auto& pin:retail::voice_wheel::Pins)if(!pin_match::Matches(base,pin))return false;
    return true;
}
inline bool Prepare(Ptr base){
    const pin_match::Optional only; // A changed function turns off the wheel, not the co-op.
    available=key>0&&key<256&&Verify(base);return available;
}
// The separate Emote Wheel can hold the same menu. Its lines are shared by the sound
// hook, so only one of the two wheels should open.
inline bool OtherWheel(){
    static const bool found=[]{
        const auto image=reinterpret_cast<const std::uint8_t*>(GetModuleHandleW(L"EmoteWheel.asi"));
        if(GetModuleHandleW(L"VoiceWheel.asi"))return true;
        if(!image)return false;
        __try{
            constexpr char mark[]="Voice wheel player";
            const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(image+reinterpret_cast<const IMAGE_DOS_HEADER*>(image)->e_lfanew);
            const auto* section=IMAGE_FIRST_SECTION(nt);
            for(unsigned i=0;i<nt->FileHeader.NumberOfSections;++i,++section){
                if((section->Characteristics&IMAGE_SCN_MEM_WRITE)||section->Misc.VirtualSize<sizeof(mark))continue;
                const auto* at=image+section->VirtualAddress;
                for(unsigned k=0;k+sizeof(mark)<=section->Misc.VirtualSize;++k)
                    if(at[k]==static_cast<unsigned char>(mark[0])&&!std::memcmp(at+k,mark,sizeof(mark)-1))return true;
            }
        }__except(EXCEPTION_EXECUTE_HANDLER){}
        return false;
    }();
    return found;
}
inline void Show(Id sid,bool on){
    const auto widget=stock::Widget(sid);Ptr table{},method{};
    if(widget&&mem::Read(widget,table)&&mem::Read(table+0x2e8,method)&&method>mem::game&&method<mem::game+0x2a00000)
        reinterpret_cast<void(__fastcall*)(Ptr,bool)>(method)(widget,on);
}
inline void Transform(Id sid,unsigned operation,float x,float y){
    const auto widget=stock::Widget(sid);if(!widget)return;
    alignas(16) const float value[4]{x,y,0,0};
    reinterpret_cast<void(__fastcall*)(Ptr,const float*)>(mem::game+operation)(widget+0x188,value);
}
inline void Tint(Id sid,bool active){
    const auto widget=stock::Widget(sid);if(!widget)return;
    alignas(16) const float on[4]{1,.79f,.47f,1},off[4]{.96f,.95f,.92f,1};
    reinterpret_cast<void(__fastcall*)(Ptr,const float*)>(mem::game+retail::voice_wheel::Tint)(widget,active?on:off);
}
inline Ptr Spawn(Id parent,const char* resource,const char* name){
    const auto widget=stock::Widget(parent);if(!widget)return 0;
    using Fn=Ptr(__fastcall*)(Ptr,const char*,const char*,bool,Id,const void*,Id,Id);
    const Id none[3]{};
    return reinterpret_cast<Fn>(mem::game+native_join::pin::SpawnWidget.rva)(widget,resource,name,true,0,none,0,0);
}
inline void Layout(unsigned character){
    using namespace retail::voice_wheel;
    Transform(Ring,PivotAs,0,0);Transform(Ring,ScalePs,.84f,.84f);
    Transform(Middle,PivotAs,0,0);Transform(Middle,ScalePs,.76f,.76f);
    for(const auto child:{Path(".radial.blurBG"),Path(".radial.blurMask"),Path(".radial.selectCircle"),Aim,Path(".radial.imageCenter"),
                          Path(".radial.imageAmmo"),Path(".radial.textAmmoCount"),Path(".radial.cursor"),Path(".ghostSelection")})Show(child,false);
    for(unsigned i=0;i<4;++i)Show(Numbered(".radial.quarterSlice",i),false);
    for(unsigned i=0;i<voice_lines::Slots;++i){
        Show(Numbered(".radial.slice",i),false);Show(Numbered(".radial.sliceItem",i),false);
        const auto text=Numbered(".radial.textSliceCount",i);
        const char* label=voice_lines::Label(character,i);
        const auto at=LabelAt(i,label);
        Transform(text,ScalePs,.70f,.70f);Transform(text,PivotAs,at.x,at.y);
        native_join::native_address::SetText(stock::Widget(text),label);Show(text,true);
    }
    Show(Middle,true);
}
inline bool Down(int vk){return (GetAsyncKeyState(vk)&0x8000)!=0;}
inline unsigned Character(){
    unsigned id{};
    return mem::Player(0)&&mem::Read(mem::game+0x4162d0c,id)&&id<voice_lines::Characters?id:voice_lines::Characters;
}
// Not guarded here: a fault has to reach Frame, which then turns the wheel off.
inline bool Visibility(Ptr widget,bool& on){
    Ptr table{},query{};
    if(!widget||!mem::Read(widget,table)||!mem::Read(table+0x2f0,query)||!query)return false;
    on=reinterpret_cast<bool(__fastcall*)(Ptr)>(query)(widget);return true;
}
inline bool Seen(Ptr widget,bool& on){
    __try{return Visibility(widget,on);}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
constexpr bool NoSelection(Id focused){return focused==stock::sid("noFocus");}
static_assert(NoSelection(6090936971669266190ull)); // The id both PCs recorded.
struct Game {
    POINT cursor{};
    bool Available()const{return available;}
    bool Key()const{return Down(key)&&!Down(VK_CONTROL)&&!Down(VK_MENU);}
    bool Cancel()const{return Down(VK_ESCAPE);}
    unsigned Scene()const{return static_cast<unsigned>(native_join::shared.local.scene);}
    bool Playing()const{
        const auto s=native_join::shared.local.scene;
        return s==native_join::Scene::Hub||s==native_join::Scene::Encounter;
    }
    bool Paused()const{return mem::Paused();}
    bool Window()const{return native_join::native_address::GameWindow()!=nullptr;}
    // Results, boards, boxes and text fields own the focus and can be seen. A widget
    // that kept the focus after its page went away is hidden and does not count.
    bool PageOpen()const{
        Ptr focus{};
        if(!mem::TryFocusedWidget(focus))return true;
        if(!focus)return false;
        Id name{},owner{};mem::Read(focus+0x128,name);mem::Read(focus+0xc0,owner);
        focusName=name;focusOwner=owner;
        // Stock parks the focus on an empty item of this name when nothing is selected.
        // In r842 play it blocked the key on both PCs for the whole session.
        if(NoSelection(name)){++emptyFocus;return false;}
        for(unsigned i=0;focus&&i<24;++i){
            bool on{};
            if(!Seen(focus,on))return true;
            if(!on){++hiddenFocus;return false;}
            focus=mem::WidgetParent(focus);
        }
        return true;
    }
    bool OtherWheel()const{return native::OtherWheel();}
    unsigned Character()const{return native::Character();}
    // The game reads the mouse itself. The screen cursor is the fallback.
    void Mouse(bool open,long& x,long& y){
        const auto moved=game_input::Take(game_input::wheel);
        POINT at{};GetCursorPos(&at);
        if(moved.moves){x=moved.x;y=moved.y;}else if(open){x=at.x-cursor.x;y=at.y-cursor.y;}
        cursor=at;
    }
    void Steer(Id until){game_input::steeringUntil=until;}
    // Names one life of the menu, so a new level asks for its own cursor once.
    Id Root()const{const auto life=stock::Weak(stock::Widget(native::Root));return life.slot?life.slot^(Id(life.generation)<<40):0;}
    bool Loaded()const{
        for(const auto child:{Numbered(".radial.quarterSlice",0),Numbered(".radial.slice",7),Numbered(".radial.textSliceCount",7),Middle})
            if(!stock::Widget(child))return false;
        return true;
    }
    void SpawnRoot(){Spawn(stock::Canvas,Resource,Name);}
    void SpawnCursor(){Spawn(Ring,Cursor,PointerName);}
    void Show(){native::Show(native::Root,true);native::Show(Ring,true);}
    bool Hide(){
        native::Show(native::Root,false);
        bool on{};return Visibility(stock::Widget(native::Root),on)&&!on;
    }
    void Layout(unsigned character){native::Layout(character);}
    void Mark(unsigned character,unsigned hover){
        for(unsigned i=0;i<voice_lines::Slots;++i)Tint(Numbered(".radial.textSliceCount",i),hover==i+1);
        native_join::native_address::SetText(stock::Widget(Middle),hover?voice_lines::Label(character,hover-1):"Voice lines");
    }
    void Aim(float x,float y){
        // The cursor picture hangs from another anchor, so it copies the screen position.
        const auto aim=stock::Widget(native::Aim),picture=stock::Widget(PointerImage);
        if(!aim||!picture)return;
        Transform(native::Aim,retail::voice_wheel::PivotAs,x*4.48f,y*4.48f);
        native::Show(Pointer,true);native::Show(PointerImage,true);
        alignas(16) float screen[4]{};
        reinterpret_cast<void*(__fastcall*)(Ptr,float*)>(mem::game+retail::voice_wheel::ReadPivotSs)(aim+0x188,screen);
        reinterpret_cast<void(__fastcall*)(Ptr,const float*)>(mem::game+retail::voice_wheel::PivotSs)(picture+0x188,screen);
    }
    bool Visible()const{bool on{};return Visibility(stock::Widget(Ring),on)&&on;}
    void Fault(){++faults;available=false;}
    void Opened(){++opened;}
    // The key is read for the whole PC, so typing in another program lands on Window.
    void Refused(Block why){
        ++blocks[static_cast<unsigned>(why)];
        if(why!=Block::Window)lastBlock=static_cast<unsigned>(why);
    }
    bool Speak(const voice_lines::Line& line,unsigned slot,Id now){
        const auto result=r15_audio::SpeakLine(mem::Player(0),line,now);
        lastSlot=slot;lastResult=static_cast<unsigned>(result);
        const bool said=result==ping_voice::Submission::Submitted;
        ++(said?spoken:refused);return said;
    }
};
inline void Tick(void* vm,Id now,bool held){
    static Game game;static Frame<Game> frame;
    if(vm)frame.Step(game,now,held);
}
inline std::string Status(){
    const auto result=lastResult.load();
    std::string stopped;
    for(unsigned i=1;i<blocks.size();++i)stopped+=(i>1?",\"":"\"")+std::string(BlockNames[i])+"\":"+std::to_string(blocks[i].load());
    return "{\"blocks\":{"+stopped+"},\"focusName\":\""+std::to_string(focusName.load())+"\",\"focusOwner\":\""+std::to_string(focusOwner.load())+
        "\",\"hiddenFocus\":"+std::to_string(hiddenFocus.load())+",\"emptyFocus\":"+std::to_string(emptyFocus.load())+",\"available\":"+std::string(available?"true":"false")+",\"opened\":"+std::to_string(opened.load())+
        ",\"spoken\":"+std::to_string(spoken.load())+",\"refused\":"+std::to_string(refused.load())+
        ",\"faults\":"+std::to_string(faults.load())+",\"lastBlock\":\""+BlockNames[lastBlock.load()]+"\",\"lastSlot\":"+std::to_string(lastSlot.load())+
        ",\"lastResult\":\""+std::string(lastSlot.load()?ping_voice::SubmissionNames[result]:"none")+"\"}";
}
}
