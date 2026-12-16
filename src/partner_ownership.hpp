// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>

namespace standalone::partner_ownership {
// A failed Resolve can mean an unreadable slot, an in-progress relocation,
// or retirement. Confirm loss against the same slot before forgetting it.
template<class Handle,class Read> bool Removed(Handle h,std::uintptr_t seatAddress,Read read){
    std::uintptr_t object{},again{};
    std::uint32_t generation{};
    std::uint8_t flags{};
    if(!h.slot||!h.generation||(h.slot&7)||!read(h.slot+8,object))return false;
    if(!object){
        // Seat() also fails during relocation. Demand an independent withdrawal
        // of the raw player registration, stable across the empty-slot check.
        Handle seat{},confirmed{};
        return read(seatAddress,seat)&&!seat.slot&&read(h.slot+8,again)&&!again&&
            read(seatAddress,confirmed)&&confirmed==seat;
    }
    if(!read(object+0x94,generation))return false;
    if(generation==h.generation&&(!read(object+0x0c,flags)||!(flags&1)))return false;
    return read(h.slot+8,again)&&again==object;
}
enum class Action {Keep,Clear,Publish};
template<class Handle,class Place>
Action Decide(bool paired,bool leaving,bool hub,std::uint64_t ticket,std::uint64_t expected,
              std::uint32_t start,std::uint64_t closing,Handle owner,Handle original,
              bool encounter,Place place,Place previous){
    const bool known=encounter&&place.node&&place.sub&&place.start;
    if(!paired||leaving||hub||ticket!=expected||(start&&start!=previous.start)||
       (known&&place!=previous)||(owner.slot&&original!=owner)||closing==previous.start)return Action::Clear;
    return known&&owner==original?Action::Publish:Action::Keep;
}
}
