#pragma once
#include "address_entry.hpp"
#include "address_keyboard.hpp"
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
inline constexpr const char* Intro="Enter your friend's LAN/VPN IP address.<br><br><br><br>";
inline constexpr const char* Invalid="Enter a valid LAN/VPN IP address, such as 192.168.1.2.<br><br><br><br>";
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
inline bool ReadWidgetText(std::uintptr_t widget,std::array<char,65>& text) {
    if(!widget)return false;
    __try {
        const auto value=widget+0x4c0,table=*reinterpret_cast<const std::uintptr_t*>(value);
        const auto function=*reinterpret_cast<const std::uintptr_t*>(table+8);
        if(function<native::game||function>=native::game+0x2a00000)return false;
        const auto* source=reinterpret_cast<const char*(__fastcall*)(std::uintptr_t)>(function)(value);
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
inline bool ButtonLabels(std::uintptr_t box) {
    for(unsigned i=0;i<2;++i){
        const auto button=Member(box,0x980+i*sizeof(Weak));
        if(!button||!native::WidgetWithin(button,box))return false;
        const auto label=native::WidgetFind(button,"label0");
        if(!label||!native::WidgetWithin(label,button))return false;
        const auto* wanted=i?"CANCEL":"JOIN";std::array<char,65> current{};
        if(!ReadWidgetText(label,current))return false;
        if(std::strcmp(current.data(),wanted)&&!SetText(label,wanted))return false;
    }
    return true;
}
inline void Rect(std::uintptr_t widget,const std::array<float,4>& offsets,unsigned mask,const float* anchors=nullptr) {
    const auto transform=widget+0x188;
    reinterpret_cast<void(__fastcall*)(std::uintptr_t)>(native::game+pin::RectBegin.rva)(transform);
    if(anchors)reinterpret_cast<void(__fastcall*)(std::uintptr_t,const float*)>(native::game+pin::RectAnchors.rva)(transform,anchors);
    reinterpret_cast<void(__fastcall*)(std::uintptr_t,const float*,unsigned)>(native::game+pin::RectOffsets.rva)(transform,offsets.data(),mask);
    reinterpret_cast<void(__fastcall*)(std::uintptr_t)>(native::game+pin::RectEnd.rva)(transform);
}
inline std::uintptr_t CreateField(std::uintptr_t box,const char* initial) {
    shared.addressCheck="native_body_lookup";
    const auto body=Member(box,0x950);
    if(!body||!native::WidgetWithin(body,box))return 0;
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
        reinterpret_cast<void(__fastcall*)(std::uintptr_t,int)>(native::game+pin::TextFieldLimit.rva)(field,15);
        shared.addressCheck="native_textfield_text";
        if(!SetText(label,"")||!SetText(value,initial))return 0;
        // A full-width native text entry above the modal's own divider. Hide
        // the debug editor's animated yellow label and oversized border caps.
        const std::array<float,4> anchors{0,0,1,1};
        Rect(field,{0,80,0,0},3);
        Rect(group,{0,0,0,0},15,anchors.data());
        reinterpret_cast<void(__fastcall*)(std::uintptr_t,bool)>(native::game+pin::WidgetVisible.rva)(border,false);
        shared.addressCheck="native_textfield_ready";
        return field;
    }__except(NR_FREEZE_FILTER(85, EXCEPTION_EXECUTE_HANDLER)){return 0;}
}
struct Prompt {
    void* page{};Weak pageLife,field;
    address_entry::Attempt attempt;
    std::uint64_t created{},openedAt{};
    bool focused{},closing{};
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
inline bool Keyboard(address_keyboard::State& state,bool& selectAll) {
    __try {
        const auto manager=originalManager(1,0);if(!manager)return false;
        if(!native::Read(manager+address_keyboard::ManagerOffset,state)||!state[0])return false;
        selectAll=reinterpret_cast<bool(__fastcall*)(const void*,int,bool)>(native::game+pin::KeyboardKeyDown.rva)(state.data(),0x95,true);
        return true;
    }__except(NR_FREEZE_FILTER(86, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline std::uintptr_t __fastcall ManagerHook(int slot,int flags) {
    if(address_keyboard::UseSnapshot(editorScope,reinterpret_cast<std::uintptr_t>(_ReturnAddress()),
        native::game+pin::EditorKeyboardRead.rva,slot))return reinterpret_cast<std::uintptr_t>(&privateManager);
    return originalManager(slot,flags);
}
inline int __fastcall FieldUpdateHook(std::uintptr_t field) {
    if(editorScope||!Active()||field!=prompt.field.Get())return originalFieldUpdate(field);
    bool selectAll{};
    if(!Keyboard(privateManager.keyboard,selectAll)){++shared.addressInputFailures;return 1;}
    address_keyboard::Filter(privateManager.keyboard,selectAll);
    ++shared.addressInputFrames;
    // The real native editor still owns caret, selection, backspace and text.
    // Restore the TLS scope even if native dispatch unwinds with an exception.
    __try {editorScope=true;return originalFieldUpdate(field);}
    __finally {editorScope=false;}
}
inline int __fastcall WidgetUpdateHook(std::uintptr_t widget) {
    if(editorScope||!Active())return originalWidgetUpdate(widget);
    const auto field=prompt.field.Get();
    if(widget==field||native::FocusedWidget()!=widget||!native::WidgetWithin(widget,reinterpret_cast<std::uintptr_t>(prompt.page)))
        return originalWidgetUpdate(widget);
    address_keyboard::State keyboard{};bool selectAll{};std::uint8_t repeat{};
    const bool inside=native::WidgetWithin(widget,field);
    const bool edit=Keyboard(keyboard,selectAll)&&native::Read(native::game+0x3840b70,repeat)&&
        address_keyboard::EditingKey(address_keyboard::Read(keyboard,repeat?0x28:8),selectAll);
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
