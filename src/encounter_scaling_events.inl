// The command and its arguments come from a fingerprinted Standalone script action.
bool ScalingEvent(std::uint64_t* out,std::span<const std::uint64_t> a){
    namespace es=encounter_scaling;
    const auto cmd=a[0];
    if(std::find(es::Commands.begin(),es::Commands.end(),cmd)==es::Commands.end())return false;
    *out=0;
    const auto now=GetTickCount64();
    const auto s=es::effective.At(now);
    if(cmd==es::Near&&a.size()==7){*out=es::SameDoor({es::Float(a[1]),es::Float(a[2]),es::Float(a[3])},
                                                      {es::Float(a[4]),es::Float(a[5]),es::Float(a[6])});return true;}
    if(cmd==es::Rate&&a.size()==1){
        if(s.rate==1){std::lock_guard g(es::clockLock);es::clock={};}
        *out=std::bit_cast<std::uint32_t>(s.rate);return true;
    }
    if(cmd==es::Cap&&a.size()==2){
        *out=a[1]>INT_MAX?a[1]:(std::min)(std::uint64_t{INT_MAX},a[1]*s.cap);return true;
    }
    if(cmd==es::Tick&&a.size()==4){
        std::lock_guard g(es::clockLock);*out=es::clock.Tick(es::Float(a[1]),s.rate,
            a[2]<=INT_MAX?static_cast<int>(a[2]):0,a[3]==1);return true;
    }
    if(cmd==es::Boss||cmd==es::Secondary||cmd==es::ResetBoss){
        std::lock_guard g(es::bossLock);
        if(cmd==es::ResetBoss&&a.size()==1)es::fight={};
        if(cmd==es::Boss&&a.size()==2)*out=es::fight.Factor(a[1]==4,s.boss);
        if(cmd==es::Secondary&&a.size()==4&&a[1]<2)
            *out=es::fight.Secondary(static_cast<unsigned>(a[1]),es::Float(a[2]),es::Float(a[3]));
        return true;
    }
    const auto link=enemies::channel.Raw();
    const auto scope=enemies::WaveScope(link);
    const auto version=enemies::scopeVersion.load();
    const bool active=!nj::practiceProfile&&link.Fresh(now)&&enemies::waveOrders.Active(scope,link.host);
    const auto width=[&](std::uint64_t mode){return active?(mode==0?s.assault:mode==3?s.capture:1u):1u;};
    if(cmd==es::Width&&a.size()==2)*out=width(a[1]);
    if(cmd==es::Token&&a.size()==1)*out=active?version:0;
    if(cmd==es::BeginGroup&&a.size()==2&&a[1]==0&&width(0)>1)*out=assault_director::director.BeginScaled(scope);
    if(cmd==es::EndGroup&&a.size()==3&&a[1]==version&&a[2]<=assault_director::Limit)
        assault_director::director.EndScaled(scope,static_cast<unsigned>(a[2]),now);
    if(cmd==es::Continue&&a.size()==3)*out=version&&a[1]==version&&width(a[2])>1;
    if(cmd==es::Marker&&a.size()==3&&active&&link.host&&a[1]==version)es::doorways.Mark(version,a[2]);
    if(cmd==es::Limit&&a.size()==3&&a[1]<=INT_MAX&&a[2]>=1&&a[2]<=8){
        const unsigned count=static_cast<unsigned>(a[1]),factor=static_cast<unsigned>(a[2]);
        // The guest may already have received births for this wave. Only the
        // host's ledger measures space used by earlier groups at construction.
        const auto size=es::Size(count,factor,link.host?enemies::waveOrders.Contiguous(scope):0);
        *out=active?size.total:count;
        if(active&&link.host&&size.capped)es::RecordCap(a[1]*factor,size.total);
    }
    return true;
}
