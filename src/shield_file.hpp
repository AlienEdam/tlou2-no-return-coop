#pragma once
#include "shield_trace.hpp"
#include <filesystem>
#include <thread>

namespace standalone::shield_trace {
constexpr U Limit=512ULL*1024*1024;
struct Header {
    U magic=0x31444c45494853ULL,bytes=sizeof(Row),submitted{},accepted{},busy{},failed{},shortText{},unreadable{},missed{},error{};
};
struct Sink {
    HANDLE file=INVALID_HANDLE_VALUE;
    U offset=sizeof(Header),limit=Limit;
    std::array<Row,128> batch{};
    ~Sink(){if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);}
    bool Write(U at,const void* data,DWORD size){
        LARGE_INTEGER pos{};pos.QuadPart=at;DWORD n{};
        if(!SetFilePointerEx(file,pos,nullptr,FILE_BEGIN)||!WriteFile(file,data,size,&n,nullptr)||n!=size){
            const auto code=GetLastError();ioError.store(code?code:ERROR_WRITE_FAULT);return false;
        }
        return true;
    }
    bool Report(){
        Header h{};h.submitted=attempts.load();h.accepted=written.load();h.busy=dropped.load();h.failed=diskLost.load();
        h.shortText=truncated.load();h.unreadable=invalid.load();h.missed=gaps.load();h.error=ioError.load();
        return Write(0,&h,sizeof(h));
    }
    bool Open(const std::filesystem::path& path){
        file=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE){ioError.store(GetLastError());return false;}
        return Report();
    }
    size_t Drain(){
        const auto n=queue.Take(batch.data(),batch.size());
        if(!n)return 0;
        const auto take=ioError.load()?0:(std::min<U>)(n,(limit-offset)/sizeof(Row));
        if(take&&Write(offset,batch.data(),static_cast<DWORD>(take*sizeof(Row)))){
            offset+=take*sizeof(Row);written+=take;diskLost+=n-take;
            if(limit-offset<sizeof(Row))ioError.store(ERROR_DISK_FULL);
        }else diskLost+=n;
        return n;
    }
};
inline void Serve(std::stop_token stop,const std::filesystem::path& folder,U birth){
    Sink sink;
    try {
        const auto path=folder/(L"NoReturnStandalone.shield.v1."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(birth)+L".bin");
        bool report=birth&&sink.Open(path);
        if(!birth)ioError.store(ERROR_INVALID_DATA);
        U last{};
        do {
            for(unsigned i=0;i<128&&sink.Drain();++i){}
            const auto now=GetTickCount64();
            if(report&&now-last>=500){report=sink.Report();last=now;}
            Sleep(20);
        }while(!stop.stop_requested());
        enabled.store(false);
        while(sink.Drain()){}
        if(report)sink.Report();
    }catch(...){ioError.store(ERROR_NOT_ENOUGH_MEMORY);while(sink.Drain()){}}
}
}
