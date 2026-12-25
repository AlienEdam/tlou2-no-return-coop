#pragma once
#include "address_keyboard.hpp"
#include "session_code.hpp"
#include "lobby.hpp"
#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>

namespace native_join::address_editor {
inline constexpr int MaxLength=51; // Versioned direct invite or reply, including its capability/tag.
// The direct code is a child of the body. Reserve its first row and a
// spacer before any text, including the first frame and every refresh.
inline constexpr float DirectFieldTop=0.f;
inline std::string DirectBody(std::string_view text){
    std::string body="<br><br>";
    body+=text;
    // Size the native box for six status/instruction lines even during discovery.
    unsigned lines=1;
    for(auto i=text.find("<br>");i!=text.npos;i=text.find("<br>",i+4))++lines;
    for(;lines<6;++lines)body+="<br>";
    return body;
}
struct Point {float x{},y{};};
struct Bounds {
    float left{},top{},right{},bottom{};
    bool Contains(Point p)const{return p.x>=left&&p.x<=right&&p.y>=top&&p.y<=bottom;}
};
// GUI2 uses 2160-high screen coordinates on wide displays. At narrower ratios
// the 3840-wide 16:9 menu is vertically centered inside the client area.
inline bool CanvasPoint(int x,int y,int width,int height,Point& point) {
    if(width<=0||height<=0)return false;
    const float scale=(std::min)(width/3840.0f,height/2160.0f);
    point={x/scale,(y-(height-2160.0f*scale)*0.5f)/scale};
    return true;
}
struct Cursor {
    int caret{},first{},last{};
    bool Valid(int length)const{
        return length>=0&&length<=MaxLength&&caret>=0&&caret<=length&&
            first>=0&&first<=length&&last>=0&&last<=length;
    }
    int Anchor()const{return first==last?caret:caret==first?last:first;}
    static Cursor To(int anchor,int at){return {at,(std::min)(anchor,at),(std::max)(anchor,at)};}
    bool operator==(const Cursor&)const=default;
};
static_assert(sizeof(Cursor)==3*sizeof(int));
class CopyCodeField {
    int manualLength;
    bool selected{};
public:
    CopyCodeField(std::string_view code,bool copied)
        : manualLength(copied ? 0 : static_cast<int>(code.size())) {}
    bool DisplayOnly() const { return manualLength==0; }
    // Manual copying selects the code shown then. That range must not stay
    // highlighted once a longer code replaces it and copies itself.
    template<class Select> void Shown(Select select)const{
        if(DisplayOnly())select(Cursor{});
    }
    template<class Focus,class Select> void FocusForManualCopy(Focus focus,Select select) {
        if(!DisplayOnly()&&!selected&&focus())selected=select(Cursor::To(0,manualLength));
    }
};
struct Glyph {float x{},y{};};
inline int Nearest(float x,const Glyph* glyphs,int count) {
    if(!glyphs||count<1||count>MaxLength+1||!std::isfinite(x))return -1;
    int at=0;
    for(int i=0;i<count;++i){
        if(!std::isfinite(glyphs[i].x)||(i&&glyphs[i].x<glyphs[i-1].x))return -1;
        if(i&&x>=(glyphs[i-1].x+glyphs[i].x)*0.5f)at=i;
    }
    return at;
}
struct Pointer {
    bool down{},captured{};
    int anchor=-1;
    std::uint64_t releaseFrame=~std::uint64_t{},sampleFrame=~std::uint64_t{};
    void Open(bool held){*this={};down=held;}
    template<class Screen> bool Poll(std::uint64_t frame,bool held,Screen& screen,bool shortPress=false) {
        if(!held){
            if(shortPress&&!down)Poll(frame,true,screen);
            if(down&&captured){
                Point point{};
                if(anchor>=0&&screen.Position(point))screen.DragTo(point,anchor);
                releaseFrame=frame;
            }
            down=false;captured=false;anchor=-1;
            return releaseFrame==frame;
        }
        if(!down){
            down=true;releaseFrame=~std::uint64_t{};sampleFrame=frame;
            Point point{};
            if(!screen.Position(point)||!screen.Hit(point))return false;
            // Even when the native focus transition is delayed, the click hit
            // the editor. Do not submit the previously focused modal button.
            captured=true;anchor=screen.FocusAt(point);
        }else if(captured&&anchor>=0&&sampleFrame!=frame){
            sampleFrame=frame;
            Point point{};
            if(screen.Position(point))screen.DragTo(point,anchor);
        }
        return captured;
    }
};
// The native TextField starts the insertionPoint pulse and tracks the glyph.
// Temporarily hide its widget when the field cannot accept keyboard input.
struct CaretVisibility {
    std::uintptr_t hidden{};
    template<class Show> void Update(std::uintptr_t caret,bool editing,Show show) {
        if(caret){
            if(!editing&&hidden!=caret)show(caret,false);
            if(editing&&hidden==caret)show(caret,true);
        }
        hidden=editing?0:caret;
    }
};
inline std::optional<std::string> ClipboardText(std::wstring_view raw){
    if(raw.size()>64)return {};
    const auto first=raw.find_first_not_of(L" \t\r\n");
    if(first==raw.npos)return {};
    raw=raw.substr(first,raw.find_last_not_of(L" \t\r\n")-first+1);
    if(raw.size()>MaxLength)return {};
    std::string text;
    for(const auto ch:raw){
        if(!address_keyboard::TextCharacter(ch))return {};
        text.push_back(static_cast<char>(ch));
    }
    return text;
}
inline bool ClipboardChord(const address_keyboard::Keys& edges,bool control){
    return control&&(address_keyboard::Has(edges,'c')||address_keyboard::Has(edges,'v'));
}
struct Shortcuts {
    std::uint64_t lastFrame=~std::uint64_t{};
    unsigned handled{};
    bool* pendingCopy{}; // Only HOST binds its one-shot request to this editor.
    template<class Field,class Clipboard>
    bool Dispatch(std::uint64_t frame,const address_keyboard::Keys& edges,bool control,bool focused,
                  Field& field,Clipboard& clipboard,std::string* pastedInvite=nullptr) {
        if(!focused||!ClipboardChord(edges,control))return false;
        if(lastFrame!=frame){lastFrame=frame;handled=0;}
        const unsigned pressed=(address_keyboard::Has(edges,'a')?1u:0u)|
            (address_keyboard::Has(edges,'c')?2u:0u)|(address_keyboard::Has(edges,'v')?4u:0u);
        const unsigned fresh=pressed&~handled;
        handled|=pressed;
        if(!(fresh&6))return true;
        std::string value;Cursor cursor{};
        if(!field.Snapshot(value,cursor)||value.size()>MaxLength||!cursor.Valid(static_cast<int>(value.size())))return true;
        // A+C or A+V can be reported in the same keyboard tick. Apply the
        // selection before the clipboard command; neither key is repeated.
        if(fresh&1){
            cursor=Cursor::To(0,static_cast<int>(value.size()));
            if(!field.Select(cursor))return true;
        }
        const bool selection=cursor.first!=cursor.last;
        const int first=selection?(std::min)(cursor.first,cursor.last):cursor.caret;
        const int last=selection?(std::max)(cursor.first,cursor.last):cursor.caret;
        if((fresh&2)&&!value.empty()){
            const bool copied=clipboard.Copy(selection?value.substr(first,last-first):value);
            if(copied&&pendingCopy)*pendingCopy=false;
        }
        if(fresh&4){
            std::wstring raw;
            if(!clipboard.Read(raw))return true;
            const auto inserted=ClipboardText(raw);
            if(!inserted)return true;
            if(pastedInvite){
                pastedInvite->clear();
                const std::wstring valueToPaste(inserted->begin(),inserted->end());
                const auto offer=direct::Code::Read(valueToPaste);
                const auto invite=setup::Invite::Read(valueToPaste);
                std::uint32_t ip{};std::uint16_t port{};
                const bool legacy=setup::enabled&&(lobby::Parse(*inserted)||join_code::Decode(valueToPaste,ip,port));
                if(legacy||(invite&&(setup::enabled||!invite->typed))||(offer&&!offer->reply)||lobby::Typed(*inserted)){
                    const auto end=static_cast<int>(inserted->size());
                    if(field.Replace(*inserted,Cursor::To(end,end)))*pastedInvite=*inserted;
                    return true;
                }
            }
            if(value.size()-(last-first)+inserted->size()>MaxLength)return true;
            value.replace(first,last-first,*inserted);
            const int at=first+static_cast<int>(inserted->size());
            field.Replace(value,Cursor::To(at,at));
        }
        return true;
    }
};
// Focus can change from a button to the editor inside its focused update. The
// router may then call the editor again before the frame's input advances.
struct OfferedKeys {
    std::uint64_t lastFrame=~std::uint64_t{};
    address_keyboard::Keys seen{};
    void Once(std::uint64_t frame,address_keyboard::State& state) {
        if(lastFrame!=frame){lastFrame=frame;seen={};}
        auto edges=address_keyboard::Read(state,8),repeats=address_keyboard::Read(state,0x28);
        for(unsigned i=0;i<seen.size();++i){
            const auto offered=edges[i]|repeats[i];
            edges[i]&=~seen[i];repeats[i]&=~seen[i];seen[i]|=offered;
        }
        address_keyboard::Write(state,8,edges);address_keyboard::Write(state,0x28,repeats);
    }
};
}
