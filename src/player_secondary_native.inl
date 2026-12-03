// Included inside standalone::animation, after the verified layout and native
// world type. Only the core palette has a native local-joint allocation.
using SecondaryMask=std::array<std::uint64_t,(MaxBones+63)/64>;
static_assert(sizeof(player_math::Pose)==sizeof(NativeWorld));
inline std::atomic<std::uint64_t> secondaryCaptured{},secondaryApplied{},secondaryLocal{},secondaryRepairs{},secondaryInvalid{};
inline std::atomic<std::uint64_t> hubSecondaryCaptured{},hubSecondaryApplied{},hubSecondaryEmpty{},hubSecondaryMismatch{};
inline std::atomic<std::uint64_t> hubSecondarySequence{},hubSecondarySecondSequence{},hubSecondaryLook{},hubSecondaryCount{},hubSecondaryVerified{};
inline bool SecondaryMasks(const Layout& b,SecondaryMask& models,SecondaryMask& worlds){
    const auto bytes=((b.rig.total+63u)/64u)*sizeof(std::uint64_t);
    return b.rig.total<=MaxBones&&b.rig.core<b.rig.total&&b.models&&b.worlds&&
        mem::ReadBytes(b.modelMask,models.data(),bytes)&&mem::ReadBytes(b.worldMask,worlds.data(),bytes);
}
inline bool SecondaryBit(const SecondaryMask& mask,unsigned i){return (mask[i/64]&(1ULL<<(i%64)))!=0;}
inline bool AddSecondaryBit(std::uintptr_t address,unsigned i){
    __try{
        auto* word=reinterpret_cast<volatile LONG64*>(address)+i/64u;
        InterlockedOr64(word,std::bit_cast<LONG64>(1ULL<<(i%64u)));return true;
    }
    __except(NR_FREEZE_FILTER(123, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool NativePoint(const player_math::Pose& p){
    return (p.position[3]==0.f||p.position[3]==1.f)&&player_math::Unit(p.rotation)&&std::all_of(p.position.begin(),p.position.begin()+3,
        [](float v){return std::isfinite(v)&&std::abs(v)<=1000000.f;});
}
inline bool ReadSecondaryWorld(const Layout& b,unsigned i,player_math::Pose& out){
    if(!mem::Read(b.worlds+i*sizeof(out),out)||!NativePoint(out))return false;
    out.position[3]=1.f;return true;
}
inline bool OwnerSecondaryWorld(const Layout& b,const Frame& f,const player_secondary::Row& r,player_math::Pose& out){
    using namespace player_secondary;
    if(!(r.flags&World)||r.index<b.rig.core||r.index>=b.rig.total)return false;
    auto parent=Transform(f.body);
    if(r.flags&ParentWorld){
        const int anchor=b.coreParents?(*b.coreParents)[r.index]:-1;
        std::uint64_t word{};
        if(anchor<0||anchor>=b.rig.core||!mem::Read(b.worldMask+8*(static_cast<unsigned>(anchor)/64),word)||
            !(word&(1ULL<<(static_cast<unsigned>(anchor)%64)))||!ReadSecondaryWorld(b,static_cast<unsigned>(anchor),parent))return false;
    }
    out=WorldFrom(parent,r.relative);return NativePoint(out);
}
inline void CaptureSecondary(const Layout& b,const player_math::Pose& root,player_secondary::Rows& out){
    using namespace player_secondary;
    out.clear();SecondaryMask models{},worlds{};
    if(!SecondaryMasks(b,models,worlds))return;
    std::size_t present{};
    for(unsigned word=b.rig.core/64u;word<(b.rig.total+63u)/64u;++word){
        auto bits=models[word]|worlds[word];
        if(word==b.rig.core/64u)bits&=~0ULL<<(b.rig.core%64u);
        if(b.rig.total%64u&&word==b.rig.total/64u)bits&=(1ULL<<(b.rig.total%64u))-1;
        present+=std::popcount(bits);
    }
    if(!present)return;
    out.reserve(present);
    unsigned invalid{};
    for(unsigned i=b.rig.core;i<b.rig.total;++i){
        Row r;r.index=static_cast<std::uint16_t>(i);
        if(SecondaryBit(models,i)){
            if(mem::Read(b.models+i*sizeof(Matrix),r.model)&&player_math::ValidMatrix(r.model))r.flags|=Model;
            else ++invalid;
        }
        if(SecondaryBit(worlds,i)){
            player_math::Pose actual{};
            if(ReadSecondaryWorld(b,i,actual)){
                const int anchor=b.coreParents?(*b.coreParents)[i]:-1;
                player_math::Pose parent{};
                if(anchor>=0&&anchor<b.rig.core&&SecondaryBit(worlds,static_cast<unsigned>(anchor))&&
                    ReadSecondaryWorld(b,static_cast<unsigned>(anchor),parent)&&ValidRelative(r.relative=Relative(parent,actual)))
                    r.flags|=World|ParentWorld;
                else if(ValidRelative(r.relative=Relative(root,actual)))r.flags|=World;
            }
            if(!(r.flags&World))++invalid;
        }
        if(r.flags)out.push_back(r);
    }
    if(!out.empty()){
        SecondaryMask finalModels{},finalWorlds{};
        if(!SecondaryMasks(b,finalModels,finalWorlds)){out.clear();++invalid;}
        else if(models!=finalModels||worlds!=finalWorlds){
            for(auto& r:out){
                if(!SecondaryBit(finalModels,r.index))r.flags&=static_cast<std::uint8_t>(~Model);
                const int anchor=b.coreParents?(*b.coreParents)[r.index]:-1;
                if(!SecondaryBit(finalWorlds,r.index)||((r.flags&ParentWorld)&&(anchor<0||
                    !SecondaryBit(finalWorlds,static_cast<unsigned>(anchor)))))r.flags&=static_cast<std::uint8_t>(~(World|ParentWorld));
            }
            std::erase_if(out,[](const Row& r){return !r.flags;});
        }
    }
    if(invalid)secondaryInvalid+=invalid;
    secondaryCaptured+=out.size();
}
struct ReceiverSecondary {player_secondary::Row row;std::uint16_t anchor{};};
// Present's guard excludes reentrant writes on this thread across the core getter.
inline thread_local std::vector<ReceiverSecondary> nativeSecondaryScratch;
inline void PrepareLocalSecondary(const Layout& b,const Frame& f,std::vector<ReceiverSecondary>& out){
    using namespace player_secondary;
    out.clear();SecondaryMask models{},worlds{};
    if(!b.coreParents||!SecondaryMasks(b,models,worlds))return;
    std::size_t owner{};
    for(unsigned i=b.rig.core;i<b.rig.total;++i){
        while(owner<f.secondary.size()&&f.secondary[owner].index<i)++owner;
        const unsigned owned=owner<f.secondary.size()&&f.secondary[owner].index==i?f.secondary[owner].flags:0;
        const bool useModel=!(owned&Model)&&SecondaryBit(models,i),useWorld=!(owned&World)&&SecondaryBit(worlds,i);
        if(!useModel&&!useWorld)continue;
        const int parent=(*b.coreParents)[i];if(parent<0||parent>=b.rig.core)continue;
        const auto anchor=static_cast<unsigned>(parent);
        ReceiverSecondary entry;auto& r=entry.row;r.index=static_cast<std::uint16_t>(i);entry.anchor=static_cast<std::uint16_t>(anchor);
        if(useModel&&SecondaryBit(models,anchor)){
            Matrix previous{},child{};
            if(mem::Read(b.models+anchor*sizeof(Matrix),previous)&&mem::Read(b.models+i*sizeof(Matrix),child)&&
                Reanchor(previous,f.joints[anchor].model,child,r.model))r.flags|=Model;
        }
        if(useWorld&&SecondaryBit(worlds,anchor)){
            player_math::Pose previous{},child{};
            if(ReadSecondaryWorld(b,anchor,previous)&&ReadSecondaryWorld(b,i,child)&&
                ValidRelative(r.relative=Relative(previous,child)))r.flags|=World;
        }
        if(r.flags)out.push_back(entry);
    }
}
inline void ApplyLocalSecondary(const Layout& b,const std::vector<ReceiverSecondary>& local){
    using namespace player_secondary;
    unsigned done{};
    for(const auto& e:local){
        const auto& r=e.row;bool componentApplied{};
        if((r.flags&Model)&&mem::Write(b.models+r.index*sizeof(Matrix),r.model))componentApplied=AddSecondaryBit(b.modelMask,r.index);
        if(r.flags&World){
            player_math::Pose parent{};
            if(ReadSecondaryWorld(b,e.anchor,parent)){
                const auto desired=WorldFrom(parent,r.relative);
                if(NativePoint(desired)&&mem::Write(b.worlds+r.index*sizeof(desired),desired))
                    componentApplied=AddSecondaryBit(b.worldMask,r.index)||componentApplied;
            }
        }
        if(componentApplied)++done;
    }
    if(done)secondaryLocal+=done;
}
// Compare only owner-supplied active components. Stock is free to evaluate other
// joints during attachments. Publishing a mask always follows its valid data.
inline bool OwnerSecondary(const Layout& b,const Frame& f,bool write){
    using namespace player_secondary;
    if(f.secondary.empty())return true;
    SecondaryMask models{},worlds{};
    if(!SecondaryMasks(b,models,worlds))return false;
    unsigned done{};
    for(const auto& r:f.secondary){
        if(r.index<b.rig.core||r.index>=b.rig.total||!ValidRow(r))return false;
        bool valid=true;
        if(r.flags&Model){
            auto at=b.models+r.index*sizeof(Matrix);
            if(write)valid=mem::Write(at,r.model)&&AddSecondaryBit(b.modelMask,r.index);
            else{Matrix actual{};valid=SecondaryBit(models,r.index)&&mem::Read(at,actual)&&actual==r.model;}
        }
        if(r.flags&World){
            player_math::Pose expected{};
            auto at=b.worlds+r.index*sizeof(expected);
            bool validWorld=OwnerSecondaryWorld(b,f,r,expected);
            if(validWorld&&write)validWorld=mem::Write(at,expected)&&AddSecondaryBit(b.worldMask,r.index);
            else if(validWorld){
                player_math::Pose actual{};
                validWorld=SecondaryBit(worlds,r.index)&&ReadSecondaryWorld(b,r.index,actual)&&actual.position==expected.position&&actual.rotation==expected.rotation;
            }
            valid=valid&&validWorld;
        }
        if(valid)++done;
        else if(!write)return false;
    }
    if(write){secondaryApplied+=done;if(!f.place.start)hubSecondaryApplied+=done;}
    return done==f.secondary.size();
}
