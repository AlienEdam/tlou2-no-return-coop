#pragma once
#include "../src/lib/join-run/address_editor.hpp"
#include "../src/lib/join-run/address_entry.hpp"
#include <windows.h>
#include <iostream>
#include <stdexcept>

namespace r258_join_editor_tests {
namespace editor=native_join::address_editor;
namespace keys=native_join::address_keyboard;
inline void Require(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
inline keys::Keys Keys(std::initializer_list<unsigned> values){
    keys::Keys result{};for(auto k:values)keys::Set(result,k);return result;
}
// Message-only Windows EDIT exercises real keyboard text, selection and caret
// readback. Every clipboard operation is routed to the private string below.
struct Field {
    HWND window{};int active{};
    Field(){
        window=CreateWindowExW(0,L"EDIT",L"",ES_AUTOHSCROLL,0,0,300,32,HWND_MESSAGE,nullptr,GetModuleHandleW(nullptr),nullptr);
        Require(window!=nullptr,"message-only Windows EDIT");
        SendMessageW(window,EM_SETLIMITTEXT,editor::MaxLength,0);
    }
    ~Field(){DestroyWindow(window);}
    std::string Text()const{
        wchar_t text[65]{};
        const int length=GetWindowTextW(window,text,65);
        std::string value;
        for(int i=0;i<length;++i)value.push_back(static_cast<char>(text[i]));
        return value;
    }
    void Type(wchar_t ch){
        SendMessageW(window,WM_CHAR,static_cast<WPARAM>(ch),1);
        DWORD first{},last{};SendMessageW(window,EM_GETSEL,reinterpret_cast<WPARAM>(&first),reinterpret_cast<LPARAM>(&last));
        active=static_cast<int>(last);
    }
    bool Snapshot(std::string& text,editor::Cursor& cursor)const{
        text=Text();DWORD first{},last{};
        SendMessageW(window,EM_GETSEL,reinterpret_cast<WPARAM>(&first),reinterpret_cast<LPARAM>(&last));
        cursor={active,static_cast<int>(first),static_cast<int>(last)};return true;
    }
    bool Select(editor::Cursor c){
        SendMessageW(window,EM_SETSEL,static_cast<WPARAM>(c.Anchor()),static_cast<LPARAM>(c.caret));active=c.caret;return true;
    }
    bool Replace(const std::string& text,editor::Cursor cursor){
        const std::wstring wide(text.begin(),text.end());
        return SetWindowTextW(window,wide.c_str())&&Select(cursor);
    }
    editor::Cursor Cursor()const{std::string value;editor::Cursor c;Snapshot(value,c);return c;}
};
struct Clipboard {
    std::wstring value;unsigned reads{},writes{};bool readable=true,writable=true;
    bool Read(std::wstring& out){++reads;if(!readable)return false;out=value;return true;}
    bool Copy(const std::string& text){++writes;if(!writable)return false;value.assign(text.begin(),text.end());return true;}
};
struct Screen {
    Field& field;
    editor::Bounds box{100,200,480,270};
    std::array<editor::Glyph,8> glyphs{{{0,0},{14,0},{29,0},{36,0},{53,0},{60,0},{72,0},{89,0}}};
    editor::Point pointer{};bool focused{},available=true,shift{};
    unsigned focusCalls{};
    bool Position(editor::Point& point)const{if(!available)return false;point=pointer;return true;}
    bool Hit(editor::Point point)const{return box.Contains(point);}
    int At(editor::Point point)const{return editor::Nearest(point.x-box.left,glyphs.data(),static_cast<int>(glyphs.size()));}
    int FocusAt(editor::Point point){
        const int at=At(point),anchor=focused&&shift?field.Cursor().Anchor():at;
        ++focusCalls;focused=true;field.Select(editor::Cursor::To(anchor,at));return anchor;
    }
    void DragTo(editor::Point point,int anchor){if(focused)field.Select(editor::Cursor::To(anchor,At(point)));}
};
inline void PointerAndAppearance() {
    Field field;field.Replace("10.22.5",{});Screen screen{field};editor::Pointer pointer;
    screen.pointer={115,240};pointer.Open(true);
    Require(!pointer.Poll(1,true,screen)&&!pointer.Poll(2,false,screen),"opening mouse press stays with JOIN RUN");
    Require(pointer.Poll(3,true,screen)&&pointer.Poll(3,true,screen)&&screen.focusCalls==1&&
        field.Cursor()==editor::Cursor::To(1,1),"field click takes focus once and consumes repeated native dispatch");
    screen.pointer={159,240};
    Require(pointer.Poll(4,false,screen)&&field.Cursor()==editor::Cursor::To(1,5)&&
        pointer.Poll(4,false,screen)&&!pointer.Poll(5,false,screen),"fast mouse drag uses the final release coordinate once");
    screen.pointer={184,240};screen.shift=true;
    Require(pointer.Poll(6,true,screen)&&field.Cursor()==editor::Cursor::To(1,7),"shift click extends from the opposite selection edge");
    screen.pointer={80,240};pointer.Poll(7,true,screen);pointer.Poll(8,false,screen);
    Require(field.Cursor()==editor::Cursor::To(1,0),"drag outside the field selects through the first position");
    screen.shift=false;screen.pointer={451,295};screen.focused=false;
    Require(!pointer.Poll(9,true,screen)&&!screen.focused&&!pointer.Poll(10,false,screen),"clicks on JOIN and CANCEL reach the modal");
    screen.pointer={136,240};
    Require(pointer.Poll(11,false,screen,true)&&field.Cursor()==editor::Cursor::To(3,3),"a complete fast click between samples focuses the glyph");
    screen.available=false;
    Require(!pointer.Poll(12,true,screen)&&!pointer.Poll(13,false,screen),"an unavailable window cannot claim a click");
    editor::Point point{};
    auto close=[](float x,float y){return std::fabs(x-y)<0.02f;};
    Require(editor::CanvasPoint(960,540,1920,1080,point)&&close(point.x,1920)&&close(point.y,1080),"16:9 client hit testing");
    Require(editor::CanvasPoint(560,350,3440,1440,point)&&close(point.x,840)&&close(point.y,525),"3440x1440 cursor matches the measured ultrawide GUI2 row");
    Require(editor::CanvasPoint(120,430,2560,1600,point)&&close(point.x,180)&&close(point.y,525),"16:10 vertical letterbox conversion");
    Require(editor::CanvasPoint(60,240,1280,960,point)&&close(point.x,180)&&close(point.y,360)&&
        !editor::CanvasPoint(10,10,0,0,point),"4:3 and minimized client geometry");
    // The stock insertionPoint owns the repeated pulse. The focus handoff
    // and authored animation are exercised by the r260 caret regressions.
}
inline void HostSelection(){
    Field field;
    for(bool partial:{false,true}){
        Clipboard clipboard;
        editor::Shortcuts keys;
        bool pending=true;
        keys.pendingCopy=&pending;
        field.Replace("ABCD",editor::Cursor::To(4,partial?1:0));
        clipboard.writable=false;
        Require(keys.Dispatch(1,Keys({'c'}),true,true,field,clipboard)&&pending,"failed copy stays pending");
        clipboard.writable=true;
        Require(keys.Dispatch(2,Keys({'c'}),true,true,field,clipboard)&&!pending&&
                clipboard.value==(partial?L"BCD":L"ABCD"),"successful HOST selection remembered");
        clipboard.writable=false;
        keys.Dispatch(3,Keys({'c'}),true,true,field,clipboard);
        Require(!pending,"failed second shortcut must not rearm an automatic write");
        keys={};
        Require(!keys.pendingCopy,"fresh prompt has its own copy state");
    }
    std::puts("PASS r741 full and partial HOST shortcuts record only successful copies for this dialog");
}
inline void EditingAndClipboard(){
    Field field;Clipboard clipboard;editor::Shortcuts shortcuts;
    field.Type(L'1');field.Type(L'0');field.Type(L'.');field.Type(L'3');
    Require(field.Text()=="10.3"&&field.Cursor()==editor::Cursor::To(4,4),"manual text and caret accumulate in Windows EDIT");
    const auto dispatch=[&](unsigned frame,keys::Keys k,bool control=true,bool focused=true){
        return shortcuts.Dispatch(frame,k,control,focused,field,clipboard);
    };
    Require(!dispatch(1,Keys({'c'}),true,false)&&!dispatch(1,Keys({'v'}),true,false)&&!dispatch(1,Keys({'v'}),false)&&
        clipboard.reads==0&&clipboard.writes==0,"no clipboard access from another button, another window or a bare letter");
    dispatch(2,Keys({'c'}));Require(clipboard.value==L"10.3"&&clipboard.writes==1,"copy the focused address");
    field.Select(editor::Cursor::To(4,2));dispatch(3,Keys({'c'}));dispatch(3,Keys({'c'}));
    Require(clipboard.value==L".3"&&clipboard.writes==2,"copy only the reverse-selected portion once");
    clipboard.value=L".23.4:2222";dispatch(3,Keys({'c','v'}));dispatch(3,Keys({'v'}));
    Require(clipboard.reads==1&&clipboard.writes==2&&field.Text()=="10.23.4:2222"&&field.Cursor().caret==12,
        "copy and paste from successive callbacks in one frame are each delivered once");
    clipboard.value=L" \t100.77.10.1:65533\r\n";dispatch(4,Keys({'a','v'}));
    Require(field.Text()=="100.77.10.1:65533"&&field.Cursor().caret==17,"Ctrl+A and paste in one input tick replace and trim the address");
    field.Select(editor::Cursor::To(0,0));clipboard.value=L"1.";dispatch(5,Keys({'v'}));
    Require(field.Text()=="1.100.77.10.1:65533"&&field.Cursor().caret==2,"paste inserts at the caret");
    field.Select(editor::Cursor::To(2,0));field.Type(L'9');
    Require(field.Text()=="9100.77.10.1:65533"&&field.Cursor().caret==1,"typing replaces a reversed selection");
    const auto before=field.Text();const auto caret=field.Cursor();unsigned shortcutsFrame=5;
    for(const auto* bad:{L"1.2.3.4\n5",L"https://invalid/",L"١٢٣",L"1111111111111111111111111111111111111111111111111111",L"  "}){
        clipboard.value=bad;dispatch(++shortcutsFrame,Keys({'v'}));
        Require(field.Text()==before&&field.Cursor()==caret,"unsupported clipboard leaves text and selection untouched");
    }
    clipboard.readable=false;dispatch(30,Keys({'v'}));
    Require(field.Text()==before&&field.Cursor()==caret,"busy clipboard leaves the field editable");
    clipboard.readable=true;clipboard.value=L"192.168.100.222:65533";dispatch(31,Keys({'a','v'}));
    field.Type(L'7');
    Require(field.Text()=="192.168.100.222:655337","editor fits a full address and remains editable until submit");
    clipboard.value=std::wstring(editor::MaxLength,L'A');dispatch(32,Keys({'a','v'}));
    clipboard.value=L"8";dispatch(33,Keys({'v'}));Require(field.Text().size()==editor::MaxLength,"paste cannot exceed the length limit");
    clipboard.value=L"999.4.4.4";dispatch(34,Keys({'a','v'}));native_join::address_entry::Attempt attempt;
    attempt.ticket=5;attempt.port=34100;
    Require(!attempt.Accept(5,clipboard.value)&&attempt.outcome==native_join::address_entry::Outcome::Editing,"invalid IPv4 remains editable at submit");
    // Mouse, keyboard and controller OK messages use the same submit callback.
    for(const auto* invalid:{L"",L"   ",L"not a join code"}){
        Require(!attempt.Submit(5,invalid,40)&&!attempt.Submit(5,invalid,40)&&!attempt.TakeInvalid(5,40),"invalid and repeated presses leave widgets alone in the callback frame");
        Require(attempt.TakeInvalid(5,41)&&!attempt.TakeInvalid(5,42),"one deferred validation message and focus request per burst");
    }
    Require(!attempt.Submit(5,L"",43)&&!attempt.TakeInvalid(6,44),"stale ticket cannot restore focus");
    Require(!attempt.Submit(5,L"",45)&&attempt.Submit(5,L"192.168.1.7:34100",45)&&!attempt.TakeInvalid(5,46),"valid submit clears a pending invalid message");
    std::puts("PASS r357 invalid JOIN presses defer feedback and preserve the valid next submission");
    const auto counts=clipboard.reads;dispatch(34,{});Require(clipboard.reads==counts,"holding the shortcut has no repeat paste");
    auto raw=Keys({0x80,0x89,0x8e,';',0x9c,0xb3,'c','v'});
    auto filtered=keys::FilterKeys(raw,false,true);
    Require(keys::Has(filtered,'0')&&keys::Has(filtered,'9')&&keys::Has(filtered,'.')&&keys::Has(filtered,':')&&
        keys::Has(filtered,'c')&&keys::Has(filtered,'v')&&!keys::Has(keys::FilterKeys(raw,false,false),';')&&
        keys::Has(filtered,0x9c)&&keys::Has(filtered,0xb3)&&!keys::EditingKey(Keys({0x9c,0xb3}),false),
        "keypad digits, decimal, shifted colon, Escape and menu navigation");
    keys::State input{};editor::OfferedKeys offered;
    keys::Write(input,8,Keys({'1','2'}));offered.Once(100,input);
    keys::Write(input,8,Keys({'1','2','3'}));offered.Once(100,input);
    Require(keys::Read(input,8)==Keys({'3'}),"repeated field dispatch preserves each new editing key once");
    keys::Write(input,0x28,Keys({'1'}));offered.Once(101,input);Require(keys::Has(keys::Read(input,0x28),'1'),"native key repeat on the next frame");
    Require(keys::UseSnapshot(true,123,123,1)&&!keys::UseSnapshot(false,123,123,1)&&!keys::UseSnapshot(true,124,123,1),
        "other native editors and nearby menus retain their own keyboard");
}
inline void InvitePaste(){
    Field field;Clipboard clipboard;editor::Shortcuts shortcuts;std::string submitted;
    const native_join::direct::Code offer{false,{0x08080801,45555},{}};
    const auto invite=offer.Text();clipboard.value.assign(invite.begin(),invite.end());
    field.Type(L'1');
    shortcuts.Dispatch(1,Keys({'v'}),true,true,field,clipboard,&submitted);
    Require(submitted==invite&&field.Text()==invite,"a complete pasted DH1 replaces a saved address and queues auto-submit");
    submitted.clear();clipboard.readable=false;
    shortcuts.Dispatch(2,Keys({'v'}),true,true,field,clipboard,&submitted);
    Require(submitted.empty(),"failed clipboard read cannot auto-submit the previous invitation");
    clipboard.readable=true;auto reply=offer;reply.reply=true;const auto replyText=reply.Text();
    clipboard.value.assign(replyText.begin(),replyText.end());
    shortcuts.Dispatch(3,Keys({'a','v'}),true,true,field,clipboard,&submitted);
    Require(submitted.empty()&&field.Text()==replyText,"DR1 keeps explicit host submission");
    clipboard.value=L"192.168.1.5";
    shortcuts.Dispatch(4,Keys({'a','v'}),true,true,field,clipboard,&submitted);
    Require(submitted.empty()&&field.Text()=="192.168.1.5","typed-address clipboard behavior retained");
    clipboard.value=L"k7qmx-3xpa9";
    shortcuts.Dispatch(5,Keys({'v'}),true,true,field,clipboard,&submitted);
    Require(submitted=="k7qmx-3xpa9"&&field.Text()==submitted,"short lobby code paste replaces prefill and starts lookup");
    submitted.clear();clipboard.value=L"1234567890";
    shortcuts.Dispatch(6,Keys({'a','v'}),true,true,field,clipboard,&submitted);
    Require(submitted.empty()&&field.Text()=="1234567890"&&!native_join::lobby::Typed(field.Text()),
            "numeric paste only edits the field");
    native_join::address_entry::Attempt deliberate;deliberate.ticket=21;deliberate.port=28775;
    Require(deliberate.Submit(21,clipboard.value,6)&&deliberate.lobbyCode.has_value(),
            "explicit submission still accepts an unformatted code");
    std::puts("PASS numeric and unformatted pastes require explicit confirmation");
    std::puts("PASS complete DH1 paste starts joining and other clipboard actions stay editable");
}
inline void DirectLayout(){
    for(const auto* instruction:{"Send the invite and enter the hideout.","Send this reply code to the host."}){
        std::string text=instruction;
        for(unsigned lines=1;lines<=32;++lines){
            const auto body=editor::DirectBody(text);
            Require(editor::DirectFieldTop==0.f&&body.starts_with("<br><br>"),"direct field needs a reserved top row");
            Require(body.substr(8,text.size())==text,"direct body changed or lost a line");
            Require(body.size()==8+text.size()+(lines<6?(6-lines)*4:0),"direct discovery and refresh height");
            text="Peer path waiting for guest.<br>"+text;
        }
    }
    std::puts("PASS r521 direct invite and guest reply reserve the code row before all status lines");
}
inline void Run(){
    DirectLayout();
    InvitePaste();
    PointerAndAppearance();
    std::cout<<"PASS r258 Join Run field focuses by click, selects by glyph and blinks across display sizes\n";
    EditingAndClipboard();
    HostSelection();
    std::cout<<"PASS r258 focused address typing, copy and paste preserve selection and modal navigation\n";
}
}
