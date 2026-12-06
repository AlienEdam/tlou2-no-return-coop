#pragma once
#include "../src/enemy_ping_voice.hpp"
#include <cstdio>
#include <stdexcept>

namespace r250_voice_submit_tests {
inline void Run(){
    namespace vox=standalone::ping_voice;
    const auto check=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
    check(!vox::MarkQueueAvailable(-1)&&vox::MarkQueueAvailable(0)&&vox::MarkQueueAvailable(95)&&
          !vox::MarkQueueAvailable(96)&&!vox::MarkQueueAvailable(97),"only available retail slots permit a mark submission");
    const vox::Request mark{vox::Voices[0].event,vox::Voices[0].takes[0]};
    check(mark.priority==-1,"mark retains the stock no-optional-field request");
    for(const auto result:{false,true}){
        volatile bool handed=false;
        unsigned calls=0;
        const auto stock=[&]{++calls;return result;};
        check(vox::SubmitRequest(mark,handed,stock)&&handed&&calls==1,"once handed over, mark never retries on a stock boolean");
        const vox::Request ordinary{vox::Voices[0].event,0};
        check(vox::SubmitRequest(ordinary,handed,stock)==result&&!handed&&calls==2,"ordinary effort and pain preserve both stock results");
    }
    volatile bool handed=false;
    volatile bool injectFault=true;
    bool caught=false;
    try{
        vox::SubmitRequest(mark,handed,[&]{
            if(injectFault)throw 1;
            return false;
        });
    }catch(int){caught=true;}
    check(caught&&handed,"fault after handing the request to retail cannot rearm the same mark");
    std::puts("PASS r250 mark voice consumes one retail submission while ordinary voice preserves both stock results");
}
}
