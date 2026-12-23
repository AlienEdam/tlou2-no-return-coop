#pragma once
#include "assault_waves.hpp"
#include "encounter_outcome.hpp"
#include <memory>
#include <optional>

namespace standalone::capture_events {
using Id=std::uint64_t;
using Outcome=encounter_outcome::Event;
enum class Source { Width,Hud,Broadcast,Banner,OutcomeEvent };
constexpr std::array Names{"width","hud","broadcast","banner","outcome"};
struct Signal {
    Source source{};
    Id symbol{},widget{},arity{};
    std::array<std::optional<int>,5> values{};
    Outcome outcome{Outcome::Count};
    bool operator==(const Signal&)const=default;
    bool Zero()const{return std::find(values.begin(),values.end(),0)!=values.end();}
    bool Terminal()const{
        return outcome==Outcome::Complete||outcome==Outcome::CompleteBanner||outcome==Outcome::Credited;
    }
};
// Only the leading event/widget IDs are raw. Never interpret an unknown
// argument as a count, or retain its address in the observation.
template<class Read> Signal Decode(Source source,Id count,std::span<const Id> args,Read read){
    const bool hud=source==Source::Hud;
    Signal s{source,args.empty()?0:args[0],hud&&args.size()>1?args[1]:0,count};
    const unsigned first=hud?2:1;
    for(unsigned i=0;i<s.values.size()&&first+i<args.size();++i){
        encounter_start::Box box{};
        const auto p=args[first+i];
        if(p<0x10000||p>0x7fffffffffffULL-sizeof(box)||p%alignof(encounter_start::Box)||
           !read(p,box)||box.tag!=encounter_start::IntTag)continue;
        const int value=static_cast<std::int32_t>(box.payload);
        if(box.payload<=UINT32_MAX||box.payload==static_cast<Id>(value))s.values[i]=value;
    }
    return s;
}
struct Life {
    Id spawner{},id{},peer{},sample{},died{},receipt{};
    unsigned occurrence{},generation{},book{};
    bool alive{},dead{},gone{},credit{},peerKnown{},peerAlive{},peerDead{};
};
struct Row {
    Id serial{},tick{},version{};
    assault_waves::Room room{};
    Signal signal{};
};
struct Snapshot {
    Row row{};
    bool known{};
    unsigned count{};
    std::array<Life,128> lives{};
};
class Journal {
    // Keep completion and credit even when unrelated widgets update every frame.
    struct Data {
        Id total{},events{},zeros{},results{};
        std::array<Row,256> history{};
        std::array<Snapshot,16> zero{},result{};
    } data_;
    std::mutex lock_;
    std::atomic<Id> active_{},lost_{};
    assault_waves::Room room_{};
    std::array<std::optional<Signal>,Names.size()> previous_{};
    static void Write(std::ostream& out,const Row& r,const Snapshot* snapshot){
        const auto& s=r.signal;
        const auto& room=r.room;
        out<<"{\"serial\":"<<r.serial<<",\"tick\":"<<r.tick<<",\"scope\":"<<r.version
           <<",\"hostBoot\":"<<room.scope.host<<",\"guestBoot\":"<<room.scope.guest
           <<",\"run\":"<<room.scope.run<<",\"encounter\":"<<room.scope.encounter
           <<",\"host\":"<<(room.host?"true":"false")<<",\"map\":"<<(room.map?std::to_string(room.map):"null")
           <<",\"source\":\""<<Names[static_cast<unsigned>(s.source)]<<"\",\"event\":"
           <<(s.symbol?std::to_string(s.symbol):"null")<<",\"widget\":"<<(s.widget?std::to_string(s.widget):"null")
           <<",\"arity\":"<<s.arity<<",\"integers\":[";
        for(unsigned i=0;i<s.values.size();++i){
            if(i)out<<',';
            out<<(s.values[i]?std::to_string(*s.values[i]):"null");
        }
        out<<']';
        if(s.source==Source::Banner)out<<",\"banner\":"<<(s.symbol?std::to_string(s.symbol):"null");
        if(s.outcome!=Outcome::Count)out<<",\"outcome\":\""<<encounter_outcome::Names[static_cast<unsigned>(s.outcome)]<<'"';
        if(snapshot){
            out<<",\"lives\":";
            if(!snapshot->known)out<<"null";
            else{
                out<<'[';
                for(unsigned i=0;i<snapshot->count;++i){
                    const auto& l=snapshot->lives[i];
                    if(i)out<<',';
                    out<<"{\"book\":"<<l.book<<",\"spawner\":"<<l.spawner<<",\"occurrence\":"<<l.occurrence
                       <<",\"id\":"<<l.id<<",\"generation\":"<<(l.generation?std::to_string(l.generation):"null")
                       <<",\"sample\":"<<l.sample<<",\"died\":"<<l.died<<",\"deathReceipt\":"<<l.receipt
                       <<",\"alive\":"<<(l.sample?(l.alive?"true":"false"):"null")<<",\"dead\":"<<l.dead
                       <<",\"gone\":"<<l.gone<<",\"guestCredit\":"<<l.credit
                       <<",\"peerId\":"<<(l.peerKnown?std::to_string(l.peer):"null")
                       <<",\"peerAlive\":"<<(l.peerKnown?(l.peerAlive?"true":"false"):"null")
                       <<",\"peerDead\":"<<(l.peerKnown?(l.peerDead?"true":"false"):"null")<<'}';
                }
                out<<']';
            }
        }
        out<<'}';
    }
public:
    bool Active(Id version)const{return trace_options::wave&&version&&version==active_.load();}
    void Mark(Id version,assault_waves::Room room,Id now){
        if(!trace_options::wave||!version||!room.scope)return;
        std::unique_lock guard(lock_,std::try_to_lock);
        if(!guard){++lost_;return;}
        if(active_==version&&room_==room)return;
        room_=room;previous_={};active_=version;
        data_.history[data_.events++%data_.history.size()]={++data_.total,now,version,room,{Source::Width}};
    }
    template<class Book> void Note(Id version,Id tick,Signal s,const Book& book){
        if(!Active(version))return;
        std::unique_lock guard(lock_,std::try_to_lock);
        if(!guard){++lost_;return;}
        if(active_!=version)return;
        auto& last=previous_[static_cast<unsigned>(s.source)];
        if(last==s&&!s.Terminal())return;
        last=s;
        const Row row{++data_.total,tick,version,room_,s};
        if(!s.Zero()&&!s.Terminal()){
            data_.history[data_.events++%data_.history.size()]=row;
            return;
        }
        auto& snap=s.Terminal()?data_.result[data_.results++%data_.result.size()]:
                                data_.zero[data_.zeros++%data_.zero.size()];
        snap.row=row;snap.count=0;
        snap.known=book.TryCaptureRoster(room_.scope.run,room_.scope.encounter,
            [&](const auto& v,unsigned generation,bool gone,Id died,Id receipt,bool credit){
                if(!v.key||snap.count==snap.lives.size())return;
                snap.lives[snap.count++]={v.key.spawner,v.key.id,v.peerId,v.sampled,died,receipt,
                    v.key.occurrence,generation,v.key.book,v.alive,v.killed,gone,credit,v.paired&&v.peerId,v.peerAlive,v.peerKilled};
            });
    }
    std::string Json(){
        if(!active_.load())return "{}";
        auto copy=std::make_unique<Data>();
        {std::lock_guard g(lock_);*copy=data_;}
        std::ostringstream out;
        out<<"{\"total\":"<<copy->total<<",\"dropped\":"<<lost_.load()<<",\"events\":"<<copy->events
           <<",\"zeros\":"<<copy->zeros<<",\"results\":"<<copy->results;
        auto write=[&](const char* name,const auto& rows,Id count){
            out<<",\""<<name<<"\":[";
            const Id first=count>rows.size()?count-rows.size():0;
            for(Id i=first;i<count;++i){
                if(i!=first)out<<',';
                const auto& r=rows[i%rows.size()];
                if constexpr(std::is_same_v<std::decay_t<decltype(r)>,Row>)Write(out,r,nullptr);
                else Write(out,r.row,&r);
            }
            out<<']';
        };
        write("history",copy->history,copy->events);
        write("atZero",copy->zero,copy->zeros);
        write("atResult",copy->result,copy->results);
        out<<'}';return out.str();
    }
};
inline Journal journal;
}
