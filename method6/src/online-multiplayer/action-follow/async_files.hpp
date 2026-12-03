#pragma once
// Method6 r27: background file writer (one per module). r26 timing showed P2's status blocks taking 160-250 ms
// (max 826 ms) in the Join loop that also carries the enemy stream, and 70-229 ms in the Online worker, while P1 needed
// ~14 ms: file writes are slow on that PC. Workers now only build the text and queue it; this thread writes it.
// Jobs run in order. A replace of a path still waiting (with nothing queued after it for that path) takes the newer
// text. Queued bytes are bounded; a job that would exceed the bound is dropped and counted.
#include <Windows.h>
#include <cstdint>
#include <deque>
#include <string>
#include <utility>

namespace nr {
class AsyncFiles {
public:
    static constexpr std::uint64_t MaxQueuedBytes=32ULL*1024*1024;
    AsyncFiles()=default;AsyncFiles(const AsyncFiles&)=delete;AsyncFiles& operator=(const AsyncFiles&)=delete;
    // Local instances (tests) stop their thread after the queue drains. The module instance (Files()) is never destroyed.
    ~AsyncFiles(){
        AcquireSRWLockExclusive(&lock_);stop_=true;const HANDLE thread=thread_;ReleaseSRWLockExclusive(&lock_);WakeAllConditionVariable(&wake_);
        if(thread){WaitForSingleObject(thread,5000);CloseHandle(thread);}
    }
    // Whole-file replace through a temporary file and rename (no forced flush).
    void Replace(const std::wstring& path,std::string text){Push(Job{path,std::move(text),0,Kind::Replace});}
    // Append. cap: skip when the file would grow past it (0 = no cap). rotate: past cap, move the file to
    // <path>.previous and start a new one instead of skipping.
    void Append(const std::wstring& path,std::string text,std::uint64_t cap=0,bool rotate=false){
        if(text.empty())return;Push(Job{path,std::move(text),cap,rotate?Kind::Rotate:Kind::Append});
    }
    std::string Json(){
        AcquireSRWLockExclusive(&lock_);const auto pending=jobs_.size();const auto bytes=queuedBytes_;ReleaseSRWLockExclusive(&lock_);
        const auto n=[](const volatile std::uint64_t& v){return std::to_string(v);};
        return "{\"queued\":"+n(queued_)+",\"written\":"+n(written_)+",\"coalesced\":"+n(coalesced_)+",\"dropped\":"+n(dropped_)+",\"capped\":"+n(capped_)
            +",\"failed\":"+n(failed_)+",\"pending\":"+std::to_string(pending)+",\"pendingBytes\":"+std::to_string(bytes)+",\"maxJobMs\":"+n(maxJobMs_)
            +",\"slowJobs\":"+n(slow_)+",\"thread\":"+(thread_?"true":"false")+"}";
    }
    std::uint64_t Failed()const{return failed_;}
    // Tests: wait until every queued job is written.
    bool WaitIdle(DWORD ms){const auto until=GetTickCount64()+ms;
        for(;;){AcquireSRWLockExclusive(&lock_);const bool idle=jobs_.empty()&&!writing_;ReleaseSRWLockExclusive(&lock_);if(idle)return true;
            if(GetTickCount64()>until)return false;Sleep(2);}}
private:
    enum class Kind : std::uint8_t {Replace,Append,Rotate};
    struct Job {std::wstring path;std::string text;std::uint64_t cap{};Kind kind{};};
    void Push(Job job){
        AcquireSRWLockExclusive(&lock_);
        if(!thread_){thread_=CreateThread(nullptr,0,&AsyncFiles::Run,this,0,nullptr);if(thread_)SetThreadPriority(thread_,THREAD_PRIORITY_BELOW_NORMAL);}
        if(!thread_){ReleaseSRWLockExclusive(&lock_);Write(job);return;} // no thread: write here as before
        if(job.kind==Kind::Replace){
            for(auto it=jobs_.rbegin();it!=jobs_.rend();++it){if(it->path!=job.path)continue;
                if(it->kind==Kind::Replace){queuedBytes_-=it->text.size();queuedBytes_+=job.text.size();it->text=std::move(job.text);++coalesced_;
                    ReleaseSRWLockExclusive(&lock_);WakeConditionVariable(&wake_);return;}
                break;}
        }
        if(queuedBytes_+job.text.size()>MaxQueuedBytes){++dropped_;ReleaseSRWLockExclusive(&lock_);return;}
        queuedBytes_+=job.text.size();jobs_.push_back(std::move(job));++queued_;
        ReleaseSRWLockExclusive(&lock_);WakeConditionVariable(&wake_);
    }
    static DWORD WINAPI Run(void* self){static_cast<AsyncFiles*>(self)->Loop();return 0;}
    void Loop(){
        for(;;){
            AcquireSRWLockExclusive(&lock_);
            while(jobs_.empty()&&!stop_)SleepConditionVariableSRW(&wake_,&lock_,INFINITE,0);
            if(jobs_.empty()){ReleaseSRWLockExclusive(&lock_);return;}
            Job job=std::move(jobs_.front());jobs_.pop_front();queuedBytes_-=job.text.size();writing_=true;
            ReleaseSRWLockExclusive(&lock_);
            const auto started=GetTickCount64();Write(job);const auto ms=GetTickCount64()-started;
            AcquireSRWLockExclusive(&lock_);writing_=false;ReleaseSRWLockExclusive(&lock_);
            if(ms>maxJobMs_)maxJobMs_=ms;if(ms>50)++slow_;
        }
    }
    void Write(const Job& job){
        const DWORD error=GetLastError();
        if(job.kind==Kind::Replace){
            const auto temp=job.path+L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
            const HANDLE file=CreateFileW(temp.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
            bool ok=file!=INVALID_HANDLE_VALUE;DWORD done{};
            if(ok){ok=WriteFile(file,job.text.data(),static_cast<DWORD>(job.text.size()),&done,nullptr)&&done==job.text.size();CloseHandle(file);}
            if(ok)ok=MoveFileExW(temp.c_str(),job.path.c_str(),MOVEFILE_REPLACE_EXISTING)!=FALSE;
            if(ok)++written_;else{++failed_;DeleteFileW(temp.c_str());}
            SetLastError(error);return;
        }
        HANDLE file=CreateFileW(job.path.c_str(),FILE_APPEND_DATA|FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE){++failed_;SetLastError(error);return;}
        LARGE_INTEGER size{};if(!GetFileSizeEx(file,&size)){CloseHandle(file);++failed_;SetLastError(error);return;}
        if(job.cap&&static_cast<std::uint64_t>(size.QuadPart)+job.text.size()>job.cap){
            if(job.kind!=Kind::Rotate){CloseHandle(file);++capped_;SetLastError(error);return;}
            CloseHandle(file);MoveFileExW(job.path.c_str(),(job.path+L".previous").c_str(),MOVEFILE_REPLACE_EXISTING);
            file=CreateFileW(job.path.c_str(),FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(file==INVALID_HANDLE_VALUE){++failed_;SetLastError(error);return;}
        }
        DWORD done{};const bool ok=WriteFile(file,job.text.data(),static_cast<DWORD>(job.text.size()),&done,nullptr)&&done==job.text.size();
        CloseHandle(file);if(ok)++written_;else ++failed_;SetLastError(error);
    }
    SRWLOCK lock_=SRWLOCK_INIT;CONDITION_VARIABLE wake_=CONDITION_VARIABLE_INIT;std::deque<Job> jobs_;std::uint64_t queuedBytes_{};HANDLE thread_{};bool writing_{},stop_{};
    volatile std::uint64_t queued_{},written_{},coalesced_{},dropped_{},capped_{},failed_{},maxJobMs_{},slow_{};
};
inline AsyncFiles& Files(){static AsyncFiles* files=new AsyncFiles();return *files;} // never destroyed: no thread wait at process exit
}
