#pragma once
#include "address_entry.hpp"
#include "address_keyboard.hpp"
#include "address_editor.hpp"
#include "address_geometry_pins.hpp"
#include "native_memory.hpp"
#include "shared.hpp"
#include <intrin.h>

// All operations run on the existing game UI callback. The game owns the
// MessageBox, TextField, text storage, keyboard editing and child destruction.
// Only this field receives a filtered copy of native keyboard events. No OS
// window, global input mutation, replacement document or background UI thread.
namespace native_join::native_address {
inline constexpr const char* PageName="menu/message-box-yes-no";
// The 33pct resource is a real Menu2::TextField. The similarly named
// textfield-default is only a Menu2::Component and has no keyboard editor.
inline constexpr const char* FieldResource="menu/components/textfield-33pct";
inline constexpr const char* Intro="Enter an invite code, join code or IPv4 address.<br><br><br>Same network? Join with the host's local IP shown on INVITE.<br>";
inline constexpr const char* Invalid="That join code isn't valid. Check it for typos.<br><br><br><br>";
struct Weak {
    std::uintptr_t slot{};std::uint32_t generation{},pad{};
    std::uintptr_t Get()const {
        std::uintptr_t object{};std::uint32_t current{};
        return slot&&generation&&native::Read(slot+8,object)&&object&&native::Read(object+0x94,current)&&current==generation?object:0;
    }
    static Weak Capture(std::uintptr_t object) {
        Weak result;if(!object||!native::Read(object+0x80,result.slot)||!native::Read(object+0x94,result.generation))return {};
        return result.Get()==object?result:Weak{};
    }
};
static_assert(sizeof(Weak)==16);
inline std::uintptr_t Member(std::uintptr_t parent,std::size_t offset) {
    Weak reference;return native::Read(parent+offset,reference)?reference.Get():0;
}
inline bool IsTextField(std::uintptr_t widget) {
    if(!widget)return false;
    __try {
        return reinterpret_cast<std::uintptr_t(__fastcall*)(std::uintptr_t)>(native::game+pin::TextFieldCast.rva)(widget)==widget;
    }__except(NR_FREEZE_FILTER(81, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool SetText(std::uintptr_t textWidget,const char* text) {
    if(!textWidget||!text)return false;
    __try {
        const auto value=textWidget+0x4c0;
        const auto table=*reinterpret_cast<const std::uintptr_t*>(value);
        const auto function=*reinterpret_cast<const std::uintptr_t*>(table+0x20);
        if(function<native::game||function>=native::game+0x2a00000)return false;
        // Native text callers mark the widget dirty before changing TextValue,
        // including MessageBox::SetTitle and TextField::PostLoadInit.
        *reinterpret_cast<std::uint8_t*>(textWidget+0x32)=1;
        // Same raw-text setter/arguments used by TextField::PostLoadInit and
        // FocusedUpdate; the native value copies the text into its own storage.
        reinterpret_cast<void(__fastcall*)(std::uintptr_t,const char*,std::uintptr_t,bool)>(function)(value,text,0,false);
        return true;
    }__except(NR_FREEZE_FILTER(82, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
// The stock TextValue owns this pointer. Compare or copy it immediately
// inside the caller's native exception guard.
inline const char* WidgetTextSource(std::uintptr_t widget){
    const auto value=widget+0x4c0,table=*reinterpret_cast<const std::uintptr_t*>(value);
    const auto function=*reinterpret_cast<const std::uintptr_t*>(table+8);
    if(function<native::game||function>=native::game+0x2a00000)return nullptr;
    return reinterpret_cast<const char*(__fastcall*)(std::uintptr_t)>(function)(value);
}
inline bool ReadWidgetText(std::uintptr_t widget,std::array<char,65>& text) {
    if(!widget)return false;
    __try {
        const auto* source=WidgetTextSource(widget);
        if(!source)return false;
        for(std::size_t i=0;i<text.size();++i){
            const unsigned char ch=static_cast<unsigned char>(source[i]);
            if(!ch){text[i]=0;return true;}
            if(i==64||ch<32||ch>126)return false;
            text[i]=static_cast<char>(ch);
        }
    }__except(NR_FREEZE_FILTER(83, EXCEPTION_EXECUTE_HANDLER)){return false;}
    return false;
}
inline bool ReadText(std::uintptr_t field,std::array<char,65>& text){return ReadWidgetText(Member(field,0x880),text);}
inline bool MessageFor(std::uintptr_t page,const void* message) {
    if(!page||!message)return false;
    __try {
        std::uint64_t current{},expected{};
        reinterpret_cast<void*(__fastcall*)(std::uint64_t*,const void*)>(native::game+pin::MessageArg.rva)(&current,message);
        reinterpret_cast<void*(__fastcall*)(std::uintptr_t,std::uint64_t*)>(native::game+pin::PageIdentity.rva)(page,&expected);
        return current&&current==expected;
    }__except(NR_FREEZE_FILTER(84, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool ButtonLabels(std::uintptr_t box,const char* accept="JOIN",const char* cancel="CANCEL") {
    for(unsigned i=0;i<2;++i){
        const auto button=Member(box,0x980+i*sizeof(Weak));
        if(!button||!native::WidgetWithin(button,box))return false;
        const auto label=native::WidgetFind(button,"label0");
        if(!label||!native::WidgetWithin(label,button))return false;
        const auto* wanted=i?cancel:accept;std::array<char,65> current{};
        if(!ReadWidgetText(label,current))return false;
        if(std::strcmp(current.data(),wanted)&&!SetText(label,wanted))return false;
    }
    return true;
}
template<class Live>
inline bool CheckedRect(Live live,std::uintptr_t widget,const std::array<float,4>& offsets,unsigned mask,const float* anchors) {
    if(!live())return false;
    const auto transform=widget+0x188;
    reinterpret_cast<void(__fastcall*)(std::uintptr_t)>(native::game+pin::RectBegin.rva)(transform);
    if(anchors&&!live())return false;
    if(anchors)reinterpret_cast<void(__fastcall*)(std::uintptr_t,const float*)>(native::game+pin::RectAnchors.rva)(transform,anchors);
    if(!live())return false;
    reinterpret_cast<void(__fastcall*)(std::uintptr_t,const float*,unsigned)>(native::game+pin::RectOffsets.rva)(transform,offsets.data(),mask);
    if(!live())return false;
    reinterpret_cast<void(__fastcall*)(std::uintptr_t)>(native::game+pin::RectEnd.rva)(transform);
    return true;
}
inline void Rect(std::uintptr_t widget,const std::array<float,4>& offsets,unsigned mask,const float* anchors=nullptr) {
    CheckedRect([]{return true;},widget,offsets,mask,anchors);
}
inline std::uintptr_t CreateField(std::uintptr_t box,const char* initial,bool direct=false) {
    shared.addressCheck="native_body_lookup";
    const auto body=Member(box,0x950);
    if(!body||!native::WidgetWithin(body,box))return 0;
    for(const auto& binding:GeometryPins)if(!native::Match(binding))return 0;
    __try {
        const std::array<std::uintptr_t,3> overrides{};
        using Spawn=std::uintptr_t(__fastcall*)(std::uintptr_t,const char*,const char*,bool,
            std::uintptr_t,const void*,std::uintptr_t,std::uintptr_t);
        const auto field=reinterpret_cast<Spawn>(native::game+pin::SpawnWidget.rva)
            (body,FieldResource,"nativeJoinAddress",true,0,overrides.data(),0,0);
        shared.addressCheck="native_textfield_type";
        if(!IsTextField(field)||!native::WidgetWithin(field,body))return 0;
        const auto value=Member(field,0x880),label=native::WidgetFind(field,"label0");
        shared.addressCheck="native_textfield_children";
        if(!value||!label||!native::WidgetWithin(value,field)||!native::WidgetWithin(label,field))return 0;
        const auto group=native::WidgetFind(field,"value"),border=native::WidgetFind(field,"border");
        if(!group||!border||!native::WidgetWithin(group,field)||!native::WidgetWithin(border,group))return 0;
        reinterpret_cast<void(__fastcall*)(std::uintptr_t,int)>(native::game+pin::TextFieldLimit.rva)(field,address_editor::MaxLength);
        shared.addressCheck="native_textfield_text";
        if(!SetText(label,"")||!SetText(value,initial))return 0;
        // Keep the full editor row clickable. Only the decorative nine-slice is transparent.
        const std::array<float,4> anchors{0,0,1,1};
        Rect(field,{0,direct?address_editor::DirectFieldTop:80.f,0,0},3);
        Rect(group,{0,0,0,0},15,anchors.data());
        reinterpret_cast<void(__fastcall*)(std::uintptr_t,float)>(native::game+SetAlpha.rva)(border,0.0f);
        shared.addressCheck="native_textfield_ready";
        return field;
    }__except(NR_FREEZE_FILTER(85, EXCEPTION_EXECUTE_HANDLER)){return 0;}
}
struct Prompt {
    void* page{};Weak pageLife,field;
    address_entry::Attempt attempt;
    address_editor::Pointer pointer;
    address_editor::Shortcuts shortcuts;
    address_editor::OfferedKeys keys;
    address_editor::CaretVisibility caretVisibility;
    std::uint64_t created{},openedAt{};
    bool focused{},closing{};
    std::string pastedInvite;
    DWORD hostClipboardSequence{};
    bool hostChecking{true};
    std::optional<address_editor::CopyCodeField> copyCode;
    bool DisplayOnly() const { return copyCode&&copyCode->DisplayOnly(); }
};
inline Prompt prompt;
using Update=int(__fastcall*)(std::uintptr_t);
using Manager=std::uintptr_t(__fastcall*)(int,int);
inline Update originalFieldUpdate{},originalWidgetUpdate{};
inline Manager originalManager{};
struct PrivateManager {std::array<std::uint8_t,address_keyboard::ManagerOffset> prefix{};address_keyboard::State keyboard{};};
static_assert(offsetof(PrivateManager,keyboard)==address_keyboard::ManagerOffset);
inline thread_local PrivateManager privateManager;
inline thread_local bool editorScope{};
inline bool Active() {
    return prompt.page&&!prompt.closing&&prompt.attempt.outcome==address_entry::Outcome::Editing&&
        prompt.pageLife.Get()==reinterpret_cast<std::uintptr_t>(prompt.page)&&prompt.field.Get()!=0;
}
inline bool Keyboard(address_keyboard::State& state,bool& control,bool& shift) {
    __try {
        const auto manager=originalManager(1,0);if(!manager)return false;
        if(!native::Read(manager+address_keyboard::ManagerOffset,state)||!state[0])return false;
        const auto keyDown=reinterpret_cast<bool(__fastcall*)(const void*,int,bool)>(native::game+pin::KeyboardKeyDown.rva);
        control=keyDown(state.data(),0x95,true);shift=keyDown(state.data(),0x92,true);
        return true;
    }__except(NR_FREEZE_FILTER(86, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline std::uintptr_t __fastcall ManagerHook(int slot,int flags) {
    if(address_keyboard::UseSnapshot(editorScope,reinterpret_cast<std::uintptr_t>(_ReturnAddress()),
        native::game+pin::EditorKeyboardRead.rva,slot))return reinterpret_cast<std::uintptr_t>(&privateManager);
    return originalManager(slot,flags);
}
inline HWND GameWindow() {
    const auto window=GetForegroundWindow();DWORD owner{};
    return window&&GetWindowThreadProcessId(window,&owner)&&owner==GetCurrentProcessId()?window:nullptr;
}
struct Clipboard {
    HWND window{};
    std::optional<DWORD> unchangedSince{};
    bool Read(std::wstring& text)const{
        if(!window||GameWindow()!=window||IsIconic(window)||!OpenClipboard(window))return false;
        struct Close {~Close(){CloseClipboard();}} close;
        const auto handle=GetClipboardData(CF_UNICODETEXT);
        if(!handle)return false;
        const auto count=(std::min)(GlobalSize(handle)/sizeof(wchar_t),std::size_t{65});
        if(!count)return false;
        const auto* data=static_cast<const wchar_t*>(GlobalLock(handle));if(!data)return false;
        struct Unlock {HGLOBAL handle;~Unlock(){GlobalUnlock(handle);}} unlock{handle};
        const auto* end=std::find(data,data+count,L'\0');
        if(end==data+count)return false;
        text.assign(data,end);return true;
    }
    bool Copy(std::string_view text)const{
        if(!window||GameWindow()!=window||text.empty()||text.size()>address_editor::MaxLength)return false;
        const auto handle=GlobalAlloc(GMEM_MOVEABLE,(text.size()+1)*sizeof(wchar_t));
        if(!handle)return false;
        auto* data=static_cast<wchar_t*>(GlobalLock(handle));
        if(!data){GlobalFree(handle);return false;}
        std::copy(text.begin(),text.end(),data);data[text.size()]=0;GlobalUnlock(handle);
        if(!OpenClipboard(window)){GlobalFree(handle);return false;}
        // Check while open so a user copy cannot race the check and EmptyClipboard.
        // An unavailable sequence number never authorizes an automatic write.
        const bool allowed=!unchangedSince||(*unchangedSince&&GetClipboardSequenceNumber()==*unchangedSince);
        const bool written=allowed&&EmptyClipboard()&&SetClipboardData(CF_UNICODETEXT,handle)!=nullptr;
        CloseClipboard();if(!written)GlobalFree(handle);
        return written;
    }
};
struct NativeField {
    std::uintptr_t field{};
    bool Snapshot(std::string& value,address_editor::Cursor& cursor)const{
        std::array<char,65> text{};
        if(!ReadText(field,text)||!native::Read(field+0x8a0,cursor))return false;
        value=text.data();
        if(value.size()>address_editor::MaxLength)return false;
        const auto length=static_cast<int>(value.size());
        // Stock focus initially uses INT_MAX for all three end positions
        // until its first text layout resolves.
        if(cursor==address_editor::Cursor{INT_MAX,INT_MAX,INT_MAX})cursor=address_editor::Cursor::To(length,length);
        return cursor.Valid(length);
    }
    bool Select(address_editor::Cursor cursor)const{
        if(!native::Write(field+0x8a0,cursor))return false;
        __try {
            reinterpret_cast<void(__fastcall*)(std::uintptr_t,std::uintptr_t,bool)>(native::game+RefreshCaret.rva)(field,0,true);
            return true;
        }__except(NR_FREEZE_FILTER(85, EXCEPTION_EXECUTE_HANDLER)){return false;}
    }
    bool Replace(const std::string& text,address_editor::Cursor cursor)const{
        return SetText(Member(field,0x880),text.c_str())&&Select(cursor);
    }
};
inline bool ReadScreenBounds(std::uintptr_t widget,address_editor::Bounds& out){
    if(!widget)return false;
    __try {
        alignas(32) std::array<float,16> corners{};
        reinterpret_cast<void(__fastcall*)(std::uintptr_t,float*)>(native::game+ScreenQuad.rva)(widget+0x188,corners.data());
        out={corners[0],corners[1],corners[0],corners[1]};
        for(unsigned i=0;i<4;++i){
            const float x=corners[4*i],y=corners[4*i+1];
            if(!std::isfinite(x)||!std::isfinite(y))return false;
            out.left=(std::min)(out.left,x);out.right=(std::max)(out.right,x);
            out.top=(std::min)(out.top,y);out.bottom=(std::max)(out.bottom,y);
        }
        return true;
    }__except(NR_FREEZE_FILTER(85, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
// Layout diagnostics also need finite, zero-area rectangles. Existing input
// and hit-test callers still require positive dimensions.
inline bool ScreenBounds(std::uintptr_t widget,address_editor::Bounds& out){
    return ReadScreenBounds(widget,out)&&out.left<out.right&&out.top<out.bottom;
}
inline int CaretAt(std::uintptr_t field,float x,int length) {
    const auto value=Member(field,0x880);
    address_editor::Bounds bounds{};
    alignas(16) std::array<std::uintptr_t,2> run{};
    if(!value||!ScreenBounds(value,bounds)||!native::Read(value+0x600,run))return -1;
    __try {
        const auto lookup=reinterpret_cast<std::uintptr_t(__fastcall*)(std::uintptr_t,const void*)>(native::game+GlyphLayout.rva);
        const auto layout=lookup(native::game+0x82781e0,run.data());
        int count{};std::array<address_editor::Glyph,address_editor::MaxLength+1> glyphs{};
        if(!layout||!native::Read(layout+8,count)||count!=length+1||count<1||count>static_cast<int>(glyphs.size())||
           !native::ReadBytes(layout+0xc,glyphs.data(),count*sizeof(glyphs[0])))return -1;
        // TextField::Refresh positions its insertionPoint from this same text
        // quad origin and the shaped glyph's (x,y) at layout+0xc+index*8.
        return address_editor::Nearest(x-bounds.left,glyphs.data(),count);
    }__except(NR_FREEZE_FILTER(85, EXCEPTION_EXECUTE_HANDLER)){return -1;}
}
struct NativeScreen {
    HWND window;NativeField input;
    bool Position(address_editor::Point& point)const{
        POINT mouse{};RECT client{};
        return window&&GetCursorPos(&mouse)&&ScreenToClient(window,&mouse)&&GetClientRect(window,&client)&&
            address_editor::CanvasPoint(mouse.x,mouse.y,client.right-client.left,client.bottom-client.top,point);
    }
    bool Hit(address_editor::Point point)const{
        address_editor::Bounds bounds{};
        return ScreenBounds(input.field,bounds)&&bounds.Contains(point);
    }
    int FocusAt(address_editor::Point point)const{
        const bool hadFocus=native::FocusedWidget()==input.field;
        if(!hadFocus&&(!native::TakeFocus(input.field)||native::FocusedWidget()!=input.field))return -1;
        prompt.focused=true;
        if(!hadFocus)++shared.addressFocusReturns;
        std::string text;address_editor::Cursor cursor{};
        if(!input.Snapshot(text,cursor))return -1;
        const int at=CaretAt(input.field,point.x,static_cast<int>(text.size()));
        if(at<0)return cursor.caret;
        const int anchor=hadFocus&&(GetAsyncKeyState(VK_SHIFT)&0x8000)?cursor.Anchor():at;
        input.Select(address_editor::Cursor::To(anchor,at));
        return anchor;
    }
    void DragTo(address_editor::Point point,int anchor)const{
        if(native::FocusedWidget()!=input.field)return;
        std::string text;address_editor::Cursor cursor{};
        if(!input.Snapshot(text,cursor)||anchor>static_cast<int>(text.size()))return;
        const int at=CaretAt(input.field,point.x,static_cast<int>(text.size()));
        if(at>=0&&cursor!=address_editor::Cursor::To(anchor,at))input.Select(address_editor::Cursor::To(anchor,at));
    }
};
inline bool PointerInput(std::uintptr_t field) {
    if(prompt.DisplayOnly())return false;
    const auto window=GameWindow();
    const auto button=window?GetAsyncKeyState(VK_LBUTTON):0;
    const bool held=(button&0x8000)!=0;
    if(!window||!native::WidgetWithin(native::FocusedWidget(),reinterpret_cast<std::uintptr_t>(prompt.page))){
        prompt.pointer.Open(held);return false;
    }
    NativeScreen screen{window,{field}};
    return prompt.pointer.Poll(shared.frames.load(),held,screen,(button&1)!=0);
}
inline bool IndependentButton() {
    return ((GetAsyncKeyState(VK_ESCAPE)|GetAsyncKeyState(VK_RETURN)|GetAsyncKeyState(VK_SPACE)|GetAsyncKeyState(VK_RBUTTON))&0x8000)!=0;
}
inline void UpdateCaretVisibility(std::uintptr_t field){
    const bool editing=!prompt.DisplayOnly()&&GameWindow()&&native::FocusedWidget()==field;
    prompt.caretVisibility.Update(Member(field,0x890),editing,[](std::uintptr_t caret,bool show){
        reinterpret_cast<void(__fastcall*)(std::uintptr_t,bool)>(native::game+pin::WidgetVisible.rva)(caret,show);
    });
}
inline int __fastcall FieldUpdateHook(std::uintptr_t field) {
    if(editorScope||!Active()||field!=prompt.field.Get())return originalFieldUpdate(field);
    if(prompt.DisplayOnly()){
        // If native navigation lands on the displayed code, return its focused update to OK.
        const auto box=prompt.pageLife.Get(),ok=Member(box,0x980);
        if(native::FocusedWidget()==field&&native::WidgetWithin(ok,box))native::TakeFocus(ok);
        return 1;
    }
    const bool click=PointerInput(field);
    bool control{},shift{};
    auto& state=privateManager.keyboard;
    if(!Keyboard(state,control,shift)){++shared.addressInputFailures;state={};}
    const auto edges=address_keyboard::Read(state,8);
    NativeField input{field};Clipboard clipboard{GameWindow()};
    // Copy dialogs share the native editor's selection machinery. Only selection and copy are editable here.
    auto allowed=edges;
    if(prompt.copyCode){
        allowed={};
        for(const unsigned key:{static_cast<unsigned>('a'),static_cast<unsigned>('c')})
            if(address_keyboard::Has(edges,key))address_keyboard::Set(allowed,key);
    }
    const bool chord=prompt.shortcuts.Dispatch(shared.frames.load(),allowed,control,clipboard.window&&native::FocusedWidget()==field,input,clipboard,prompt.copyCode?nullptr:&prompt.pastedInvite);
    const bool edit=address_keyboard::EditingKey(edges,control,shift);
    if(click&&!edit&&!IndependentButton())return 1;
    address_keyboard::Filter(state,control,shift,chord);
    if(prompt.copyCode){
        for(const auto offset:{8u,0x28u}){
            auto keys=address_keyboard::Read(state,offset);
            address_keyboard::Keys keep{};
            for(unsigned key=0;key<256;++key)
                if(address_keyboard::Has(keys,key)&&((key=='a'&&control)||(key>=0xaf&&key<=0xb2)))
                    address_keyboard::Set(keep,key);
            address_keyboard::Write(state,offset,keep);
        }
    }
    prompt.keys.Once(shared.frames.load(),state);
    ++shared.addressInputFrames;
    // The real native editor still owns caret, selection, backspace and text.
    // Restore the TLS scope even if native dispatch unwinds with an exception.
    __try {editorScope=true;return originalFieldUpdate(field);}
    __finally {editorScope=false;}
}
inline int __fastcall WidgetUpdateHook(std::uintptr_t widget) {
    if(editorScope||!Active()||prompt.DisplayOnly())return originalWidgetUpdate(widget);
    const auto field=prompt.field.Get();
    if(widget==field||native::FocusedWidget()!=widget||!native::WidgetWithin(widget,reinterpret_cast<std::uintptr_t>(prompt.page)))
        return originalWidgetUpdate(widget);
    if(PointerInput(field)&&!IndependentButton()){
        if(native::FocusedWidget()==field)FieldUpdateHook(field);
        return 1;
    }
    address_keyboard::State keyboard{};bool control{},shift{};std::uint8_t repeat{};
    const bool inside=native::WidgetWithin(widget,field);
    const bool keys=Keyboard(keyboard,control,shift);
    // A shortcut over a modal button belongs to that button. Do not reclaim
    // focus and read the clipboard as a side effect of its Ctrl+C / Ctrl+V.
    if(keys&&address_editor::ClipboardChord(address_keyboard::Read(keyboard,8),control))return originalWidgetUpdate(widget);
    const bool edit=keys&&native::Read(native::game+0x3840b70,repeat)&&
        address_keyboard::EditingKey(address_keyboard::Read(keyboard,repeat?0x28:8),control,shift);
    if(address_keyboard::Reclaim(true,true,false,inside,edit)&&native::TakeFocus(field)&&native::FocusedWidget()==field){
        prompt.focused=true;++shared.addressFocusReturns;
        FieldUpdateHook(field);
        // Consume this focused update: the outer Button/Component must not
        // also handle the same keystroke. This preserves the first typed digit.
        return 1;
    }
    return originalWidgetUpdate(widget);
}
}
