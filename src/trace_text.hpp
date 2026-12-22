// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <charconv>
#include <string>
#include <type_traits>
#include <utility>

namespace standalone {
// For the background writer's integer-only records. Use the same field
// emitters as the stream readers' fixtures, without a locale lookup and
// stream sentry for every number and punctuation mark. Each batch owns its
// text. No live record or address survives the writer's snapshot.
struct TraceText {
    std::string text;
    TraceText& operator<<(char c){text.push_back(c);return *this;}
    TraceText& operator<<(const char* s){text.append(s);return *this;}
    TraceText& operator<<(bool flag){return *this<<(flag?'1':'0');}
    template<class T> requires std::is_integral_v<T>
    TraceText& operator<<(T n){
        static_assert(sizeof(T)<=8);
        char digits[24];
        const auto end=std::to_chars(digits,digits+sizeof digits,n).ptr;
        text.append(digits,static_cast<std::size_t>(end-digits));
        return *this;
    }
    template<class T> requires std::is_floating_point_v<T>
    TraceText& operator<<(T)=delete;
};
}
