#pragma once
#include "melee_trace_calls.hpp"
#include <atomic>
#include <cstdint>

namespace standalone::bystander {
struct AttackModeLatch {
    std::uint64_t scope{},episode{};
    bool enabled{};
    template<class Read> bool Sample(std::uint64_t version,std::uint64_t action,Read read){
        if(version!=scope||action>episode){
            scope=version;episode=action;enabled=read();
        }
        return enabled;
    }
};
struct TraceEpisodes {
    struct Entry {std::uint64_t episode{};bool mode{};};
    std::array<Entry,256> history{};
    std::array<std::uint64_t,3> run{};
    std::uint64_t count{},native{},bystander{};
    void Begin(std::uint64_t host,std::uint64_t guest,std::uint64_t serial){
        const std::array<std::uint64_t,3> key{host,guest,serial};
        if(key!=run){*this={};run=key;}
    }
    bool Choose(std::uint64_t episode,bool fallback,bool enabled,bool playerAttack){
        if(!episode||!playerAttack)return fallback;
        for(auto it=history.rbegin();it!=history.rend();++it)if(it->episode==episode)return it->mode;
        const bool mode=enabled?bool(count%2):fallback;
        history[count%history.size()]={episode,mode};++count;
        if(mode)++bystander;else ++native;
        return mode;
    }
};
inline std::atomic<std::uint64_t> traceNativeEpisodes{},traceBystanderEpisodes{};
inline bool (*readAttackOption)(){};
inline std::atomic<bool> requestedPlayerAttacks{};
// Both authenticated receivers run on the network worker. Their action identifiers are independent.
// Read outside their gameplay queue locks, and carry the snapshot with the accepted packet.
inline bool ReadAttackMode(std::uint64_t scope,std::uint64_t action,bool bystanderFrame){
    static thread_local AttackModeLatch player,frame;
    return (bystanderFrame?frame:player).Sample(scope,action,[]{
        const auto begin=melee_trace::memory.load()?melee_trace::Now():0;
        const bool enabled=readAttackOption&&readAttackOption();
        if(begin)melee_trace::Control(melee_trace::OptionRead,enabled,melee_trace::Now()-begin);
        requestedPlayerAttacks.store(enabled,std::memory_order_relaxed);
        return enabled;
    });
}
}
