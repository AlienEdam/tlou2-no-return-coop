#pragma once
#include "rescue_alignment.hpp"
#include <filesystem>
#include <vector>

namespace standalone::rescue_alignment {
// Append-only batches. A completed footer commits exactly one payload.
struct File {
    HANDLE file=INVALID_HANDLE_VALUE;
    U rows{},at{},limit=64000000;
    bool closed{};
    ~File(){if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);}
    bool Open(const std::filesystem::path& folder){
        if(file!=INVALID_HANDLE_VALUE)return true;
        FILETIME birth{},exit{},kernel{},user{};
        if(!GetProcessTimes(GetCurrentProcess(),&birth,&exit,&kernel,&user))return false;
        U stamp=(U(birth.dwHighDateTime)<<32)|birth.dwLowDateTime;
        const auto name=L"NoReturnCoop.rescue-alignment.v2."+std::to_wstring(GetCurrentProcessId())+
            L"."+std::to_wstring(stamp)+L".bin";
        file=CreateFileW((folder/name).c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        return file!=INVALID_HANDLE_VALUE;
    }
    bool Write(const void* data,U pos,U n){
        LARGE_INTEGER offset{};offset.QuadPart=pos;
        DWORD bytes{},wanted=static_cast<DWORD>(n);
        return SetFilePointerEx(file,offset,nullptr,FILE_BEGIN)&&WriteFile(file,data,wanted,&bytes,nullptr)&&bytes==wanted;
    }
    // Worker only. Each batch starts from zeros. One mask byte per
    // eight bytes of the row, followed by the changed bytes in bit order.
    using Buffer=std::vector<unsigned char>;
    static void Pack(Buffer& out,const Row& row,const Row* previous){
        const auto* p=reinterpret_cast<const unsigned char*>(&row);
        const auto* q=reinterpret_cast<const unsigned char*>(previous);
        for(size_t i=0;i<sizeof(Row);i+=8){
            const auto mask=out.size();out.push_back(0);
            for(unsigned j=0;j<8;++j){
                if(p[i+j]==(q?q[i+j]:0))continue;
                out[mask]|=static_cast<unsigned char>(1u<<j);
                out.push_back(p[i+j]);
            }
        }
    }
    void Drain(Journal& j,const std::filesystem::path& folder){
        if(closed)return;
        const bool final=j.stopping&&!j.producers;
        auto* batch=j.Take(final);
        if(!batch&&(!final||(!enabled&&!at)))return;
        // Even an idle tail commits the final split counters.
        Journal::Batch* const data=batch?batch:&j.batches[j.index];
        auto& h=*data->prior;
        // Take detached this ring from producers. Walk its logical span even
        // when eviction has moved the head before the ring filled.
        unsigned kept{};
        for(unsigned i=0;i<h.size;++i){
            auto& r=h.rows[(h.head+i)%Journal::History];
            if(r.tick+HistoryMs<data->at)continue;
            r.press=data->press;r.flags|=HistoryRow;
            if(kept!=i)h.rows[(h.head+kept)%Journal::History]=r;
            ++kept;
        }
        const U total=kept+data->size;
        const auto rowAt=[&](U i)->const Row&{
            return i<kept?h.rows[(h.head+i)%Journal::History]:data->rows[i-kept];
        };
        constexpr U markers=2*sizeof(Row),counts=sizeof(U)*std::size(Journal::Kinds);
        // Leave room for the final loss table and commit even at the byte cap.
        static_assert(counts==55*8);
        const U reserve=markers+counts+(final?0:markers);
        U n{};
        bool countedTail{};
        try{
            Buffer payload;
            payload.reserve(total*(sizeof(Row)+sizeof(Row)/8)+counts);
            const Row* prev=nullptr;
            for(;n<total;++n){
                const auto& row=rowAt(n);
                const auto before=payload.size();
                Pack(payload,row,prev);
                if(at+reserve+payload.size()>limit){payload.resize(before);break;}
                prev=&row;
            }
            if(n<total||at+reserve+payload.size()+sizeof(Row)/8>limit)j.capped=true;
            for(U i=n;i<total;++i)j.Lose(rowAt(i));
            j.expired+=total-n;countedTail=true;
            if(!n&&(!final||at+reserve>limit))return;
            const U encoded=payload.size();
            if(final)for(const auto& counter:j.lostByKind){
                const U value=counter.load();
                const auto bytes=reinterpret_cast<const unsigned char*>(&value);
                payload.insert(payload.end(),bytes,bytes+sizeof value);
            }
            Row header("alignment-v2",3,"mask1"),footer("committed-v2",3,"mask1");
            header.sequence=footer.sequence=n;header.order=footer.order=at;
            header.age=footer.age=encoded;
            // A final mask1 commit prefixes the footer with a checksummed
            // table of uint64 losses. It is not part of the row count.
            header.loss=final?3:0;
            footer.key={j.edgeLoss,j.lateEdges,j.expired,j.failed,j.entityBusy,j.missedBindings};
            U checksum=2166136261u;
            for(auto byte:payload)checksum=((checksum^byte)*16777619u)&0xffffffffu;
            header.clip=footer.clip=checksum;
            footer.detail=j.Lost();footer.flags=j.capped?Capped:0u;
            footer.sample=j.busy;footer.op=j.full;footer.parent=j.overrun;footer.caller=j.thinned;
            footer.loss=final?3:1;footer.press=final;
            std::memcpy(footer.reason+56,&n,sizeof n);
            if(Open(folder)&&Write(&header,at,sizeof(Row))&&
               (payload.empty()||Write(payload.data(),at+sizeof(Row),payload.size()))&&
               Write(&footer,at+sizeof(Row)+payload.size(),sizeof(Row))){
                at+=payload.size()+markers;rows+=n;j.written+=n;
                closed=final;
                if(final&&!result_trace::Closing()&&!FlushFileBuffers(file))++headerErrors;
                return;
            }
        }catch(...){if(!countedTail)n=total;}
        for(U i=0;i<n;++i)j.Lose(rowAt(i));
        ++headerErrors;j.failed+=n;
    }
    inline static std::atomic<U> headerErrors{};
};
inline void Flush(const std::filesystem::path& folder){
    static File file;
    file.Drain(journal,folder);
}
}
