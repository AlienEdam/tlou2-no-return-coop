#pragma once
#include "stock_audio.hpp"
#include "audio_wire.hpp"

namespace standalone::r15_audio {
// Serialized with the audio session. This is both the source for the host's
// cue selection and the single-use record for deduplication on either PC.
// A stock queue call owns the record even if it returns false. A start is
// evidence only, never a second record.
template<class Seen> struct PainHistory {
    static constexpr Id Keep=r18_stock_audio::FlinchMs+2*wire::Life+r18_stock_audio::OrdinaryMs;
    std::array<Seen,64> rows{};
    Id uncertainUntil{};
    enum class Result { Reserved, Matched, Uncertain };
    Result Reserve(Seen item,Id now){
        Seen* best{};
        Seen* free{};
        Id gap=UINT64_MAX;
        for(auto& row:rows){
            if(!row.at||(now>=row.at&&now-row.at>Keep)){free=&row;continue;}
            if(row.covered||row.body!=item.body||row.remote==item.remote)continue;
            if(item.remote&&row.signedSerial){
                if(row.signedSerial==item.signedSerial){best=&row;break;}
                continue;
            }
            const auto hit=item.remote?item.sourceAt:row.sourceAt;
            const auto native=item.remote?row.at:item.at;
            // The receiver's estimate includes transit. Give early native
            // reactions the delivery window, but never let an old packet
            // borrow a much later hit merely because it just arrived.
            const auto delta=native>hit?native-hit:hit-native;
            if(delta>(native>hit?r18_stock_audio::OrdinaryMs+2:wire::Life+r18_stock_audio::OrdinaryMs))continue;
            if(delta<gap){best=&row;gap=delta;}
        }
        if(best){
            best->covered=true;
            if(item.remote){best->sourceAt=item.sourceAt;best->signedSerial=item.signedSerial;}
            return Result::Matched;
        }
        if(!free){uncertainUntil=now+Keep;return Result::Uncertain;}
        if(item.remote&&now<uncertainUntil)return Result::Uncertain;
        *free=item;
        return Result::Reserved;
    }
};
}
