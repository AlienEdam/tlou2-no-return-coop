#pragma once
#include "rescue_alignment.hpp"
#include <filesystem>
#include <vector>

namespace standalone::rescue_alignment {
// Append-only batches. A completed footer commits exactly one payload.
struct File {
    HANDLE file=INVALID_HANDLE_VALUE;
    U rows{},at{},limit=64000000;
    ~File(){if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);}
    bool Open(const std::filesystem::path& folder){
        if(file!=INVALID_HANDLE_VALUE)return true;
        FILETIME birth{},exit{},kernel{},user{};
        if(!GetProcessTimes(GetCurrentProcess(),&birth,&exit,&kernel,&user))return false;
        U stamp=(U(birth.dwHighDateTime)<<32)|birth.dwLowDateTime;
        const auto name=L"NoReturnStandalone.rescue-alignment.v2."+std::to_wstring(GetCurrentProcessId())+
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
        const bool final=j.stopping&&!j.producers;
        auto* batch=j.Take(final);
        if(!batch&&(!final||(!enabled&&!at)))return;
        // Even an idle tail commits the final split counters.
        Journal::Batch* const data=batch?batch:&j.batches[j.index];
        auto& h=*data->prior;
        Row* prior=h.rows;
        if(h.size){
            std::rotate(prior,prior+h.head,prior+h.size);
            for(unsigned i=0;i<h.size;++i){
                auto& r=prior[i];r.press=data->press;r.flags|=HistoryRow;
            }
            while(h.size&&prior->tick+HistoryMs<data->at){++prior;--h.size;}
        }
        const U total=h.size+data->size;
        constexpr U markers=2*sizeof(Row);
        U n{};
        try{
            Buffer payload;
            payload.reserve(total*(sizeof(Row)+sizeof(Row)/8));
            const Row* prev=nullptr;
            for(;n<total;++n){
                const auto& row=n<h.size?prior[n]:data->rows[n-h.size];
                const auto before=payload.size();
                Pack(payload,row,prev);
                if(at+markers+payload.size()>limit){payload.resize(before);break;}
                prev=&row;
            }
            if(n<total||at+payload.size()+2*markers+sizeof(Row)/8>limit){
                j.capped=true;j.expired+=total-n;
            }
            if(!n&&(!final||at+markers>limit))return;
            Row header("alignment-v2",3,"mask1"),footer("committed-v2",3,"mask1");
            header.sequence=footer.sequence=n;header.order=footer.order=at;
            header.age=footer.age=payload.size();
            U checksum=2166136261u;
            for(auto byte:payload)checksum=((checksum^byte)*16777619u)&0xffffffffu;
            header.clip=footer.clip=checksum;
            footer.detail=j.Lost();footer.flags=j.capped?Capped:0u;
            footer.sample=j.busy;footer.op=j.full;footer.parent=j.overrun;footer.caller=j.thinned;
            footer.loss=1;footer.press=final;
            std::memcpy(footer.reason+56,&n,sizeof n);
            if(Open(folder)&&Write(&header,at,sizeof(Row))&&
               (payload.empty()||Write(payload.data(),at+sizeof(Row),payload.size()))&&
               Write(&footer,at+sizeof(Row)+payload.size(),sizeof(Row))){
                at+=payload.size()+markers;rows+=n;j.written+=n;
                if(final&&!FlushFileBuffers(file))++headerErrors;
                return;
            }
        }catch(...){n=total;}
        ++headerErrors;j.failed+=n;
    }
    inline static std::atomic<U> headerErrors{};
};
inline void Flush(const std::filesystem::path& folder){
    static File file;
    file.Drain(journal,folder);
}
}
