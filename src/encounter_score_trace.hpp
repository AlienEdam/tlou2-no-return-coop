#pragma once
#include "encounter_score_layout.hpp"
#include <atomic>
#include <sstream>

namespace standalone::scoreboard::details {
// GameFrame owns the working copy. The stock event is only a wake-up signal:
// duplicate animation events do not mean the player visited twice.
struct InvalidBounds {
    const char* field{};
    Box box{};
    bool readable{};
};
struct Decision {
    Id tick{},token{};
    unsigned start{},encounter{},board{};
    int selected{-1};
    bool signaled{},found{},eligible{},left{},finished{},host{},paired{},final{},matching{};
    bool created{},reused{},written{},measured{},fit{},revealed{},cleared{};
    InvalidBounds invalid{};
    Clearance layout{};
    Box group{},space{};
    const char* reason{};
    bool Fail(const char* why){if(!reason)reason=why;return false;}
};
struct Visit {
    Id number{},token{},opened{},last{},firstFailureTick{},firstReveal{},finalReveal{},lastClear{};
    unsigned start{},encounter{},board{},failures{},created{},writes{},measurements{},fits{},reveals{},clears{};
    int selected{-1};
    bool host{},paired{},matching{},found{},eligible{},reused{},closed{};
    const char *firstFailure{},*firstLabelFailure{},*lastFailure{},*exitReason{};
    InvalidBounds invalid{};
    Clearance layout{};
    Box group{},space{};
    Id layoutTick{},invalidTick{};
    void Add(const Decision& f){
        if(f.eligible&&f.invalid.field&&!invalid.field){invalid=f.invalid;invalidTick=f.tick;}
        if(f.eligible&&f.layout.rejection&&!layout.rejection){layout=f.layout;layoutTick=f.tick;}
        if(!opened){opened=f.tick;token=f.token;start=f.start;encounter=f.encounter;board=f.board;host=f.host;}
        last=f.tick;paired|=f.paired;matching|=f.matching;found|=f.found;eligible|=f.eligible;
        if(f.selected>=0)selected=f.selected;
        if(f.group.Valid())group=f.group;
        if(f.space.Valid())space=f.space;
        created+=f.created;reused|=f.reused;writes+=f.written;measurements+=f.measured;fits+=f.fit;
        if(f.revealed){
            if(!firstReveal)firstReveal=f.tick;
            if(f.final&&!finalReveal)finalReveal=f.tick;
            ++reveals;
        }
        if(f.cleared){lastClear=f.tick;++clears;}
        if(f.reason&&(!(f.left||f.finished)||!firstReveal)){
            if(!firstFailure){firstFailure=f.reason;firstFailureTick=f.tick;}
            if(f.eligible&&!firstLabelFailure)firstLabelFailure=f.reason;
            lastFailure=f.reason;++failures;
        }
        if(f.left||f.finished){closed=true;exitReason=f.reason?f.reason:"left page";}
    }
    void Write(std::ostream& out)const{
        auto rect=[&](Box b){
            if(!b.Valid())out<<"null";
            else out<<'['<<b.left<<','<<b.top<<','<<b.right<<','<<b.bottom<<']';
        };
        // Preserve reversed and zero edges. Never write a NaN to JSON.
        auto raw=[&](Box b){
            out<<'[';
            bool first=true;
            for(float v:{b.left,b.top,b.right,b.bottom}){
                if(!first)out<<',';
                if(std::isfinite(v))out<<v;else out<<"null";
                first=false;
            }
            out<<']';
        };
        // Reasons are fixed literals. There are no names, widget addresses or label contents.
        out<<"{\"visit\":"<<number<<",\"token\":"<<token<<",\"start\":"<<start<<",\"encounter\":"<<encounter
           <<",\"host\":"<<host<<",\"boardIndex\":"<<board<<",\"selectedIndex\":"<<selected
           <<",\"opened\":"<<opened<<",\"last\":"<<last<<",\"closed\":"<<closed
           <<",\"capable\":"<<paired<<",\"tokenMatched\":"<<matching<<",\"pageFound\":"<<found
           <<",\"eligible\":"<<eligible<<",\"created\":"<<created<<",\"reused\":"<<reused
           <<",\"textSet\":"<<writes<<",\"measured\":"<<measurements<<",\"fit\":"<<fits
           <<",\"revealed\":"<<reveals<<",\"firstReveal\":"<<firstReveal<<",\"finalReveal\":"<<finalReveal
           <<",\"cleared\":"<<clears<<",\"lastClear\":"<<lastClear<<",\"failures\":"<<failures
           <<",\"firstFailureTick\":"<<firstFailureTick<<",\"firstFailure\":\""<<(firstFailure?firstFailure:"")
           <<"\",\"firstLabelFailure\":\""<<(firstLabelFailure?firstLabelFailure:"")
           <<"\",\"lastFailure\":\""<<(lastFailure?lastFailure:"")<<"\",\"exitReason\":\""<<(exitReason?exitReason:"")
           <<"\",\"group\":";rect(group);out<<",\"space\":";rect(space);
        out<<",\"firstInvalidBounds\":";
        if(!invalid.field)out<<"null";
        else{
            out<<"{\"tick\":"<<invalidTick<<",\"field\":\""<<invalid.field
               <<"\",\"readable\":"<<invalid.readable<<",\"valid\":0,\"bounds\":";
            if(invalid.readable)raw(invalid.box);else out<<"null";
            out<<'}';
        }
        out<<",\"firstLayoutFailure\":";
        if(!layout.rejection)out<<"null";
        else{
            out<<"{\"tick\":"<<layoutTick<<",\"reason\":\""<<layout.rejection<<"\",\"tab\":";raw(layout.tab);
            out<<",\"group\":";raw(layout.group);
            out<<",\"title\":";raw(layout.title);
            out<<",\"description\":";raw(layout.description);
            out<<",\"modifiersVisible\":"<<layout.visible<<",\"modifiers\":";
            if(layout.visible)raw(layout.modifiers);else out<<"null";
            out<<",\"edges\":";raw(layout.edges);
            out<<",\"titleInk\":";rect(layout.titleInk);
            out<<",\"descriptionInk\":";rect(layout.descriptionInk);
            out<<",\"measurement\":\""<<(layout.measurement?layout.measurement:"")<<"\",\"recovered\":";
            rect(layout.recovered);out<<'}';
        }
        out<<'}';
    }
};
struct Visits {
    std::array<Visit,16> rows{};
    Id count{};
    Visit* Current(){return count?&rows[(count-1)%rows.size()]:nullptr;}
    bool Add(const Decision& f){
        auto* v=Current();
        const bool changed=v&&!v->closed&&v->token!=f.token;
        if(changed){v->closed=true;v->exitReason="result changed";}
        if(!v||v->closed){
            if(!(f.signaled||(f.found&&!f.left&&!f.finished)))return changed;
            v=&rows[count%rows.size()];*v={};v->number=++count;
        }
        v->Add(f);return true;
    }
};
class DecisionTrace {
    Visits working_{},saved_{};
    std::mutex lock_;
    bool dirty_{};
public:
    std::atomic<bool> enabled{true},signal{};
    Decision frame{};
    void Begin(Id now){
        frame={};frame.tick=now;frame.signaled=signal.exchange(false);
    }
    void Finish(){
        if(!enabled)return;
        dirty_|=working_.Add(frame);
        if(!dirty_)return;
        std::unique_lock guard(lock_,std::try_to_lock);
        if(guard){saved_=working_;dirty_=false;}
    }
    std::string Json(){
        Visits snapshot;
        {std::lock_guard guard(lock_);snapshot=saved_;}
        std::ostringstream out;
        out<<"{\"enabled\":"<<enabled.load()<<",\"total\":"<<snapshot.count<<",\"visits\":[";
        const auto first=snapshot.count>(Id)snapshot.rows.size()?snapshot.count-snapshot.rows.size():0;
        for(auto i=first;i<snapshot.count;++i){
            if(i!=first)out<<',';
            snapshot.rows[i%snapshot.rows.size()].Write(out);
        }
        out<<"]}";return out.str();
    }
};
inline DecisionTrace decisions;
inline Decision& decision=decisions.frame;
}
