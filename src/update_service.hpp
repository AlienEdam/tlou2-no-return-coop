// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "update_package.hpp"
#include <winhttp.h>
#include <atomic>
#include <memory>
#pragma comment(lib,"winhttp.lib")

// One look for a newer version per launch, on its own thread. Nothing is
// downloaded or changed until the player chooses UPDATE.
namespace standalone::update {
enum class Stage {Off,Checking,Unreachable,Current,Offer,Downloading,Installing,Cancelled,Installed,Failed};
inline constexpr const char* StageNames[]={"off","checking","unreachable","current","offer","downloading",
    "installing","cancelled","installed","failed"};
struct Service {
    std::atomic<Stage> stage{};
    std::atomic<unsigned> percent{};
    std::atomic<bool> accepted{},cancelled{};
    std::atomic<std::shared_ptr<const Release>> release;
    void Accept(){accepted=true;accepted.notify_all();}
};
struct Files {
    std::filesystem::path plugin,folder;
    // Neither name ends in .asi, so a mod loader never picks them up.
    std::filesystem::path Fresh()const{return folder/L"NoReturnCoop.download";}
    std::filesystem::path Previous()const{return folder/L"NoReturnCoop.previous";}
};
// Fetch is (path, sink) -> bool. False from the sink stops the transfer.
template<class Fetch> void Run(Service& service,Fetch fetch,unsigned running,const Key& key,const Files& files){
    const std::wstring releases=L"/AlienEdam/tlou2-no-return-coop/releases/";
    service.stage=Stage::Checking;
    std::string text;
    const bool answered=fetch(releases+L"latest/download/update.txt",[&](std::span<const char> bytes){
        if(text.size()+bytes.size()>MaxNotice)return false;
        text.append(bytes.data(),bytes.size());
        return true;
    });
    const auto found=answered?Read(std::move(text),key):std::nullopt;
    if(!found){service.stage=Stage::Unreachable;return;}
    if(found->revision<=running){service.stage=Stage::Current;return;}
    service.release=std::make_shared<const Release>(*found);
    service.stage=Stage::Offer;
    service.accepted.wait(false);
    service.stage=Stage::Downloading;
    std::error_code error;
    std::filesystem::create_directories(files.folder,error);
    {
        Download file(files.Fresh(),*found);
        const auto path=releases+L"download/r"+std::to_wstring(found->revision)+L"/NoReturnCoop.asi";
        const bool received=file.Open()&&fetch(path,[&](std::span<const char> bytes){
            if(service.cancelled||!file.Add(bytes))return false;
            service.percent=file.Percent();
            return true;
        });
        if(service.cancelled){service.stage=Stage::Cancelled;return;}
        if(!received||!file.Finish()){service.stage=Stage::Failed;return;}
    }
    service.stage=Stage::Installing;
    const bool installed=Swap(files.plugin,files.Fresh(),files.Previous());
    if(!installed)DeleteFileW(files.Fresh().c_str());
    service.stage=installed?Stage::Installed:Stage::Failed;
}
// Plain HTTPS GET from github.com. GitHub answers with redirects to its file
// host. WinHTTP follows those, but never down to an unencrypted address.
struct Https {
    struct Handle {
        HINTERNET value{};
        explicit Handle(HINTERNET handle):value(handle){}
        Handle(const Handle&)=delete;
        Handle& operator=(const Handle&)=delete;
        ~Handle(){if(value)WinHttpCloseHandle(value);}
    };
    template<class Sink> bool operator()(const std::wstring& path,Sink sink)const{
        const Handle session{WinHttpOpen(L"NoReturnCoop/1",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0)};
        if(!session.value||!WinHttpSetTimeouts(session.value,5000,5000,5000,10000))return false;
        const Handle connection{WinHttpConnect(session.value,L"github.com",INTERNET_DEFAULT_HTTPS_PORT,0)};
        if(!connection.value)return false;
        const Handle request{WinHttpOpenRequest(connection.value,L"GET",path.c_str(),nullptr,nullptr,
            WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE|WINHTTP_FLAG_REFRESH)};
        DWORD disabled=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION,hops=5;
        DWORD policy=WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP,code{},length=sizeof(code);
        if(!request.value||!WinHttpSetOption(request.value,WINHTTP_OPTION_DISABLE_FEATURE,&disabled,sizeof(disabled))||
           !WinHttpSetOption(request.value,WINHTTP_OPTION_REDIRECT_POLICY,&policy,sizeof(policy))||
           !WinHttpSetOption(request.value,WINHTTP_OPTION_MAX_HTTP_AUTOMATIC_REDIRECTS,&hops,sizeof(hops))||
           !WinHttpSendRequest(request.value,nullptr,0,nullptr,0,0,0)||!WinHttpReceiveResponse(request.value,nullptr)||
           !WinHttpQueryHeaders(request.value,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&code,&length,nullptr)||
           code!=200)return false;
        const auto buffer=std::make_unique<std::array<char,65536>>();
        for(;;){
            DWORD count{};
            if(!WinHttpReadData(request.value,buffer->data(),static_cast<DWORD>(buffer->size()),&count))return false;
            if(!count)return true;
            if(!sink(std::span<const char>(buffer->data(),count)))return false;
        }
    }
};
inline Service service;
// The thread ends with the process. The plugin is never unloaded before that.
inline void Start(unsigned running,const Key& key,Files files)noexcept{
    if(Unset(key))return;
    struct Job {unsigned running;Key key;Files files;};
    try{
        std::unique_ptr<Job> job(new Job{running,key,std::move(files)});
        const auto thread=CreateThread(nullptr,0,[](void* raw)->DWORD{
            const std::unique_ptr<Job> owned(static_cast<Job*>(raw));
            try{Run(service,Https{},owned->running,owned->key,owned->files);}catch(...){service.stage=Stage::Failed;}
            return 0;
        },job.get(),0,nullptr);
        if(thread){job.release();CloseHandle(thread);}
    }catch(...){}
}
}
