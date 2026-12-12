#pragma once
#include <memory>
#include "wave_spawns.hpp"
#include "wave_roster.hpp"
#include <array>
#include <atomic>
#include <mutex>
#include <sstream>

namespace standalone::wave_test {
using Id=std::uint64_t;
using Scope=wave_spawns::Scope;
using Counts=std::array<std::uint8_t,5>;
using encounter_start::Sid;
inline constexpr std::array Names{"Runner","Stalker","Clicker","Shambler","Bloater"};
inline constexpr Id Member=Sid("nr-test-eligible-wave-member"),Finished=Sid("nr-test-wave-roster-finished");
inline std::atomic<bool> ready{},invalidConfiguration{};
inline Counts configured{}; // Written once, before gameplay/network hooks are installed.
inline bool Valid(Counts c){unsigned sum{};for(auto v:c)sum+=v;return sum<=wave_spawns::Capacity;}
using wave_roster::Type;
inline constexpr Id Open=Sid("nr-test-open-wave-roster"),Collect=Sid("nr-test-read-wave-pool"),
                    Next=Sid("nr-test-next-wave-row"),Admit=Sid("nr-test-admit-loaded-row"),
                    BeforeSpawn=Sid("nr-test-check-wave-spawn");
struct Selection {
    Scope scope{};Counts effective{},admitted{};bool finished{};
    Id ticket{},schemaArray{};bool donors{};wave_roster::Plan plan;
    std::array<Id,5> recipes{};Counts fromPool{},assetFailed{},unsignedRecipe{};
    std::array<wave_roster::Proof,5> refusal{};
    std::array<unsigned,5> birthRefused{};
    Id pending{};bool pendingDonor{};
    unsigned MemberCount(Scope room,unsigned wave,Counts setting,Id schema){
        if(!room||wave!=1||scope!=room||effective!=setting||setting==Counts{}||!Valid(setting))return 0;
        const auto type=Type(schema);
        if(type>=setting.size()||admitted[type])return 1;
        admitted[type]=setting[type];return 1u+admitted[type];
    }
    Id NextRow(wave_roster::VmMember& copy){
        pending=0;
        while(plan.next<plan.rows.size()){
            const auto& c=plan.rows[plan.next++];const auto type=Type(c.schema);
            if(type>=effective.size()||admitted[type]||!effective[type])continue;
            pending=c.schema;pendingDonor=c.donor;return copy.Set(c);
        }
        return 0;
    }
    unsigned AdmitRow(Id schema,Id recipe,wave_roster::Proof proof,unsigned signedCount=wave_spawns::Capacity){
        const auto type=Type(schema);
        if(!pending||schema!=pending||type>=effective.size()||admitted[type])return 0;
        pending=0;
        if(!signedCount){unsignedRecipe[type]=1;return 0;}
        if(!recipe||proof!=wave_roster::Proof::Ready){
            assetFailed[type]=1;refusal[type]=recipe?proof:wave_roster::Proof::MissingSpawner;return 0;
        }
        recipes[type]=recipe;fromPool[type]=pendingDonor;
        return admitted[type]=static_cast<std::uint8_t>(std::min<unsigned>(signedCount,effective[type]));
    }
};
inline Selection selection;
inline std::mutex mutex;
inline void Begin(Scope scope,Counts effective){
    if(scope!=selection.scope)selection={scope,effective};
}
inline Counts ForScope(Scope scope){
    std::lock_guard lock(mutex);return scope&&selection.scope==scope?selection.effective:Counts{};
}
inline const char* Result(const Selection& s,unsigned i){
    if(!s.effective[i])return "off";
    if(s.admitted[i])return s.fromPool[i]?"encounter roster":"wave one";
    if(!s.finished)return "pending";
    if(s.assetFailed[i])return wave_roster::ProofName[static_cast<unsigned>(s.refusal[i])];
    if(s.unsignedRecipe[i])return "no matching signed host birth";
    if(s.plan.incomplete)return "roster data unavailable";
    if(!s.plan.seen[i])return s.donors?"absent from encounter roster":"absent from wave one";
    return "excluded by retail spawn tags";
}
inline std::string Json(){
    struct Snapshot {
        decltype(selection) current;
    };
    auto snapshot=std::make_unique<Snapshot>();
    {
        std::lock_guard lock(mutex);
        snapshot->current=selection;
    }
    std::ostringstream out;
    out<<"{\"rosterOverlayReady\":"<<ready.load()<<",\"invalidConfiguration\":"<<invalidConfiguration.load()
       <<",\"run\":"<<snapshot->current.scope.run<<",\"encounter\":"<<snapshot->current.scope.encounter
       <<",\"filterComplete\":"<<snapshot->current.finished<<",\"searchedEncounterRosters\":"<<snapshot->current.donors<<",\"types\":{";
    for(unsigned i=0;i<Names.size();++i){
        if(i)out<<',';out<<'"'<<Names[i]<<"\":{\"requested\":"<<unsigned(snapshot->current.effective[i])
            <<",\"admitted\":"<<unsigned(snapshot->current.admitted[i])<<",\"unavailable\":"
            <<(snapshot->current.finished&&snapshot->current.effective[i]>snapshot->current.admitted[i]?"true":"false")
            <<",\"result\":\""<<Result(snapshot->current,i)<<"\",\"constructorRefusals\":"<<snapshot->current.birthRefused[i]
            <<",\"lastConstructorRefusal\":\""<<(snapshot->current.birthRefused[i]?wave_roster::ProofName[static_cast<unsigned>(snapshot->current.refusal[i])]:"")<<"\"}";
    }
    return out.str()+"}}";
}
}
