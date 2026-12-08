#pragma once
#include "lib/join-run/native_memory.hpp"
namespace native_join::appearance {class NativeAssets;}
namespace standalone::partner_backpack {
using CopyPalette=std::uint64_t(__fastcall*)(void*,void*,void*,unsigned,unsigned);
inline CopyPalette stockSkinCopy{};
inline void ServiceDrawnBag(native_join::native::Handle local,native_join::native::Handle peer,std::uint64_t now,void* vm,native_join::appearance::NativeAssets& assets);
using BagResourcePoll=int(*)(void*,std::uint64_t);
inline void ServiceBag(native_join::native::Handle local,native_join::native::Handle peer,std::uint64_t now,
                       void* assets,BagResourcePoll poll);
}
