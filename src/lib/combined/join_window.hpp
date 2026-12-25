#pragma once
// Combined dev16: the Host/Join window of the join ASI (research/join-flow FINDINGS.md C.1-C.4, SOLO-CHECK-RESULTS.md).
// - Role comes from NoReturnEncounterJoin.ini (host on P1's PC, join on the friend's), as before.
// - Pairing=window (the default; Pairing=ini keeps the old fixed INI pairing): no PeerAddress or SessionKey needed. The
//   host shows its private addresses and a join code; the friend types the host's address and the code. The code
//   handshake (join_handshake.hpp) runs on the bridge port + 2 and produces the session key both ASIs use.
// - The result is published in NoReturnJoinPairing (pairing_export.hpp) for the join's network loop and the bridge.
// - P2's "Create the run" asks the bridge (frame callback) to open the game's own character select with P1's run type;
//   the join's step-9 guard writes P1's run type again when the run starts.
// The window runs on its own thread; it never calls the game. No code, key or address is written to disk.
#include "join_handshake.hpp"
#include "../join-run/join_observation.hpp"
#include "pairing_export.hpp"
#include "../run-join/encounter-join/net_sim.hpp"
#include <ws2tcpip.h>
#include <mswsock.h>
#include "../../melee_trace.hpp"
#include <iphlpapi.h>
#include <commctrl.h>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

extern "C" __declspec(dllexport) join_flow::PairingExport NoReturnJoinPairing{};

namespace join_flow {
inline constexpr std::uint64_t FriendGoneMs=10000;   // removal of the friend's copy after this long without them
inline constexpr std::uint64_t AutoOpenAfterMs=15000; // the window opens once, this long after start, if unpaired

// dev16 timings: menu hooks wait for the bridge's pin check (or this long without a bridge); auto-connect retries; a
// pairing whose friend is not heard for this long is redone (JoinCode=off only).
inline constexpr std::uint64_t MenuHookWaitMs=180000,AutoRetryMs=5000,ReconnectAfterMs=30000;
inline bool ParseHost(std::wstring text,std::uint16_t defaultPort,Endpoint& out,PeerScope scope=PeerScope::PrivateNetwork);

struct WindowConfig {
    bool window=true,host=false,leaveInEncounter=true,codeOff=false; // codeOff: [NoReturnOnline] JoinCode=off (dev16, testing)
    bool newRunFollowsHost=true;   // [NoReturnEncounterJoin] NewRunFollowsHost (dev16): P2's New Run opens character select
    bool autoJoin=false;           // [NoReturnOnline] JoinAddress set (dev16): pre-filled; with JoinCode=off, connects by itself
    Endpoint autoHost{};std::wstring joinAddress;
    std::uint32_t bindIp=0;        // host order; 0 = any
    std::uint16_t bridgePort=28771;
    std::wstring folder;
};
// [NoReturnOnline] Pairing: window (default) | ini. BindAddress/BindPort as the bridge reads them.
inline bool ReadWindowConfig(const std::wstring& online,const std::wstring& join,WindowConfig& out,std::string& error,bool dynamicAddress=false) {
    auto get=[&](const std::wstring& path,const wchar_t* section,const wchar_t* name,const wchar_t* fallback) {
        std::wstring s(256,L'\0');
        const auto n=GetPrivateProfileStringW(section,name,fallback,s.data(),static_cast<DWORD>(s.size()),path.c_str());
        s.resize(n<s.size()?n:0);return s;
    };
    if(get(online,L"NoReturnOnline",L"Enabled",L"0")!=L"1") {error="bridge disabled";return false;}
    const auto pairing=get(online,L"NoReturnOnline",L"Pairing",L"window");
    if(pairing!=L"window" && pairing!=L"ini") {error="Pairing must be window or ini";return false;}
    out.window=pairing==L"window";
    const auto joinCode=get(online,L"NoReturnOnline",L"JoinCode",L"on");
    if(_wcsicmp(joinCode.c_str(),L"off")==0) out.codeOff=true;
    else if(_wcsicmp(joinCode.c_str(),L"on")==0) out.codeOff=false;
    else {error="JoinCode must be on or off";return false;}
    const auto port=get(online,L"NoReturnOnline",L"BindPort",L"28771");
    if(port.empty() || port.size()>5 || port.find_first_not_of(L"0123456789")!=std::wstring::npos) {error="BindPort";return false;}
    const auto value=std::stoul(port);
    if(value<1 || value>65533) {error="BindPort";return false;}
    out.bridgePort=static_cast<std::uint16_t>(value);
    IN_ADDR address{};
    if(InetPtonW(AF_INET,get(online,L"NoReturnOnline",L"BindAddress",L"0.0.0.0").c_str(),&address)!=1) {error="BindAddress";return false;}
    out.bindIp=ntohl(address.s_addr);
    if(out.bindIp && !Endpoint{out.bindIp,1}.Private()) {error="private addresses only";return false;}
    out.host=dynamicAddress||get(join,L"NoReturnEncounterJoin",L"Role",L"")==L"host";
    out.leaveInEncounter=GetPrivateProfileIntW(L"NoReturnEncounterJoin",L"LeaveRemovesInEncounter",1,join.c_str())!=0;
    out.newRunFollowsHost=GetPrivateProfileIntW(L"NoReturnEncounterJoin",L"NewRunFollowsHost",1,join.c_str())!=0;
    // Native JOIN RUN gets its destination from the per-attempt prompt. Stale
    // legacy Role/JoinAddress entries must neither select a role nor block startup.
    out.joinAddress=dynamicAddress?std::wstring{}:get(online,L"NoReturnOnline",L"JoinAddress",L"");
    out.autoJoin=false;out.autoHost={};
    if(!out.joinAddress.empty()) {
        if(!ParseHost(out.joinAddress,out.bridgePort,out.autoHost)) {error="JoinAddress must be a private address (optionally :port)";return false;}
        out.autoJoin=true;
    }
    return true;
}

// dev16 counters and switches shared with the join's menu hooks (runtime.cpp).
inline std::atomic<std::uint64_t> newRunPresses{},newRunRedirects{},autoAttempts{},repairs{};
inline std::atomic<int> menuHookState{0}; // 0 waiting for the bridge, 1 installed, 2 installed without a bridge, 3 refused, 4 not used
inline std::atomic<bool> newRunFollowsHost{true};
inline const char* MenuHookName(int s) {
    switch(s) {case 0:return "waiting_for_bridge";case 1:return "installed";case 2:return "installed_no_bridge";case 3:return "refused";default:return "not_used";}
}
// The No Return page's New Run pushes page 1 (Standard / Custom / Daily, game 0xfd88ff). On P2's PC, while paired, the
// friend is heard and P1's run type is known, open the game's character select (page 5) instead: the difficulty and
// Custom pages don't matter, the seed and settings come from P1 (FINDINGS.md B.1). Any other case keeps the game's page.
inline int NewRunPageFor(int page,bool follow,bool joinRole,bool windowPairing,bool paired,bool present,int hostType) {
    return page==1 && follow && joinRole && windowPairing && paired && present && (hostType==0 || hostType==1)?5:page;
}
// The bridge's status file says its join-flow pin check is done in THIS game session: setup true and a tick between
// the join's start and now (a file from an earlier session, or from before a reboot, fails one of the two).
inline bool BridgeSetupIn(std::string_view json,std::uint64_t since,std::uint64_t now) {
    if(json.find("\"kind\":\"join-flow-bridge-v1\"")==std::string_view::npos || json.find("\"setup\":true")==std::string_view::npos) return false;
    const auto at=json.find("\"tick\":");
    if(at==std::string_view::npos) return false;
    std::uint64_t tick=0;std::size_t i=at+7,digits=0;
    for(;i<json.size() && json[i]>='0' && json[i]<='9';++i,++digits) {
        if(digits>=19) return false; // 19 digits never overflow 64 bits
        tick=tick*10+static_cast<std::uint64_t>(json[i]-'0');
    }
    return digits && tick>=since && tick<=now;
}
inline bool BridgeSetupSince(const std::wstring& folder,std::uint64_t since,std::uint64_t now) {
    std::string text(8192,'\0');DWORD read=0;
    const HANDLE file=CreateFileW((folder+L"\\NoReturnJoinFlowBridge.json").c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
        nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE) return false;
    const bool ok=ReadFile(file,text.data(),static_cast<DWORD>(text.size()),&read,nullptr)!=0;CloseHandle(file);
    return ok && BridgeSetupIn(std::string_view(text.data(),read),since,now);
}
// JoinCode=off: a pairing whose friend hasn't been heard for ReconnectAfterMs is redone (the friend restarted the game).
inline bool ShouldRepair(bool paired,bool present,std::uint64_t changedAt,std::uint64_t now) {
    return paired && !present && now>=changedAt && now-changedAt>=ReconnectAfterMs;
}

// The window-side writer of the export. Writers are serialised; the readers use the sequence lock.
class Pairing {
    SRWLOCK lock_=SRWLOCK_INIT;
public:
    void Start(bool window,bool leaveInEncounter) {
        AcquireSRWLockExclusive(&lock_);
        WritePairing(NoReturnJoinPairing,[&](PairingExport& e){e.version=ExportVersion;e.windowPairing=window?1:0;e.leaveInEncounter=leaveInEncounter?1:0;});
        ReleaseSRWLockExclusive(&lock_);
    }
    void Set(std::uint32_t ip,std::uint16_t bridgePort,const Bytes32& key) {
        const auto tag=EncounterTag(key);
        AcquireSRWLockExclusive(&lock_);
        WritePairing(NoReturnJoinPairing,[&](PairingExport& e){
            ++e.epoch;e.paired=1;e.peerIp=ip;e.peerBridgePort=bridgePort;std::memcpy(e.key,key.data(),sizeof(e.key));
            std::memcpy(e.tag,tag.data(),sizeof(e.tag));e.friendPresent=0;e.friendChangedAt=GetTickCount64();});
        ReleaseSRWLockExclusive(&lock_);
    }
    void Clear() {
        AcquireSRWLockExclusive(&lock_);
        WritePairing(NoReturnJoinPairing,[&](PairingExport& e){
            ++e.epoch;e.paired=0;e.peerIp=0;e.peerBridgePort=0;SecureZeroMemory(e.key,sizeof(e.key));SecureZeroMemory(e.tag,sizeof(e.tag));
            if(e.friendPresent) {e.friendPresent=0;e.friendChangedAt=GetTickCount64();}});
        ReleaseSRWLockExclusive(&lock_);
    }
    // From the join's network loop: whether the join channel hears the friend.
    void Friend(bool present,std::uint64_t now) {
        if((NoReturnJoinPairing.friendPresent!=0)==present) return;
        AcquireSRWLockExclusive(&lock_);
        WritePairing(NoReturnJoinPairing,[&](PairingExport& e){e.friendPresent=present?1:0;e.friendChangedAt=now;});
        ReleaseSRWLockExclusive(&lock_);
    }
    std::uint32_t RequestRun(std::uint32_t type) {
        AcquireSRWLockExclusive(&lock_);
        std::uint32_t id=0;
        WritePairing(NoReturnJoinPairing,[&](PairingExport& e){id=++e.runRequest;e.runType=type;});
        ReleaseSRWLockExclusive(&lock_);
        return id;
    }
};
inline Pairing pairing;
// Set by the join's network loop when P1's rules arrive on P2's PC: P1's run type (0 Standard, 1 Custom), or -1.
inline std::atomic<int> hostRunType{-1};
// The join's step-9 guard (runtime.cpp, NewRunStepHook) reports here.
inline std::atomic<std::uint64_t> guardSteps{},guardWrites{},guardSkipped{};

// The legacy window keeps private-only transmission. Standalone opts in to directed IPv4 joins.
class HandshakeUdp {
    SOCKET socket_=INVALID_SOCKET;
    WSAEVENT readable_=WSA_INVALID_EVENT;
    PeerScope scope_=PeerScope::PrivateNetwork;
    mutable nr_netsim::Queue delayed_;
public:
    ~HandshakeUdp() {Close();}
    bool Open(std::uint32_t ip,std::uint16_t port,PeerScope scope=PeerScope::PrivateNetwork) {
        Close();scope_=scope;
        socket_=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
        if(socket_==INVALID_SOCKET) return false;
        BOOL exclusive=TRUE;u_long nonblocking=1;BOOL reset=FALSE;DWORD returned=0;
        setsockopt(socket_,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,reinterpret_cast<const char*>(&exclusive),sizeof(exclusive));
        ioctlsocket(socket_,FIONBIO,&nonblocking);
        WSAIoctl(socket_,SIO_UDP_CONNRESET,&reset,sizeof(reset),nullptr,0,&returned,nullptr,nullptr);
        sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(port);a.sin_addr.s_addr=htonl(ip);
        const int bound=bind(socket_,reinterpret_cast<const sockaddr*>(&a),sizeof(a));
        if(native_join::join_observation::enabled)
            native_join::join_observation::Note(native_join::join_observation::Control,"bind",0,ntohs(a.sin_port),0,bound?WSAGetLastError():0);
        if(bound!=0) {Close();return false;}
        readable_=WSACreateEvent();
        if(readable_==WSA_INVALID_EVENT||WSAEventSelect(socket_,readable_,FD_READ)!=0){Close();return false;}
        return true;
    }
    HANDLE ReadEvent() const{return readable_;}
    void AcknowledgeRead(){if(readable_!=WSA_INVALID_EVENT){WSANETWORKEVENTS mask{};WSAEnumNetworkEvents(socket_,readable_,&mask);}}
    void Close() {
        if(socket_!=INVALID_SOCKET)closesocket(socket_);
        if(readable_!=WSA_INVALID_EVENT)WSACloseEvent(readable_);
        socket_=INVALID_SOCKET;readable_=WSA_INVALID_EVENT;delayed_.Clear();
    }
    bool IsOpen() const {return socket_!=INVALID_SOCKET;}
    bool Send(const Endpoint& to,const Datagram& d) const {
        if(socket_==INVALID_SOCKET || !to.Allowed(scope_)) return false;
        sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(to.port);a.sin_addr.s_addr=htonl(to.ip);
        const int n=sendto(socket_,reinterpret_cast<const char*>(d.data()),static_cast<int>(d.size()),0,reinterpret_cast<const sockaddr*>(&a),sizeof(a));
        if(standalone::melee_trace::memory.load()){
            const int err=WSAGetLastError();
            if(d.size()>=19&&!std::memcmp(d.data(),"NR14",4)){
                std::uint64_t seq{};std::memcpy(&seq,d.data()+8,sizeof(seq));
                standalone::melee_trace::Control(standalone::melee_trace::ControlSend,d[5],seq,
                    standalone::melee_trace::Pack(static_cast<unsigned>(n),n<0?static_cast<unsigned>(err):0u),
                    standalone::melee_trace::Pack(d[17],d[18]));
            }
            if(n<0)standalone::melee_trace::Control(standalone::melee_trace::SocketError,1,static_cast<unsigned>(err),d.size());
            WSASetLastError(err);
        }
        return n==static_cast<int>(d.size());
    }
    bool Receive(Endpoint& from,std::vector<std::uint8_t>& buffer,std::uint64_t& readAt,std::size_t capacity=512) const {
        if(socket_==INVALID_SOCKET) return false;
        buffer.resize(capacity);sockaddr_in a{};int length=sizeof(a);
        int n;
        if(nr_netsim::On())n=delayed_.FromSocket(socket_,a,buffer,readAt,&GetTickCount64);
        else{
            n=recvfrom(socket_,reinterpret_cast<char*>(buffer.data()),static_cast<int>(buffer.size()),0,reinterpret_cast<sockaddr*>(&a),&length);
            readAt=n>=0?GetTickCount64():0;
        }
        native_join::join_observation::Raw(native_join::join_observation::Control,a,n,readAt);
        if(n<0){
            if(standalone::melee_trace::memory.load()){
                const int error=WSAGetLastError();
                if(error!=WSAEWOULDBLOCK)standalone::melee_trace::Control(standalone::melee_trace::SocketError,2,static_cast<unsigned>(error));
                WSASetLastError(error);
            }
            return false;
        }
        buffer.resize(static_cast<std::size_t>(n));from={ntohl(a.sin_addr.s_addr),ntohs(a.sin_port)};return true;
    }
};

inline std::wstring Widen(const std::string& t) {
    if(t.empty()) return {};
    const int n=MultiByteToWideChar(CP_UTF8,0,t.data(),static_cast<int>(t.size()),nullptr,0);
    std::wstring w(static_cast<std::size_t>(n),L'\0');MultiByteToWideChar(CP_UTF8,0,t.data(),static_cast<int>(t.size()),w.data(),n);return w;
}
inline std::string Narrow(const std::wstring& t) {
    if(t.empty()) return {};
    const int n=WideCharToMultiByte(CP_UTF8,0,t.data(),static_cast<int>(t.size()),nullptr,0,nullptr,nullptr);
    std::string s(static_cast<std::size_t>(n),'\0');WideCharToMultiByte(CP_UTF8,0,t.data(),static_cast<int>(t.size()),s.data(),n,nullptr,nullptr);return s;
}
// "100.64.1.2" or "100.64.1.2:28771" (the host's bridge port; default: ours).
inline bool ParseHost(std::wstring text,std::uint16_t defaultPort,Endpoint& out,PeerScope scope) {
    while(!text.empty() && (text.back()==L' ' || text.back()==L'\t')) text.pop_back();
    while(!text.empty() && (text.front()==L' ' || text.front()==L'\t')) text.erase(text.begin());
    std::wstring ip=text,port;
    const auto colon=text.find(L':');
    if(colon!=std::wstring::npos) {ip=text.substr(0,colon);port=text.substr(colon+1);}
    while(!ip.empty() && ip.back()==L' ') ip.pop_back();
    while(!port.empty() && port.front()==L' ') port.erase(port.begin());
    IN_ADDR a{};
    if(InetPtonW(AF_INET,ip.c_str(),&a)!=1) return false;
    unsigned long p=defaultPort;
    if(!port.empty()) {if(port.size()>5 || port.find_first_not_of(L"0123456789")!=std::wstring::npos) return false;p=std::stoul(port);}
    if(p<1 || p>65533) return false;
    out={ntohl(a.s_addr),static_cast<std::uint16_t>(p)};
    return out.Allowed(scope);
}
inline std::wstring Dotted(std::uint32_t ip) {
    wchar_t text[48]{};swprintf_s(text,L"%u.%u.%u.%u",ip>>24,(ip>>16)&255,(ip>>8)&255,ip&255);return text;
}
// dev16: with a BindAddress set, the sockets listen on that address only, so only it is listed (dev15 listed every
// adapter, and a LAN address there could never connect).
inline std::wstring PrivateAddresses(std::uint16_t port,std::uint32_t bindIp=0) {
    const std::wstring portLine=port!=28771?L"Port "+std::to_wstring(port)+L" (the friend types address:port)":L"";
    if(bindIp) return Dotted(bindIp)+L"  (only this one: BindAddress in NoReturnOnline.ini; 0.0.0.0 allows LAN and Tailscale)\r\n"+portLine;
    ULONG size=16*1024;std::vector<std::uint8_t> buffer(size);
    auto* list=reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
    const ULONG flags=GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER;
    if(GetAdaptersAddresses(AF_INET,flags,nullptr,list,&size)==ERROR_BUFFER_OVERFLOW) {
        buffer.resize(size);list=reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
        if(GetAdaptersAddresses(AF_INET,flags,nullptr,list,&size)!=NO_ERROR) return L"(could not read the network adapters)";
    }
    std::wstring tailscale,lan;
    for(auto* adapter=list;adapter;adapter=adapter->Next) {
        if(adapter->OperStatus!=IfOperStatusUp) continue;
        for(auto* u=adapter->FirstUnicastAddress;u;u=u->Next) {
            if(u->Address.lpSockaddr->sa_family!=AF_INET) continue;
            const auto ip=ntohl(reinterpret_cast<const sockaddr_in*>(u->Address.lpSockaddr)->sin_addr.s_addr);
            const auto text=Dotted(ip);
            if((ip>>22)==0x191) tailscale+=text+L"  (Tailscale)\r\n";
            else if((ip>>24)==10 || (ip>>20)==0xac1 || (ip>>16)==0xc0a8) lan+=text+L"  (LAN)\r\n";
        }
    }
    const auto all=tailscale+lan;
    return (all.empty()?std::wstring(L"(no private address found)\r\n"):all)+portLine;
}

enum : int {IdAddresses=200,IdCode,IdStatus,IdNewCode,IdDisconnect,IdHostAddress,IdJoinCode,IdConnect,IdCreateRun,IdRunStatus,IdHelp};

class Window {
public:
    explicit Window(WindowConfig config):config_(std::move(config)),host_(config_.bridgePort),client_(config_.bridgePort) {host_.UseOpenCode(config_.codeOff);}
    void Run(HMODULE module) {
        module_=module;
        WSADATA winsock{};
        if(WSAStartup(MAKEWORD(2,2),&winsock)) {last_="winsock unavailable";return;}
        INITCOMMONCONTROLSEX common{sizeof(common),ICC_STANDARD_CLASSES};InitCommonControlsEx(&common);
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        WNDCLASSEXW cls{sizeof(cls)};cls.hInstance=module;cls.lpszClassName=L"NoReturnJoinFlow";cls.lpfnWndProc=&Window::Proc;
        cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.hbrBackground=reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_BTNFACE+1));
        RegisterClassExW(&cls);
        const wchar_t* title=config_.host?L"No Return online - Host (Ctrl+Shift+O)":L"No Return online - Join (Ctrl+Shift+O)";
        window_=CreateWindowExW(WS_EX_TOPMOST,cls.lpszClassName,title,WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,CW_USEDEFAULT,CW_USEDEFAULT,600,480,nullptr,nullptr,module,this);
        if(!window_) {last_="window creation failed";return;}
        scale_=static_cast<float>(GetDpiForWindow(window_))/96.0f;
        font_=CreateFontW(-Px(16),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        big_=CreateFontW(-Px(40),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,FIXED_PITCH,L"Consolas");
        RECT bounds{0,0,Px(600),Px(470)};
        AdjustWindowRectExForDpi(&bounds,WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,FALSE,WS_EX_TOPMOST,GetDpiForWindow(window_));
        SetWindowPos(window_,nullptr,0,0,bounds.right-bounds.left,bounds.bottom-bounds.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
        Create();
        if(config_.host) StartHosting();
        started_=GetTickCount64();
        SetTimer(window_,1,50,nullptr);SetTimer(window_,2,250,nullptr);
        MSG msg{};
        while(GetMessageW(&msg,nullptr,0,0)>0) {
            if(msg.message==WM_KEYDOWN && msg.wParam==VK_ESCAPE && IsWindowVisible(window_)) {Hide();continue;}
            if(!IsDialogMessageW(window_,&msg)) {TranslateMessage(&msg);DispatchMessageW(&msg);}
        }
    }
    std::string StatusJson();
private:
    WindowConfig config_;HMODULE module_{};HWND window_{},previous_{};HFONT font_{},big_{};float scale_=1;
    HostSession host_;ClientSession client_;HandshakeUdp socket_;Endpoint target_{};
    bool comboDown_=false,autoOpened_=false,lastPresent_=false,manualStop_=false;std::uint64_t started_=0,nextAuto_=0;
    bool AutoJoin() const {return !config_.host && config_.autoJoin && config_.codeOff;}
    std::uint32_t runRequested_=0;std::string last_,hostLastSeen_,clientLastSeen_,fingerprint_;
    std::mutex statusMutex_;std::string statusJson_="{}";
    int Px(float v) const {return static_cast<int>(v*scale_+0.5f);}
    HWND Add(const wchar_t* cls,const wchar_t* text,DWORD style,float x,float y,float w,float h,int id,HFONT f=nullptr) {
        HWND c=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,Px(x),Px(y),Px(w),Px(h),window_,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),module_,nullptr);
        SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(f?f:font_),TRUE);return c;
    }
    HWND Item(int id) const {return GetDlgItem(window_,id);}
    void SetText(int id,const std::wstring& t) {wchar_t now[2048]{};GetWindowTextW(Item(id),now,2048);if(t!=now) SetWindowTextW(Item(id),t.c_str());}
    std::wstring Text(int id) const {wchar_t v[256]{};GetWindowTextW(Item(id),v,256);return v;}
    void Create() {
        if(config_.host) {
            Add(L"STATIC",config_.codeOff?L"You host. Give your friend one of these addresses (JoinCode=off: no code needed):"
                :L"You host. Give your friend one of these addresses and the code below:",SS_LEFT,20,14,560,22,0);
            Add(L"STATIC",PrivateAddresses(config_.bridgePort,config_.bindIp).c_str(),SS_LEFT,20,38,560,64,IdAddresses);
            Add(L"STATIC",L"",SS_CENTER,20,108,560,56,IdCode,big_);
            Add(L"BUTTON",L"New code",BS_PUSHBUTTON|WS_TABSTOP,20,172,170,32,IdNewCode);
            Add(L"BUTTON",L"Disconnect friend",BS_PUSHBUTTON|WS_TABSTOP,200,172,190,32,IdDisconnect);
            Add(L"STATIC",L"",SS_LEFT,20,216,560,150,IdStatus);
            Add(L"STATIC",L"The friend's copy appears at your next load (Continue, or an encounter start) once they are in, "
                L"and leaves when they do. Esc hides this window; Ctrl+Shift+O brings it back.",SS_LEFT,20,376,560,60,IdHelp);
        } else {
            Add(L"STATIC",L"Host address (e.g. 100.64.1.2, or 100.64.1.2:28771)",SS_LEFT,20,14,560,22,0);
            Add(L"EDIT",config_.joinAddress.c_str(),ES_AUTOHSCROLL|WS_BORDER|WS_TABSTOP,20,38,300,26,IdHostAddress);
            Add(L"STATIC",config_.codeOff?L"Join code: off (JoinCode=off in NoReturnOnline.ini)":L"Join code",SS_LEFT,20,72,320,22,0);
            Add(L"EDIT",L"",ES_AUTOHSCROLL|ES_UPPERCASE|WS_BORDER|WS_TABSTOP,20,96,300,26,IdJoinCode);
            if(config_.codeOff) EnableWindow(Item(IdJoinCode),FALSE);
            Add(L"BUTTON",L"Connect",BS_DEFPUSHBUTTON|WS_TABSTOP,340,94,120,30,IdConnect);
            Add(L"BUTTON",L"Disconnect",BS_PUSHBUTTON|WS_TABSTOP,470,94,110,30,IdDisconnect);
            Add(L"STATIC",L"",SS_LEFT,20,134,560,110,IdStatus);
            Add(L"BUTTON",L"Create the run (P1's settings)",BS_PUSHBUTTON|WS_TABSTOP,20,252,300,32,IdCreateRun);
            Add(L"STATIC",L"",SS_LEFT,20,292,560,48,IdRunStatus);
            Add(L"STATIC",L"Open No Return in the main menu, then press Create the run: the game's own character select opens. "
                L"Pick your character. If you have a saved No Return run, the game asks before replacing it. "
                L"Esc hides this window; Ctrl+Shift+O brings it back.",SS_LEFT,20,346,560,90,IdHelp);
            EnableWindow(Item(IdCreateRun),FALSE);
        }
    }
    void Show() {previous_=GetForegroundWindow();ShowWindow(window_,SW_SHOW);SetForegroundWindow(window_);}
    void Hide() {ShowWindow(window_,SW_HIDE);if(previous_ && IsWindow(previous_)) SetForegroundWindow(previous_);}
    bool GameForeground() const {
        DWORD owner=0;const HWND f=GetForegroundWindow();if(!f) return false;
        GetWindowThreadProcessId(f,&owner);return owner==GetCurrentProcessId();
    }
    void StartHosting() {
        if(!socket_.IsOpen() && !socket_.Open(config_.bindIp,static_cast<std::uint16_t>(config_.bridgePort+2))) {last_="the code port (bridge port + 2) is busy";return;}
        host_.Start(GetTickCount64());
    }
    void Command(int id) {
        const auto now=GetTickCount64();
        switch(id) {
        case IDCANCEL:Hide();break;
        case IdNewCode:StartHosting();break;
        case IdDisconnect:
            pairing.Clear();fingerprint_.clear();last_="disconnected";
            if(config_.host) host_.Stop(); else {socket_.Close();manualStop_=true;}
            if(config_.host) StartHosting();
            break;
        case IdConnect:manualStop_=false;Connect(now);break;
        case IdCreateRun: {
            const int type=hostRunType.load();
            if(type<0 || type>1) {SetText(IdRunStatus,L"P1's settings have not arrived yet.");break;}
            runRequested_=pairing.RequestRun(static_cast<std::uint32_t>(type));
            SetText(IdRunStatus,L"Requested. Click back into the game on the No Return page.");
            break;
        }
        default:break;
        }
    }
    void Connect(std::uint64_t now) {
        const auto code=config_.codeOff?std::optional<Code>(OpenCode):ParseCode(Narrow(Text(IdJoinCode)));
        if(!ParseHost(Text(IdHostAddress),config_.bridgePort,target_)) {last_="type the host's private address (Tailscale 100.x or LAN), optionally :port";return;}
        if(!code) {last_="the code is 10 letters and digits (dashes and spaces are ignored)";return;}
        if(!socket_.IsOpen() && !socket_.Open(config_.bindIp,static_cast<std::uint16_t>(config_.bridgePort+2))) {last_="the code port (bridge port + 2) is busy";return;}
        const Endpoint codePort{target_.ip,static_cast<std::uint16_t>(target_.port+2)};
        socket_.Send(codePort,client_.Start(now,codePort,*code));last_="contacting the host";
    }
    // dev16, JoinCode=off: P2 connects to JoinAddress by itself and keeps trying; the host takes a new friend once the
    // old one has been silent for ReconnectAfterMs. Disconnect (P2) stops the automatic tries until Connect.
    void Automatic(std::uint64_t now) {
        if(!config_.codeOff) return;
        const bool paired=NoReturnJoinPairing.paired!=0,present=NoReturnJoinPairing.friendPresent!=0;
        const auto changed=static_cast<std::uint64_t>(NoReturnJoinPairing.friendChangedAt);
        if(config_.host) {
            if(host_.Status(now).state==HostSession::State::Connected && ShouldRepair(paired,present,changed,now)) {
                pairing.Clear();fingerprint_.clear();host_.Stop();StartHosting();repairs.fetch_add(1);last_="the friend was silent for 30 s: hosting again";
            }
            return;
        }
        if(!AutoJoin() || manualStop_) return;
        // Closing the socket keeps the old (still Connected) session from being re-applied if the next try fails early.
        if(ShouldRepair(paired,present,changed,now)) {pairing.Clear();fingerprint_.clear();socket_.Close();repairs.fetch_add(1);nextAuto_=now;}
        const auto state=client_.Status().state;
        if(!NoReturnJoinPairing.paired && (state==ClientSession::State::Idle || state==ClientSession::State::Failed || state==ClientSession::State::Connected)
            && now>=nextAuto_) {
            nextAuto_=now+AutoRetryMs;autoAttempts.fetch_add(1);Connect(now);
        }
    }
    void Network() {
        auto now=GetTickCount64();std::vector<std::uint8_t> buffer;Endpoint from{};
        Automatic(now);
        if(!socket_.IsOpen()) return;
        std::uint64_t readAt{};
        for(int i=0;i<32 && socket_.Receive(from,buffer,readAt);++i) {
            now=readAt;
            if(!from.Private()) continue;
            if(config_.host) {if(const auto reply=host_.OnDatagram(readAt,from,buffer)) socket_.Send(from,*reply);}
            else if(const auto reply=client_.OnDatagram(readAt,from,buffer)) socket_.Send(from,*reply);
        }
        if(config_.host) {
            host_.Tick(now);
            Bytes32 key{};
            const auto v=host_.Status(now);
            if(v.state==HostSession::State::Connected && v.fingerprint!=fingerprint_ && host_.SessionKey(key)) {
                pairing.Set(v.peer.ip,host_.PeerBridgePort(),key);fingerprint_=v.fingerprint;SecureZeroMemory(key.data(),key.size());
            }
        } else {
            const Endpoint codePort{target_.ip,static_cast<std::uint16_t>(target_.port+2)};
            if(const auto again=client_.Poll(now)) socket_.Send(codePort,*again);
            Bytes32 key{};
            const auto v=client_.Status();
            if(v.state==ClientSession::State::Connected && v.fingerprint!=fingerprint_ && client_.SessionKey(key)) {
                pairing.Set(target_.ip,client_.PeerBridgePort(),key);fingerprint_=v.fingerprint;SecureZeroMemory(key.data(),key.size());
            }
        }
    }
    void Hotkey() {
        const bool down=(GetAsyncKeyState(VK_CONTROL)&0x8000) && (GetAsyncKeyState(VK_SHIFT)&0x8000) && (GetAsyncKeyState('O')&0x8000);
        if(down && !comboDown_ && GameForeground()) {if(IsWindowVisible(window_)) Hide();else Show();}
        comboDown_=down;
        // Once, when nothing is paired yet: the window is how a session starts.
        // dev16: not with JoinCode=off; pairing then needs no typing (Ctrl+Shift+O still opens the window).
        if(!autoOpened_ && GetTickCount64()-started_>=AutoOpenAfterMs && GameForeground()) {
            autoOpened_=true;
            if(!config_.codeOff && !NoReturnJoinPairing.paired && !IsWindowVisible(window_)) Show();
        }
    }
    static const char* HostName(HostSession::State s) {
        switch(s) {case HostSession::State::Waiting:return "waiting";case HostSession::State::Connected:return "connected";case HostSession::State::Expired:return "expired";default:return "idle";}
    }
    static const char* ClientName(ClientSession::State s) {
        switch(s) {case ClientSession::State::Hello:return "contacting";case ClientSession::State::Proving:return "proving";
        case ClientSession::State::Connected:return "connected";case ClientSession::State::Failed:return "failed";default:return "idle";}
    }
    void Refresh() {
        const auto now=GetTickCount64();
        const bool paired=NoReturnJoinPairing.paired!=0,present=NoReturnJoinPairing.friendPresent!=0;
        std::wstringstream s;
        std::string stateName,detail;
        HostSession::View hv{};ClientSession::View cv{};
        if(config_.host) {
            hv=host_.Status(now);stateName=HostName(hv.state);detail=hv.last;
            SetText(IdCode,hv.state!=HostSession::State::Waiting?std::wstring():config_.codeOff?std::wstring(L"NO CODE (testing)"):Widen(hv.code));
            s<<L"Code: "<<Widen(stateName)<<L" - "<<Widen(hv.last);
            if(hv.rateLimited) s<<L"\r\nToo many wrong codes: new tries refused for "<<(hv.retryAfterMs+999)/1000<<L" s";
        } else {
            cv=client_.Status();stateName=ClientName(cv.state);detail=cv.last;
            s<<L"Connection: "<<Widen(stateName)<<L" - "<<Widen(cv.last);
            if(config_.bindIp && !paired) s<<L"\r\nThis PC only uses "<<Dotted(config_.bindIp)<<L" (BindAddress). For LAN, set BindAddress=0.0.0.0.";
        }
        if(!last_.empty()) s<<L"\r\n"<<Widen(last_);
        s<<L"\r\nFriend: "<<(paired?(present?L"in the game, connected":L"paired, not heard yet (both games must be running)"):L"not paired");
        if(!fingerprint_.empty() && paired) s<<L"\r\nKey fingerprint (must match on both screens): "<<Widen(fingerprint_);
        SetText(IdStatus,s.str());
        if(!config_.host) {
            const int type=hostRunType.load();
            EnableWindow(Item(IdCreateRun),paired && present && (type==0 || type==1));
            const auto answered=static_cast<std::uint32_t>(NoReturnJoinPairing.runResultFor);
            if(runRequested_ && answered==runRequested_) {
                const auto r=static_cast<RunResult>(NoReturnJoinPairing.runResult);
                SetText(IdRunStatus,r==RunResult::Pushed?L"Character select opened. Pick your character.":
                    r==RunResult::NotInMenu?L"Not in the main menu: open No Return there and press Create the run again.":
                    r==RunResult::Expired?L"Expired: click back into the game within 30 s of pressing.":
                    L"The bridge refused (see NoReturnJoinFlowBridge.json).");
            }
        }
        if(present!=lastPresent_) {lastPresent_=present;if(present) last_.clear();}
        std::ostringstream j;
        j<<"{\"kind\":\"join-flow-v1\",\"candidate\":\"Combined-Online-Candidate-dev16\",\"tick\":"<<now<<",\"role\":\""<<(config_.host?"host":"join")
         <<"\",\"windowPairing\":"<<(config_.window?"true":"false")<<",\"codeOff\":"<<(config_.codeOff?"true":"false")
         <<",\"bindAll\":"<<(config_.bindIp?"false":"true")<<",\"epoch\":"<<NoReturnJoinPairing.epoch<<",\"paired\":"<<(paired?"true":"false")
         <<",\"friendPresent\":"<<(present?"true":"false")<<",\"handshake\":\""<<stateName<<"\",\"handshakeDetail\":\""<<detail
         <<"\",\"fingerprint\":\""<<(paired?fingerprint_:std::string())<<"\"";
        if(config_.host) j<<",\"wrongCodesRecent\":"<<hv.recentFailures<<",\"wrongCodesThisCode\":"<<hv.totalFailures<<",\"codesIssued\":"<<hv.codesIssued
                           <<",\"malformed\":"<<hv.malformed<<",\"rateLimited\":"<<(hv.rateLimited?"true":"false");
        j<<",\"hostRunType\":"<<hostRunType.load()<<",\"runRequest\":"<<NoReturnJoinPairing.runRequest<<",\"runResultFor\":"<<NoReturnJoinPairing.runResultFor
         <<",\"runResult\":"<<NoReturnJoinPairing.runResult<<",\"step9Seen\":"<<guardSteps.load()<<",\"step9Writes\":"<<guardWrites.load()
         <<",\"step9Skipped\":"<<guardSkipped.load()<<",\"menuHooks\":\""<<MenuHookName(menuHookState.load())<<"\",\"newRunFollowsHost\":"
         <<(config_.newRunFollowsHost?"true":"false")<<",\"newRunPresses\":"<<newRunPresses.load()<<",\"newRunRedirects\":"<<newRunRedirects.load()
         <<",\"autoJoin\":"<<(AutoJoin()?"true":"false")<<",\"autoAttempts\":"<<autoAttempts.load()<<",\"repairs\":"<<repairs.load()<<"}";
        std::lock_guard lock(statusMutex_);statusJson_=j.str();
    }
    static LRESULT CALLBACK Proc(HWND window,UINT message,WPARAM w,LPARAM l) {
        auto* self=reinterpret_cast<Window*>(GetWindowLongPtrW(window,GWLP_USERDATA));
        if(message==WM_NCCREATE) {
            self=static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        try {
            if(self) switch(message) {
            case WM_COMMAND:if(HIWORD(w)==BN_CLICKED || LOWORD(w)==IDCANCEL) self->Command(LOWORD(w));return 0;
            case WM_TIMER:if(w==1){self->Hotkey();self->Network();}else self->Refresh();return 0;
            case WM_CLOSE:self->Hide();return 0;
            default:break;
            }
        } catch(...) {if(self) self->last_="internal error in the window (handled)";}
        return DefWindowProcW(window,message,w,l);
    }
};
inline std::string Window::StatusJson() {std::lock_guard lock(statusMutex_);return statusJson_;}
inline Window* window=nullptr;
inline DWORD WINAPI WindowThread(void* module) {
    try {window->Run(static_cast<HMODULE>(module));} catch(...) {}
    return 0;
}
// Called once by the join's Worker in window-pairing mode, after its hooks are in.
inline void StartWindow(HMODULE module,const WindowConfig& config) {
    pairing.Start(true,config.leaveInEncounter);
    newRunFollowsHost.store(config.newRunFollowsHost);
    window=new Window(config); // lives for the process, like the join's other state
    if(HANDLE thread=CreateThread(nullptr,0,WindowThread,module,0,nullptr)) CloseHandle(thread);
}
}
