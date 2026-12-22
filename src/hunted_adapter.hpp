#pragma once
#include "hunted_preparation.hpp"
#include <bit>

namespace standalone::hunted_prep {
// Zero is also the result of an unreadable event. Only an explicit Stock
// response permits a local debit. A failed Begin retries the initial reads.
enum Decision : unsigned { RetryRead=0,Update=1,Complete=2,Wait=3,Stock=4 };
struct ScriptClock {
    double last{};
    bool started{},guest{},sampled{},retrying{};
    View pending{};
    unsigned read{};
    std::array<Id,5> fields{};
    Decision Poll(Channel& ch,bool begin,Id seconds,Id budget,Id held,float game,int inventory,
                  Id now,Inputs inputs={},bool replay=false){
        if(begin&&!retrying)*this={};
        pending={};read=0;
        inputs.manager=inputs.manager&&seconds<=Limit/1000&&budget<=Limit/1000&&held<=1&&(!begin||seconds);
        const double clock=double(game)*1000.;
        inputs.clock=inputs.clock&&std::isfinite(clock)&&clock>=0&&(guest||!sampled||clock>=last);
        // A valid clock still measures elapsed time through a missed manager
        // or HUD sample. Never consume a failed clock or a guest's local delta.
        const unsigned delta=!sampled||guest||!inputs.clock?0u:
            unsigned((std::min)(double(Limit),std::floor(clock)-std::floor(last)));
        if(inputs.clock&&!sampled){last=clock;sampled=true;}
        pending=ch.Poll(begin,inputs.manager?unsigned(seconds)*1000:0,inputs.manager?unsigned(budget)*1000:0,
                        delta,inventory,now,inputs,replay);
        if(!pending.controlled)return !begin&&guest?Wait:Stock;
        guest=pending.guest;
        retrying=!pending.period;
        if(retrying)return RetryRead;
        started=true;
        if(inputs.clock)last=clock;
        if(!pending.publish)return Wait;
        const auto& t=pending.times;
        fields={t.done?Id(UINT32_MAX):Id(Seconds(t.hunt)-1),Seconds(t.allowance),Id(t.held),
                std::bit_cast<std::uint32_t>(float(t.hunt)/1000.f),
                std::bit_cast<std::uint32_t>(float(t.allowance)/1000.f)};
        return t.done?Complete:Update;
    }
    Id Value(Id key){
        if(!pending.publish||key>=fields.size())return 0;
        read|=1u<<key;
        return fields[key];
    }
    Decision Commit(Channel& ch,std::span<const Id> values,Inputs inputs){
        inputs.script=inputs.script&&read==31&&std::ranges::equal(fields,values);
        const bool applied=ch.Commit(pending,inputs);
        read=0;pending.publish=false;
        if(!applied)return RetryRead;
        started=!pending.times.done;
        return started?Update:Complete;
    }
};
} // namespace standalone::hunted_prep
