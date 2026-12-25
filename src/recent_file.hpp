// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "result_trace.hpp"
#include <algorithm>
#include <deque>
#include <filesystem>
#include <string_view>

namespace standalone::recent_file {
using result_trace::Word;
inline constexpr Word MiB=1024*1024;
inline constexpr Word Motion=24*MiB,Combat=16*MiB,Camera=12*MiB,Traversal=32*MiB,Binding=16*MiB;
inline constexpr Word CombatEvents=20*MiB,MotionEvents=4*MiB,MotionMoves=8*MiB,BindingEvents=MiB,CameraEvents=8*MiB;
struct Handle {
    HANDLE file=INVALID_HANDLE_VALUE;
    void Close(){if(file!=INVALID_HANDLE_VALUE){CloseHandle(file);file=INVALID_HANDLE_VALUE;}}
    ~Handle(){Close();}
    bool Write(std::string_view data)const{
        DWORD n{};
        return data.empty()||(WriteFile(file,data.data(),static_cast<DWORD>(data.size()),&n,nullptr)&&n==data.size());
    }
};
// One background owner. Index whole committed batches, never individual
// frames. On overflow replace the file with its recent half plus the new
// batch. A partial replacement cannot corrupt the last good window.
// Combat and camera use at most five 20-digit counters plus field names
// and flags. Keep their closing record outside the data budget.
inline constexpr Word ClosingBytes=256;
class Window {
    struct Span {Word bytes,units;};
    std::deque<Span> spans_;
    Word size_{};
    const Word limit_,reserve_;
    result_trace::Counters& stats_;
    bool failed_{};
    bool Error(DWORD code){stats_.Error(code);return false;}
    static bool Seek(HANDLE file,Word offset){
        LARGE_INTEGER n{};n.QuadPart=static_cast<LONGLONG>(offset);
        return SetFilePointerEx(file,n,nullptr,FILE_BEGIN)!=FALSE;
    }
public:
    Window(Word bytes,result_trace::Counters& stats,Word reserve=0):
        limit_(bytes),reserve_((std::min)(bytes,reserve)),stats_(stats){}
    Word Size()const{return size_;}
    bool Append(const std::filesystem::path& path,std::string_view data,Word units=1,std::string_view header={}){
        return Store(path,data,units,header,limit_-reserve_);
    }
    // A checkpoint never rotates data. A final line consumes only its
    // reservation and is acknowledged only after the write succeeds.
    bool Summary(const std::filesystem::path& path,std::string_view line,std::string_view header,bool final){
        if(line.empty()||line.size()>reserve_||header.size()>limit_-reserve_)return Error(ERROR_BUFFER_OVERFLOW);
        const auto used=size_?size_:header.size();
        if(!final&&used+line.size()>limit_-reserve_)return true;
        if(used+line.size()>limit_)return Error(ERROR_BUFFER_OVERFLOW);
        return Store(path,line,0,header,final?limit_:limit_-reserve_);
    }
private:
    bool Store(const std::filesystem::path& path,std::string_view data,Word units,std::string_view header,Word budget){
        if(failed_||result_trace::Expired())return false;
        if(data.empty())return true;
        if(data.size()+header.size()>budget){
            // A single pathological batch must not wedge the queue forever.
            stats_.oversize+=units;stats_.evictedBytes+=data.size();
            if(!stats_.firstError.load())stats_.Error(ERROR_FILE_TOO_LARGE);
            return true;
        }
        Word remove{},evicted{};
        size_t discard{};
        if(size_+data.size()>budget){
            const auto target=(std::min)(budget/2,budget-data.size());
            while(size_-remove>target&&discard<spans_.size()){
                remove+=spans_[discard].bytes;evicted+=spans_[discard++].units;
            }
        }
        Handle source;
        source.file=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,
            size_?OPEN_EXISTING:CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(source.file==INVALID_HANDLE_VALUE)return Error(GetLastError());
        LARGE_INTEGER actual{};
        if(!GetFileSizeEx(source.file,&actual)||static_cast<Word>(actual.QuadPart)!=size_)return Error(ERROR_INVALID_DATA);
        if(!remove){
            if(!Seek(source.file,size_)||(!size_&&!source.Write(header))||!source.Write(data)){
                const auto code=GetLastError();
                if(!Seek(source.file,size_)||!SetEndOfFile(source.file))failed_=true;
                if(!size_){source.Close();if(!DeleteFileW(path.c_str()))failed_=true;}
                return Error(code);
            }
        }else{
            auto temp=path;temp+=L".rotate";
            Handle next;
            next.file=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(next.file==INVALID_HANDLE_VALUE)return Error(GetLastError());
            auto copy=[&]{
                if(!next.Write(header)||!Seek(source.file,header.size()+remove))return false;
                std::array<char,32768> buf;
                for(Word left=size_-header.size()-remove;left;){
                    if(result_trace::Expired()){SetLastError(ERROR_TIMEOUT);return false;}
                    const auto take=static_cast<DWORD>((std::min)(left,Word(buf.size())));
                    DWORD n{};
                    if(!ReadFile(source.file,buf.data(),take,&n,nullptr)||n!=take||!next.Write({buf.data(),n}))return false;
                    left-=n;
                }
                return next.Write(data);
            };
            const bool ready=copy();
            auto code=GetLastError();
            next.Close();source.Close();
            if(!ready||!MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING)){
                if(ready)code=GetLastError();
                DeleteFileW(temp.c_str());return Error(code);
            }
            while(discard){spans_.pop_front();--discard;}
            stats_.evictedBytes+=remove;stats_.evictedUnits+=evicted;
        }
        size_=(size_?size_:header.size())-remove+data.size();
        stats_.retained=size_;
        if(!spans_.empty()&&spans_.back().bytes+data.size()<=65536){
            spans_.back().bytes+=data.size();spans_.back().units+=units;
        }else spans_.push_back({data.size(),units});
        return true;
    }
};
// Small non-rotating companion for first failures and discrete events.
// Never overwrite an earlier launch and never resume across a failed write.
struct Events {
    Word size{};
    bool sealed{};
    void Append(const std::filesystem::path& path,std::string_view data,Word cap,result_trace::Counters& stats,Word units){
        if(data.empty())return;
        if(sealed||size+data.size()>cap||result_trace::Expired()){
            sealed=true;stats.eventLoss+=units;return;
        }
        Handle f;
        f.file=CreateFileW(path.c_str(),FILE_APPEND_DATA,FILE_SHARE_READ,nullptr,size?OPEN_EXISTING:CREATE_NEW,0,nullptr);
        if(f.file==INVALID_HANDLE_VALUE||!f.Write(data)){
            stats.Error(GetLastError());sealed=true;stats.eventLoss+=units;return;
        }
        size+=data.size();stats.eventBytes+=data.size(); // files can share one counter
    }
};
}
