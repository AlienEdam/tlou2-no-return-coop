#pragma once
#include "rescue_alignment.hpp"
#include <filesystem>

namespace standalone::rescue_alignment {
// Append-only batches. A completed footer commits exactly one payload.
struct File {
    HANDLE file=INVALID_HANDLE_VALUE;
    U rows{},at{},limit=128ull*1024*1024/sizeof(Row);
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
    bool Write(const Row* data,U pos,U n){
        if(!n)return true;
        LARGE_INTEGER offset{};offset.QuadPart=pos*sizeof(Row);
        DWORD bytes{},wanted=static_cast<DWORD>(n*sizeof(Row));
        return SetFilePointerEx(file,offset,nullptr,FILE_BEGIN)&&WriteFile(file,data,wanted,&bytes,nullptr)&&bytes==wanted;
    }
    void Drain(Journal& j,const std::filesystem::path& folder){
        auto* batch=j.Take(j.stopping);
        if(!batch)return;
        auto& h=*batch->prior;
        Row* prior=h.rows;
        if(h.size){
            std::rotate(prior,prior+h.head,prior+h.size);
            for(unsigned i=0;i<h.size;++i){
                auto& r=prior[i];r.press=batch->press;r.flags|=HistoryRow;
            }
            while(h.size&&prior->tick+HistoryMs<batch->at){++prior;--h.size;}
        }
        const U total=h.size+batch->size;
        const U n=at+2<limit?(std::min)(total,limit-at-2):0;
        if(at+n+4>limit){j.capped=true;j.expired+=total-n;}
        if(!n)return;
        const U pre=(std::min)(U(h.size),n);
        Row header("alignment-v2"),footer("committed-v2");
        header.sequence=footer.sequence=n;header.order=footer.order=at;
        footer.detail=j.Lost();footer.flags=j.capped?Capped:0u;
        // The final word detects a torn marker even after its event name.
        std::memcpy(footer.reason+56,&n,sizeof n);
        try{
            if(Open(folder)&&Write(&header,at,1)&&Write(prior,at+1,pre)&&
               Write(batch->rows,at+1+pre,n-pre)&&Write(&footer,at+1+n,1)){
                at+=n+2;rows+=n;j.written+=n;return;
            }
        }catch(...){}
        ++headerErrors;j.failed+=n;
    }
    inline static std::atomic<U> headerErrors{};
};
inline void Flush(const std::filesystem::path& folder){
    static File file;
    file.Drain(journal,folder);
}
}
