#pragma once
#include "encounter_scoreboard.hpp"
#include "lib/action-follow/look_catalog.hpp"
#include <algorithm>
#include <atomic>
#include <memory>
#include <utility>
#include <cmath>
#include <string>
#include <string_view>

namespace standalone::scoreboard {
inline std::string PlayerName(Id look,Seat seat){
    const auto* entry=nr::FindLook(look);
    if(!entry)return seat==Seat::Host?"P1":"P2";
    const std::string_view label=entry->name;
    std::string name(label.substr(0,label.find('-')));
    name.front()=char(name.front()-'a'+'A');
    return name;
}
inline std::string Accuracy(const Personal& p){
    if(!p.fired)return "-";
    // One stock shot can hit several targets. Retain the original counts.
    const auto tenth=(Id(p.hit)*1000+p.fired/2)/p.fired;
    return std::to_string(tenth/10)+"."+std::to_string(tenth%10)+"%";
}
struct Summary {
    using Pair=std::array<std::string,2>;
    Pair names;
    std::array<Pair,4> rows;
    static constexpr const char* titles[]{"Kills","Headshots","Accuracy","Revives"};
    std::string Label()const{
        std::string text=names[0]+" / "+names[1];
        for(unsigned i=0;i<rows.size();++i)
            text+="<br>"+std::string(titles[i])+"   "+rows[i][0]+" / "+rows[i][1];
        return text;
    }
    std::string Speech()const{
        std::string text;
        for(unsigned n=0;n<2;++n){
            text+=names[n]+". ";
            for(unsigned i=0;i<rows.size();++i)
                text+=std::string(titles[i])+" "+(rows[i][n]=="-"?"unavailable":rows[i][n])+". ";
        }
        return text;
    }
};
inline Summary Values(const Display& d){
    Summary s;
    for(unsigned n=0;n<2;++n){
        const auto seat=static_cast<Seat>(n);
        const auto& p=d.board.player[n];
        const bool own=d.ending&&seat==d.local;
        s.names[n]=PlayerName(p.look,seat);
        s.rows[0][n]=d.ready||(own&&seat==Seat::Host)?std::to_string(d.board.kills[n]):"-";
        s.rows[1][n]=d.ready||own?std::to_string(p.head):"-";
        s.rows[2][n]=d.ready||own?Accuracy(p):"-";
        // A revive also needs the other player's confirmed restoration.
        s.rows[3][n]=d.ready?std::to_string(d.board.Revives(seat)):"-";
    }
    return s;
}

namespace details {
struct Box {
    float left{},top{},right{},bottom{};
    float Width()const{return right-left;}
    float Height()const{return bottom-top;}
    bool Valid()const{
        return std::isfinite(left)&&std::isfinite(top)&&std::isfinite(right)&&std::isfinite(bottom)&&
               Width()>0&&Height()>0;
    }
    bool Contains(Box b)const{
        return Valid()&&b.Valid()&&left<=b.left&&top<=b.top&&right>=b.right&&bottom>=b.bottom;
    }
    bool operator==(const Box&)const=default;
};
// ScreenQuad uses the 2160-unit Menu2 canvas. Keep the lower band for grade and prompts.
inline Box Space(Box tab,Box group,Box title,Box description,Box modifiers={}){
    if(!tab.Valid()||!group.Valid()||!title.Valid()||!description.Valid())return {};
    const float top=(std::max)({title.bottom,description.bottom,modifiers.bottom})+32.f;
    const Box region{(std::max)({tab.left,group.left,description.left}),top,
                     (std::min)({tab.right,group.right,description.right}),
                     (std::min)({tab.bottom,group.bottom,1720.f})-12.f};
    return region.Valid()?region:Box{};
}
// Inset all four sides inside the details group, without crossing a title clip.
inline std::array<float,4> Margins(Box group,Box space){
    return {space.left-group.left,space.top-group.top,group.right-space.right,group.bottom-space.bottom};
}
// Local XY corners are relative to the text widget. Project both corners
// before testing containment. A narrow but shifted line can still overflow.
inline Box Project(Box widget,float width,float height,Box local){
    if(!widget.Valid()||!local.Valid()||!std::isfinite(width)||!std::isfinite(height)||
       width<=0||height<=0||local.left<0||local.top<0||local.right>width||local.bottom>height)return {};
    const float sx=widget.Width()/width,sy=widget.Height()/height;
    return {widget.left+sx*local.left,widget.top+sy*local.top,
            widget.left+sx*local.right,widget.top+sy*local.bottom};
}
inline bool Fits(Box space,Box widget,Box ink,Box clip){
    return space.Contains(widget)&&widget.Contains(ink)&&space.Contains(ink)&&clip.Contains(ink);
}
struct Shape {
    Id slot{},generation{};
    bool operator==(const Shape&)const=default;
};
struct Measurement {
    Shape prior{};
    bool waiting{};
    void Changed(Shape previous){prior=previous;waiting=true;}
    bool Fresh(Shape before,Shape after){
        if(!before.slot||!before.generation||before!=after||before==prior)return false;
        waiting=false;return true;
    }
};
struct Life {
    Id slot{};unsigned generation{};
    explicit operator bool()const{return slot&&generation;}
    bool operator==(const Life&)const=default;
};
struct Tree {
    Life page,tab,group,title,description,modifiers;
    explicit operator bool()const{return page&&tab&&group&&title&&description&&modifiers;}
    bool operator==(const Tree&)const=default;
};
struct Result {
    Room room{};Id token{};unsigned index{};
    bool operator==(const Result&)const=default;
};
struct Page {
    Tree tree{};
    int index{-1};
    bool closed{};
    Box space{},anchor{};
};
enum class Action {Remove,Hide,End,Show};
inline Action Decide(const Display& d,Id token,bool awaiting,const Page& page){
    if(!d.room||!d.capable||d.retired||!token||d.token!=token||page.closed)return Action::Remove;
    if(page.index<0||unsigned(page.index)!=d.boardIndex)return Action::Hide;
    if(!d.ending&&!d.ready)return awaiting?Action::End:Action::Hide;
    return page.tree&&page.space.Valid()&&page.anchor.Valid()?Action::Show:Action::Hide;
}

// Only the UI thread touches Menu2. A voice worker gets an immutable copy of
// the words and a shared request, never a widget or a pointer into this owner.
enum class Phase {Queued,Starting,Started,Completed,Cancelled,Interrupted,Failed};
struct Reading {
    const std::string words;
    std::atomic<Phase> phase{Phase::Queued};
    std::atomic<bool> stop{};
    explicit Reading(std::string value):words(std::move(value)){}
    bool Begin(){
        auto expected=Phase::Queued;
        return phase.compare_exchange_strong(expected,Phase::Starting);
    }
    // A pending SAPI submission can still be superseded. Only its successful
    // acknowledgement starts the one reading allowed for this result.
    bool Accepted(){
        auto expected=Phase::Starting;
        return phase.compare_exchange_strong(expected,Phase::Started);
    }
    void FinishPending(Phase outcome){
        auto expected=phase.load();
        while(expected==Phase::Queued||expected==Phase::Starting){
            if(phase.compare_exchange_weak(expected,outcome))break;
        }
    }
    void FailSetup(){FinishPending(Phase::Failed);}
    void CancelQueued(){FinishPending(Phase::Cancelled);}
    void Leave(){
        stop=true;
        CancelQueued();
    }
};
using Request=std::shared_ptr<Reading>;
struct Narrator {
    Result key{};
    Request request;
    Id visibleSince{},retry{};
    unsigned failures{};
    void Leave(){
        visibleSince=0;
        if(request)request->Leave();
    }
    void Select(Result next){
        if(key==next)return;
        Leave();
        *this={};key=next;
    }
    void Reflow(){
        if(request)request->CancelQueued();
    }
    template<class UI> void Present(UI& ui,const Display& d,Id now){
        if(!visibleSince)visibleSince=now;
        if(request){
            switch(request->phase.load()){
            case Phase::Failed:
                ++failures;retry=now+1000;request.reset();return;
            case Phase::Cancelled:request.reset();break;
            default:return; // Active, completed or already heard before departure.
            }
        }
        if(failures>=3||now<retry||now-visibleSince<(d.ready?350u:2000u))return;
        if(!ui.VoiceReady()){retry=now+100;return;}
        request=std::make_shared<Reading>(Values(d).Speech());
        if(!ui.Launch(request))request->phase=Phase::Failed;
    }
};
enum class Health {Live,Unknown,Retired,Gone};
struct Child {
    // The spawn return is saved here first. Until capture succeeds, raw is
    // only a comparison key for the named child of this exact parent.
    Id raw{};
    Life handle{};
    bool prepared{},removing{};
    explicit operator bool()const{return raw!=0;}
};
struct Owner {
    Child label{};
    Tree tree{};
    Result bound{};
    Narrator voice;
    Id nextCreate{};
    Tree attempted{};
    Result attemptedKey{};
    template<class UI> void Drop(UI& ui){
        label.removing=true;
        if(!ui.Remove(label,tree.group))return;
        label={};tree={};bound={};
    }
    template<class UI> void Fault(UI& ui){
        voice.Leave();
        if(label)Drop(ui);
    }
    template<class UI> void Frame(UI& ui,const Display& d,Id token,bool awaiting,const Page& page,Id now){
        const Result key{d.room,d.token,d.boardIndex};
        const auto action=Decide(d,token,awaiting,page);
        voice.Select(key);
        const bool sameDetails=action==Action::Hide&&page.index>=0&&unsigned(page.index)==d.boardIndex&&
                               page.tree&&page.tree==tree;
        if(sameDetails)voice.Reflow();
        else if(action!=Action::Show)voice.Leave();
        if(action==Action::End)ui.End(d.room);
        const bool replaced=page.index>=0&&unsigned(page.index)==d.boardIndex&&page.tree&&tree!=page.tree;
        if(label){
            if(label.removing||!label.prepared||action==Action::Remove||bound!=key||replaced){
                voice.Leave();Drop(ui);return;
            }
            const auto health=ui.Check(tree,label);
            if(health!=Health::Live){
                voice.Leave();
                if(health==Health::Unknown)ui.Hide(label);
                else Drop(ui);
                return; // Never respawn using a snapshot that just failed.
            }
        }
        if(action!=Action::Show){
            if(label)ui.Hide(label);
            return;
        }
        if(!label){
            if(attemptedKey==key&&attempted==page.tree&&now<nextCreate)return;
            if(!ui.Live(page.tree))return;
            attemptedKey=key;attempted=page.tree;nextCreate=now+1000;
            tree=page.tree;bound=key;
            ui.Spawn(label,tree);
            if(!label)return;
            if(!ui.Setup(label,tree)){Drop(ui);return;}
            label.prepared=true;nextCreate=0;
        }
        if(ui.Check(tree,label)!=Health::Live){
            voice.Leave();Drop(ui);return;
        }
        if(ui.Changing(page,d))voice.Reflow();
        if(!ui.Paint(label,page,d)){
            voice.Reflow();ui.Hide(label);return;
        }
        voice.Present(ui,d,now);
    }
};
}
}
