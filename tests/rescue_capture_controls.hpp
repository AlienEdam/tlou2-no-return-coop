#pragma once
#include "../src/clicker_strike_search.hpp"
#include "../src/grapple_rescue_selection.hpp"
#include <thread>

namespace rescue_capture_controls {
namespace cc=standalone::clicker_strike_search;
namespace sc=standalone::search_capture;
namespace rescue=standalone::grapple_rescue;
namespace fit=standalone::fit_capture;
using W=std::uint64_t;
inline std::array<W,2> moves{301,302};
inline std::array<W,0x5000/8> params{};
inline std::array<W,0x210/8> common{};
inline std::array<std::array<W,0x100/8>,2> actors{};
inline std::array<std::array<W,8>,2> slots{};
inline std::array<W,16> args{};
inline W* __fastcall Predicate(W* answer,W,unsigned,const W*){*answer=1;return answer;}
inline unsigned char __fastcall StockRate(W definition,W,unsigned char,W,W,W,W,W,unsigned char,unsigned,unsigned char){
    W answer{};args[0]=definition;
    return rescue::EvaluateFit(&answer,501,16,args.data())==&answer&&answer==1;
}
inline unsigned char __fastcall StockFind(void* p,void* output){
    const auto key=reinterpret_cast<W>(p);
    const auto rate=[&](unsigned which,bool worker){
        cc::FitObserved(worker,reinterpret_cast<W>(&moves[which]),0,0,key,reinterpret_cast<W>(common.data()),0,0,0,0,0,0);
    };
    rate(0,false);
    std::thread stockWorker([&]{rate(1,true);});stockWorker.join();
    *static_cast<W*>(output)=reinterpret_cast<W>(&moves[1]);return 1;
}
inline void Run(){
    if(!sc::ratings.Prepare()||!sc::finds.Prepare())throw std::runtime_error("capture fiber storage");
    auto journal=std::make_unique<fit::Journal>();
    for(unsigned i=0;i<2;++i){
        const auto body=reinterpret_cast<W>(actors[i].data()),slot=reinterpret_cast<W>(slots[i].data());
        const unsigned generation=41+i;
        std::memcpy(reinterpret_cast<void*>(body+0x94),&generation,sizeof(generation));
        actors[i][0x80/8]=slot;actors[i][0xc0/8]=701+i;slots[i][1]=body;
        common[0x1f8/8+i]=body;args[1+i]=701+i;
    }
    fit::journal.store(journal.get());sc::rescue=sc::fitVm=true;
    const auto oldFind=cc::stockFind;const auto oldFit=cc::stockFit;const auto oldEval=rescue::evaluate;const auto oldId=sc::identify;
    cc::stockFind=&StockFind;cc::stockFit=&StockRate;rescue::evaluate=&Predicate;
    sc::identify=+[](W)->sc::Press{return {221,81,302,2,{701,777,702},{41,55,42}};};
    W selected{};const auto ok=cc::Find(params.data(),&selected);
    sc::rescue=sc::fitVm=false;fit::journal.store(nullptr);cc::stockFind=oldFind;cc::stockFit=oldFit;rescue::evaluate=oldEval;sc::identify=oldId;
    const sc::Search* ticket=nullptr;
    for(const auto& s:sc::completed)if(s.press.press==221)ticket=&s;
    if(!ok||!ticket||ticket->key.params!=reinterpret_cast<W>(params.data())||ticket->selected!=302||ticket->leaves!=2||
       ticket->entries[0].serial!=1||ticket->entries[1].worker!=1||ticket->entries[0].vmYes!=1||ticket->entries[1].accepted!=1)
        throw std::runtime_error("native Find and worker ratings must return to the same physical input");
    if(journal->events.next.load()!=4)throw std::runtime_error("two fit entries each need one corresponding return");
    const auto& event=journal->events.slots[2].values;
    if(event[5]!=ticket->key.serial||event[12]!=302||event[13]!=501||event[15]!=701||event[16]!=41||event[17]!=702||event[18]!=42)
        throw std::runtime_error("forwarded worker predicate lost its actual move or either resolved participant");
}
}
