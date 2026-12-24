// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "worker_deadline.hpp"
#include "crash_archive.hpp"
#include <shellapi.h>
#include <thread>
#pragma comment(lib,"shell32.lib")

namespace standalone::reports {
// Native menu lifetime only. No network objects or transport callbacks.
struct Startup {
    std::atomic<ULONGLONG> tick{};
    bool Alive(ULONGLONG now=GetTickCount64())const{
        const auto last=tick.load();
        return last&&last!=Capture::Closed&&(now<last||now-last<=Capture::FreshMs);
    }
    void Stop(){tick.store(Capture::Closed);}
    bool Observe(bool supported,bool menu,bool active,unsigned task,ULONGLONG now=GetTickCount64()){
        auto last=tick.load();
        if(!supported||!menu||active||task!=3||last==Capture::Closed||
           (last&&now>last&&now-last>Capture::FreshMs)){Stop();return false;}
        return tick.compare_exchange_strong(last,now);
    }
};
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
    fs::path blocked;
    ULONGLONG retryUntil{};
    bool retrying{};
    bool Load(const fs::path& root,std::uint64_t birth,ULONGLONG now=GetTickCount64()){
        retrying=false;
        bool busySeen=false;
        for(const auto& file:ReportNames(root)){
            Claim c;
            if(!c.Open(file)){
                if(!busySeen&&(c.state.busy||c.archive.busy)){
                    busySeen=true;
                    // The helper holds an exclusive claim across the POST.
                    // Retry on the menu worker without blocking input.
                    if(blocked!=file){blocked=file;retryUntil=now+2200;}
                    if(now<retryUntil){retrying=true;return false;}
                }
                continue;
            }
            if(c.row.birth>=birth||!c.row.notice)continue;
            if(!busySeen)blocked.clear();
            zip=file;row=c.row;
            return true;
        }
        if(!busySeen)blocked.clear();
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
    startup.Stop();CloseWindow();
    observing=false;
}
// Only the final Close or a successful browser launch dismisses the
// notice. Opening the folder leaves the subsequent GitHub choice pending.
template<class Open,class Live>
bool NoticeAction(const Notice& notice,Panel panel,bool accept,Open open,Live live){
    if(accept){
        const auto target=panel==Panel::Folder?notice.zip.parent_path().wstring():Issue(notice.row.incident);
        if(target.empty()||!live()||open(target)<=32)return false;
    }
    if(panel==Panel::Folder)return live();
    const auto deadline=GetTickCount64()+3000;
    while(live()){
        if(notice.Acknowledge())return true;
        if(GetTickCount64()>=deadline)return false;
        Sleep(50);
    }
    return false;
}
inline void ServeMenu(const fs::path& root,const fs::path& ini,std::uint64_t birth){
    const auto begin=GetTickCount64();
    while(!startup.tick.load()&&GetTickCount64()-begin<90000)Sleep(40);
    if(!startup.Alive())return;
    // Look again during the verified startup menu for a previous helper that
    // publishes after relaunch. The source birth, not publication time, owns it.
    Prune(root);
    const auto started=GetTickCount64();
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
                        "Settings were updated, but we could not verify your choice.":
                        result==SaveChoice::Stale?"Settings changed in another window. Your choice was not saved.":
                        "Could not save your crash reporting choice.");
                }
            }else if(previous==Panel::Folder||previous==Panel::GitHub){
                const auto open=[](const std::wstring& target){
                    return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",target.c_str(),nullptr,nullptr,SW_SHOWNORMAL));
                };
                if(!NoticeAction(notice,previous,yes,open,[]{return startup.Alive();})){
                    if(!startup.Alive())return;
                    shown=Panel::Failed;
                    prompts.Show(shown,"Could not complete the request. The report will be offered again next launch.");
                    notified=true;
                    continue;
                }
                notified=true;
                if(previous==Panel::Folder){
                    shown=Panel::GitHub;
                    prompts.Show(shown,"Drag "+notice.zip.filename().string()+" into the issue. Only share this ZIP.");
                }
            }
        }
        const auto now=GetTickCount64();
        if(shown==Panel::None&&now>=scan){
            scan=now+500;
            if(!notified&&now-started<30000&&notice.Load(root,birth,now)){
                shown=Panel::Folder;
                prompts.Show(shown,(notice.row.incident.code?"A previous session ended unexpectedly":"A previous session froze")+
                    std::string("<br>Report: ")+notice.zip.filename().string());
            }else if(!notified&&notice.retrying){
                scan=now+100;
            }else if(ask){
                shownVersion=VersionOf(ini);
                if(!Ask(ini)){ask=false;continue;}
                shown=Panel::Question;
                prompts.Show(shown,"Allow automatic crash reports?<br>At startup, the mod can send a scrubbed minidump and build details to Sentry. Nothing is sent without a valid upload destination.");
            }else if(now-started>=30000)break;
        }
        Sleep(40);
    }
}
struct MenuLifetime {
    std::jthread worker;
    void Start(const fs::path& dir,const fs::path& ini,std::uint64_t birth,bool verified) noexcept {
        if(!verified||!birth||!PinReporter()){StopMenu();return;}
        try {
            observing=true;
            worker=std::jthread([dir,ini,birth]{
                try {ServeMenu(dir/L"NoReturnCrashReports",ini,birth);}catch(...){}
                StopMenu();
            });
        }catch(...){StopMenu();}
    }
    ~MenuLifetime(){StopMenu();Retire();result_trace::Finish(worker,"menu worker");}
};
}
