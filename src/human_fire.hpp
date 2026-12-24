#pragma once
#include "enemy_evaluation_core.hpp"
#include "runner_approach.hpp"
#include <limits>

namespace standalone::human_fire {
namespace ev=r21_enemy_evaluation;
using Id=std::uint64_t;
using Ptr=std::uintptr_t;
using Tick=std::int64_t;
constexpr Tick Never=-0x4000000000000000LL;
enum class Stage : unsigned { Poll,Search,Motion,Gate,Attempt,Emit,Count };
enum class Search : unsigned { Unknown,Absent,Listed,Unresolved,NonEntity,Filtered,Ineligible,Rejected,Rated,Ambiguous };
struct Candidate {
    Id id{};unsigned generation{};
    int contact{-1},level{-1},los{-1},forceMiss{-1},seenNow{-2};
    long mm{-1};
    Tick seen{Never},heard{Never};
    bool clocks{};
    Search search{};
    float score{};
    const char* Last()const{
        if(!clocks)return "unknown";
        if(seen==heard)return seen==Never?"none":"tie";
        return seen>heard?"seen":"heard";
    }
    void Rate(float value){
        if(search==Search::Ambiguous)return;
        if(!std::isfinite(value)){search=Search::Unknown;return;}
        if(value==-(std::numeric_limits<float>::max)()){search=Search::Rejected;return;}
        search=Search::Rated;score=value;
    }
};
struct Decision {
    runner_approach::Subject life{};
    Id frame{},at{},order{},target{},preferred{},aimed{},serial{},attempt{},move{};
    unsigned generation{},aimGeneration{},mode{},count{};
    Stage stage{};
    Candidate p1{},p2{};
    // -2 skipped, -1 unavailable. A non-player target is 3. Results are native values,
    // so obstruction and forced miss are vetoes while visibility and facing are passes.
    int selected{-1},preference{-1},contactTarget{-1},checked{-2},context{-2},input{-2},shield{-2},finalSeat{-2},canonical{-2};
    int obstruction{-2},visibility{-2},threshold{-2},forced{-2},facing{-2},result{-2},emissions{-2};
    bool Valid()const{
        return life.host&&life.hostBoot&&life.guestBoot&&life.hostBoot!=life.guestBoot&&life.run&&life.encounter&&
            life.book&&life.spawner&&life.hostId&&life.guestId&&generation&&at&&frame&&stage<Stage::Count&&
            p1.id==ev::PlayerId&&p2.id==ev::PartnerId&&p1.generation&&p2.generation;
    }
    bool SameFrame(const Decision& b)const{
        return frame&&frame==b.frame&&generation==b.generation&&life==b.life&&
            p1.generation==b.p1.generation&&p2.generation==b.p2.generation;
    }
    int Seat(Id id)const{return !id?0:id==p1.id?1:id==p2.id?2:3;}
    void Poll(const runner_approach::HumanPoll& poll){
        selected=poll.state.target;target=poll.state.targetId;move=poll.state.move;
        p1.seenNow=poll.state.see1;p2.seenNow=poll.state.see2;p1.mm=poll.d1;p2.mm=poll.d2;
    }
};
inline void (*observePoll)(Ptr,const runner_approach::HumanPoll&){};

// A local context read alone is insufficient. Require both the actual operand
// of this call and a fresh, unambiguous selection on the same living shooter.
inline Ptr Participant(Ptr stock,const ev::Subject& entered,const ev::Subject& current,
                       const Decision& row,Ptr operand,bool verified){
    if(!verified||!row.Valid()||row.selected!=2||row.contactTarget!=2||operand!=entered.partner.body||
       row.target!=entered.partner.id||row.generation!=entered.enemy.generation||row.life.hostId!=entered.enemy.id||
       row.p1.generation!=entered.host.generation||row.p2.generation!=entered.partner.generation||
       (row.stage!=Stage::Gate&&row.stage!=Stage::Motion))return stock;
    return ev::SelectPlayer(ev::PlayerId,stock,entered,current,2);
}

inline const char* SearchName(Search search){
    constexpr const char* names[]{"unknown","absent","listed","unresolved","nonEntity","filtered","ineligible","veto","rated","ambiguous"};
    return names[unsigned(search)];
}
inline const char* GateName(int code){
    switch(code){
    case 1:return "action/weapon";
    case 2:return "controller";
    case 4:return "eligible";
    case 5:return "weapon/target/range";
    case 6:return "facing";
    case 7:return "threshold/forced miss/shield";
    case 8:return "aim/timing";
    case 9:return "contact/obstruction/visibility";
    case 10:case 11:return "state";
    case 12:return "disabled";
    case 13:return "action/timer";
    case 14:return "setup/target";
    default:return "unknown";
    }
}
inline void WriteCandidate(std::ostream& out,const Candidate& c){
    out<<"{\"id\":"<<c.id<<",\"generation\":"<<c.generation<<",\"contact\":"<<c.contact<<",\"level\":"<<c.level
       <<",\"los\":"<<c.los<<",\"forceMiss\":"<<c.forceMiss<<",\"seenNow\":"<<c.seenNow<<",\"mm\":"<<c.mm
       <<",\"lastStimulus\":\""<<c.Last()<<"\",\"search\":\""<<SearchName(c.search)<<'"';
    if(c.clocks){
        if(c.seen!=Never)out<<",\"seenTick\":"<<c.seen;
        if(c.heard!=Never)out<<",\"heardTick\":"<<c.heard;
    }
    if(c.search==Search::Rated)out<<",\"rating\":"<<c.score;
    out<<'}';
}
inline void WriteDecision(std::ostream& out,const Decision& d){
    constexpr const char* names[]{"poll","search","motion","eligibility","attempt","weapon"};
    const auto& l=d.life;
    out<<"{\"order\":"<<d.order<<",\"at\":"<<d.at<<",\"frame\":"<<d.frame<<",\"stage\":\""<<names[unsigned(d.stage)]
       <<"\",\"hostBoot\":"<<l.hostBoot<<",\"guestBoot\":"<<l.guestBoot<<",\"run\":"<<l.run<<",\"encounter\":"<<l.encounter
       <<",\"book\":"<<l.book<<",\"spawner\":"<<l.spawner<<",\"occurrence\":"<<l.occurrence<<",\"hostId\":"<<l.hostId
       <<",\"guestId\":"<<l.guestId<<",\"generation\":"<<d.generation<<",\"selected\":"<<d.selected<<",\"targetId\":"<<d.target
       <<",\"contactTarget\":"<<d.contactTarget<<",\"preference\":"<<d.preference<<",\"preferredId\":"<<d.preferred<<",\"p1\":";
    WriteCandidate(out,d.p1);out<<",\"p2\":";WriteCandidate(out,d.p2);
    if(d.stage==Stage::Poll)out<<",\"move\":"<<d.move;
    if(d.stage==Stage::Search)out<<",\"candidateCount\":"<<d.count;
    if(d.stage==Stage::Gate||d.stage==Stage::Motion){
        out<<",\"mode\":"<<d.mode<<",\"checked\":"<<d.checked<<",\"result\":"<<d.result<<",\"contextPlayer\":"<<d.context;
        if(d.stage==Stage::Motion)out<<",\"inputPlayer\":"<<d.input;
        else out<<",\"fire\":\""<<GateName(d.result)<<"\",\"obstructed\":"<<d.obstruction<<",\"visibility\":"<<d.visibility
                <<",\"threshold\":"<<d.threshold<<",\"forcedMiss\":"<<d.forced<<",\"facing\":"<<d.facing<<",\"shieldPlayer\":"<<d.shield;
    }
    if(d.stage==Stage::Attempt)out<<",\"explicit\":"<<d.checked<<",\"returnByte\":"<<d.result<<",\"weaponCalls\":"<<d.emissions;
    if(d.stage==Stage::Attempt||d.stage==Stage::Emit)out<<",\"attempt\":"<<d.attempt;
    if(d.stage==Stage::Emit)out<<",\"shot\":"<<d.serial<<",\"aimedSeat\":"<<d.finalSeat<<",\"aimedId\":"<<d.aimed
        <<",\"aimedGeneration\":"<<d.aimGeneration<<",\"canonicalSlot\":"<<d.canonical;
    out<<'}';
}

// Preserve seat-specific losses after the detailed rows have rotated out.
// A gate belongs to its selected seat. A weapon call belongs to its aimed seat.
struct Totals {
    std::array<Id,16> gates{};
    std::array<Id,unsigned(Search::Ambiguous)+1> searches{};
    Id weapons{};
    void Write(std::ostream& out)const{
        out<<"{\"weaponCalls\":"<<weapons<<",\"gateCodes\":[";
        for(unsigned i=0;i<gates.size();++i){if(i)out<<',';out<<gates[i];}
        out<<"],\"search\":{";
        for(unsigned i=0;i<searches.size();++i){if(i)out<<',';out<<'"'<<SearchName(Search(i))<<"\":"<<searches[i];}
        out<<"}}";
    }
};
// One partition per stage so a busy search or a per-frame veto cannot erase
// weapon calls. Never infer a shot from a successful predicate or from time.
template<std::size_t N=96> class Journal {
    static constexpr auto Stages=unsigned(Stage::Count);
    std::mutex mutex_;
    std::array<std::array<Decision,N>,Stages> data_{};
    std::array<Id,Stages> counts_{};
    std::array<Id,16> gates_{};
    Totals p1_{},p2_{};
    Id total_{},input_{},shield_{},noCall_{};
    std::atomic<Id> missed_{};
public:
    void Miss(){++missed_;}
    bool Record(Decision d){
        if(!d.Valid()){Miss();return false;}
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(!lock){Miss();return false;}
        d.order=++total_;
        const auto stage=unsigned(d.stage);
        data_[stage][counts_[stage]++%N]=d;
        if(d.stage==Stage::Gate){
            const unsigned index=unsigned(d.result)<15?unsigned(d.result):15;
            ++gates_[index];
            if(d.selected==1)++p1_.gates[index];
            if(d.selected==2)++p2_.gates[index];
        }
        if(d.stage==Stage::Search){
            ++p1_.searches[unsigned(d.p1.search)];++p2_.searches[unsigned(d.p2.search)];
        }
        if(d.stage==Stage::Emit){
            if(d.finalSeat==1)++p1_.weapons;
            if(d.finalSeat==2)++p2_.weapons;
        }
        if(d.stage==Stage::Attempt&&!d.emissions)++noCall_;
        if(d.context==1&&d.input==2)++input_;
        if(d.context==1&&d.shield==2)++shield_;
        return true;
    }
    void Write(std::ostream& out){
        std::vector<Decision> rows;rows.reserve(N*Stages);
        decltype(counts_) counts{};decltype(gates_) gates{};Id total{},missed{},input{},shield{},noCall{};
        Totals first{},second{};
        {
            std::lock_guard lock(mutex_);
            counts=counts_;gates=gates_;total=total_;missed=missed_.load();input=input_;shield=shield_;noCall=noCall_;
            first=p1_;second=p2_;
            for(unsigned i=0;i<Stages;++i)
                for(Id j=0;j<(std::min)(Id{N},counts[i]);++j)rows.push_back(data_[i][j]);
        }
        std::sort(rows.begin(),rows.end(),[](const Decision& a,const Decision& b){return a.order<b.order;});
        out<<"{\"capacityPerStage\":"<<N<<",\"total\":"<<total<<",\"missed\":"<<missed<<",\"evicted\":"<<total-rows.size()
           <<",\"polls\":"<<counts[0]<<",\"searches\":"<<counts[1]<<",\"motionChecks\":"<<counts[2]<<",\"eligibilityChecks\":"<<counts[3]
           <<",\"attempts\":"<<counts[4]<<",\"weaponCalls\":"<<counts[5]<<",\"attemptsWithoutWeapon\":"<<noCall
           <<",\"p2InputReads\":"<<input<<",\"p2ShieldReads\":"<<shield<<",\"gateCodes\":[";
        bool comma=false;for(auto n:gates){if(comma)out<<',';out<<n;comma=true;}
        out<<"],\"p1Totals\":";first.Write(out);out<<",\"p2Totals\":";second.Write(out);
        out<<",\"rows\":[";comma=false;for(const auto& row:rows){if(comma)out<<',';WriteDecision(out,row);comma=true;}
        out<<"]}";
    }
};
}
