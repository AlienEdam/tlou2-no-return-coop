#pragma once
#include "lib/method6/enemy/clip_packages.hpp"
#include "lib/method6/action-follow/look_catalog.hpp"
#include "player_draw_evidence.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstdint>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <string_view>

namespace standalone::partner_packages {
using Id=std::uint64_t;
inline std::atomic<bool> enabled{true};
struct Package { const char* name{}; unsigned kib{}; };
inline Package ExactPackage(Id clip,unsigned source){
    using namespace nr_clip_packages;
    auto at=std::lower_bound(Clips,Clips+EntryCount,clip);
    for(;at!=Clips+EntryCount&&*at==clip;++at){
        auto i=at-Clips;
        if(Namespaces[i]==source){auto index=Packages[i];return {Names[index],Kilobytes[index]};}
    }
    return {};
}
// A role demand carries a clip name and the drawing rig, which may differ
// from the author's namespace. Only acquire a bank when the catalog agrees.
inline Package RolePackage(Id clip,unsigned receiver){
    if(const auto exact=ExactPackage(clip,receiver);exact.name)return exact;
    using namespace nr_clip_packages;
    const auto first=std::lower_bound(Clips,Clips+EntryCount,clip);
    if(first==Clips+EntryCount||*first!=clip)return {};
    const auto bank=Packages[first-Clips];
    for(auto it=first+1;it!=Clips+EntryCount&&*it==clip;++it)
        if(Packages[it-Clips]!=bank)return {};
    return {Names[bank],Kilobytes[bank]};
}
inline bool PlayableFamily(std::string_view family){
    return !family.empty()&&std::any_of(std::begin(nr::LookCatalog),std::end(nr::LookCatalog),[family](const nr::LookEntry& entry){
        const std::string_view look=entry.name;
        return look.substr(0,look.find('-'))==family;
    });
}
inline bool Allowed(std::string_view name){
    if(name.find("facial")!=name.npos||name.find("face")!=name.npos)return false;
    if(name.starts_with("anim-player-")||name.starts_with("anim-shared-player-"))return true;
    if(name.starts_with("anim-melee-")){
        name.remove_prefix(std::string_view("anim-melee-").size());
        if(name.starts_with("player-shared-")||name.starts_with("inf-shared-"))return true;
        return PlayableFamily(name.substr(0,name.find('-')));
    }
    if(!name.starts_with("anim-"))return false;
    name.remove_prefix(5);
    const auto separator=name.find('-');
    if(separator==0||separator==name.npos)return false;
    // Stock bench gestures, including the blend back to relaxed look, live
    // outside the usual player banks. Keep the exact catalogue and family gates.
    const auto suffix=name.substr(separator);
    if(!suffix.starts_with("-player-")&&suffix!="-workbench"&&!suffix.starts_with("-workbench-"))return false;
    return PlayableFamily(name.substr(0,separator));
}
struct Clip {
    Id name{},firstMissing{},firstResolved{},draws{},binding{};
    unsigned source{},receiver{};
    Package package{};
    bool roleChecked{};
};
struct Bank {
    Package package{};
    Id firstMiss{},requested{},resident{},held[2]{},empty[2]{},binding{};
    bool attempted{},alreadyResident{},retained{};
    int result{};
};
struct State {
    Id ticket{},actor{},generation{},epoch{},lastPoll{},lastFrame{};
    std::array<Clip,64> clips{};
    std::array<Bank,16> banks{};
    unsigned clipCount{},bankCount{},kib{};
};
class Monitor {
    std::mutex mutex_;
    State state_;
    // The stock acquisition creates a persistent type-2 want. The supported
    // backend has no paired release. Cap retained references across all runs.
    std::array<Package,16> retained_{};
    unsigned retainedCount_{},retainedKib_{};
    std::atomic<Id> epoch_{},actor_{},generation_{},lost_{},filter_{};
    Id sequence_{};
    static Id Bit(Id name){return Id{1}<<((name^(name>>32))&63);}
    static bool Same(Package a,Package b){return a.name&&b.name&&std::string_view(a.name)==b.name;}
    void ObserveBank(Package pkg,Id token,Id now){
        if(!pkg.name||!Allowed(pkg.name))return;
        auto& s=state_;
        auto end=s.banks.begin()+s.bankCount;
        auto bank=std::find_if(s.banks.begin(),end,[&](const Bank& b){return Same(b.package,pkg);});
        if(bank==end){
            if(s.bankCount==s.banks.size()||pkg.kib>65536-s.kib)return;
            ++s.bankCount;s.kib+=pkg.kib;bank->package=pkg;bank->firstMiss=now;
        }
        bank->binding=token;
    }
public:
    Id Token(Id actor,unsigned generation)const{
        auto epoch=epoch_.load();
        return epoch&&actor_.load()==actor&&generation_.load()==generation&&epoch_.load()==epoch?epoch:0;
    }
    void Bind(Id ticket,Id actor,unsigned gen){
        if(ticket&&Token(actor,gen)&&state_.ticket==ticket)return; // game service is the sole binding writer
        epoch_=0;
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(!lock){++lost_;return;}
        if(ticket&&ticket!=state_.ticket){state_={};filter_=0;}
        state_.ticket=ticket?ticket:state_.ticket;state_.actor=actor;state_.generation=gen;
        state_.epoch=++sequence_;state_.lastPoll=state_.lastFrame=0;
        actor_=actor;generation_=gen;if(ticket&&actor)epoch_=state_.epoch;
    }
    void Detach(){if(epoch_.load())Bind(0,0,0);}
    bool Watching(Id token)const{return token&&epoch_.load()==token&&filter_.load()!=0;}
    template<class Lookup>
    void LookupResult(Id token,Id name,unsigned source,unsigned receiver,bool resolved,Id now,Lookup lookup,bool role=false){
        if(!token||!name||epoch_.load()!=token||(resolved&&!(filter_.load()&Bit(name))))return;
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(!lock){++lost_;return;}
        if(epoch_.load()!=token)return;
        auto& s=state_;
        for(unsigned i=0;i<s.clipCount;++i){
            auto& c=s.clips[i];
            if(c.name!=name||c.source!=source||c.receiver!=receiver)continue;
            if(resolved){if(!c.firstResolved)c.firstResolved=now;}
            else if(c.binding!=token||(!c.package.name&&role&&!c.roleChecked)){
                if(!c.package.name&&role)c.package=lookup(name,source);
                c.roleChecked|=role;c.binding=token;ObserveBank(c.package,token,now);
            }
            return;
        }
        if(resolved)return;
        if(s.clipCount==s.clips.size()){++lost_;return;}
        auto pkg=lookup(name,source);
        s.clips[s.clipCount++]={name,now,0,0,token,source,receiver,pkg,role};
        ObserveBank(pkg,token,now);filter_.fetch_or(Bit(name));
    }
    // Poll on the verified partner's game-thread service. Each poll makes at
    // most one new want and never waits for the package.
    template<class Backend> void Poll(Id token,Id now,Backend& backend,bool load){
        if(!load||!Watching(token))return;
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(!lock){++lost_;return;}
        auto& s=state_;
        if(token!=epoch_.load()||(s.lastPoll&&now>=s.lastPoll&&now-s.lastPoll<100))return;
        s.lastPoll=now;
        bool posted=false;
        for(unsigned i=0;i<s.bankCount;++i){
            auto& b=s.banks[i];if(b.binding!=token||b.resident)continue;
            if(backend.LoadedNamed(b.package.name)==1){
                b.resident=now;b.alreadyResident=!b.requested;continue;
            }
            if(b.attempted||posted)continue;
            auto end=retained_.begin()+retainedCount_;
            if(std::find_if(retained_.begin(),end,[&](Package p){return Same(p,b.package);})!=end){b.retained=true;continue;}
            if(retainedCount_==retained_.size()||b.package.kib>65536-retainedKib_)continue;
            posted=b.attempted=true;b.requested=now;b.result=backend.WantNamed(b.package.name);
            if(b.result==1){b.retained=true;retained_[retainedCount_++]=b.package;retainedKib_+=b.package.kib;}
        }
    }
    struct Targets {
        std::array<Clip,64> clips{};unsigned count{};
        Id Match(Id name,unsigned source,unsigned receiver)const{
            for(unsigned i=0;i<count;++i)if(clips[i].name==name&&clips[i].source==source&&clips[i].receiver==receiver&&clips[i].firstResolved)return Id{1}<<i;
            return 0;
        }
    };
    bool TargetsFor(Id token,Targets& out){
        if(!Watching(token))return false;
        std::unique_lock lock(mutex_,std::try_to_lock);if(!lock){++lost_;return false;}
        if(token!=epoch_.load())return false;
        out.count=state_.clipCount;std::copy_n(state_.clips.begin(),out.count,out.clips.begin());return true;
    }
    void Held(Id token,Id now){
        if(!Watching(token))return;
        std::unique_lock lock(mutex_,std::try_to_lock);if(!lock){++lost_;return;}
        if(token!=epoch_.load())return;
        for(unsigned i=0;i<state_.bankCount;++i){auto& b=state_.banks[i];if(b.binding==token)++b.held[b.resident&&now>=b.resident];}
    }
    void Render(Id token,Id frame,Id now,Id mask,bool empty){
        if(!Watching(token))return;
        std::unique_lock lock(mutex_,std::try_to_lock);if(!lock){++lost_;return;}
        if(token!=epoch_.load()||!frame||state_.lastFrame>=frame)return;
        state_.lastFrame=frame;
        while(mask){auto i=std::countr_zero(mask);if(static_cast<unsigned>(i)<state_.clipCount)++state_.clips[i].draws;mask&=mask-1;}
        if(empty)for(unsigned i=0;i<state_.bankCount;++i){auto& b=state_.banks[i];if(b.binding==token)++b.empty[b.resident&&now>=b.resident];}
    }
    State Snapshot(){std::lock_guard lock(mutex_);return state_;}
    std::string Json();
    Id Lost()const{return lost_.load();}
};
inline Monitor monitor;
struct Layers {player_draw::Fact body{};Id clips{};};
inline Layers Blend(unsigned op,unsigned mode,float weight,bool same,Layers a,Layers b){
    Id mask{};
    if(mode==1||mode==2){
        if(weight==0||same)mask=a.clips;
        else{
            if(weight<1||mode==2)mask=a.clips;
            if(op==8)mask|=b.clips;
        }
    }
    return {player_draw::BlendFacts(op,mode,weight,same,a.body,b.body,false),mask};
}
struct Graph { Id epoch{},frame{},serial{},rig{},mask{};bool empty{};Id end{};
    bool Completed()const{
        return serial&&end&&player_draw::NR_CompletedProgram[1].load()==serial&&
               player_draw::NR_ProgramSerial[1].load()==serial&&player_draw::NR_ProgramEnd[1].load()==end;
    } };
inline std::atomic<Graph> graph{};
}
