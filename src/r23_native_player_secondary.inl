// Included in standalone::animation. A successful native body draw can leave
// secondary joints from another animation layer. Restore only authenticated
// components, in the coordinate system of the current receiving core parent.
namespace native_secondary {
struct Result { unsigned verified{},repaired{},unavailable{};bool retired{}; };
struct Totals {
    std::atomic<std::uint64_t> draws{},empty{},verified{},repaired{},unavailable{},retired{};
    std::atomic<std::uint64_t> lastSource{},lastLook{};
    void Add(const Result& r,bool missing,std::uint64_t source,std::uint64_t look){
        ++draws;if(missing)++empty;
        if(r.retired){++retired;return;}
        if(r.verified){verified+=r.verified;lastSource=source;lastLook=look;}
        if(r.repaired)repaired+=r.repaired;
        if(r.unavailable)unavailable+=r.unavailable;
    }
    void Write(std::ostringstream& out)const{
        out<<"{\"draws\":"<<draws<<",\"noOwnerRows\":"<<empty<<",\"verifiedComponents\":"<<verified
           <<",\"repairedComponents\":"<<repaired<<",\"unavailableComponents\":"<<unavailable<<",\"retired\":"<<retired
           <<",\"lastVerifiedSource\":"<<lastSource<<",\"lastVerifiedLook\":\"0x"<<std::hex<<lastLook.load()<<std::dec<<"\"}";
    }
};
inline Totals hideout,encounter;
inline std::string Status(){
    std::ostringstream out;out<<"{\"hideout\":";hideout.Write(out);out<<",\"encounter\":";encounter.Write(out);out<<"}";return out.str();
}
inline bool Near(const Matrix& a,const Matrix& b){
    for(unsigned j=0;j<a.size();++j)if(!std::isfinite(a[j])||std::abs(a[j]-b[j])>.001f)return false;
    return true;
}
inline bool Near(const player_math::Pose& a,const player_math::Pose& b){
    if(!NativePoint(a))return false;
    for(unsigned j=0;j<3;++j)if(std::abs(a.position[j]-b.position[j])>.001f)return false;
    float same{},opposite{};
    for(unsigned j=0;j<4;++j){
        same=(std::max)(same,std::abs(a.rotation[j]-b.rotation[j]));
        opposite=(std::max)(opposite,std::abs(a.rotation[j]+b.rotation[j]));
    }
    return (std::min)(same,opposite)<=.001f;
}
template<class T,class Current>
void Component(std::uintptr_t address,std::uintptr_t mask,unsigned index,bool active,const T& desired,Current& current,Result& result){
    T actual{};
    const auto published=[&](){
        std::uint64_t bits{};
        return mem::Read(mask+(index/64u)*sizeof(bits),bits)&&(bits&(1ULL<<(index%64u)));
    };
    if(active&&mem::Read(address,actual)&&Near(actual,desired)&&published()){++result.verified;return;}
    if(!current()){result.retired=true;return;}
    if(mem::Write(address,desired)&&AddSecondaryBit(mask,index)&&mem::Read(address,actual)&&Near(actual,desired)&&published()){
        ++result.repaired;++result.verified;
    }else ++result.unavailable;
}
template<class Current>
Result Apply(const Layout& b,const Frame& f,Current current){
    using namespace player_secondary;
    Result result{};
    if(f.secondary.empty())return result;
    if(f.rig!=b.rig||!Valid(b.rig)||!b.coreParents||f.joints.size()!=b.rig.core||!current()){result.retired=true;return result;}
    SecondaryMask models{},worlds{};
    if(!SecondaryMasks(b,models,worlds)){++result.unavailable;return result;}
    for(const auto& row:f.secondary){
        if(result.retired)break;
        if(row.index<b.rig.core||row.index>=b.rig.total||!ValidRow(row)){++result.unavailable;continue;}
        const int parent=(*b.coreParents)[row.index];
        if(parent<0||parent>=b.rig.core){++result.unavailable;continue;}
        const unsigned anchor=static_cast<unsigned>(parent);
        if(row.flags&Model){
            Matrix nativeParent{},desired{};
            if(SecondaryBit(models,anchor)&&mem::Read(b.models+anchor*sizeof(Matrix),nativeParent)&&
               Reanchor(f.joints[anchor].model,nativeParent,row.model,desired))
                Component(b.models+row.index*sizeof(Matrix),b.modelMask,row.index,SecondaryBit(models,row.index),desired,current,result);
            else ++result.unavailable;
        }
        if((row.flags&World)&&!result.retired){
            player_math::Pose desired{};
            if((row.flags&ParentWorld)&&SecondaryBit(worlds,anchor)&&OwnerSecondaryWorld(b,f,row,desired)&&NativePoint(desired))
                Component(b.worlds+row.index*sizeof(desired),b.worldMask,row.index,SecondaryBit(worlds,row.index),desired,current,result);
            else ++result.unavailable;
        }
    }
    if(!result.retired&&!current())result.retired=true;
    return result;
}
} // namespace native_secondary
