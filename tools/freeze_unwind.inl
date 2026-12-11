// AMD64 StackWalk64 uses the image's published unwind data. Save module+RVA for
// stripped retail builds as well as for symbols provided by the OS.
struct Image {
    const Module& m;const BYTE* view{};bool attempted{};
    explicit Image(const Module& module):m(module){}
    ~Image(){if(view)UnmapViewOfFile(view);}
    const BYTE* Map(){
        if(attempted)return view;
        attempted=true;
        Handle file(CreateFileW(m.path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr));
        if(!file)return nullptr;
        Handle map(CreateFileMappingW(file.h,nullptr,PAGE_READONLY|SEC_IMAGE_NO_EXECUTE,0,0,nullptr));
        if(!map)return nullptr;
        auto* p=static_cast<const BYTE*>(MapViewOfFile(map.h,FILE_MAP_READ,0,0,0));
        if(!p)return nullptr;
        const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(p);
        const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(p+dos->e_lfanew);
        if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->OptionalHeader.SizeOfImage!=m.size||nt->FileHeader.TimeDateStamp!=m.timestamp){
            UnmapViewOfFile(p);return nullptr;
        }
        return view=p;
    }
};
class Symbols {
    HANDLE process_;bool ready_{};
    std::vector<std::unique_ptr<Image>> images_;
    static inline Symbols* current_{};
    const Thread* reading_{};
    static BOOL CALLBACK Memory(HANDLE,DWORD64 address,PVOID buf,DWORD size,LPDWORD copied){
        *copied=0;
        const auto& t=*current_->reading_;
        if(address>=t.ctx.Rsp&&address-t.ctx.Rsp<=t.stack.size()&&size<=t.stack.size()-(address-t.ctx.Rsp)){
            std::memcpy(buf,t.stack.data()+(address-t.ctx.Rsp),size);*copied=size;return TRUE;
        }
        auto* image=current_->Find(address);
        if(!image||size>image->m.size-(address-image->m.base)||!image->Map())return FALSE;
        // Uncommitted holes in an image have no unwind bytes.
        SIZE_T n{};const auto ok=ReadProcessMemory(GetCurrentProcess(),image->view+(address-image->m.base),buf,size,&n);
        *copied=static_cast<DWORD>(n);return ok;
    }
public:
    Symbols(HANDLE process,const std::vector<Module>& ms):process_(process){
        for(const auto& m:ms)images_.push_back(std::make_unique<Image>(m));
        SymSetOptions(SYMOPT_DEFERRED_LOADS|SYMOPT_FAIL_CRITICAL_ERRORS|SYMOPT_NO_PROMPTS|SYMOPT_IGNORE_NT_SYMPATH);
        ready_=SymInitializeW(process_,L".",FALSE)!=FALSE;current_=this;
        if(ready_)for(const auto& m:ms)SymLoadModuleExW(process_,nullptr,m.path.c_str(),nullptr,m.base,m.size,nullptr,0);
    }
    ~Symbols(){if(ready_)SymCleanup(process_);current_=nullptr;}
    Image* Find(Word pc){
        for(auto& i:images_)if(pc>=i->m.base&&pc-i->m.base<i->m.size)return i.get();
        return nullptr;
    }
    void Write(std::ostream& o,const Thread& t){
        o<<'[';
        if(t.ctx.Rip){
            reading_=&t;CONTEXT ctx=t.ctx; STACKFRAME64 frame{};
            frame.AddrPC={ctx.Rip,0,AddrModeFlat};frame.AddrStack={ctx.Rsp,0,AddrModeFlat};frame.AddrFrame={ctx.Rbp,0,AddrModeFlat};
            Word prevPc{},prevSp{};bool wrote{};
            for(unsigned depth=0;depth<64;++depth){
                if(!frame.AddrPC.Offset)break;
                if(frame.AddrPC.Offset!=prevPc||frame.AddrStack.Offset!=prevSp){
                    if(wrote)o<<',';wrote=true;
                    auto* image=Find(frame.AddrPC.Offset);
                    o<<"{\"module\":";Quoted(o,image?Utf8(fs::path(image->m.path).filename().wstring()):"unknown");
                    o<<",\"pc\":"<<frame.AddrPC.Offset<<",\"rva\":"<<(image?frame.AddrPC.Offset-image->m.base:0)
                     <<",\"sp\":"<<frame.AddrStack.Offset<<'}';
                    prevPc=frame.AddrPC.Offset;prevSp=frame.AddrStack.Offset;
                }else if(depth>1)break;
                if(!ready_||!StackWalk64(IMAGE_FILE_MACHINE_AMD64,process_,nullptr,&frame,&ctx,&Memory,
                                          SymFunctionTableAccess64,SymGetModuleBase64,nullptr))break;
            }
        }
        o<<']';
    }
};
bool Stacks(const fs::path& path,const Sample& a,Symbols& syms,bool saved){
    std::ostringstream o;o<<"{\"sampleTick\":"<<a.tick<<",\"gameFrameTick\":"<<a.beat<<",\"dumpClosedTick\":"<<a.closed
      <<",\"dumpClosed\":"<<(saved?"true":"false")<<",\"marker\":"<<MarkerJson(a)<<",\"meleeCameraFaults\":"<<a.cameraFaults<<",\"threads\":[";
    bool first=true;
    for(const auto& t:a.threads){
        if(!first)o<<',';first=false;o<<"{\"tid\":"<<t.tid<<",\"name\":";Quoted(o,Utf8(t.name));
        o<<",\"error\":"<<t.error<<",\"stackBytes\":"<<t.stack.size()<<",\"roles\":[";
        bool role=false;auto tag=[&](bool use,const char* name){if(use){if(role)o<<',';Quoted(o,name);role=true;}};
        tag(t.tid==a.mark.data[1],"marked");tag(t.tid==a.roles[0],"game");tag(t.tid==a.roles[1],"network");tag(t.tid==a.roles[2],"status");
        tag(std::find(a.render.begin(),a.render.end(),t.tid)!=a.render.end(),"render-job");o<<"],\"frames\":";syms.Write(o,t);o<<'}';
    }
    o<<"]}\n";const auto str=o.str();return Publish(path,str.data(),str.size());
}
