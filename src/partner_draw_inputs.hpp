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
inline unsigned BadJoint(const Joint& row){
    unsigned mask=0;
    for(unsigned i=0;i<12;++i)
        if(i!=3&&i!=11&&(row[i]&0x7f800000u)==0x7f800000u)mask|=1u<<i;
    return mask;
}
inline bool ReadBank(const Joint* data,unsigned count,Bank* save,Joint& sample,unsigned& index){
    __try {
        if(save){std::memcpy(save->rows.data(),data,count*sizeof(Joint));data=save->rows.data();}
        sample=data[0];index=0;
        for(unsigned i=0;i<count;++i)if(BadJoint(data[i])){sample=data[i];index=i;break;}
        sample[3]=sample[11]=0;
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
    const bool save=lastBank[side].exchange(stamp)!=stamp&&!bank.busy.test_and_set(std::memory_order_acquire);
    Joint sample{};unsigned index{};
    const bool ok=ReadBank(rows,count,save?&bank:nullptr,sample,index);
    if(save){
        bank.header={c.epoch,now,c.seq,c.life.actor,reinterpret_cast<Id>(rows),Serial(),static_cast<unsigned>(stage),ok?count:0u};
        bank.busy.clear(std::memory_order_release);
    }
    if(ok)Observe(c,stage,sample.data(),12,index,reinterpret_cast<Id>(rows+index));
    else ++missed;
}
// Copy selected banks before encoding. No worker waits on disk or a compressor
// with a rolling slot held. The header immediately precedes its raw joint bank.
inline void AttachDraws(std::ostream& out,const Sample& hit){
    Bytes bytes;
    auto copy=std::make_unique<Joint[]>(maxJoints);
    auto previous=std::make_unique<Joint[]>(maxJoints);
    BankHeader previousHeader{};
    for(auto& side:banks)for(auto& bank:side){
        if(bank.busy.test_and_set(std::memory_order_acquire)){++missed;continue;}
        auto h=bank.header;
        const bool keep=h.count&&h.order<=hit.order&&h.epoch==hit.epoch&&h.tick<=hit.tick&&hit.tick-h.tick<=2000;
        if(keep)std::memcpy(copy.get(),bank.rows.data(),h.count*sizeof(Joint));
        bank.busy.clear(std::memory_order_release);
        if(!keep)continue;
        const bool delta=h.stage==previousHeader.stage&&h.actor==previousHeader.actor&&h.address==previousHeader.address&&h.count==previousHeader.count;
        previousHeader=h;
        if(delta){
            h.stage|=0x80000000u;
            for(unsigned j=0;j<h.count;++j)for(unsigned k=0;k<12;++k){
                const auto actual=copy[j][k];copy[j][k]^=previous[j][k];previous[j][k]=actual;
            }
        }else std::memcpy(previous.get(),copy.get(),h.count*sizeof(Joint));
        Append(bytes,&h,sizeof h);Append(bytes,copy.get(),h.count*sizeof(Joint));
    }
    Attachment(out,"poseBanks",bytes);
}
}
