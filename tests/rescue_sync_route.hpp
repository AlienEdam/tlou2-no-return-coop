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
inline W debugCalls{},unexpectedSymbol{};
inline void NativeDebug(void*,const W* argv,unsigned count,W* result,void*){
    if(unexpectedSymbol){*result=0;return;}
    ++debugCalls;g::FitFailure(result,count,argv,nullptr);
}
inline W* DebugResult(W* out,W,const W*,void*){*out=0;return out;}
inline W functionTable=reinterpret_cast<W>(&NativeDebug);
inline W descriptor=reinterpret_cast<W>(&functionTable);
inline W descriptorAddress=reinterpret_cast<W>(&descriptor);
inline W* Lookup(W symbol){
    if(symbol!=g::Symbol("melee-debug-text-file-line-fail"))unexpectedSymbol=symbol;
    return &descriptorAddress;
}
inline void Gathered(W* list){*list=1;}
inline W Zero(){return 0;}
alignas(16) inline std::array<float,8> identityTransform{0,0,0,1,0,0,0,1};
inline const float* Locator(){return identityTransform.data();}
inline void Run(){
    auto blob=Read(L"NR_RESCUE_STOCK");if(blob.empty())return;
    Require(sc::ratings.Prepare()&&rc::frames.Prepare(),"rescue fixture worker fiber storage");
    Image image;
    image.Copy(0x1355de0,0x13569cc+94*4-0x1355de0);
    Require(standalone::pin_match::Matches(reinterpret_cast<W>(image.base),pins::RescueVmDispatch),"synchronous fetch pin");
    // Substitute a ready worker's initialized static TLS, frame bookkeeping and stack cookie services.
    image.Bytes(0x1355ed0,{0xe9,0x29,0x01,0,0});
    for(unsigned site:{0x16130e0u,0x1613190u,0x286c610u})image.Bytes(site,{0xc3});
    for(unsigned data:{0x2e049e8u,0x3889238u,0x2af9720u,0x2b039a0u})image.Copy(data,8);
    const W zero{},truth=1;image.Put(0x8247e38,&truth,8);image.Put(0x8247e48,&zero,8);
    image.Jump(0x2872b20,reinterpret_cast<const void*>(static_cast<void*(*)(void*,const void*,size_t)>(&std::memcpy)));
    for(unsigned site:{0x1356d60u,0x1356f60u,0x1357110u})image.Jump(site,reinterpret_cast<const void*>(&Lookup));
    // Stock worker and shared rater run from their function entries. Only external
    // services are supplied. The rater reads common+0x1f8/0x200, builds all sixteen
    // operands, selects its predicate from the list and consumes the real VM result.
    image.Copy(0xe40930,0xe40a8b-0xe40930);
    image.Copy(0xe3f760,0xe3ffa0-0xe3f760);
    image.Call(0xe409f9,0xe3f760);image.Call(0xe3ff18,0x1355de0);
    for(unsigned site:{0xe51f90u,0x4fb040u,0x3ed680u,0xe88100u})
        image.Jump(site,reinterpret_cast<const void*>(&Zero));
    for(unsigned site:{0x1ff4810u,0x16da8f0u,0x1c3e980u,0x1ff48a0u,0xe97660u})image.Bytes(site,{0xc3});
    image.Jump(0xe3e570,reinterpret_cast<const void*>(&Gathered));
    image.Jump(0x133db30,reinterpret_cast<const void*>(&Locator));
    image.Bytes(0xe84e50,{0xb0,1,0xc3}); // externally supplied candidate is enabled
    image.Bytes(0x4134ff7,{1});image.Bytes(0x41351ea,{0});
    image.Put(0x40fa838,&zero,4);image.Put(0x3da8898,&zero,4);
    for(unsigned data:{0x2d11ed0u,0x2af9620u,0x2d11fb0u})image.Copy(data,16);
    const auto init=MH_Initialize();Require(init==MH_OK||init==MH_ERROR_ALREADY_INITIALIZED,"rescue fixture hooks");
    const auto entry=image.base+0x1355de0,dispatch=image.base+pins::RescueVmDispatch.rva;
    const auto oldEval=g::evaluate;const auto oldFit=cc::stockFit;const auto oldDebug=g::stockDebugFailure;
    const auto rate=image.base+0xe3f760;
    Require(MH_CreateHook(rate,reinterpret_cast<void*>(&cc::Fit),reinterpret_cast<void**>(&cc::stockFit))==MH_OK&&
            MH_CreateHook(entry,reinterpret_cast<void*>(&g::EvaluateFit),reinterpret_cast<void**>(&g::evaluate))==MH_OK&&
            MH_CreateHook(dispatch,reinterpret_cast<void*>(&NrRescueVmStep),&NrSearchStock[3])==MH_OK,"rescue route hooks");
    Require(MH_EnableHook(rate)==MH_OK&&MH_EnableHook(entry)==MH_OK&&MH_EnableHook(dispatch)==MH_OK,"rescue route enable");
    FlushInstructionCache(GetCurrentProcess(),image.base+0x1355de0,0xf00);
    const auto oldBase=native_join::native::game;const auto oldTrace=sc::rescue;
    native_join::native::game=reinterpret_cast<W>(image.base);sc::rescue=true;g::stockDebugFailure=&DebugResult;
    std::array<W,0x3000/8> common{};std::array<W,0x5000/8> params{};
    reinterpret_cast<unsigned char*>(params.data())[0x22]=1;
    std::array<W,0x7c8/8> vtable{};vtable[0x7c0/8]=reinterpret_cast<W>(&Zero);
    std::array<W,8> types{};
    std::array<std::array<W,0x100/8>,2> actors{};
    std::array<std::array<W,2>,2> slots{};
    for(unsigned i=0;i<2;++i){
        actors[i][0xc0/8]=i?0:701; // live defender allocation, missing stock symbol
        const unsigned generation=41+i;
        std::memcpy(reinterpret_cast<char*>(actors[i].data())+0x94,&generation,sizeof generation);
        slots[i][1]=reinterpret_cast<W>(actors[i].data());actors[i][0]=reinterpret_cast<W>(vtable.data());
        actors[i][0x80/8]=reinterpret_cast<W>(slots[i].data());actors[i][0x40/8]=reinterpret_cast<W>(types.data());
    }
    const auto oldHelper=slots[0][1];common[0x200/8]=slots[1][1];
    for(unsigned mode=0;mode<3;++mode){
        const bool selected=mode!=0,generic=mode==2;
        rescue_condition_tests::Script root(blob,0x18418);
        std::vector<W> constants(256);std::copy_n(root.pool,constants.size(),constants.begin());
        for(unsigned i:{1u,2u,3u})constants[i]+=reinterpret_cast<W>(blob.data());
        root.header[1]=reinterpret_cast<W>(constants.data());
        std::vector<W> otherCode;
        static constexpr char alternateFile[]="fixture/selected-candidate.dcx";
        if(generic){
            otherCode.assign(root.code,root.code+578);
            otherCode[545]^=W{1}<<40; // unreachable operand in this refusal path
            root.header[0]=reinterpret_cast<W>(otherCode.data());
            constants[2]=reinterpret_cast<W>(alternateFile);
        }
        W fn=root.Id(),move=9501;std::array<W,2> list{1,reinterpret_cast<W>(&fn)};
        std::array<W,0x130/8> def{};def[0]=move;def[16]=reinterpret_cast<W>(list.data());
        std::array<W,0x300/8> job{};job[0]=reinterpret_cast<W>(def.data());
        job[2]=reinterpret_cast<W>(params.data());job[3]=reinterpret_cast<W>(common.data());
        common[0x1f8/8]=selected?oldHelper:0;
        const auto key=sc::Begin(job[2],{208,17,selected?0:move,1,{701,707,702},{41,57,42}},{});
        debugCalls=unexpectedSymbol=0;
        reinterpret_cast<void(*)(W*)>(image.base+pins::RatingWorker.rva)(job.data());
        bool verified=false;std::ostringstream details;sc::Note(key,[&](auto& s){
            details<<" rated="<<s.rated<<" recorded="<<s.ratings.size()<<" nativeDebug="<<debugCalls<<" unexpectedSymbol="<<std::hex<<unexpectedSymbol;
            if(s.rated!=1||s.ratings.size()!=1)return;
            const auto& o=s.ratings.front();details<<" candidate=";rc::Json(details,o);
            const bool operands=generic?(o.branchPc==39&&o.branchValue.has_value()&&o.comparisonPc==35&&
                o.leftOperand==0&&o.rightOperand==0&&std::string_view(o.source.data())==alternateFile):
                (o.attackData==reinterpret_cast<W>(job.data())+0x1b0&&o.defenderSymbol==0&&std::string_view(o.source.data())==rc::Source);
            verified=operands&&o.worker&&o.rootMatched!=generic&&o.ordinal==1&&o.line==1323&&o.lastRootPc&&
                o.argsRead&&o.predicateArgs[13]==reinterpret_cast<W>(job.data())+0x1b0&&
                o.ratingResult==0&&o.scriptResult==0&&o.helperArg==(selected?701u:0u)&&o.commonHelper==common[0x1f8/8];
        });
        sc::End(key,true,false,0);
        if(unexpectedSymbol||debugCalls!=1||!verified)throw std::runtime_error("worker native synchronous result, source and operands"+details.str());
    }
    common[0x1f8/8]=oldHelper;sc::rescue=oldTrace;native_join::native::game=oldBase;
    MH_RemoveHook(rate);MH_RemoveHook(dispatch);MH_RemoveHook(entry);NrSearchStock[3]=nullptr;
    if(init==MH_OK)MH_Uninitialize();
    cc::stockFit=oldFit;g::evaluate=oldEval;g::stockDebugFailure=oldDebug;
    std::puts("PASS r362 worker native call, synchronous stock interpreter and actual dispatch trace explicit and selected candidates");
}
}
