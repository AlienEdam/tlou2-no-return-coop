#pragma once
#include "voice_wheel.hpp"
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
inline std::atomic<unsigned> lastSlot{},lastResult{};
inline int key='O';

inline bool Verify(Ptr base){
    if(!base||!stock::retail::Verify(base))return false;
    for(const auto& pin:retail::voice_wheel::Pins)if(!pin_match::Matches(base,pin))return false;
    return true;
}
inline bool Prepare(Ptr base){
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
struct Page {bool requested{},laid{},shown{};unsigned hover{~0u};};
// True while the ring is really on the screen.
inline bool Draw(Page& page,unsigned character,const Output& out){
    __try{
        if(!stock::Widget(Root)){
            page.laid=false;
            if(page.requested||!Spawn(stock::Canvas,Resource,Name))return false;
            page.requested=true;
        }
        for(const auto child:{Numbered(".radial.quarterSlice",0),Numbered(".radial.slice",7),Numbered(".radial.textSliceCount",7),Middle})
            if(!stock::Widget(child))return false; // The menu can take a few frames to load.
        page.shown=true;Show(Root,true);Show(Ring,true);
        if(!page.laid){Layout(character);page.laid=true;page.hover=~0u;Spawn(Ring,Cursor,PointerName);}
        if(page.hover!=out.hover){
            page.hover=out.hover;
            for(unsigned i=0;i<voice_lines::Slots;++i)Tint(Numbered(".radial.textSliceCount",i),out.hover==i+1);
            native_join::native_address::SetText(stock::Widget(Middle),out.hover?voice_lines::Label(character,out.hover-1):"Voice lines");
        }
        // The cursor picture hangs from another anchor, so it copies the screen position.
        const auto aim=stock::Widget(Aim),cursor=stock::Widget(PointerImage);
        if(aim&&cursor){
            Transform(Aim,retail::voice_wheel::PivotAs,out.x*4.48f,out.y*4.48f);
            Show(Pointer,true);Show(PointerImage,true);
            alignas(16) float screen[4]{};
            reinterpret_cast<void*(__fastcall*)(Ptr,float*)>(mem::game+retail::voice_wheel::ReadPivotSs)(aim+0x188,screen);
            reinterpret_cast<void(__fastcall*)(Ptr,const float*)>(mem::game+retail::voice_wheel::PivotSs)(cursor+0x188,screen);
        }
        bool visible{};
        return partner_hud::Visible(stock::Widget(Ring),visible)&&visible;
    }__except(EXCEPTION_EXECUTE_HANDLER){++faults;available=false;return false;}
}
inline void Hide(Page& page){
    if(page.shown){__try{Show(Root,false);}__except(EXCEPTION_EXECUTE_HANDLER){++faults;available=false;}}
    page={};
}
inline bool Down(int vk){return (GetAsyncKeyState(vk)&0x8000)!=0;}
inline unsigned Character(){
    unsigned id{};
    return mem::Player(0)&&mem::Read(mem::game+0x4162d0c,id)&&id<voice_lines::Characters?id:voice_lines::Characters;
}
inline void Tick(void* vm,Id now,bool held){
    static Control control;static Page page;static bool visible{};static Id last{};static POINT cursor{};
    if(!vm||!available)return;
    const auto scene=native_join::shared.local.scene;
    Input in;in.now=now;in.key=Down(key)&&!Down(VK_CONTROL)&&!Down(VK_MENU);
    if(!in.key&&!control.Open()){control.Step(in);if(page.shown)Hide(page);game_input::steeringUntil=0;return;}
    in.usable=!held&&!mem::Paused()&&native_join::native_address::GameWindow()&&
        (scene==native_join::Scene::Hub||scene==native_join::Scene::Encounter)&&!OtherWheel();
    in.cancel=Down(VK_ESCAPE);in.character=Character();in.visible=visible;
    const bool wasOpen=control.Open();
    const auto moved=game_input::Take(game_input::wheel);
    POINT at{};GetCursorPos(&at);
    // The game reads the mouse itself. The screen cursor is the fallback.
    in.dx=moved.moves?moved.x:wasOpen?at.x-cursor.x:0;in.dy=moved.moves?moved.y:wasOpen?at.y-cursor.y:0;cursor=at;
    const auto out=control.Step(in);
    if(out.open){
        if(!wasOpen)++opened;
        game_input::steeringUntil=now+100; // Keeps the camera still, and lets go by itself.
        visible=Draw(page,in.character,out);return;
    }
    game_input::steeringUntil=0;visible=false;Hide(page);
    if(!out.speak)return;
    const auto* line=voice_lines::Choose(in.character,out.speak-1,static_cast<unsigned>(now*2654435761u>>7),last);
    if(!line)return;
    const auto result=r15_audio::SpeakLine(mem::Player(0),*line,now);
    lastSlot=out.speak;lastResult=static_cast<unsigned>(result);
    if(result==ping_voice::Submission::Submitted){last=line->take;++spoken;}else ++refused;
}
inline std::string Status(){
    const auto result=lastResult.load();
    return "{\"available\":"+std::string(available?"true":"false")+",\"opened\":"+std::to_string(opened.load())+
        ",\"spoken\":"+std::to_string(spoken.load())+",\"refused\":"+std::to_string(refused.load())+
        ",\"faults\":"+std::to_string(faults.load())+",\"lastSlot\":"+std::to_string(lastSlot.load())+
        ",\"lastResult\":\""+std::string(lastSlot.load()?ping_voice::SubmissionNames[result]:"none")+"\"}";
}
}
