#pragma once
#include "../src/capture_events.hpp"
#include "../src/lib/enemy/types.hpp"
#include <fstream>

namespace capture_event_tests {
namespace ce=standalone::capture_events;
namespace aw=standalone::assault_waves;
using ce::Id;
using ce::Outcome;
struct Life {
    nr_enemy::Key key{};
    Id peer{},dead{};
    unsigned generation{};
    int before{-1},after{-1};
    bool operator==(const Life&)const=default;
};
struct Roster {
    std::vector<Life> rows;
    bool busy{};
    template<class Visit> bool TryCaptureRoster(unsigned run,unsigned encounter,Visit visit)const{
        if(busy)return false;
        for(const auto& l:rows){
            Check(l.key.run==run&&l.key.encounter==encounter,"Capture actor belongs to current scope");
            nr_enemy::View v{};v.key=l.key;v.paired=true;v.peerId=l.peer;v.killed=true;v.sampled=l.dead;
            visit(v,l.generation,false,l.dead,1,false);
        }
        return true;
    }
};
inline void Units(){
    const auto prev=standalone::trace_options::wave;
    standalone::trace_options::wave=true;
    auto log=std::make_unique<ce::Journal>();
    const aw::Room room{{3,9,2,1},85,false};
    Roster roster{{{{2,1,8,91,71,4},74,121,17}}};
    log->Mark(4,room,100);
    const std::array<Id,7> args{85,17,0x10000,0x20000,0x30000,0x40000,0};
    const auto read=[](Id p,encounter_start::Box& b){
        b={p==0x10000?0:UINT64_MAX,0,encounter_start::IntTag,0};
        if(p==0x30000)b.tag=encounter_start::BoolTag;
        return p!=0x40000;
    };
    auto s=ce::Decode(ce::Source::Hud,args.size(),args,read);
    Check(s.symbol==85&&s.widget==17&&s.values[0]==0&&s.values[1]==-1&&!s.values[2]&&!s.values[3]&&!s.values[4],
          "Capture records known integer boxes and explicit unknowns");
    log->Note(5,120,s,roster);
    for(unsigned i=0;i<200;++i)log->Note(4,121+i,s,roster);
    roster.busy=true;
    s.symbol=87;log->Note(4,321,s,roster);
    s.source=ce::Source::Banner;s.outcome=Outcome::CompleteBanner;
    log->Note(4,330,s,roster);
    for(unsigned i=0;i<1024;++i)log->Note(4,340+i,{ce::Source::Broadcast,200+i},roster);
    const auto text=log->Json();
    Check(text.find("\"events\":1025,\"zeros\":2,\"results\":1")!=std::string::npos&&
          text.find("\"serial\":773,")!=std::string::npos&&text.find("\"serial\":5,")==std::string::npos&&
          text.find("\"generation\":17")!=std::string::npos&&text.find("\"lives\":null")!=std::string::npos&&
          text.find("\"banner\":87")!=std::string::npos,"bounded history preserves zero and result on overflow or busy roster");
    standalone::trace_options::wave=false;
    log->Note(4,1500,s,roster);
    Check(!log->Active(4)&&text==log->Json(),"disabled trace cannot affect a call");
    standalone::trace_options::wave=prev;
    std::cout<<"PASS r776 Capture changed values, unknown reads, scoped actor keys and bounded overflow\n";
}
// A private table contains only signed life keys, recorded HP when available
// and local outcome times. Unknown widget arguments are an explicit control.
inline void Archive(const char* input,const char* output){
    std::ifstream in(input);std::ofstream out(output);
    auto log=std::make_unique<ce::Journal>();
    const bool previous=standalone::trace_options::wave;
    for(unsigned run:{2u,4u}){
        aw::Room room{};auto& k=room.scope;
        unsigned n{},score{};Id start{},banner{},complete{},credit{},scoreAt{};
        in>>k.host>>k.guest>>k.run>>k.encounter>>room.map>>n>>start>>banner>>complete>>credit>>scoreAt>>score;
        Check(in&&run==k.run&&n==(run==2?10u:14u)&&start<banner&&banner<complete&&complete<=credit,"Capture timeline");
        Roster roster;
        for(unsigned i=0;i<n;++i){
            Life l{};l.key.run=k.run;l.key.encounter=k.encounter;l.key.book=run;
            in>>l.key.spawner>>l.key.occurrence>>l.key.id>>l.peer>>l.generation>>l.dead>>l.before>>l.after;
            Check(in&&l.key&&l.generation&&l.dead<banner,"life settled before banner");
            roster.rows.push_back(l);
        }
        const auto original=roster.rows;
        const auto call=[&](bool trace){
            standalone::trace_options::wave=trace;
            log->Mark(run,room,start);
            std::vector<Id> sent;
            for(const auto& l:roster.rows){
                encounter_start::Box box{0,0,encounter_start::IntTag,0};
                std::array<Id,3> args{91,77,reinterpret_cast<Id>(&box)};
                const auto before=args;
                if(log->Active(run)){
                    const auto signal=ce::Decode(ce::Source::Hud,args.size(),args,
                        [](Id p,auto& b){return native_join::native::Read(p,b);});
                    log->Note(run,l.dead,signal,roster);
                }
                Check(args==before&&!box.payload&&box.tag==encounter_start::IntTag,"unidentified counter is observational");
                sent.insert(sent.end(),{args[0],args[1],box.payload,l.key.id,l.dead,Id(l.before),Id(l.after)});
            }
            auto event=[&](ce::Source type,Id tick,Id symbol,Outcome kind,unsigned value=0){
                ce::Signal signal{type,symbol};signal.outcome=kind;
                if(kind==Outcome::Score)signal.values[0]=static_cast<int>(value);
                log->Note(run,tick,signal,roster);
                sent.insert(sent.end(),{tick,symbol,value});
            };
            event(ce::Source::Banner,banner,encounter_start::Sid("ENCOUNTER_MISSION_COMPLETE"),Outcome::CompleteBanner);
            event(ce::Source::OutcomeEvent,complete,encounter_start::Sid("encounter-complete"),Outcome::Complete);
            event(ce::Source::OutcomeEvent,credit,encounter_start::Sid("rogue-encounter-complete"),Outcome::Credited);
            event(ce::Source::OutcomeEvent,scoreAt,encounter_start::Sid("current-encounter-score"),Outcome::Score,score);
            return sent;
        };
        const auto stock=call(false);const auto observed=call(true);
        Check(stock==observed&&roster.rows==original,"Capture arguments, HP, banner order, credit and score match");
    }
    standalone::trace_options::wave=previous;
    out<<log->Json();Check(bool(out),"Capture replay output");
    std::cout<<"PASS r776 both Capture recordings with 24 life keys and unchanged outcome inputs\n";
}
}
