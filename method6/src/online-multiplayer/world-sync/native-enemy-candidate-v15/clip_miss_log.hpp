#pragma once
// r56 missing-clip log. Every clip a replayed copy could not resolve on this PC (anim_replay.hpp TryReplay) is recorded once
// per (copy kind, skeleton id, clip id) with a count, and named with its game package from clip_packages.hpp (generated from
// the game archive). The first sighting writes one crash-safe journal line ("clip_missing", NoReturnMeleeJournal-<pid>.jsonl);
// NoReturnPlayerReplay.json / NoReturnEnemyReplay.json list the most frequent entries. Until r55 the only trace was one
// shared counter for enemy humans and the other player's character together.
// For the other player's character only, a missing clip's player animation package is also posted to NoReturnOnline
// (peer_anim_packages.hpp), which holds a native want for it, so the clip itself can load here: at most 16 packages and
// 64 MB per session, and only "anim-" packages naming "player" or "workbench" (the r54 gaps: anim-abby-player-braid-collider,
// -hands, -gestures, anim-abby-workbench, anim-ellie-player-facial, ...). PeerAnimPackages=0 in NoReturnEncounterJoin.ini
// keeps the log but posts nothing. Animation-job threads: lock-free, no allocation.
#include "clip_packages.hpp"
#include "melee_journal.hpp"
#include "peer_anim_packages.hpp"
#include "../../action-follow/peer_face_assets.hpp"
#include <windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace nr_clip_miss {
enum class Kind : std::uint8_t {Player=1,Enemy=2};
inline constexpr std::uint16_t NoPackage=0xffff;
inline constexpr unsigned Capacity=256,Probes=32;
inline constexpr std::uint64_t MaxPostedKilobytes=64ull*1024;
struct Entry {
    std::atomic<std::uint64_t> key{};std::atomic<bool> ready{};
    std::uint64_t clip{};std::uint32_t skel{};Kind kind{};std::uint16_t package{NoPackage};std::uint8_t posted{};
    std::atomic<std::uint64_t> count{},first{},last{};
};
inline std::array<Entry,Capacity> table{};
inline std::atomic<std::uint64_t> occurrences{},distinct{},dropped{},unnamed{},posted{},postSkipped{},postFull{};
inline std::atomic<std::uint64_t> postedKilobytes{};
inline std::atomic<bool> postEnabled{true};
inline nr_peer_anim::Block block{nr_peer_anim::Version,0,{},{},{}};

// The package holding (clip, namespace); the list's skeleton id is the namespace for most clips, the player skeletons
// (0x9a018a16 Ellie, 0x2b99c2fa Abby) carry clips of other namespaces, so any namespace of the clip is the fallback.
inline std::uint16_t PackageOf(std::uint64_t clip,std::uint32_t skel,bool exactNamespace=false){
    using namespace nr_clip_packages;
    const auto* begin=Clips;const auto* end=Clips+EntryCount;
    const auto* at=std::lower_bound(begin,end,clip);
    if(at==end||*at!=clip)return NoPackage;
    std::uint16_t any=NoPackage;
    for(auto i=static_cast<std::size_t>(at-begin);i<EntryCount&&Clips[i]==clip;++i){
        if(Namespaces[i]==skel)return Packages[i];
        if(any==NoPackage)any=Packages[i];
    }
    return exactNamespace?NoPackage:any;
}
inline const char* PackageName(std::uint16_t package){
    return package<nr_clip_packages::PackageCount?nr_clip_packages::Names[package]:"";
}
// Player animation packages only: the other character's own clips, never a level or enemy set.
inline bool Loadable(const char* name){
    if(std::strncmp(name,"anim-",5)!=0)return false;
    return std::strstr(name,"player")!=nullptr||std::strstr(name,"workbench")!=nullptr||nr::PeerFacePackage(name);
}
inline bool AlreadyPosted(const char* name){
    for(unsigned i=0;i<nr_peer_anim::MaxPackages;++i)
        if(block.ready[i]&&std::strncmp(block.names[i],name,nr_peer_anim::NameBytes)==0)return true;
    return false;
}
// Returns true when the package was appended for NoReturnOnline.
inline bool Post(std::uint16_t package){
    if(!postEnabled.load(std::memory_order_relaxed)||package>=nr_clip_packages::PackageCount){++postSkipped;return false;}
    const char* name=nr_clip_packages::Names[package];
    if(!Loadable(name)||std::strlen(name)>=nr_peer_anim::NameBytes){++postSkipped;return false;}
    if(AlreadyPosted(name))return false;
    const auto kb=nr_clip_packages::Kilobytes[package];
    if(postedKilobytes.load(std::memory_order_relaxed)+kb>MaxPostedKilobytes){++postFull;return false;}
    const auto index=InterlockedIncrement(&block.reserved)-1;
    if(index<0||static_cast<unsigned>(index)>=nr_peer_anim::MaxPackages){++postFull;return false;}
    std::memset(block.names[index],0,nr_peer_anim::NameBytes);std::memcpy(block.names[index],name,std::strlen(name));
    block.kilobytes[index]=kb;postedKilobytes+=kb;
    MemoryBarrier();InterlockedExchange(&block.ready[index],1);++posted;
    nr_journal::Line("peer_package_posted","\"package\":\"%s\",\"kilobytes\":%u,\"index\":%ld",name,kb,index);
    return true;
}
inline std::uint64_t Key(Kind kind,std::uint32_t skel,std::uint64_t clip){
    std::uint64_t k=clip^(static_cast<std::uint64_t>(skel)*0x9e3779b97f4a7c15ull)^(static_cast<std::uint64_t>(kind)<<61);
    k^=k>>29;k*=0xbf58476d1ce4e5b9ull;k^=k>>32;return k?k:1;
}
// Animation job: one missing clip occurrence on a copy (slot 33 = the other player's character, 0-31 = enemies).
inline void Record(Kind kind,unsigned slot,std::uint32_t skel,std::uint64_t clip){
    ++occurrences;const auto key=Key(kind,skel,clip);const auto now=GetTickCount64();
    for(unsigned probe=0;probe<Probes;++probe){
        auto& e=table[(key+probe)%Capacity];auto current=e.key.load(std::memory_order_acquire);
        if(current==key){if(e.ready.load(std::memory_order_acquire)){++e.count;e.last.store(now,std::memory_order_relaxed);}return;}
        if(current)continue;
        if(!e.key.compare_exchange_strong(current,key,std::memory_order_acq_rel)){
            if(current==key)return;continue;}
        e.clip=clip;e.skel=skel;e.kind=kind;e.package=PackageOf(clip,skel);
        e.count.store(1,std::memory_order_relaxed);e.first.store(now,std::memory_order_relaxed);e.last.store(now,std::memory_order_relaxed);
        if(e.package==NoPackage)++unnamed;
        e.posted=kind==Kind::Player&&e.package!=NoPackage&&Post(e.package)?1:0;
        e.ready.store(true,std::memory_order_release);++distinct;
        nr_journal::Line("clip_missing","\"copy\":\"%s\",\"slot\":%u,\"skel\":\"%08x\",\"clip\":\"%016llx\",\"package\":\"%s\",\"posted\":%s",
            kind==Kind::Player?"player":"enemy",slot,skel,static_cast<unsigned long long>(clip),PackageName(e.package),e.posted?"true":"false");
        return;
    }
    ++dropped;
}
// Status thread: totals, the posted packages and the most frequent missing clips (optionally one copy kind only).
inline std::string Json(int onlyKind=0,unsigned top=24){
    struct Row {std::uint64_t count,clip;std::uint32_t skel;Kind kind;std::uint16_t package;std::uint8_t posted;};
    std::vector<Row> rows;rows.reserve(Capacity);
    for(const auto& e:table)if(e.ready.load(std::memory_order_acquire)&&(!onlyKind||static_cast<int>(e.kind)==onlyKind))
        rows.push_back({e.count.load(std::memory_order_relaxed),e.clip,e.skel,e.kind,e.package,e.posted});
    std::sort(rows.begin(),rows.end(),[](const Row& a,const Row& b){return a.count>b.count||(a.count==b.count&&a.clip<b.clip);});
    std::string s="{\"occurrences\":"+std::to_string(occurrences.load())+",\"distinct\":"+std::to_string(distinct.load())
        +",\"listed\":"+std::to_string(rows.size())+",\"dropped\":"+std::to_string(dropped.load())+",\"unnamed\":"+std::to_string(unnamed.load())
        +",\"postEnabled\":"+(postEnabled.load()?"true":"false")+",\"posted\":"+std::to_string(posted.load())+",\"postedKilobytes\":"+std::to_string(postedKilobytes.load())
        +",\"postSkipped\":"+std::to_string(postSkipped.load())+",\"postFull\":"+std::to_string(postFull.load())+",\"packages\":[";
    bool comma=false;
    for(unsigned i=0;i<nr_peer_anim::MaxPackages;++i)if(block.ready[i]){
        s+=std::string(comma?",":"")+"\""+std::string(block.names[i],strnlen(block.names[i],nr_peer_anim::NameBytes))+"\"";comma=true;}
    s+="],\"top\":[";
    for(std::size_t i=0;i<rows.size()&&i<top;++i){
        const auto& r=rows[i];char line[256];
        std::snprintf(line,sizeof line,"%s{\"copy\":\"%s\",\"skel\":\"%08x\",\"clip\":\"%016llx\",\"package\":\"%s\",\"posted\":%s,\"count\":%llu}",
            i?",":"",r.kind==Kind::Player?"player":"enemy",r.skel,static_cast<unsigned long long>(r.clip),PackageName(r.package),
            r.posted?"true":"false",static_cast<unsigned long long>(r.count));
        s+=line;
    }
    return s+"]}";
}
} // namespace nr_clip_miss
