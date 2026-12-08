#pragma once
#include "lib/join-run/native_memory.hpp"
namespace standalone::partner_backpack {
using CopyPalette=std::uint64_t(__fastcall*)(void*,void*,void*,unsigned,unsigned);
inline bool ObserveBagPalette(CopyPalette copy,void* ctx,void* other,void* input,unsigned segment,unsigned flags,std::uint64_t& result);
inline void ServiceDrawnBag(native_join::native::Handle local,native_join::native::Handle peer,std::uint64_t now,void* vm);
using BagResourcePoll=int(*)(void*,std::uint64_t);
inline void ServiceBag(native_join::native::Handle local,native_join::native::Handle peer,std::uint64_t now,
                       void* assets,BagResourcePoll poll);
}
