#pragma once
#include "rescue_condition.hpp"

// A sparse copy of the pinned, archived instructions runs inside the offline test process.
// Only the engine dependencies listed below are replaced. Both stock call displacements,
// the synchronous entry, frame construction, fetch loop, opcode handlers and return run natively.
namespace rescue_route_tests {
using namespace rescue_condition_tests;
namespace cc=standalone::clicker_strike_search;
namespace pins=standalone::retail::rescue_capture;
extern "C" void NrRescueVmStep();
extern "C" void* NrSearchStock[4];
inline void Require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Image {
    HMODULE file{};
    unsigned char* base{};
    const unsigned char* disk{};
    Image(){
        wchar_t path[32768]{};
        Require(GetEnvironmentVariableW(L"NR_R225_RETAIL",path,32768)>0,"rescue native image missing");
        file=LoadLibraryExW(path,nullptr,LOAD_LIBRARY_AS_IMAGE_RESOURCE);
        Require(file!=nullptr,"rescue native image mapping");
        disk=reinterpret_cast<const unsigned char*>(reinterpret_cast<W>(file)&~W{3});
        base=static_cast<unsigned char*>(VirtualAlloc(nullptr,0x9800000,MEM_RESERVE,PAGE_NOACCESS));
        Require(base!=nullptr,"rescue private address space");
    }
    ~Image(){if(base)VirtualFree(base,0,MEM_RELEASE);if(file)FreeLibrary(file);}
    void Put(unsigned r,const void* data,size_t n){
        Require(VirtualAlloc(base+r,n,MEM_COMMIT,PAGE_EXECUTE_READWRITE)!=nullptr,"rescue fixture page");
        std::memcpy(base+r,data,n);
    }
    void Copy(unsigned r,size_t n){Put(r,disk+r,n);}
    void Bytes(unsigned r,std::initializer_list<unsigned char> b){Put(r,b.begin(),b.size());}
    void Jump(unsigned r,const void* destination){
        Bytes(r,{0xff,0x25,0,0,0,0});Put(r+6,&destination,sizeof destination);
    }
    void Call(unsigned from,unsigned to){
        std::int32_t disp{};std::memcpy(&disp,disk+from+1,4);
        Require(disk[from]==0xe8&&from+5+disp==to,"retail rescue call target changed");
        Copy(from,5);
    }
};
inline W debugCalls{};
inline void NativeDebug(void*,const W* argv,unsigned count,W* result,void*){
    ++debugCalls;g::FitFailure(result,count,argv,nullptr);
}
inline W* DebugResult(W* out,W,const W*,void*){*out=0;return out;}
inline W functionTable=reinterpret_cast<W>(&NativeDebug);
inline W descriptor=reinterpret_cast<W>(&functionTable);
inline W descriptorAddress=reinterpret_cast<W>(&descriptor);
inline W* Lookup(W symbol){
    Require(symbol==g::Symbol("melee-debug-text-file-line-fail"),"unexpected rescue fixture native symbol");
    return &descriptorAddress;
}
using Eval=decltype(g::evaluate);
inline Eval predicateCall{};
inline unsigned char __fastcall Rate(W def,W,unsigned char,W,W common,W,W,W,unsigned char,unsigned,unsigned char){
    // Controlled rating prerequisites. The helper and victim use the stock common-block layout.
    Args argv{};argv[0]=def;
    for(unsigned i=0;i<2;++i){
        W body{};std::memcpy(&body,reinterpret_cast<void*>(common+0x1f8+8*i),8);
        if(body)std::memcpy(&argv[i+1],reinterpret_cast<void*>(body+0xc0),8);
    }
    auto* definition=reinterpret_cast<const W*>(def);
    const auto fn=**reinterpret_cast<W**>(definition[16]+8);
    W answer{};return predicateCall(&answer,fn,16,argv.data())==&answer&&answer!=0;
}
inline void Run(){
    auto blob=Read(L"NR_RESCUE_STOCK");if(blob.empty())return;
    Image image;
    image.Copy(0x1355de0,0x13569cc+94*4-0x1355de0);
    Require(standalone::pin_match::Matches(reinterpret_cast<W>(image.base),pins::RescueVmDispatch),"synchronous fetch pin");
    // Substitute a ready worker's initialized static TLS, frame bookkeeping and stack cookie services.
    image.Bytes(0x1355ed0,{0xe9,0x29,0x01,0,0});
    for(unsigned site:{0x16130e0u,0x1613190u,0x286c610u})image.Bytes(site,{0xc3});
    for(unsigned data:{0x2e049e8u,0x3889238u,0x2af9720u,0x2b039a0u})image.Copy(data,8);
    const W zero{};image.Put(0x8247e38,&zero,8);image.Put(0x8247e48,&zero,8);
    image.Jump(0x2872b20,reinterpret_cast<const void*>(static_cast<void*(*)(void*,const void*,size_t)>(&std::memcpy)));
    for(unsigned site:{0x1356d60u,0x1356f60u,0x1357110u})image.Jump(site,reinterpret_cast<const void*>(&Lookup));
    // Worker ABI adapter supplies an owned job in RDI. The actual worker loads the definition,
    // common block and params, and calls the same production rating observer at the same return PC.
    image.Bytes(0xe409d5,{0x57,0x48,0x89,0xcf,0x48,0x83,0xec,0x60});
    image.Copy(0xe409dd,0xe409f9-0xe409dd);image.Call(0xe409f9,0xe3f760);
    image.Bytes(0xe409fe,{0x48,0x83,0xc4,0x60,0x5f,0xc3});
    image.Jump(0xe3f760,reinterpret_cast<const void*>(&cc::Fit));
    image.Bytes(0xe3ff14,{0x48,0x83,0xec,0x28});image.Call(0xe3ff18,0x1355de0);
    image.Bytes(0xe3ff1d,{0x48,0x83,0xc4,0x28,0xc3});
    predicateCall=reinterpret_cast<Eval>(image.base+0xe3ff14);
    const auto init=MH_Initialize();Require(init==MH_OK||init==MH_ERROR_ALREADY_INITIALIZED,"rescue fixture hooks");
    const auto entry=image.base+0x1355de0,dispatch=image.base+pins::RescueVmDispatch.rva;
    const auto oldEval=g::evaluate;const auto oldFit=cc::stockFit;const auto oldDebug=g::stockDebugFailure;
    Require(MH_CreateHook(entry,reinterpret_cast<void*>(&g::EvaluateFit),reinterpret_cast<void**>(&g::evaluate))==MH_OK&&
            MH_CreateHook(dispatch,reinterpret_cast<void*>(&NrRescueVmStep),&NrSearchStock[3])==MH_OK,"rescue route hooks");
    Require(MH_EnableHook(entry)==MH_OK&&MH_EnableHook(dispatch)==MH_OK,"rescue route enable");
    FlushInstructionCache(GetCurrentProcess(),image.base+0x1355de0,0xf00);
    const auto oldBase=native_join::native::game;const auto oldTrace=sc::rescue;
    native_join::native::game=reinterpret_cast<W>(image.base);sc::rescue=true;cc::stockFit=&Rate;g::stockDebugFailure=&DebugResult;
    auto& common=rescue_capture_controls::common;const auto oldHelper=common[0x1f8/8];
    for(bool selected:{false,true}){
        rescue_condition_tests::Script root(blob,0x18418);
        std::vector<W> constants(256);std::copy_n(root.pool,constants.size(),constants.begin());
        for(unsigned i:{1u,2u})constants[i]+=reinterpret_cast<W>(blob.data());
        root.header[1]=reinterpret_cast<W>(constants.data());
        W fn=root.Id(),move=9501;std::array<W,2> list{1,reinterpret_cast<W>(&fn)};
        std::array<W,20> def{};def[0]=move;def[16]=reinterpret_cast<W>(list.data());
        std::array<W,72> job{};job[0]=reinterpret_cast<W>(def.data());
        job[2]=reinterpret_cast<W>(rescue_capture_controls::params.data());job[3]=reinterpret_cast<W>(common.data());
        common[0x1f8/8]=selected?oldHelper:0;
        const auto key=sc::Begin(job[2],{208,17,selected?0:move,1,{701,707,702},{41,57,42}},{});
        debugCalls=0;
        const auto answer=reinterpret_cast<unsigned char(*)(W*)>(image.base+0xe409d5)(job.data());
        bool verified=false;sc::Note(key,[&](auto& s){
            if(s.rated!=1||s.ratings.size()!=1)return;
            const auto& o=s.ratings.front();
            verified=o.worker&&o.rootMatched&&o.ordinal==1&&o.line==1322&&o.lastRootPc&&o.attackData==0&&
                o.ratingResult==0&&o.scriptResult==0&&o.helperArg==(selected?701u:0u)&&o.commonHelper==common[0x1f8/8];
        });
        sc::End(key,true,false,0);
        Require(!answer&&debugCalls==1&&verified,"worker native synchronous result, source and operands");
    }
    common[0x1f8/8]=oldHelper;sc::rescue=oldTrace;native_join::native::game=oldBase;
    MH_RemoveHook(dispatch);MH_RemoveHook(entry);NrSearchStock[3]=nullptr;
    if(init==MH_OK)MH_Uninitialize();
    cc::stockFit=oldFit;g::evaluate=oldEval;g::stockDebugFailure=oldDebug;
    std::puts("PASS r362 worker native call, synchronous stock interpreter and actual dispatch trace explicit and selected candidates");
}
}
