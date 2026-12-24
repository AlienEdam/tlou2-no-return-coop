#pragma once
#include "hunted_preparation.hpp"
#include <bit>

namespace standalone::hunted_prep {
// Zero is also the result of an unreadable event. Stock enters the original
// loop directly. Resume installs both clocks before entering that loop.
enum Decision : unsigned { RetryRead=0,Update=1,Complete=2,Wait=3,Stock=4,Resume=5,StockTick=6 };
// The display counts down by itself from one event, sent by stock just before
// this loop. Sending it again restarts it and its clock sound.
struct Display {
    static constexpr double Tolerance=1500;
    double until{},left{};
    bool known{},held{};
    void Sent(double hunt,bool hold,double clock){*this={clock+hunt,hunt,true,hold};}
    bool Matches(const Times& t,double clock)const{
        const double shown=held?left:(std::max)(0.,until-clock);
        return known&&held==t.held&&std::abs(shown-double(t.hunt))<Tolerance;
    }
};
struct ScriptClock {
    Display display{};
    double last{},nextDebit{};
    bool started{},guest{},sampled{},retrying{},released{};
    View pending{};
    unsigned read{};
    std::array<Id,6> fields{};
    // The stock action spends one whole second *before* each wait. Both
    // budgets started at whole seconds and only one runs at a time. Their
    // sum therefore gives the unpaid fraction of the current wait, even
    // when a backpack switch split that second between the two clocks.
    Decision LocalFields(double clock,Inputs inputs){
        started=retrying=guest=false;
        if(inputs.clock)last=clock;
        inputs.player=inputs.room=true; // Stock callbacks own the local bag now.
        if(!inputs.Valid())return RetryRead;
        const auto& t=pending.times;
        const auto total=t.hunt+t.allowance;
        nextDebit=std::floor(clock)+(t.done?0:total%1000);
        pending.publish=true;
        fields={t.done?Id(UINT32_MAX):t.hunt/1000,total/1000-t.hunt/1000,Id(t.held),
                std::bit_cast<std::uint32_t>(float(t.hunt)/1000.f),
                std::bit_cast<std::uint32_t>(float(t.allowance)/1000.f),Id(!display.Matches(t,last))};
        return t.done?Complete:Update;
    }
    Decision Poll(Channel& ch,bool begin,Id seconds,Id budget,Id held,float game,int inventory,
                  Id now,Inputs inputs={},bool replay=false){
        const bool retryStock=begin&&pending.retryStock;
        if(begin&&!retrying)*this={};
        pending={};read=0;
        inputs.manager=inputs.manager&&seconds<=Limit/1000&&budget<=Limit/1000&&held<=1&&(!begin||seconds);
        const double clock=double(game)*1000.;
        inputs.clock=inputs.clock&&std::isfinite(clock)&&clock>=0&&(guest||!sampled||clock>=last);
        if(released)return inputs.script&&inputs.clock&&std::floor(clock)>=nextDebit?Stock:Wait;
        // A valid clock still measures elapsed time through a missed manager
        // or HUD sample. Guest deltas are only for a later return to stock.
        const unsigned delta=!sampled||clock<last||!inputs.clock?0u:
            unsigned((std::min)(double(Limit),std::floor(clock)-std::floor(last)));
        if(inputs.clock&&!sampled){
            last=clock;sampled=true;
            if(begin&&inputs.manager)display.Sent(double(seconds)*1000.,false,clock);
        }
        pending=ch.Poll(begin,inputs.manager?unsigned(seconds)*1000:0,inputs.manager?unsigned(budget)*1000:0,
                        delta,inventory,now,inputs,replay,retryStock);
        if(!pending.controlled){
            if(pending.period)return LocalFields(clock,inputs);
            started=retrying=false;
            return pending.retryStock?StockTick:Stock;
        }
        guest=pending.guest;
        retrying=!pending.period;
        if(retrying)return RetryRead;
        started=true;
        if(inputs.clock)last=clock;
        if(!pending.publish)return Wait;
        const auto& t=pending.times;
        fields={t.done?Id(UINT32_MAX):Id(Seconds(t.hunt)-1),Seconds(t.allowance),Id(t.held),
                std::bit_cast<std::uint32_t>(float(t.hunt)/1000.f),
                std::bit_cast<std::uint32_t>(float(t.allowance)/1000.f),Id(!display.Matches(t,last))};
        return t.done?Complete:Update;
    }
    Id Value(Id key){
        if(!pending.publish||key>=fields.size())return 0;
        read|=1u<<key;
        return fields[key];
    }
    Decision Commit(Channel& ch,std::span<const Id> values,Inputs inputs){
        inputs.script=inputs.script&&read==63&&std::ranges::equal(fields,values);
        const bool applied=ch.Commit(pending,inputs);
        read=0;pending.publish=false;
        if(!applied)return RetryRead;
        if(fields[5])display.Sent(pending.times.hunt,pending.times.held,last);
        if(!pending.controlled){
            released=true;
            if(pending.times.done)return Complete;
            return nextDebit>std::floor(last)?Update:Resume;
        }
        started=!pending.times.done;
        return started?Update:Complete;
    }
};
} // namespace standalone::hunted_prep
