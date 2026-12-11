// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <sstream>
#include <vector>

namespace standalone::gunfire_audio {
using Id=std::uint64_t;
enum class Route { OwnerDescriptor, ReplicaConstructor, ReplicaSpawn, StockCredit, RelayWorld, RelayActor, Fire, SoundExpiry, Continuous };
enum class Bank { Unknown, Missing, Selected };
enum class Result { Selected, Ready, Pending, Failed, ListenerSuppressed, MuzzleOnly, NoLayer, Expired };
struct Key {
    Id weapon{}, source{}, cue{};
    Route route{};
    Bank bank{};
    unsigned style{};Id originalCue{},signedWeapon{};
    bool operator==(const Key&) const=default;
};
// Bank records the verified weapon's settings lookup. A ready sound process can
// still be silent at the listener. Measurements never infer mixer output.
class Journal {
    struct Row {
        Key key{};
        std::array<Id,8> results{};
        float maxDistance{};
        Id distances{};
    };
    std::array<Row,512> rows_{};
    size_t used_{};
    Id overflow_{};
    mutable std::mutex mutex_;
public:
    void Note(Key key,Result result,float distance=-1.f){
        std::lock_guard lock(mutex_);
        size_t index=0;
        while(index<used_ && !(rows_[index].key==key))++index;
        if(index==rows_.size()){++overflow_;return;}
        if(index==used_){rows_[index].key=key;++used_;}
        auto& row=rows_[index];
        ++row.results[static_cast<size_t>(result)];
        if(distance>=0.f&&std::isfinite(distance)){
            ++row.distances;
            if(distance>row.maxDistance)row.maxDistance=distance;
        }
    }
    std::string Fields() const{
        constexpr std::array routes{"ownerDescriptor","replicaConstructor","replicaSpawn","stockCredit","relayWorld","relayActor","signedFire","soundExpiry","continuous"};
        constexpr std::array results{"selected","processReady","processPending","failed","listenerSuppressed","muzzleOnly","noLayer","expired"};
        // Formatting and stream operations stay outside the recording lock.
        std::vector<Row> copy;
        Id lost;
        {std::lock_guard lock(mutex_);lost=overflow_;copy.assign(rows_.begin(),rows_.begin()+used_);}
        std::ostringstream out;
        out<<",\"weaponAudioOverflow\":"<<lost<<",\"weaponAudio\":[";
        for(size_t i=0;i<copy.size();++i){
            const auto& row=copy[i];const auto& key=row.key;
            if(i)out<<',';
            out<<"{\"weaponId\":\""<<std::hex<<key.weapon<<"\",\"sourceCueId\":\""<<key.source
               <<"\",\"cueId\":\""<<key.cue<<"\",\"originalCueId\":\""<<key.originalCue<<std::dec<<"\",\"route\":\""<<routes[static_cast<size_t>(key.route)]
               <<"\",\"bankResolved\":"<<(key.bank==Bank::Unknown?"null":key.bank==Bank::Selected?"true":"false")
               <<",\"style\":"<<key.style<<",\"distanceSamples\":"<<row.distances<<",\"maxEmitterDistanceM\":"<<row.maxDistance;
            if(key.route==Route::Fire)out<<",\"signedWeaponId\":\""<<std::hex<<key.signedWeapon<<std::dec<<'"';
            for(size_t j=0;j<results.size();++j)out<<",\""<<results[j]<<"\":"<<row.results[j];
            out<<'}';
        }
        out<<']';return out.str();
    }
};
inline Journal journal;
}
