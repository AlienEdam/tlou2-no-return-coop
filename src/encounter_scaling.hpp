#pragma once
#include "wave_spawns.hpp"
#include "boss_entry.hpp"
#include "arcade_arrivals.hpp"
#include "boss_phase.hpp"
#include "boss_schedule.hpp"
#include "run_progress.hpp"
#include "lib/run-join/encounter-start/start_core.hpp"
#include <charconv>
#include <atomic>
#include <climits>
#include <fstream>
#include <type_traits>
#include <sstream>

namespace standalone::encounter_scaling {
using Id=std::uint64_t;
using encounter_start::Sid;
struct Settings {
    unsigned capture{1},assault{1},cap{1},boss{1};
    float rate{1};
    unsigned holdout{1};
    bool operator==(const Settings&) const=default;
    bool Valid() const {
        for(auto n:{capture,assault,cap,boss,holdout})if(n<1||n>8)return false;
        return std::isfinite(rate)&&rate>=.25f&&rate<=8.f;
    }
};
#include "encounter_settings_history.inl"
inline constexpr Settings Defaults{2,2,2,2,2,2};
inline constexpr std::array<std::string_view,6> Keys{"CaptureEnemies","AssaultEnemiesPerWave","HuntedSpawnRate","HuntedActiveEnemyCap","BossHealth","HoldoutEnemiesPerWave"};
inline std::string_view Trim(std::string_view s){
    auto first=s.find_first_not_of(" \t\r\n");
    return first==s.npos?std::string_view{}:s.substr(first,s.find_last_not_of(" \t\r\n")-first+1);
}
inline bool SameName(std::string_view a,std::string_view b){
    auto lower=[](char c){return c>='A'&&c<='Z'?c+('a'-'A'):int(c);};
    return a.size()==b.size()&&std::equal(a.begin(),a.end(),b.begin(),[&](char x,char y){return lower(x)==lower(y);});
}
inline Settings Parse(std::istream& in){
    Settings result=Defaults;
    std::string line;
    bool first=true,section=false;
    while(std::getline(in,line)){
        std::string_view row=line;
        if(first&&row.starts_with("\xef\xbb\xbf"))row.remove_prefix(3);
        first=false;
        row=Trim(row.substr(0,row.find_first_of(";#")));
        if(row.empty())continue;
        if(row.front()=='['){
            section=row.back()==']'&&SameName(Trim(row.substr(1,row.size()-2)),"Encounters");
            continue;
        }
        auto split=row.find('=');
        if(!section||split==row.npos)continue;
        auto key=Trim(row.substr(0,split)),value=Trim(row.substr(split+1));
        const auto end=value.empty()?value.data():value.data()+value.size();
        if(SameName(key,Keys[2])){
            double number{};
            const auto parsed=value.empty()?std::from_chars_result{}:std::from_chars(value.data(),end,number,std::chars_format::fixed);
            result.rate=parsed.ptr==end&&!value.empty()&&parsed.ec==std::errc{}&&number>=.25&&number<=8?static_cast<float>(number):2.f;
        }else{
            unsigned* fields[]{&result.capture,&result.assault,nullptr,&result.cap,&result.boss,&result.holdout};
            for(unsigned i=0;i<Keys.size();++i)if(fields[i]&&SameName(key,Keys[i])){
                unsigned n{};const auto parsed=value.empty()?std::from_chars_result{}:std::from_chars(value.data(),end,n);
                *fields[i]=!value.empty()&&parsed.ptr==end&&parsed.ec==std::errc{}&&n>=1&&n<=8?n:2;
            }
        }
    }
    return result;
}
inline Id Pack(Settings s){
    return s.capture|(Id{s.assault}<<4)|(Id{s.cap}<<8)|(Id{s.boss}<<12)|(Id{std::bit_cast<std::uint32_t>(s.rate)}<<16)
           |(Id{s.holdout-1}<<48);
}
inline Settings Unpack(Id n){
    return {unsigned(n&15),unsigned((n>>4)&15),unsigned((n>>8)&15),unsigned((n>>12)&15),
            std::bit_cast<float>(static_cast<std::uint32_t>(n>>16)),1u+unsigned((n>>48)&7)};
}
inline unsigned RowWidth(Settings settings,Id mode,bool active){
    if(!active)return 0;
    switch(mode){
    case 0:return settings.assault>1?settings.assault:0;
    case 1:return settings.cap!=1||settings.rate!=1?1u:0u;
    case 2:return settings.holdout>1?settings.holdout:0;
    case 3:return settings.capture>1?settings.capture:0;
    default:return 0;
    }
}
struct RosterSize {unsigned total{};bool capped{};};
// 0 keeps the stock limit.
inline Id HoldoutAlive(Id stock,unsigned factor){
    return factor>1?(std::min)(stock*factor,Id{wave_spawns::Capacity}):0;
}
inline RosterSize Size(unsigned originals,unsigned factor,unsigned used){
    const auto remaining=wave_spawns::Capacity-(std::min)(used,wave_spawns::Capacity);
    const Id requested=Id{originals}*factor;
    return {static_cast<unsigned>((std::min)(requested,Id{remaining})),requested>remaining};
}
inline bool SameDoor(const wave_spawns::Point& anchor,const wave_spawns::Point& p){
    if(!wave_spawns::ValidPoint(anchor)||!wave_spawns::ValidPoint(p))return false;
    const float dx=p[0]-anchor[0],dz=p[2]-anchor[2];
    return dx*dx+dz*dz<=16.f&&std::abs(p[1]-anchor[1])<=1.5f;
}
// The spawn track supplies game time. Keep the fractional tick across stock clock
// beats; a full room or a missed update can never accumulate a burst.
struct HuntedClock {
    float previous{},rate{};double fraction{};int countdown{};
    bool Tick(float now,float speed,int seconds,bool room){
        if(!std::isfinite(now)||now<0||seconds<=0||speed==1||!room){
            *this={};return false;
        }
        const bool reset=rate!=speed||now<previous||seconds>countdown;
        if(reset)fraction=0;
        else fraction+=double(now-previous)*speed;
        previous=now;rate=speed;countdown=seconds;
        if(fraction<1)return false;
        fraction-=std::floor(fraction);return true;
    }
};
inline constexpr Id Width=Sid("nr-encounter-row-factor"),Limit=Sid("nr-encounter-row-limit"),
    Token=Sid("nr-encounter-roster-scope"),Continue=Sid("nr-encounter-roster-current"),Near=Sid("nr-encounter-door-near"),
    Rate=Sid("nr-hunted-rate"),Cap=Sid("nr-hunted-cap"),Tick=Sid("nr-hunted-tick"),Boss=Sid("nr-boss-factor"),
    ResetBoss=Sid("nr-boss-reset"),Secondary=Sid("nr-boss-secondary");
inline constexpr Id Marker=Sid("nr-encounter-authored-marker"),BeginGroup=Sid("nr-assault-scale-begin"),EndGroup=Sid("nr-assault-scale-end");
inline constexpr Id RecheckCap=Sid("nr-hunted-recheck-cap"),CapFactor=Sid("nr-hunted-cap-factor"),
                    Admit=Sid("nr-hunted-reinforcement-admission");
inline constexpr Id HoldoutTarget=Sid("nr-holdout-stock-target"),HoldoutGroup=Sid("nr-holdout-group-size");
inline constexpr Id HoldoutWait=Sid("nr-holdout-wait-for-peer");
inline constexpr Id HoldoutScope=Sid("nr-holdout-scope"),HoldoutGoal=Sid("nr-holdout-host-goal"),
    HoldoutProgress=Sid("nr-holdout-progress"),HoldoutSuccess=Sid("nr-holdout-success");
inline constexpr Id AwaitRun=Sid("nr-await-host-run");
inline constexpr Id Progress=Sid("nr-run-progress");
inline constexpr Id HoldoutCap=Sid("nr-holdout-alive-cap");
inline constexpr std::array Commands{HoldoutCap,Progress,AwaitRun,boss_schedule::Command,arcade::Select,arcade::Gate,arcade::Begin,arcade::Before,arcade::Append,theater::Open,theater::Before,theater::Append,boss_phase::Command,boss_setup::Setup,boss_setup::Readback,HoldoutScope,HoldoutGoal,HoldoutProgress,HoldoutSuccess,HoldoutWait,HoldoutTarget,HoldoutGroup,Width,Limit,Token,Continue,Near,Rate,Cap,Tick,Boss,ResetBoss,Secondary,Marker,BeginGroup,EndGroup,RecheckCap,CapFactor,Admit};
inline float Float(Id bits){return std::bit_cast<float>(static_cast<std::uint32_t>(bits));}
inline HuntedClock clock;
inline std::mutex clockLock;
inline std::atomic<bool> resetClock{};
inline std::atomic_flag bossEditing{};
inline boss_phase::Gate phases;
inline MotionSnapshot<boss_phase::Record> phaseReport;
struct BossEdit {
    bool entered{!bossEditing.test_and_set()};
    ~BossEdit(){if(entered)bossEditing.clear();}
};
inline bool huntedWasScaled{};
inline void ApplyClockReset(){
    if(resetClock.exchange(false)){clock={};huntedWasScaled=false;}
}
enum class RatStep : unsigned {Main=1,Carried,Detached,Split,Damage,MainDamage};
constexpr Id RatMain=Sid("npc-ratking-bloater-1"),RatCarried=Sid("npc-superstalker-3"),RatDetached=Sid("npc-superstalker-2");
struct Life {
    Id slot{},generation{};
    explicit operator bool()const{return slot&&generation;}
    bool operator==(const Life&)const=default;
};
struct Bodies {Life main{},carried{},detached{};};
struct Fight {
    unsigned factor{};
    std::array<unsigned,2> scaledMaximum{};
    boss_setup::Key owner{};
    Bodies bound{};
    bool mainVerified{},carriedVerified{};
    boss_setup::Key retired{};
    // These are actual stock setter readbacks, tied to the handles seen
    // before the calls. A split poll or a new body cannot create proof.
    void Verify(Id target,Life life,Id maximum,Id hp,float seenMaximum,float seenHp){
        if(owner.sub!=boss_setup::Rat||!life||!maximum||!hp||hp>maximum||
           seenMaximum!=float(maximum)||seenHp!=float(hp))return;
        if(target==RatMain&&bound.main==life)mainVerified=true;
        if(target==RatCarried&&bound.carried==life)carriedVerified=true;
    }
    unsigned RatFactor(const boss_setup::Decision& d,Id departed,Bodies b,RatStep step){
        const bool setup=step==RatStep::Main||step==RatStep::Carried;
        const bool signedRoom=d.matched&&d.rules.key.sub==boss_setup::Rat;
        if(signedRoom&&owner!=d.rules.key&&retired!=d.rules.key)*this={};
        if(owner&&owner.sub==boss_setup::Rat){
            const auto replaced=[](Life prior,Life now){return prior&&now&&prior!=now;};
            if(replaced(bound.main,b.main)||replaced(bound.carried,b.carried)||replaced(bound.detached,b.detached)){
                const auto key=owner;*this={};retired=key;
            }
        }
        if(signedRoom&&!setup&&!owner)return retired==d.rules.key?1:d.rules.health;
        if(signedRoom&&setup){
            ForRoom(d);
            if(step==RatStep::Main&&b.main)bound.main=b.main;
            if(step==RatStep::Carried&&b.carried)bound.carried=b.carried;
        }
        if(!signedRoom){
            if(!owner||owner.sub!=boss_setup::Rat||!departed||departed!=owner.attempt){
                if(departed&&departed!=owner.attempt)*this={};
                return 1;
            }
            if(setup||!mainVerified||!carriedVerified||!bound.main||!bound.carried||
               bound.main.slot==bound.carried.slot||b.main!=bound.main)return 1;
            // A released passenger can disappear. Transfer its role only
            // at the detached setter and keep checking that generation.
            if(step==RatStep::Split&&b.carried!=bound.carried)return 1;
            // Shared damage needs both operands. Cleanup and the inactive
            // reset use only the verified main after the other life ends.
            if(step==RatStep::Damage&&(bound.detached?b.detached!=bound.detached:b.carried!=bound.carried))return 1;
        }
        if(step==RatStep::Detached){
            if(!b.detached||b.detached.slot==b.main.slot)return 1;
            if(owner&&owner.sub==boss_setup::Rat)bound.detached=b.detached;
        }
        return factor?factor:1;
    }
    unsigned ForRoom(const boss_setup::Decision& decision){
        if(!decision.matched)return 1;
        if(decision.rules.key!=owner){
            *this={};
            owner=decision.rules.key;
        }
        return Factor(true,decision.rules.health);
    }
    unsigned Factor(bool boss,unsigned setting){
        if(!boss)return 1;
        if(!factor)factor=setting;
        return factor;
    }
    bool Secondary(unsigned which,float maximum,float hp){
        if(which>=scaledMaximum.size()||factor<2||!std::isfinite(maximum)||!std::isfinite(hp)||
           maximum<1||maximum>INT_MAX/double(factor)||hp<=0||hp>maximum||maximum==scaledMaximum[which])return false;
        scaledMaximum[which]=static_cast<unsigned>(maximum*factor);
        return true;
    }
};
inline Fight fight;
struct Doorways {
    std::mutex lock;
    Id scope{};std::array<Id,wave_spawns::Capacity> markers{};unsigned next{};
    void Mark(Id version,Id id){
        if(!id||!version)return;
        std::lock_guard g(lock);
        if(scope!=version){scope=version;markers={};next=0;}
        if(std::find(markers.begin(),markers.end(),id)==markers.end())markers[next++%markers.size()]=id;
    }
    bool Has(Id version,Id id){
        std::lock_guard g(lock);
        return id&&scope==version&&std::find(markers.begin(),markers.end(),id)!=markers.end();
    }
};
inline Doorways doorways;
inline Settings configured=Defaults;
inline constexpr unsigned HuntedRule=1,ResetRule=2,RosterRule=4;
inline std::atomic<unsigned> blockedManagers{};
inline std::atomic<Id> activeRuleScope{},observedRuleMode{};
inline void ObserveMode(Id scope,unsigned mode){
    if(scope&&scope<=UINT64_MAX/8&&mode<=4)
        observedRuleMode.store(scope*8+mode+1,std::memory_order_release);
}
inline bool CanApplyRules(){
    const unsigned failures=blockedManagers.load(std::memory_order_acquire);
    if(!failures)return true;
    const auto scope=activeRuleScope.load(),seen=observedRuleMode.load();
    if(!scope||seen/8!=scope)return false;
    switch(seen%8){
    case 2:return !(failures&(HuntedRule|ResetRule|RosterRule)); // Hunted
    case 1:case 3:case 4:return !(failures&(ResetRule|RosterRule)); // Assault, Holdout or Capture
    case 5:return !(failures&~HuntedRule); // Boss encounter
    default:return false;
    }
}
struct Lease {
    std::mutex lock;
    Settings settings{};
    Id until{};
    bool scaleHoldoutGoal{};
    void Set(Settings s,Id expiry,bool goal=false){
        std::lock_guard g(lock);settings=s;until=expiry;scaleHoldoutGoal=goal;
    }
    Id HoldoutGoal(Id stock,Id now){
        std::lock_guard g(lock);
        if(stock>INT_MAX||!scaleHoldoutGoal||!CanApplyRules()||now>=until||settings.holdout<=1)return 0;
        return (std::min)(stock*settings.holdout,Id{wave_spawns::Capacity});
    }
    Settings At(Id now){std::lock_guard g(lock);return CanApplyRules()&&until&&now<until?settings:Settings{};}
};
struct RuleFailure {
    const char* manager{};const char* state{};const char* track{};unsigned action{};
    const char* reason{};Id expected{},observed{};
    bool operator==(const RuleFailure&)const=default;
};
inline std::mutex failuresLock;
inline RuleFailure firstFailure{},lastFailure{};
inline std::atomic<unsigned> overlayRefusals{};
inline void WriteFailure(std::ostream& out,const RuleFailure& f){
    if(!f.manager){out<<"null";return;}
    out<<"{\"manager\":\""<<f.manager<<"\",\"state\":\""<<f.state<<"\",\"track\":\""<<f.track
       <<"\",\"action\":"<<f.action<<",\"reason\":\""<<f.reason<<"\",\"expected\":"<<f.expected
       <<",\"observed\":"<<f.observed<<'}';
}
inline Lease effective;
#include "hunted_encounter.inl"
inline std::atomic<unsigned> cappedGroups{},lastRequested{},lastAllowed{};
inline void RecordCap(Id requested,unsigned allowed){
    ++cappedGroups;lastRequested=static_cast<unsigned>((std::min)(requested,Id{UINT32_MAX}));lastAllowed=allowed;
}
struct Admission {
    Id scope{},tick{},base{},live{},effective{},factor{};
    bool host{};
    bool Extra()const{return live>=base&&live<effective;}
};
// One sample per stock spawn-track comparison. The wave request can occur
// later, so take a separate live census there without changing its decision.
struct HuntedCounts {
    Id scope{},tick{},base{},factor{},cap{},live{},maximum{},ticks{},over{},admitted{},atLimit{},lastAdmissionLive{},lastAdmissionCap{};
    void Observe(const Admission& a,bool request){
        if(!a.host||!a.scope||!a.base||a.base>INT_MAX||a.live>INT_MAX||!a.factor||a.factor>8||
           a.effective!=(std::min)(Id{INT_MAX},a.base*a.factor))return;
        if(scope!=a.scope){*this={};scope=a.scope;}
        maximum=(std::max)(maximum,a.live);
        if(request){
            ++admitted;atLimit+=a.live>=a.effective;
            lastAdmissionLive=a.live;lastAdmissionCap=a.effective;
        }else{
            tick=a.tick;base=a.base;factor=a.factor;cap=a.effective;live=a.live;
            ++ticks;over+=live>cap;
        }
    }
};
inline std::atomic<bool> traceHunted{true};
inline std::mutex censusLock;
inline HuntedCounts census{};
inline std::atomic<Id> missedCensus{};
inline void Census(const Admission& a,bool request){
    if(!a.host||!traceHunted)return;
    std::unique_lock lock(censusLock,std::try_to_lock);
    if(!lock){++missedCensus;return;}
    census.Observe(a,request);
}
inline void CensusJson(std::ostream& out,Id activeHostScope){
    HuntedCounts c;
    {std::lock_guard lock(censusLock);c=census;}
    out<<",\"huntedHost\":";
    if(!traceHunted||!c.scope||c.scope!=activeHostScope){out<<"null";return;}
    out<<"{\"scope\":"<<c.scope;
    const auto comparison=[&](const char* key,Id value){
        out<<",\""<<key<<"\":";
        if(c.ticks)out<<value;else out<<"null";
    };
    comparison("tick",c.tick);comparison("stockCap",c.base);comparison("factor",c.factor);
    comparison("effectiveCap",c.cap);comparison("liveHostiles",c.live);
    out<<",\"maxSeen\":"<<c.maximum<<",\"ticks\":"<<c.ticks<<",\"ticksOverCap\":"<<c.over
       <<",\"spawnsAdmitted\":"<<c.admitted<<",\"spawnsAdmittedAtOrOverCap\":"<<c.atLimit
       <<",\"lastAdmissionLive\":"<<c.lastAdmissionLive<<",\"lastAdmissionCap\":"<<c.lastAdmissionCap
       <<",\"missedSinceLaunch\":"<<missedCensus.load()<<'}';
}
inline std::mutex admissionLock;
inline std::array<Admission,128> admissions{};
inline Id admissionCount{};
inline void RecordAdmission(Admission a){
    if(!a.scope||!a.tick||!a.factor||a.factor>8||!a.base||a.base>INT_MAX||a.live>=a.effective||
       a.effective!=(std::min)(Id{INT_MAX},a.base*a.factor))return;
    std::lock_guard g(admissionLock);admissions[admissionCount++%admissions.size()]=a;
}
inline void Json(std::ostream& out,Id now,Id activeHostScope=0){
    const auto s=effective.At(now);
    out<<"{\"CaptureEnemies\":"<<s.capture<<",\"AssaultEnemiesPerWave\":"<<s.assault
       <<",\"HoldoutEnemiesPerWave\":"<<s.holdout
       <<",\"HuntedSpawnRate\":"<<s.rate<<",\"HuntedActiveEnemyCap\":"<<s.cap<<",\"BossHealth\":"<<s.boss
       <<",\"cappedGroups\":"<<cappedGroups.load()<<",\"lastCappedRequest\":"<<lastRequested.load()
       <<",\"lastCappedTotal\":"<<lastAllowed.load()<<",\"refusedSchemas\":"<<overlayRefusals.load();
    const auto phase=phaseReport.Load();
    out<<",\"bossPhase\":";boss_phase::Write(out,phase);
    RuleFailure firstSchema,lastSchema;
    {std::lock_guard g(failuresLock);firstSchema=firstFailure;lastSchema=lastFailure;}
    {out<<",\"firstSchemaFailure\":";WriteFailure(out,firstSchema);
     out<<",\"lastSchemaFailure\":";WriteFailure(out,lastSchema);}
    decltype(admissions) rows;
    Id count{};
    {std::lock_guard g(admissionLock);rows=admissions;count=admissionCount;}
    {const auto first=count>rows.size()?count-rows.size():0;
     out<<",\"admissionsDropped\":"<<first<<",\"reinforcementAdmissions\":[";
     for(Id i=first;i<count;++i){
         const auto& a=rows[i%rows.size()];if(i!=first)out<<',';
         out<<"{\"scope\":"<<a.scope<<",\"tick\":"<<a.tick<<",\"host\":"<<(a.host?"true":"false")
            <<",\"baseCap\":"<<a.base<<",\"liveCount\":"<<a.live<<",\"factor\":"<<a.factor
            <<",\"effectiveCap\":"<<a.effective<<",\"usedExtraCapacity\":"<<(a.Extra()?"true":"false")<<'}';
     }out<<']';}
    CensusJson(out,activeHostScope);hunted.Json(out);history.Json(out);boss_setup::entry.Json(out);theater::arrivals.Json(out);arcade::arrivals.Json(out);boss_schedule::channel.Json(out);out<<'}';
}
}
