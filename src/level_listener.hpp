#pragma once
#include "native-join-run/native_memory.hpp"

namespace standalone {
// The level manager has one intrusive-list node shared by these two process
// instances. Keep its selected recipient alongside the two logical owners.
struct LevelListener {
    using Handle=native_join::native::Handle;
    Handle recipient{},second{};
    bool Add(Handle candidate,bool linked) {
        if(!linked){recipient=candidate;second={};return true;}
        if(candidate.slot && candidate!=recipient)second=candidate;
        return false;
    }
    bool Remove(bool recipientLive) {
        if(second.slot){
            if(!recipientLive)recipient=second;
            second={};return false;
        }
        recipient={};return true;
    }
};
}
