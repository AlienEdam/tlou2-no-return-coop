#pragma once
// Method6 r29: passive log of enemy requests from the game's controllers (melee, AnimAction performances, cover, hit
// reactions; ControllerCaller), which are never replayed on copies (r17). r28: copies slid 12.4 s while P1's zombie was in
// these states. One fixed-size entry per request (hook side: try-lock, never waits), written as JSON lines by the status
// thread to NoReturnEnemyActions.jsonl (role 1 = P1 original, 0 = P2 copy). Pointer-like qwords are zeroed.
#include <Windows.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "../../action-follow/async_files.hpp"
#include "command_probe.hpp"

namespace nr_enemy::segmented::enemy_actions {
inline constexpr unsigned ParamBytes=0x120,Capacity=512;inline constexpr std::uint64_t MaxLines=5000;
struct Entry {std::uint64_t at{},spawner{},layer{},sid{};std::uint32_t caller{};std::uint16_t occurrence{};std::uint8_t role{},kind{};bool hasParams{};
    std::array<std::uint8_t,ParamBytes> params{};std::uintptr_t layerPtr{};}; // r30: layerPtr for the playing-animation readback
class Log {
    SRWLOCK lock_=SRWLOCK_INIT;std::array<Entry,Capacity> ring_{};unsigned head_{},count_{};std::vector<Entry> batch_;bool created_{};std::uint64_t lines_{};
public:
    std::atomic<std::uint64_t> recorded{},busy{},dropped{},written{},capped{};
    void Push(const Entry& e){
        if(!TryAcquireSRWLockExclusive(&lock_)){++busy;return;}
        if(count_>=Capacity)++dropped;else{ring_[(head_+count_)%Capacity]=e;++count_;++recorded;}
        if(e.layerPtr)follows_[followNext_++%follows_.size()]={e.layerPtr,e.at,e.spawner,e.layer,e.sid,e.occurrence,e.role,0};
        ReleaseSRWLockExclusive(&lock_);
    }
    // r30: status thread, every loop pass: the playing animation on that layer at +250 and +600 ms.
    struct Follow {std::uintptr_t layer{};std::uint64_t at{},spawner{},layerSid{},sid{};std::uint16_t occurrence{};std::uint8_t role{},stage{};};
    std::array<Follow,32> follows_{};unsigned followNext_{};std::string pendingText_;
    void FollowUp(std::uint64_t now){
        std::array<Follow,32> copy{};AcquireSRWLockExclusive(&lock_);copy=follows_;ReleaseSRWLockExclusive(&lock_);
        for(unsigned i=0;i<copy.size();++i){auto& f=copy[i];if(!f.layer||f.stage>=2)continue;const std::uint64_t due=f.stage?600:250;if(now<f.at||now-f.at<due)continue;
            probe::Top t{};const bool ok=probe::ReadTop(f.layer,t,probe::SehRead);
            AcquireSRWLockExclusive(&lock_);if(follows_[i].layer==f.layer&&follows_[i].at==f.at)++follows_[i].stage;ReleaseSRWLockExclusive(&lock_);
            if(!ok||lines_>=MaxLines)continue;++lines_;++playingReads;
            pendingText_+="{\"t\":"+std::to_string(now)+",\"after\":"+std::to_string(now-f.at)+",\"role\":"+std::to_string(f.role)+",\"spawner\":"+Hex(f.spawner)+",\"occ\":"+std::to_string(f.occurrence)
                +",\"layer\":"+Hex(f.layerSid)+",\"sid\":"+Hex(f.sid)+",\"playing\":[";
            for(unsigned k=0;k<(t.count<4?t.count:4u);++k){if(k)pendingText_+=',';char b[96]{};std::snprintf(b,sizeof b,"{\"sid\":\"0x%llx\",\"fade\":%.3f,\"phase\":%.3f}",static_cast<unsigned long long>(t.sid[k]),static_cast<double>(t.fade[k]),static_cast<double>(t.phase[k]));pendingText_+=b;}
            pendingText_+="]}\n";}
    }
    std::atomic<std::uint64_t> playingReads{};
    static void Scrub(std::array<std::uint8_t,ParamBytes>& p){
        for(unsigned i=0;i+8<=ParamBytes;i+=8){std::uint64_t v{};std::memcpy(&v,p.data()+i,8);if(v>=0x10000000ULL&&v<=0x7fffffffffffULL&&!(v&7)){v=0;std::memcpy(p.data()+i,&v,8);}}
    }
    static std::string Hex(std::uint64_t v){char b[24]{};std::snprintf(b,sizeof b,"\"0x%llx\"",static_cast<unsigned long long>(v));return b;}
    // Status thread.
    void Flush(const std::wstring& folder){
        batch_.clear();AcquireSRWLockExclusive(&lock_);for(unsigned i=0;i<count_;++i)batch_.push_back(ring_[(head_+i)%Capacity]);head_=(head_+count_)%Capacity;count_=0;ReleaseSRWLockExclusive(&lock_);
        std::string text=std::move(pendingText_);pendingText_.clear();
        if(batch_.empty()&&text.empty())return;static constexpr char digits[]="0123456789abcdef";
        for(const auto& e:batch_){if(lines_>=MaxLines){++capped;continue;}++lines_;
            text+="{\"t\":"+std::to_string(e.at)+",\"role\":"+std::to_string(e.role)+",\"spawner\":"+Hex(e.spawner)+",\"occ\":"+std::to_string(e.occurrence)
                +",\"k\":"+std::to_string(e.kind)+",\"caller\":"+Hex(e.caller)+",\"layer\":"+Hex(e.layer)+",\"sid\":"+Hex(e.sid);
            if(e.hasParams){std::string h(ParamBytes*2,'0');for(unsigned i=0;i<ParamBytes;++i){h[2*i]=digits[e.params[i]>>4];h[2*i+1]=digits[e.params[i]&15];}text+=",\"params\":\""+h+"\"";}
            text+="}\n";}
        if(text.empty())return;const auto path=folder+L"\\NoReturnEnemyActions.jsonl";
        if(!created_){nr::Files().Replace(path,std::move(text));created_=true;}else nr::Files().Append(path,std::move(text));written+=batch_.size();
    }
    std::string Json()const{const auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load());};
        return "{\"playingReads\":"+n(playingReads)+",\"recorded\":"+n(recorded)+",\"busy\":"+n(busy)+",\"dropped\":"+n(dropped)+",\"written\":"+n(written)+",\"capped\":"+n(capped)+"}";}
};
inline Log log;
}
