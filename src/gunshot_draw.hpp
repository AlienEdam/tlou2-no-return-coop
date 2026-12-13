#pragma once
#include "player_draw_evidence.hpp"

namespace standalone::gunshot_draw {
using player_draw::Fact;
using player_draw::Id;
enum class Writer { Unknown, Native, Peer, Core };
inline const char* Name(Writer w){
    switch(w){
    case Writer::Native:return "native commands";
    case Writer::Peer:return "received commands";
    case Writer::Core:return "received core pose";
    default:return "unobserved";
    }
}
struct Sample {
    Id frame{},tick{},move{};
    Writer writer{};
    Fact clip{};
    bool keptCore{};Fact observedSymbol{},observedStock{};
};
struct Evidence {
    Sample first{},contribution{},competitor{};
    Id lastFrame{},peerMissFrame{},firstSymbolPresent{},firstSymbolAbsent{},stockInsteadFrame{};bool incomplete{};
    void Draw(const Sample& s){
        if(!s.frame||!s.tick)return;
        if(!first.frame)first=s;
        if(s.observedSymbol==Fact::Yes&&!firstSymbolPresent)firstSymbolPresent=s.frame;
        if(s.observedSymbol==Fact::No&&!firstSymbolAbsent)firstSymbolAbsent=s.frame;
        if(!stockInsteadFrame&&s.observedSymbol==Fact::No&&s.observedStock==Fact::Yes)stockInsteadFrame=s.frame;
        if(s.clip==Fact::Unknown||(lastFrame&&s.frame>lastFrame+1))incomplete=true;
        if(s.frame>lastFrame)lastFrame=s.frame;
        if(s.clip==Fact::Yes&&!contribution.frame)contribution=s;
        if(!competitor.frame&&(s.clip==Fact::No||s.writer==Writer::Core))competitor=s;
        if(!peerMissFrame&&s.writer==Writer::Peer&&s.clip==Fact::No)peerMissFrame=s.frame;
    }
    void Json(std::ostream& out)const{
        const auto sample=[&](const Sample& s){
            out<<"{\"frame\":"<<s.frame<<",\"tick\":"<<s.tick<<",\"move\":"<<s.move
               <<",\"writer\":\""<<Name(s.writer)<<"\",\"contributes\":"<<player_draw::Json(s.clip)
               <<",\"preservedCore\":"<<(s.keptCore?"true":"false")<<'}';
        };
        out<<"{\"firstEligible\":";sample(first);out<<",\"firstContribution\":";sample(contribution);
        out<<",\"firstCompetingWriter\":";sample(competitor);
        out<<",\"firstExcludedPeerFrame\":"<<peerMissFrame<<",\"lastFrame\":"<<lastFrame
           <<",\"firstCompletedGraphWithSymbol\":"<<firstSymbolPresent<<",\"firstCompletedGraphWithoutSymbol\":"<<firstSymbolAbsent<<",\"stockInsteadOfWitnessFrame\":"<<stockInsteadFrame
           <<",\"incomplete\":"<<(incomplete?"true":"false")<<'}';
    }
};
}
