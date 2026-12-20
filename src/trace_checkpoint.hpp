#pragma once
#include "melee_trace.hpp"
#include <filesystem>
#include <ostream>

namespace standalone::melee_trace {
// The status thread is the only writer of these counters. A mapped write
// alone need not update LastWriteTime, even when many records arrived.
struct Checkpoint {
    U attempts{},flushed{},lastAttempt{},lastSuccess{},records{};
    DWORD flushError{},timeError{};
    void Save(const std::filesystem::path& file,Store* view,U now,bool final){
        if(!view||(!final&&attempts&&now-lastAttempt<4000))return;
        ++attempts;lastAttempt=now;
        if(!FlushViewOfFile(view,sizeof(Store))){flushError=GetLastError();return;}
        ++flushed;flushError=0;
        HANDLE handle=CreateFileW(file.c_str(),FILE_WRITE_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                                  nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(handle==INVALID_HANDLE_VALUE){timeError=GetLastError();return;}
        FILETIME time{};GetSystemTimeAsFileTime(&time);
        timeError=SetFileTime(handle,nullptr,nullptr,&time)?0:GetLastError();
        CloseHandle(handle);
        if(!timeError){
            lastSuccess=now;records=0;
            for(const auto& ring:view->h.rings)records+=Load(ring.write);
        }
    }
    void Write(std::ostream& out)const{
        out<<"{\"mapped\":"<<(memory.load()!=nullptr)<<",\"mappingError\":"<<initError.load()
           <<",\"attempts\":"<<attempts<<",\"flushed\":"<<flushed<<",\"lastAttempt\":"<<lastAttempt
           <<",\"lastSuccess\":"<<lastSuccess<<",\"records\":"<<records<<",\"flushError\":"<<flushError
           <<",\"timeError\":"<<timeError<<'}';
    }
};
inline Checkpoint checkpoint;
inline std::filesystem::path mappedPath;
}
