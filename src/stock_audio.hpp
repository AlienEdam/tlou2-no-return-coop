#pragma once
#include <cstdint>

namespace standalone::r18_stock_audio {
using Id=std::uint64_t;
inline constexpr Id OrdinaryMs=120,FlinchMs=600;
enum class Match { None, Nearby, BoundFlinch };
inline constexpr Match MatchCue(Id debit,Id tagged,Id debitAt,Id cueAt){
    if(!debitAt||!cueAt)return Match::None;
    if(tagged)return debit==tagged&&cueAt>=debitAt&&cueAt-debitAt<=FlinchMs?Match::BoundFlinch:Match::None;
    const auto delta=cueAt>=debitAt?cueAt-debitAt:debitAt-cueAt;
    return delta<=OrdinaryMs?Match::Nearby:Match::None;
}
inline constexpr bool Await(Id debit,Id at,Id now){return debit&&now>=at&&now-at<FlinchMs;}
}
