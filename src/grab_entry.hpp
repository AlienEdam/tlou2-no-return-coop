#pragma once
#include "knife_chain_placement.hpp"
#include "bystander_wire.hpp"

namespace standalone::bystander::entry {
// No placement lease or native-playback receipt. One chance per signed grab,
// even when the owner refreshes the same tracks with a new wire number.
struct Selection {
    Id move{};
    std::array<Id,2> clips{};
    bool Matches(const melee::Move& m,bool host)const{
        if(!move||!clips[0]||!clips[1]||terminal_tracks::Matches(clips)||m.name!=move||
           !m.episode||!m.serial||m.ended||!melee::ValidPlayerMelee(m))return false;
        if(!m.performers)return !host;
        const auto& p=*m.performers;
        return host&&ChainRoles(m,p)&&p.player.clip==clips[0]&&p.infected.clip==clips[1];
    }
};
inline constexpr Id NativeGrace=64, MaxAge=150;
enum class Safety { Free, Unknown, Attached, Fighting, Busy, ActiveClip, Replaced, Dead, Conflict };
inline const char* Reason(Safety s){
    constexpr const char* labels[]{"free","unreadable","native attachment","local fight","busy victim",
        "victim clip active","actors changed","not living","other writer"};
    return labels[static_cast<unsigned>(s)];
}
struct Pending {
    Id scope{},began{},firstMiss{},until{},requested{},lastFrame{};
    grab_replay::Instance layer{};
    melee::Move move{};
    Selection selected{};
    Stage shown{};
    float phase{};
    bool attempted{},playing{},closed{};
    bool Begin(Id room,const melee::Move& m,Selection choice,bool host,Id now){
        if(!room||!now||!choice.Matches(m,host)||(scope==room&&m.episode<=move.episode))return false;
        *this={};scope=room;move=m;selected=choice;began=now;
        return true;
    }
    bool Repeat(const melee::Move& m)const{
        return !closed&&m.serial>move.serial&&melee::SameBoundAction(move,m)&&
            (m.phase==move.phase||(m.phase.index>move.phase.index&&m.phase.previous==move.name));
    }
    // Leave one 30 Hz service interval for queueing and dispatch on slow links.
    static Id Lifetime(Id transit){return (std::max)(MaxAge,transit+34);}
    bool Match(const Received& row,bool host,Id now,Id transit)const{
        const auto& f=row.frame;const auto& s=f.move;
        return !closed&&!f.released&&Valid(f)&&ValidTerminalMeasurement(f)&&f.terminalRoles->wire==f.sequence&&
            s.clips==selected.clips&&s.ticket.allocation<=s.stage&&ChainTicket(move,s,host)&&
            transit<=MaxAge&&FreshRunnerSample(row,now,transit,Lifetime(transit))&&(!lastFrame||f.sequence>=lastFrame)&&
            (!shown.action||SameTerminal(shown,s));
    }
    bool Superseded(const Frame& f)const{
        return (f.move.ticket.playerWire==move.serial&&f.released)||
               (shown.action&&f.sequence>=lastFrame&&(f.released||!SameTerminal(shown,f.move)));
    }
    void Bind(const Received& row,bool host,Id now,Id transit){
        if(!shown.action&&Match(row,host,now,transit)){
            shown=row.frame.move;lastFrame=row.frame.sequence;
        }
    }
    // The measured phase is distinct from the solving sample and the age of
    // the reliable move. Count network time only once.
    std::optional<float> PhaseAt(const Received& row,bool host,Id now,Id transit)const{
        if(!Match(row,host,now,transit))return {};
        const auto& f=row.frame;
        const float t=f.terminalRoles->phase[1]+float(now-row.at+row.queueMs+transit)/(1000.f*f.move.seconds[1]);
        if(!(t>=0.f&&t<1.f))return {};
        return t;
    }
    bool Ready(Id now)const{
        return scope&&!closed&&firstMiss&&now>firstMiss&&now>=began&&now-began>=NativeGrace&&now-began<=500;
    }
    template<class Recheck,class Play>
    bool Start(const Received& row,bool host,Id now,Id transit,Recheck recheck,Play play){
        if(attempted||!Ready(now))return false;
        const auto t=PhaseAt(row,host,now,transit);
        if(!t||recheck()!=Safety::Free)return false;
        attempted=true;
        const auto& s=row.frame.move;
        // PlayLayer runs the final check after allocating its argument list.
        if(!play(s.clips[1],s.reference,*t,[&]{return !closed&&recheck()==Safety::Free;})){closed=true;return false;}
        playing=true;phase=*t;shown=s;
        Renew(row,transit);
        return true;
    }
    void Renew(const Received& row,Id transit){
        lastFrame=row.frame.sequence;
        until=row.at+(Lifetime(transit)-transit-row.queueMs);
    }
    bool End(){
        closed=true;
        return std::exchange(playing,false);
    }
};
}
