// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "partner_input_trace.hpp"
#include "partner_input_attachment.hpp"
#include <memory>

namespace standalone::partner_input {
// The rig uses 48-byte local rows: scale XYZ, quaternion XYZW and translation XYZ.
// Spare lanes are not transform inputs. History retains whole banks at 32 ms intervals.
using Joint=std::array<unsigned,12>;
constexpr unsigned maxJoints=4096, bankSlots=66;
struct BankHeader {Id epoch,tick,seq,actor,address,order;unsigned stage,count;};
struct Bank {std::atomic_flag busy{};BankHeader header{};std::array<Joint,maxJoints> rows{};};
inline Bank banks[3][bankSlots];
inline std::atomic<Id> lastBank[3]{};
// A pose bank is history, not a list of evaluated operands. Keep all raw
// rows for later inspection. The indexed joint and collision hooks observe
// the values that actually reach the stock consumers.
inline bool ReadBank(const Joint* data,unsigned count,Bank& save){
    __try {
        std::memcpy(save.rows.data(),data,count*sizeof(Joint));
        return true;
    }__except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR?
              EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){return false;}
}
inline void Draw(Context c,Stage stage,const Joint* rows,unsigned count){
    if(!c.life.actor||!rows||!count||count>maxJoints)return;
    const unsigned side=stage==Stage::JobInput?2u:unsigned(stage==Stage::DrawAfter);
    const auto now=GetTickCount64(),bucket=now/32;
    auto& bank=banks[side][bucket%bankSlots];
    const auto stamp=(c.epoch<<32)|static_cast<unsigned>(bucket);
    if(lastBank[side].exchange(stamp)==stamp||bank.busy.test_and_set(std::memory_order_acquire))return;
    const bool ok=ReadBank(rows,count,bank);
    bank.header={c.epoch,now,c.seq,c.life.actor,reinterpret_cast<Id>(rows),Serial(),static_cast<unsigned>(stage),ok?count:0u};
    bank.busy.clear(std::memory_order_release);
    if(!ok)++missed;
}
// Copy selected banks before encoding. No worker waits on disk or a compressor
// with a rolling slot held. The header immediately precedes its raw joint bank.
inline void CaptureDraws(Bytes& bytes,const Sample& hit){
    bytes.reserve(sizeof(Bank)*bankSlots*3);
    auto copy=std::make_unique<Joint[]>(maxJoints);
    for(auto& side:banks)for(auto& bank:side){
        if(bank.busy.test_and_set(std::memory_order_acquire)){++missed;continue;}
        auto h=bank.header;
        const bool keep=h.count&&h.order<=hit.order&&h.epoch==hit.epoch&&h.tick<=hit.tick&&hit.tick-h.tick<=2000;
        if(keep)std::memcpy(copy.get(),bank.rows.data(),h.count*sizeof(Joint));
        bank.busy.clear(std::memory_order_release);
        if(!keep)continue;
        Append(bytes,&h,sizeof h);Append(bytes,copy.get(),h.count*sizeof(Joint));
    }
}
// Run the delta pass on the private snapshot, never on a rolling slot.
inline void EncodeDraws(std::ostream& out,Bytes& bytes){
    BankHeader previousHeader{};
    Bytes previous;
    for(size_t offset=0;offset<bytes.size();){
        BankHeader h{};
        std::memcpy(&h,bytes.data()+offset,sizeof h);
        const auto n=sizeof(Joint)*h.count;
        auto* data=bytes.data()+offset+sizeof h;
        const bool delta=h.stage==previousHeader.stage&&h.actor==previousHeader.actor&&
            h.address==previousHeader.address&&h.count==previousHeader.count;
        previousHeader=h;
        if(delta){
            h.stage|=0x80000000u;
            std::memcpy(bytes.data()+offset,&h,sizeof h);
            for(size_t j=0;j<n;++j){
                const auto actual=data[j];data[j]^=previous[j];previous[j]=actual;
            }
        }else previous.assign(data,data+n);
        offset+=sizeof h+n;
    }
    Attachment(out,"poseBanks",bytes);
}
}
