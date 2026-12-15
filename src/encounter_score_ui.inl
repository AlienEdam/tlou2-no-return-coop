// GameFrame owns all Menu2 reads. The r92 passive window only consumes a
// completed board, a measured stock text boundary and a short display lease.
namespace scoreboard {
namespace panel {
struct Model {Display display{};float titleTop{};HWND game{};Id until{};};
inline std::mutex modelLock;
inline Model pending,painted;
inline std::atomic<HWND> window{};
inline std::atomic<bool> starting{};
inline constexpr UINT Refresh=WM_APP+137;
inline void Hide(){
    if(const auto w=window.load()){
        {std::lock_guard lock(modelLock);pending={};}
        ShowWindowAsync(w,SW_HIDE);
    }
}
inline void Text(HDC dc,RECT cell,const std::string& utf8,bool right){
    wchar_t wide[48]{};
    if(!MultiByteToWideChar(CP_UTF8,0,utf8.c_str(),-1,wide,48))return;
    DrawTextW(dc,wide,-1,&cell,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS|(right?DT_RIGHT:DT_LEFT));
}
inline void Paint(HWND w){
    PAINTSTRUCT ps{};HDC dc=BeginPaint(w,&ps);
    RECT r{};GetClientRect(w,&r);
    HDC back=CreateCompatibleDC(dc);
    HBITMAP bitmap=CreateCompatibleBitmap(dc,r.right,r.bottom);
    if(!back||!bitmap){if(back)DeleteDC(back);if(bitmap)DeleteObject(bitmap);EndPaint(w,&ps);return;}
    const auto oldBitmap=SelectObject(back,bitmap);SetBkMode(back,TRANSPARENT);
    const auto brush=CreateSolidBrush(RGB(26,24,23));FillRect(back,&r,brush);DeleteObject(brush);
    const int pad=(std::max)(3L,r.bottom/18),line=(r.bottom-2*pad)/5;
    const auto font=CreateFontW(-(std::max)(8,line*7/10),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    const auto oldFont=SelectObject(back,font);
    const char* labels[]{"CO-OP","Kills","Headshots","Accuracy","Revives"};
    const auto& board=painted.display.board;
    for(int i=0;i<5;++i){
        SetTextColor(back,i?RGB(230,226,219):RGB(255,251,243));
        const int y=pad+i*line;
        Text(back,{pad,y,r.right*36/100,y+line},labels[i],false);
        for(unsigned n=0;n<2;++n){
            const auto seat=static_cast<Seat>(n);const auto& v=board.player[n];
            std::string s;
            switch(i){
            case 0:s=PlayerName(v.look,seat);break;
            case 1:s=std::to_string(board.kills[n]);break;
            case 2:s=std::to_string(v.head);break;
            case 3:s=Accuracy(v);break;
            default:s=std::to_string(board.Revives(seat));break;
            }
            const LONG left=n?r.right*69/100:r.right*36/100,right=n?r.right-pad:r.right*67/100;
            Text(back,{left,y,right,y+line},s,true);
        }
    }
    BitBlt(dc,0,0,r.right,r.bottom,back,0,0,SRCCOPY);
    SelectObject(back,oldFont);DeleteObject(font);SelectObject(back,oldBitmap);DeleteObject(bitmap);DeleteDC(back);EndPaint(w,&ps);
}
inline void Layout(HWND w){
    Model m;{std::lock_guard lock(modelLock);m=pending;}
    RECT c{};POINT origin{};
    if(!m.game||GetTickCount64()>m.until||GetForegroundWindow()!=m.game||IsIconic(m.game)||
       !GetClientRect(m.game,&c)||!ClientToScreen(m.game,&origin)){ShowWindow(w,SW_HIDE);return;}
    const auto box=PanelRect(c.right,c.bottom,m.titleTop);
    if(box.w<=0||box.h<=0){ShowWindow(w,SW_HIDE);return;}
    const bool changed=painted.display.board!=m.display.board||painted.display.room!=m.display.room;
    painted=m;
    SetWindowPos(w,HWND_TOPMOST,origin.x+box.x,origin.y+box.y,box.w,box.h,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    if(changed)InvalidateRect(w,nullptr,FALSE);
}
inline LRESULT CALLBACK Proc(HWND w,UINT m,WPARAM wp,LPARAM lp){
    switch(m){
    case WM_TIMER:case Refresh:Layout(w);return 0;
    case WM_PAINT:Paint(w);return 0;
    case WM_ERASEBKGND:return 1;
    case WM_NCHITTEST:return HTTRANSPARENT;
    case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
    default:return DefWindowProcW(w,m,wp,lp);
    }
}
inline DWORD WINAPI Thread(void*){
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const wchar_t* name=L"NoReturnCoopEncounterScore";
    WNDCLASSW cls{};cls.lpfnWndProc=Proc;cls.hInstance=GetModuleHandleW(nullptr);cls.lpszClassName=name;
    if(!RegisterClassW(&cls)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS){starting=false;return 0;}
    const auto w=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
        name,L"Co-op encounter statistics",WS_POPUP,0,0,1,1,nullptr,nullptr,cls.hInstance,nullptr);
    if(!w){starting=false;return 0;}
    SetLayeredWindowAttributes(w,0,233,LWA_ALPHA);window.store(w);SetTimer(w,1,75,nullptr);Layout(w);
    MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
    return 0;
}
inline void Present(Model m){
    {std::lock_guard guard(modelLock);pending=m;}
    if(auto w=window.load()){PostMessageW(w,Refresh,0,0);return;}
    if(starting.exchange(true))return;
    if(const auto t=CreateThread(nullptr,0,Thread,nullptr,0,nullptr))CloseHandle(t);else starting=false;
}
}
inline bool StockTab(Id now,failed_board::return_ui::ScoreTab& tab){
    __try{
        return failed_board::return_ui::Read(0,now,&tab)==failed_board::Foreground::Scores&&tab.boardIndex>=0;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline void PanelFrame(Id now){
    static bool shown{};static Id next{};
    if(!installed||!failed_board::returnSupported)return;
    const auto d=ledger.View();
    if(!d.capable||d.retired||!d.token||encounter_outcome::journal.ScoreToken(d.room.start)!=d.token||
       (!d.ready&&(d.ending||!encounter_outcome::journal.AwaitingScore(d.token)))){
        if(shown){panel::Hide();shown=false;}return;
    }
    // Check the page every visible frame. Only refresh the passive surface at 10 Hz.
    if(!shown&&now<next)return;
    failed_board::return_ui::ScoreTab tab;const HWND game=GetForegroundWindow();
    DWORD pid{};if(game)GetWindowThreadProcessId(game,&pid);
    if(pid!=GetCurrentProcessId()||game==panel::window.load()||!StockTab(now,tab)||unsigned(tab.boardIndex)!=d.boardIndex){
        if(shown)panel::Hide();shown=false;next=now+100;return;
    }
    if(!d.ready){ledger.End(d.room);next=now+100;return;}
    if(!shown||now>=next){panel::Present({d,tab.titleTop,game,now+240});next=now+100;shown=true;}
}
}
