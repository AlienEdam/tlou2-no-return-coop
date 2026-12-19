#pragma once
#include "rescue_alignment.hpp"
#include <filesystem>

namespace standalone::rescue_alignment {
// Only the existing status worker owns this object and the detached batch.
struct File {
    HANDLE file=INVALID_HANDLE_VALUE;
    U rows{},limit=128ull*1024*1024/sizeof(Row);
    ~File(){if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);}
    bool Open(const std::filesystem::path& folder){
        if(file!=INVALID_HANDLE_VALUE)return true;
        FILETIME birth{},exit{},kernel{},user{};
        if(!GetProcessTimes(GetCurrentProcess(),&birth,&exit,&kernel,&user))return false;
        U stamp=(U(birth.dwHighDateTime)<<32)|birth.dwLowDateTime;
        const auto name=L"NoReturnStandalone.rescue-alignment.v1."+std::to_wstring(GetCurrentProcessId())+
            L"."+std::to_wstring(stamp)+L".bin";
        file=CreateFileW((folder/name).c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        return file!=INVALID_HANDLE_VALUE;
    }
    bool Write(const Row* data,U at,U n){
        LARGE_INTEGER offset{};offset.QuadPart=at*sizeof(Row);
        DWORD bytes{},wanted=static_cast<DWORD>(n*sizeof(Row));
        return SetFilePointerEx(file,offset,nullptr,FILE_BEGIN)&&WriteFile(file,data,wanted,&bytes,nullptr)&&bytes==wanted;
    }
    void Drain(Journal& j,const std::filesystem::path& folder){
        const auto* batch=j.Take();
        if(batch){
            const U n=(std::min)(U(batch->size),limit-1-rows);
            if(n<batch->size){j.capped=true;j.expired+=batch->size-n;}
            try{
                if(n&&Open(folder)&&Write(batch->rows,rows+1,n)){rows+=n;j.written+=n;}
                else j.failed+=n;
            }catch(...){j.failed+=n;}
        }
        if(file!=INVALID_HANDLE_VALUE){
            Row header("alignment-v1");
            header.sequence=rows;header.detail=j.Lost();header.flags=j.capped?16u:0u;
            if(!Write(&header,0,1))++headerErrors;
        }
    }
    inline static std::atomic<U> headerErrors{};
};
inline void Flush(const std::filesystem::path& folder){
    static File file;
    file.Drain(journal,folder);
}
}
