#pragma once
#include <cstdint>
#include <cstring>
#include <span>

namespace standalone::hunted_prep {
using Bytes=std::span<const std::uint8_t>;
inline constexpr unsigned BodyBytes=4+32+5*8+1+8,TagBytes=32,WireBytes=BodyBytes+TagBytes;
inline bool Marker(Bytes b){return b.size()>=4&&!std::memcmp(b.data(),"NHP1",4);}
// The original preparation capability is shared with older peers. Only this
// exact signed shape goes to gameplay. A punch has the same label and 54 bytes.
inline bool PreparationWire(Bytes b){return b.size()==WireBytes&&Marker(b);}
}
