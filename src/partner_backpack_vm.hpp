#pragma once
#include "lib/join-run/native_memory.hpp"
namespace standalone::partner_backpack {
using BagResourcePoll=int(*)(void*,std::uint64_t);
inline void ServiceBag(native_join::native::Handle local,native_join::native::Handle peer,std::uint64_t now,
                       void* assets,BagResourcePoll poll);
}
