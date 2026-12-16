// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "crash_upload.hpp"
#include <shellapi.h>
#include <thread>
#pragma comment(lib,"shell32.lib")

namespace standalone::reports {
inline std::string Encode(std::string_view text){
    constexpr char hex[]="0123456789ABCDEF";
    std::string out;
    for(unsigned char ch:text){
        if((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='-'||ch=='.')out+=char(ch);
        else {out+='%';out+=hex[ch>>4];out+=hex[ch&15];}
    }
    return out;
}
inline std::wstring Issue(const Incident& r){
    if(!Valid(r))return {};
    const std::string type=r.code?"Abnormal exit":"Freeze";
    const auto title=type+" in "+Version(r)+" - "+Evidence(r)+" "+Site(r);
    const auto body=Encode("Version "+Version(r)+"\n"+type+" - "+Evidence(r)+" "+Site(r)+"\n\nWhat happened before this?\n");
    const auto url="https://github.com/AlienEdam/tlou2-no-return-coop/issues/new?template=crash.yml&title="+
        Encode(title)+"&details="+body+"&body="+body;
    return std::wstring(url.begin(),url.end());
}
struct Notice {
    fs::path zip;
    Record row{};
    bool Load(const fs::path& root,std::uint64_t birth){
        for(const auto& file:Reports(root)){
            Claim c;
            if(!c.Open(file)||c.row.birth>=birth||!c.row.notice)continue;
            zip=file;row=c.row;
            return true;
        }
        return false;
    }
    bool Acknowledge()const{
        Claim c;
        if(!c.Open(zip)||c.row.birth!=row.birth||c.row.zipCrc!=row.zipCrc||c.row.stamp!=row.stamp)return false;
        c.row.notice=0;
        return c.Commit();
    }
};
enum class Panel {None,Folder,GitHub,Question,Failed};
enum class Choice {None,Accept,Back};
struct Prompts {
    std::atomic<Panel> panel{};
    std::atomic<Choice> choice{};
    std::atomic<std::shared_ptr<const std::string>> text;
    void Show(Panel next,const std::string& message){
        text.store(std::make_shared<const std::string>(message));
        panel=next;
    }
    bool Pick(Startup& gate,Panel current,bool positive,bool focused,bool top,bool armed){
        if(!gate.Alive()||!focused||!top||!armed||current==Panel::None||!panel.compare_exchange_strong(current,Panel::None))return false;
        choice=positive?Choice::Accept:Choice::Back;
        return true;
    }
    static bool CanShow(bool focused,bool modal,bool pending,bool solo){
        return focused&&!modal&&!pending&&solo;
    }
};
inline Startup startup;
inline Prompts prompts;
inline std::atomic<bool> observing{};
inline void StopMenu(){
    startup.Stop();
    observing=false;
}
inline void EndWorker(){
    startup.Cancel();
    observing=false;
}
inline void ServeMenu(const fs::path& root,const fs::path& ini,std::uint64_t birth){
    const auto begin=GetTickCount64();
    while(startup.phase==Startup::Waiting&&GetTickCount64()-begin<90000)
        if(WaitForSingleObject(startup.cancelled,40)!=WAIT_TIMEOUT)return;
    if(!startup.Alive())return;
    // Look again during the verified startup menu for a previous helper that
    // publishes after relaunch. The source birth, not publication time, owns it.
    Prune(root);
    const auto started=GetTickCount64();
    std::jthread sender;
    if(Enabled(ini)&&ParseDsn(Option(ini,L"CrashUploadDsn")))try {
        sender=std::jthread([root,ini,birth,started](std::stop_token stop){
            try {
                Pass pass;
                while(!stop.stop_requested()&&startup.Alive()&&GetTickCount64()-started<30000){
                    pass.Run(root,ini,birth,startup,Transport{});
                    if(pass.tried>=5||(pass.until&&GetTickCount64()>=pass.until))break;
                    if(WaitForSingleObject(startup.cancelled,500)!=WAIT_TIMEOUT)break;
                }
            }catch(...){}
        });
    }catch(...){}
    Notice notice;
    ProfileVersion shownVersion;
    bool notified=false,ask=Ask(ini);
    Panel shown=Panel::None;
    ULONGLONG scan{};
    while(startup.Alive()){
        const auto action=prompts.choice.exchange(Choice::None);
        if(action!=Choice::None&&shown!=Panel::None){
            const bool yes=action==Choice::Accept;
            const auto previous=shown;shown=Panel::None;
            if(previous==Panel::Question){
                ask=false;
                if(!startup.Alive())break;
                const auto result=SaveConsent(ini,yes,shownVersion,+[]{return startup.Alive();});
                if(result!=SaveChoice::Saved){
                    shown=Panel::Failed;
                    prompts.Show(shown,result==SaveChoice::Unverified?
                        "The file was replaced, but the choice could not be verified. Check CrashUpload in NoReturnStandalone.ini.":
                        result==SaveChoice::Stale?"Settings changed in another window. Your choice was not saved.":
                        "Could not save the setting. Check that NoReturnStandalone.ini is writable.");
                }
            }else if(previous==Panel::Folder||previous==Panel::GitHub){
                if(yes||previous==Panel::GitHub){
                    const auto deadline=GetTickCount64()+3000;
                    while(startup.Alive()&&!notice.Acknowledge()){
                        if(GetTickCount64()>=deadline)return;
                        Sleep(50);
                    }
                    notified=true;
                }
                if(yes&&startup.Alive()){
                    const auto target=previous==Panel::Folder?root.wstring():Issue(notice.row.incident);
                    ShellExecuteW(nullptr,L"open",target.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
                }
                if(previous==Panel::Folder){
                    shown=Panel::GitHub;
                    prompts.Show(shown,"Drag "+notice.zip.filename().string()+" into the issue. Only share this ZIP.");
                }
            }
        }
        const auto now=GetTickCount64();
        if(shown==Panel::None&&now>=scan){
            scan=now+500;
            if(!notified&&notice.Load(root,birth)){
                shown=Panel::Folder;
                prompts.Show(shown,(notice.row.incident.code?"A previous session ended unexpectedly":"A previous session froze")+
                    std::string("<br>Report: ")+notice.zip.filename().string());
            }else if(ask){
                shownVersion=VersionOf(ini);
                if(!Ask(ini)){ask=false;continue;}
                shown=Panel::Question;
                prompts.Show(shown,"Send crash reports automatically?<br>Send a scrubbed minidump and build details to Sentry at the next startup. Change CrashUpload in NoReturnStandalone.ini.");
            }else if(now-started>=30000)break;
        }
        Sleep(40);
    }
    EndWorker();
}
struct MenuLifetime {
    std::jthread worker;
    void Start(const fs::path& dir,const fs::path& ini,std::uint64_t birth,bool verified) noexcept {
        if(!verified||!birth||!PinReporter()||!startup.Begin()){EndWorker();return;}
        try {
            observing=true;
            worker=std::jthread([dir,ini,birth]{
                try {ServeMenu(dir/L"NoReturnCrashReports",ini,birth);}catch(...){}
                EndWorker();
            });
        }catch(...){EndWorker();}
    }
    ~MenuLifetime(){EndWorker();Retire();}
};
}
