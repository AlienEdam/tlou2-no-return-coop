#pragma once
#include <array>
#include <atomic>
#include <algorithm>
#include <cstdint>
#include <vector>
#include "lib/method6/enemy/runner_combat.hpp"

namespace standalone::impact {
using Id=std::uint64_t;
enum class Role:unsigned {Unknown,Attacker,Defender,Either};
enum class Reason:unsigned {Unknown,Local,Partner,Changed,Unrelated,Nested,Unverified};
inline bool PersonalCue(bool pad,Id cue){
    if(!pad)return cue==nr_runner::Sid("camera-shake-melee-hit-b");
    return cue==nr_runner::Sid("melee-standing-attack-rumble-settings")||
        cue==nr_runner::Sid("melee-standing-finisher-strong-rumble-settings")||
        cue==nr_runner::Sid("melee-standing-bloater-rumble-settings");
}
struct Cast {
    std::array<Id,4> ids{},slots{};
    std::array<unsigned,4> generations{};
    std::array<Id,2> seats{};
    std::array<unsigned,2> lives{};
    Id action{},definition{},move{},row{};
    unsigned generation{};
    bool operator==(const Cast&)const=default;
};
inline Reason Decide(Role role,const Cast& original,const Cast& now,Id local,Id remote,bool nested,bool personal){
    if(!personal)return Reason::Unrelated;
    if(nested)return Reason::Nested;
    if(role==Role::Unknown||!local||!remote||remote==local)return Reason::Unknown;
    if(original!=now||!now.lives[0]||!now.lives[1]||!now.seats[0]||!now.seats[1]||
       now.seats[0]==now.seats[1])return Reason::Changed;
    for(auto who:now.ids)if(who==local)return Reason::Local;
    for(unsigned i=0;i<2;++i)if(now.ids[i]==remote&&(role==Role::Either||unsigned(role)==i+1))
        return now.slots[i]==now.seats[1]&&now.generations[i]==now.lives[1]?Reason::Partner:Reason::Changed;
    return Reason::Unknown;
}
struct Op {std::uint8_t code{},dest{},arg{},b{};unsigned upper{};};
static_assert(sizeof(Op)==8);
// Check the actual predicate, saved role operand, conditional edge and effect call.
// The high byte of a VM branch address lives in the fourth instruction byte.
template<class Script> Role Guard(const Script& s,unsigned work,unsigned call,Id command,unsigned argc,bool native){
    if((work!=6&&work!=12)||call<work+6||call>=s.count||argc>7||
       !s.Is(call,native?28:27,work,work,argc))return Role::Unknown;
    for(unsigned i=0;i<work;++i)if(!s.Is(i,67,i,49+i))return Role::Unknown;
    for(unsigned i=0;i<argc;++i)if(!s.Is(call-argc+i,67,49+i,work+1+i))return Role::Unknown;
    unsigned start=call-argc;
    while(start>work&&call-start<=24&&!s.Symbol(start,21,work,command))--start;
    if(start<=work||!s.Symbol(start,21,work,command))return Role::Unknown;
    const auto subject=[&](unsigned pc){
        Op arg{};
        if(!s.Symbol(pc,21,work,nr_runner::Sid("is-player?"))||!s.At(pc+1,arg)||
           arg.code!=67||arg.dest!=work+1||arg.b||(arg.arg!=1&&arg.arg!=2)||
           !s.Is(pc+2,67,49,work+1)||!s.Is(pc+3,28,work,work,1))return Role::Unknown;
        return static_cast<Role>(arg.arg);
    };
    const auto branch=[&](unsigned pc,unsigned opcode){
        Op op{};if(!s.At(pc,op)||op.code!=opcode||op.arg!=work)return 0u;
        return unsigned(op.dest)+256u*op.b;
    };
    for(unsigned pc=start;pc>work&&start-pc<48;){
        --pc;
        const auto who=subject(pc);if(who==Role::Unknown)continue;
        const auto end=branch(pc+4,47);
        if(end>call&&end<s.count){
            if(pc>=work+5&&branch(pc-1,46)==pc+4){
                const auto first=subject(pc-5);
                return first!=Role::Unknown&&first!=who?Role::Either:Role::Unknown;
            }
            return who;
        }
        // Short-circuit "player and not no-impact-rumble". On false the
        // predicate skips straight to the branch that omits the personal cue.
        if(end==pc+12&&branch(end,47)>call&&branch(end,47)<s.count&&
           s.Symbol(pc+5,21,work,nr_runner::Sid("melee-fact-get-bool"))&&
           s.Symbol(pc+7,74,work+2,nr_runner::Sid("no-impact-rumble"))&&s.Is(pc+11,48,work,work))
            return who;
        return Role::Unknown;
    }
    return Role::Unknown;
}
enum class Site:unsigned {Swing,Release,Hit,Script,Shake,Pad,Hud,Post,ControllerBefore,ControllerAfter,
    Set,Reset,Direct,Animated,Lock,Input,BeforeMix,Contribution,AfterMix,Render,Binding};
inline constexpr std::array Names{"swing","release","hit","script","shake","rumble","hud","post","controller-before",
    "controller-after","set","reset","direct","animated","lock","input","pre-mix","contribution","post-mix","render","binding"};
inline constexpr std::array Reasons{"unknown","local","partner-only","identity-changed","unrelated","nested-hit","unverified"};
struct Pose {std::array<float,3> position{};std::array<float,4> rotation{};float fov{};bool valid{},lens{};};
struct Row {
    Id serial{},tick{},us{},utc{},frame{},render{},gap{},request{},parent{},caller{},hit{},episode{},wire{},scope{},room{},run{};
    Id subject{},context{},manager{},target{},cue{},anchor{},result{},controller{},selector{},next{},function{},pc{},thread{};
    Cast cast{};
    std::array<unsigned,2> indices{~0u,~0u};
    unsigned index{~0u},direction{},seat{};
    Site site{};Role role{};Reason reason{};
    bool skipped{},host{},known{},stack{},matches{};
    float scale{},blend{},phase{};
    std::array<float,4> input{};
    Pose before{},after{};
};
// Two rolling banks. The closed bank stays readable while the next pre-roll
// accumulates. Switching to it costs no copying on the producer.
template<size_t N=4096> class Ring {
    struct Slot {std::atomic_flag busy{};Row row{};};
    struct Bank {std::array<Slot,N+3> slots{};Id count{},first{},until{},contact{};};
    struct Binding {Id scope{},action{},generation{},move{},episode{},wire{};unsigned direction{};};
    std::array<Binding,32> bindings_{};
    std::array<Bank,2> banks_{};
    std::atomic_flag writer_{};
    std::atomic<unsigned> selected_{};
    std::atomic<Id> begin_{},end_{},drops_{},rotations_{};
    Id serial_{},last_{};
    std::atomic<Id> windowVersion_{};
    bool Store(Slot& slot,const Row& row){
        if(slot.busy.test_and_set(std::memory_order_acquire)){++drops_;return false;}
        slot.row=row;slot.busy.clear(std::memory_order_release);return true;
    }
public:
    bool enabled{true};
    std::atomic<Id> renders{},requests{};
    void Put(Row row,bool trigger=false,bool contact=false,bool release=false){
        if(!enabled)return;
        if(writer_.test_and_set(std::memory_order_acquire)){++drops_;return;}
        if(row.cast.action&&row.cast.generation){
            auto& b=bindings_[(row.cast.action/16+row.cast.generation)%bindings_.size()];
            if(row.site==Site::Binding&&row.wire&&row.episode)
                b={row.scope,row.cast.action,row.cast.generation,row.cast.move,row.episode,row.wire,row.direction};
            else if(b.scope==row.scope&&b.action==row.cast.action&&b.generation==row.cast.generation&&
                    b.move==row.cast.move&&!row.episode){
                row.episode=b.episode;row.wire=b.wire;row.direction=b.direction;
            }
        }
        auto selected=selected_.load(std::memory_order_relaxed);
        const bool live=banks_[selected].first&&row.tick<=banks_[selected].until;
        const unsigned dest=live?selected:1-selected;
        auto& bank=banks_[dest];
        row.serial=++serial_;row.gap=row.tick>=last_&&last_?row.tick-last_:0;last_=row.tick;
        if(trigger)++windowVersion_;
        if(trigger&&!live){
            bank.first=row.tick;bank.contact=0;bank.until=row.tick+1500;
            Store(bank.slots[N],row);
            begin_.store(row.tick>500?row.tick-500:0);selected_.store(dest);
        }
        if(trigger||live){
            if(trigger)bank.until=(std::max)(bank.until,row.tick+1500);
            if(contact&&trigger&&!bank.contact&&Store(bank.slots[N+1],row))bank.contact=row.serial;
            if(release&&trigger)Store(bank.slots[N+2],row);
            end_.store(bank.until);
        }
        if(Store(bank.slots[bank.count%N],row)&&++bank.count>N)++rotations_;
        if(trigger)++windowVersion_;
        writer_.clear(std::memory_order_release);
    }
    struct Snapshot {Id begin{},end{},lost{},rotations{},readerSkips{};std::vector<Row> rows;};
    Snapshot Read(){
        Snapshot s{};s.lost=drops_.load();s.rotations=rotations_.load();
        const auto version=windowVersion_.load();
        if(version&1){++s.readerSkips;return s;}
        s.begin=begin_.load();s.end=end_.load();if(!s.end)return s;
        // A preceding fight can own the first part of this window.
        for(auto& bank:banks_)for(auto& slot:bank.slots){
            if(slot.busy.test_and_set(std::memory_order_acquire)){++s.readerSkips;continue;}
            auto row=slot.row;slot.busy.clear(std::memory_order_release);
            if(row.serial&&row.tick>=s.begin&&row.tick<=s.end)s.rows.push_back(row);
        }
        if(version!=windowVersion_.load()){s.rows.clear();++s.readerSkips;return s;}
        std::sort(s.rows.begin(),s.rows.end(),[](const auto& a,const auto& b){return a.serial<b.serial;});
        s.rows.erase(std::unique(s.rows.begin(),s.rows.end(),[](const auto& a,const auto& b){return a.serial==b.serial;}),s.rows.end());
        return s;
    }
};
inline Ring<> ring;
}
