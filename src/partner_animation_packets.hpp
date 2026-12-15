// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "partner_input_trace.hpp"
#include "partner_input_attachment.hpp"

namespace standalone::partner_input {
// Animation floats are bit-packed alongside IDs and opcodes. Keep the bytes
// before dictionary decode, then check only typed operands as they become available.
struct PacketHeader {Id epoch,tick,seq,order;unsigned size,reserved;};
struct Packet {PacketHeader header{};std::array<unsigned char,4079> bytes{};};
struct PacketSlot {std::atomic_flag busy{};Packet packet{};};
inline std::array<PacketSlot,512> packets{};
inline std::atomic<Id> nextPacket{};
inline void PacketBefore(Context c,const unsigned char* data,size_t size){
    if(!c.life.actor||!size||size>Packet{}.bytes.size())return;
    auto& s=packets[nextPacket.fetch_add(1)%packets.size()];
    if(s.busy.test_and_set(std::memory_order_acquire)){++missed;return;}
    s.packet.header={c.epoch,GetTickCount64(),c.seq,Serial(),static_cast<unsigned>(size),0};
    std::memcpy(s.packet.bytes.data(),data,size);s.busy.clear(std::memory_order_release);
}
inline void AttachPackets(std::ostream& out,const Sample& hit){
    Bytes bytes;
    for(auto& s:packets){
        if(s.busy.test_and_set(std::memory_order_acquire)){++missed;continue;}
        const auto h=s.packet.header;
        const bool keep=h.size&&h.order<=hit.order&&h.epoch==hit.epoch&&h.tick<=hit.tick&&hit.tick-h.tick<=2000;
        Packet packet;
        if(keep)std::memcpy(&packet,&s.packet,sizeof(h)+h.size);
        s.busy.clear(std::memory_order_release);
        if(keep)Append(bytes,&packet,sizeof(h)+h.size);
    }
    Attachment(out,"animationPackets",bytes);
}
}
