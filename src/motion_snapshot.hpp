// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <atomic>
#include <bit>
#include <cstdint>

namespace standalone {
// One publisher per snapshot. Readers never wait for publication.
template<class T> struct MotionSnapshot {
    static_assert(sizeof(T)%8==0&&std::atomic<std::uint64_t>::is_always_lock_free);
    using Words=std::array<std::uint64_t,sizeof(T)/8>;
    std::atomic<std::uint64_t> stamp{},words[sizeof(T)/8]{};
    void Store(const T& value){StoreWith(value,[]{});}
    // Keep the stamp odd across the associated publication as well as the copy.
    template<class Publish> void StoreWith(const T& value,Publish publish){
        const auto next=std::bit_cast<Words>(value);
        ++stamp;
        publish();
        for(unsigned i=0;i<next.size();++i)words[i]=next[i];
        ++stamp;
    }
    T Load()const{T value{};Read(value);return value;}
    std::uint64_t Read(T& value)const{
        const auto start=stamp.load();
        if(!start||(start&1))return 0;
        Words raw{};
        for(unsigned i=0;i<raw.size();++i)raw[i]=words[i];
        if(start!=stamp.load())return 0;
        value=std::bit_cast<T>(raw);
        return start;
    }
};
}
