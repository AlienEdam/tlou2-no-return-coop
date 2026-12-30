#pragma once
#include "boss_infected.hpp"
#include "door_sync.hpp"

// Some groups bring infected on a chain. The game keeps each one's state in its own
// script: "chained", "chained-struggle", "yank-back", then "unchained" for good. Every
// break (hand, shot, grab, fire) ends there, and only on the PC that saw it.
// The post answers one stock event, "unchain-infected" with the infected's name: it
// frees it, plays the rope and lets the chain go. Send that on the other PC.
namespace standalone::chains {
using doors::Id;
using encounter_start::Sid;
inline constexpr Id Unchained=Sid("unchained"),Dead=Sid("dead"),Release=Sid("unchain-infected");
inline constexpr unsigned Magic=0x3143524e; // NRC1
inline bool Marker(doors::Span bytes){return bytes.size()>=4&&!std::memcmp(bytes.data(),"NRC1",4);}
constexpr bool Held(Id state){return state==Sid("chained")||state==Sid("chained-struggle")||state==Sid("yank-back");}
// Open means there is nothing left to release.
constexpr doors::State Read(Id state){
    return Held(state)?doors::State::Closed:state==Unchained||state==Dead?doors::State::Open:doors::State::Unavailable;
}
// The body pass sees a release, the script pass sends it once the partner answers.
class Seen {
    std::array<std::atomic<Id>,boss_infected::Names.size()> at_{};
public:
    std::atomic<Id> released{};
    void Note(Id name,Id now){
        const auto i=boss_infected::NameIndex(name);
        if(i<at_.size()){at_[i]=now;++released;}
    }
    template<class Send> void Drain(Id now,Send send){
        for(unsigned i=0;i<at_.size();++i){
            auto at=at_[i].load();
            if(!at)continue;
            if((now>=at&&now-at>=2000)||send(boss_infected::Names[i]))at_[i].compare_exchange_strong(at,0);
        }
    }
};
inline Seen seen;
inline doors::Channel channel{Magic};
inline std::atomic_bool enabled{true};
inline std::string Status(){
    using std::to_string;
    return "{\"enabled\":"+std::string(enabled?"true":"false")+",\"released\":"+to_string(seen.released.load())+
        ",\"published\":"+to_string(channel.published.load())+",\"freed\":"+to_string(channel.confirmed.load())+
        ",\"alreadyFree\":"+to_string(channel.alreadyOpen.load())+",\"unconfirmed\":"+to_string(channel.unconfirmed.load())+"}";
}
}
