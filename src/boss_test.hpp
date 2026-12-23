#pragma once
#include "coop_profile.hpp"
#include "lib/join-run/network.hpp"
#include "lib/run-join/world-import/board_import.hpp"

namespace standalone::boss_test {
namespace wi=world_import;
namespace nj=native_join;
using Id=std::uint64_t;
using boundary_graph::Sid;

// Read once at startup. A prefix such as "1oops" is not a valid request.
inline int requested{};
inline int Option(const wchar_t* ini){
    wchar_t value[16]{};
    const auto n=GetPrivateProfileStringW(coop_profile::Section(ini),L"BossTest",L"0",value,16,ini);
    if(!n)return 0;
    return n==1&&value[0]>=L'0'&&value[0]<=L'9'?value[0]-L'0':-1;
}

struct Ticket {
    Id attempt{},invite{};
    explicit operator bool()const{return attempt!=0;}
    bool operator==(const Ticket&)const=default;
};
// Caller holds the join mutex. New Run by itself also sets Role::Host.
// Before the first hideout the older flow has an invite, not a paired guest.
inline Ticket Owner(const nj::Shared& s,const nj::direct::Service& service,bool setup,bool host,bool practice,Id now){
    if(!host||practice||s.flow.Client()||s.flow.Paired()||s.leavePending||s.unwindSetup)return {};
    const auto attempt=s.flow.Attempt();
    if(setup){
        const auto& p=s.preRun;
        if(s.flow.State()==nj::Stage::HostSetup&&p.ticket==attempt&&!p.guest&&!p.hostArrived&&
           p.link.Bound()&&!p.link.guest&&!p.link.finished&&p.link.verified&&p.link.ready&&
           p.link.started&&!p.link.promoted&&p.link.other.kind==nj::setup::Kind::Ready)
            return {attempt,0};
    }else if(s.flow.State()==nj::Stage::Solo&&!s.preRun.Active()&&service.Admits(now)&&!service.HostEnteredRun()){
        return {attempt,service.lobby.generation};
    }
    return {};
}

struct Room {Id id,sub;};
inline constexpr Room Theater{Sid("infected-theater"),Sid("t2r-theater-fight")};
inline constexpr Room Resort{Sid("super-slaver"),Sid("t2r-resort-farm-fight")};
inline constexpr Room Rooms[]{
    {Sid("bloater-king"),Sid("t2r-courthouse-carpark")},{Sid("bloater-arcade"),Sid("t2r-arcade-fight")},
    {Sid("ratking"),Sid("t2r-ratking-fight")},{Sid("brute-archer"),Sid("t2r-brute-archer-fight")},Theater,Resort
};
// BossTest values. 1 and 2 keep their r787 meaning.
inline constexpr Room Choices[]{{0,0},Theater,Resort,Rooms[0],Rooms[1],Rooms[2],Rooms[3]};
constexpr Room Choice(int value){return value>0&&value<int(std::size(Choices))?Choices[value]:Room{0,0};}
inline constexpr Id Boss=Sid("t2r-bosses");
inline constexpr Id Ordinary[]{Sid("t2r-assault"),Sid("t2r-survival"),Sid("t2r-defense"),Sid("t2r-siege")};
enum Field : unsigned { Map,Mode,FactionRng,MasterSeed,Layout,Faction,Task,EncounterRng,Subtask };
inline bool Stock(const wi::Target& board){
    if(!wi::Valid(board)||board.settings.runTemplate!=Sid("template-1")||board.count!=14)return false;
    for(unsigned i=0;i<board.count;++i){
        const auto& n=board.encounters[i];
        const auto& v=n.values;
        if(v[FactionRng]!=0)return false;
        if(i==board.count-1){
            if(v[Mode]!=4||v[Task]!=Boss||v[Layout]!=0||v[Faction]!=UINT64_MAX||n.modifierCount)return false;
            for(auto room:Rooms)if(v[Map]==room.id&&v[Subtask]==room.sub)return true;
            return false;
        }
        if(v[Mode]>=std::size(Ordinary)||v[Task]!=Ordinary[v[Mode]]||v[Layout]>5||v[Faction]>3)return false;
        for(auto room:Rooms)if(v[Map]==room.id||v[Subtask]==room.sub)return false;
    }
    return false;
}
struct Decision {
    int request{};
    const char* reason{"not requested"};
    wi::Node before{},after{};
    wi::BoardOutcome writer{wi::BoardResult::NotRequested};
    bool applied{},readback{};
};
template<class Reader,class Setter,class Guard>
Decision Apply(int choice,Reader& read,Setter& set,Guard& current,Id game,Id structure,const wi::Settings& live,
               wi::Graph& source,wi::Target& candidate,wi::BoardWork& work){
    Decision d{choice};
    if(!choice)return d;
    if(!Choice(choice).id){d.reason="unsupported value";return d;}
    if(!current()){d.reason="not a fresh hosted run";return d;}
    if(wi::Capture(read,game,structure,source)!=wi::Error::None||!wi::FromGraph(source,live,candidate)){
        d.reason="unreadable board";return d;
    }
    auto& first=candidate.encounters[0];
    d.before=first;
    if(!Stock(candidate)){d.reason="unexpected board";return d;}
    const auto room=Choice(choice);
    // Keep both random streams native to this slot. The first photo has no
    // ordinary encounter modifiers or buddy. Leave its reward dictionary alone.
    const auto seed=first.values[MasterSeed],rng=first.values[EncounterRng];
    first={};first.present=wi::Required;
    first.values={room.id,4,0,seed,0,UINT64_MAX,Boss,rng,room.sub};
    auto noAllocation=[](std::span<const Id>,Id&){return false;};
    d.writer=wi::ImportBoard(read,set,noAllocation,current,game,structure,live,candidate,work,&source);
    // ImportBoard confirms every raw box and the entire target before success.
    d.applied=d.writer.state==wi::BoardResult::Applied;
    if(d.applied||d.writer.state==wi::BoardResult::RolledBack){
        d.readback=wi::NodeFrom(work.observed.encounters[0],d.after)&&d.after==(d.applied?first:d.before);
    }
    d.reason=d.applied?"applied":d.writer.state==wi::BoardResult::RolledBack?"restored":
             d.writer.state==wi::BoardResult::RollbackFailed?"restore failed":"writer refused";
    return d;
}

inline std::string Describe(const wi::Node& node){
    if(!node.present)return "null";
    std::string s="{";
    for(unsigned k=0;k<=Subtask;++k){
        if(k)s+=',';
        s+='"';s+=wi::Names[k];s+="\":";
        wi::AppendValue(s,wi::Tags[k],node.values[k]);
    }
    s+=",\"buddy\":";
    if(node.values[wi::Buddy])wi::AppendId(s,node.values[wi::Buddy]);else s+="null";
    s+=",\"modifiers\":[";
    for(unsigned k=0;k<node.modifierCount;++k){if(k)s+=',';wi::AppendId(s,node.modifiers[k]);}
    return s+"]}";
}
inline void Write(std::ostream& out,const Decision& d){
    out<<"{\"requested\":"<<d.request<<",\"applied\":"<<(d.applied?"true":"false")
       <<",\"route\":0,\"reason\":\""<<d.reason<<"\",\"before\":"<<Describe(d.before)
       <<",\"after\":"<<Describe(d.after)<<",\"readback\":"<<(d.readback?"true":"false")
       <<",\"writerResult\":"<<unsigned(d.writer.state)<<",\"writerReason\":"<<unsigned(d.writer.reason)
       <<",\"writes\":"<<d.writer.writes<<",\"restores\":"<<d.writer.restores<<"}";
}

class Journal {
    std::mutex lock_;
    Decision last_{};
    Ticket used_{};
    Id blocked_{};
public:
    bool Begin(Ticket ticket,int choice){
        std::lock_guard guard(lock_);
        if(ticket&&ticket==used_)return false;
        if(ticket)used_=ticket;
        last_={choice,ticket?"checking board":"not hosting"};
        return bool(ticket);
    }
    void Finish(Decision d,Id structure){
        std::lock_guard guard(lock_);
        last_=d;
        if(d.writer.state==wi::BoardResult::RollbackFailed)blocked_=structure;
        else if(d.applied||d.writer.state==wi::BoardResult::RolledBack)blocked_=0;
    }
    bool Blocked(Id structure){std::lock_guard guard(lock_);return blocked_&&blocked_==structure;}
    Decision Last(){std::lock_guard guard(lock_);return last_;}
};
inline Journal journal;
}
