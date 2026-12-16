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
    const std::string type=r.code?"Crash":"Freeze";
    const auto title=type+" in "+Version(r)+" at "+Site(r);
    const auto body=Encode("Version "+Version(r)+"\n"+type+" at "+Site(r)+"\n\nWhat happened before this?\n");
    const auto url="https://github.com/AlienEdam/tlou2-no-return-coop/issues/new?template=crash.yml&title="+
        Encode(title)+"&details="+body+"&body="+body;
    return std::wstring(url.begin(),url.end());
}
struct Notices {
    Incident latest{};
    std::vector<fs::path> files;
    void Load(const fs::path& root,std::uint64_t birth){
        for(const auto& zip:Reports(root)){
            if(Created(zip)>=birth)continue;
            const auto marker=Marker(zip,L".notice");
            Incident r;
            if(!ReadTicket(marker,r))continue;
            if(files.empty())latest=r;
            files.push_back(marker);
        }
    }
    void Shown() const {for(const auto& file:files)DeleteFileW(file.c_str());}
};
struct Startup {
    std::atomic<bool> menu{},finished{};
    void Scene(bool mainMenu,bool playing){
        if(playing)finished.store(true);
        menu.store(mainMenu&&!finished.load());
    }
    bool Active() const {return menu.load()&&!finished.load();}
};
inline Startup startup;
inline std::atomic<bool> observing{};
struct Panel {
    fs::path root,ini;
    Notices notices;
    bool asking{};
};
inline constexpr int FolderButton=1001,GitHubButton=1002;
inline INT_PTR CALLBACK DialogProc(HWND window,UINT message,WPARAM w,LPARAM l) noexcept {
    try {
        auto* panel=reinterpret_cast<Panel*>(GetWindowLongPtrW(window,DWLP_USER));
        if(message==WM_INITDIALOG){
            panel=reinterpret_cast<Panel*>(l);
            SetWindowLongPtrW(window,DWLP_USER,l);
            SetWindowTextW(window,L"No Return Co-op");
            const auto item=[&](const wchar_t* kind,const wchar_t* label,int id,int x,int y,int width,int height,DWORD extra){
                auto control=CreateWindowExW(0,kind,label,WS_CHILD|WS_VISIBLE|extra,x,y,width,height,window,
                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
                if(!control)throw std::runtime_error("report panel");
                SendMessageW(control,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
                return control;
            };
            RECT owner{};GetWindowRect(GetWindow(window,GW_OWNER),&owner);
            SetWindowPos(window,HWND_TOP,(owner.left+owner.right-470)/2,(owner.top+owner.bottom-186)/2,470,186,0);
            if(panel->asking){
                item(L"STATIC",L"Send crash reports automatically?\n\nAt the next startup, send a scrubbed minidump and build details to Sentry. "
                    L"You can change CrashUpload in NoReturnStandalone.ini.",0,16,12,424,72,0);
                item(L"BUTTON",L"Yes",IDYES,240,98,92,30,WS_TABSTOP);
            }else{
                const auto text=panel->notices.latest.code?
                    L"The game crashed last time\n\nOpen the report folder and drag the latest ZIP into your GitHub issue.":
                    L"The game froze last time\n\nOpen the report folder and drag the latest ZIP into your GitHub issue.";
                item(L"STATIC",text,0,16,12,424,72,0);
                item(L"BUTTON",L"Open report folder",FolderButton,16,98,144,30,WS_TABSTOP);
                item(L"BUTTON",L"Report on GitHub",GitHubButton,170,98,156,30,WS_TABSTOP);
            }
            const auto button=item(L"BUTTON",panel->asking?L"No":L"Close",IDCANCEL,342,98,92,30,WS_TABSTOP|BS_DEFPUSHBUTTON);
            SendMessageW(window,DM_SETDEFID,IDCANCEL,0);SetFocus(button);
            if(!SetTimer(window,1,75,nullptr))DestroyWindow(window);
            return FALSE;
        }
        if(!panel)return FALSE;
        if(message==WM_TIMER&&!startup.Active()){DestroyWindow(window);return TRUE;}
        if(message==WM_CLOSE||(message==WM_COMMAND&&(LOWORD(w)==IDCANCEL||LOWORD(w)==IDYES))){
            if(panel->asking)Consent(panel->ini,message==WM_COMMAND&&LOWORD(w)==IDYES);
            DestroyWindow(window);return TRUE;
        }
        if(message==WM_COMMAND&&!panel->asking&&startup.Active()){
            if(LOWORD(w)==FolderButton)ShellExecuteW(window,L"open",panel->root.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
            if(LOWORD(w)==GitHubButton)ShellExecuteW(window,L"open",Issue(panel->notices.latest).c_str(),nullptr,nullptr,SW_SHOWNORMAL);
            return TRUE;
        }
    }catch(...){DestroyWindow(window);}
    return FALSE;
}
inline bool Show(HWND game,Panel& panel){
    if(!startup.Active())return false;
    struct Template {DLGTEMPLATE dialog;WORD menu{},windowClass{},title{};};
    alignas(4) Template layout{};
    layout.dialog.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_CENTER;
    layout.dialog.cx=260;layout.dialog.cy=105;
    const auto window=CreateDialogIndirectParamW(GetModuleHandleW(nullptr),&layout.dialog,game,&DialogProc,
                                                   reinterpret_cast<LPARAM>(&panel));
    if(!window||!IsWindow(window))return false;
    ShowWindow(window,SW_SHOW);
    if(!panel.asking)panel.notices.Shown();
    MSG msg{};
    while(IsWindow(window)&&GetMessageW(&msg,nullptr,0,0)>0){
        if(!IsDialogMessageW(window,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
    }
    return true;
}
inline void StartMenu(const fs::path& gameDir,const fs::path& ini,std::uint64_t birth){
    observing.store(true);
    std::thread([gameDir,ini,birth]{
        try {
            Panel panel{gameDir/L"NoReturnCrashReports",ini,{},false};
            panel.notices.Load(panel.root,birth);
            const bool ask=Ask(ini);
            const bool upload=Enabled(ini)&&ParseDsn(Option(ini,L"CrashUploadDsn")).has_value();
            if(ask||upload||!panel.notices.files.empty()){
                HWND game{};
                while(!startup.finished.load()){
                    DWORD pid{};
                    game=GetForegroundWindow();
                    if(startup.Active()&&game&&GetWindowThreadProcessId(game,&pid)&&pid==GetCurrentProcessId())break;
                    Sleep(100);
                }
                if(startup.Active()&&game){
                    // The worker joins only on this menu thread. The game frame only publishes state.
                    std::jthread sender;
                    if(upload)try {
                        sender=std::jthread([root=panel.root,ini,birth]{
                            try {
                                auto active=[] {return startup.Active();};
                                UploadPrevious(root,ini,birth,active,[](const auto& endpoint,Bytes body,auto permitted){
                                    return Post(endpoint,std::move(body),permitted);
                                });
                            }catch(...){}
                        });
                    }catch(...){}
                    if(!panel.notices.files.empty())Show(game,panel);
                    if(ask){panel.asking=true;Show(game,panel);}
                }
            }
        }catch(...){}
        observing.store(false);
    }).detach();
}
}
