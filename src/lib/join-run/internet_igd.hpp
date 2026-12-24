#pragma once
#include "internet_ssdp.hpp"
#include "join_observation.hpp"
#include <charconv>
#include <optional>
#include <bcrypt.h>
#include <miniupnpc.h>
#include <upnpcommands.h>

namespace native_join::internet {
class Gateway {
    std::stop_token stop_;
    Route route_{};
    std::uint32_t target_{0xeffffffa};
    unsigned short discoveryPort_{1900};
    bool fixedRoute_{};
    UPNPUrls urls_{};
    IGDdatas data_{};
    std::string local_, owner_;
    // Only a session Add can create a slot. The router may store
    // an empty label, distinct from no readback yet.
    struct Lease {
        unsigned external{},internal{};
        std::optional<std::string> label;
    };
    std::array<Lease,2> added_{};
    Lease* Added(unsigned external){
        for(auto& entry:added_)if(entry.external==external)return &entry;
        return nullptr;
    }
    void Disown(unsigned external){
        if(auto* entry=Added(external))*entry={};
    }
    static bool Enabled(const char* value){return !std::strcmp(value,"1")||!_stricmp(value,"true");}
    static std::string Label(unsigned long long id){return "No Return Standalone "+std::to_string(id);}
    const char* Service() const { return data_.first.servicetype; }
    void Record(const char* event,unsigned port=0,unsigned detail=0,int result=0,unsigned ip=0)const{
        if(fixedRoute_&&join_observation::attempt)
            join_observation::Note(join_observation::Gateway,event,ip,port,detail,result);
    }
public:
    explicit Gateway(std::stop_token stop = {}) : stop_(stop) {
        unsigned long long nonce{};
        if(BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(&nonce),sizeof(nonce),BCRYPT_USE_SYSTEM_PREFERRED_RNG)>=0)
            owner_=Label(nonce);
    }
    Gateway(std::stop_token stop,Route route) : Gateway(stop) {route_=route;fixedRoute_=true;}
    Gateway(Route route, std::uint32_t target, unsigned short port, std::stop_token stop = {}) : Gateway(stop) {
        route_=route; target_=target; discoveryPort_=port; fixedRoute_=true;
    }
    Gateway(const Gateway&)=delete;
    ~Gateway(){ Close(); }
    bool Stopping() const { return stop_.stop_requested(); }
    std::uint32_t Lan() {
        if (!fixedRoute_) route_=LocalRoute();
        if(!fixedRoute_)localAddress.store(route_.address);
        return route_.address;
    }
    void Close(){ FreeUPNPUrls(&urls_); urls_={}; data_={}; added_={}; }
    PortCheck Readback(unsigned external,unsigned expected){
        return Inspect(external,expected,Query::Periodic);
    }
private:
    enum class Query { Periodic, BeforeAdd, Cleanup };
    // All reads resolve the same per-port record. An orderly stop
    // interrupts discovery and polling, but still permits cleanup.
    PortCheck Inspect(unsigned external,unsigned expected,Query query){
        const bool cleanup=query==Query::Cleanup;
        if(!urls_.controlURL||(!cleanup&&Stopping()))return PortCheck::Unknown;
        char client[64]{},port[16]{},description[256]{},enabled[8]{},lease[32]{};
        const auto key=std::to_string(external);
        auto rc=UPNP_GetSpecificPortMappingEntryExt(urls_.controlURL,Service(),key.c_str(),
            "UDP",nullptr,client,port,description,sizeof(description),enabled,lease);
        Record(query==Query::Periodic?"specific":"lookup",external,expected,rc);
        if(rc==714){Disown(external);Record("readback",external,0,rc);return PortCheck::Missing;}
        if(rc>0||(!rc&&(!*client||!*port||!*enabled))){
            // Only a specific missing result can authorize a new Add.
            if(query==Query::BeforeAdd)return PortCheck::Unknown;
            // Do not multiply a transport timeout into a long enumeration.
            const auto end=GetTickCount64()+1500;
            bool found=false;
            for(unsigned i=0;i<32&&(cleanup||!Stopping())&&GetTickCount64()<end;++i){
                char ext[16]{},protocol[8]{},remote[128]{};
                *client=*port=*description=*enabled=*lease=0;
                rc=UPNP_GetGenericPortMappingEntryExt(urls_.controlURL,Service(),std::to_string(i).c_str(),
                    ext,client,port,protocol,description,sizeof(description),enabled,remote,sizeof(remote),lease);
                Record("generic",external,i,rc);
                if(rc)break;
                if(key==ext&&!_stricmp(protocol,"UDP")&&(!*remote||!std::strcmp(remote,"0.0.0.0"))){
                    found=true;break;
                }
            }
            if(!found){
                Record("readback",external,0,rc?rc:-1);
                if(rc==713){Disown(external);return PortCheck::Missing;}
                return PortCheck::Unknown;
            }
        }else if(rc){Record("readback",external,0,rc);return PortCheck::Unknown;}
        const unsigned checks=(local_==client?1u:0u)|(std::to_string(expected)==port?2u:0u)|
            (Enabled(enabled)?4u:0u)|(owner_==description?8u:0u);
        if(!*client||!*port||!*enabled)return PortCheck::Unknown;
        if(auto* own=Added(external)){
            if((checks&7)!=7||expected!=own->internal||(own->label&&*own->label!=description))
                *own={};
            else if(!own->label)own->label.emplace(description);
        }
        if(query!=Query::Periodic)return (checks&7)==7?PortCheck::Match:PortCheck::Mismatch;
        // Bit 8 still compares with the requested description. Only
        // the periodic route check also needs the lease duration.
        unsigned seconds{};
        const auto end=lease+std::strlen(lease);
        const auto parsed=std::from_chars(lease,end,seconds);
        const bool duration=parsed.ec==std::errc{}&&parsed.ptr==end;
        in_addr addr{};
        const auto address=InetPtonA(AF_INET,client,&addr)==1?ntohl(addr.s_addr):0;
        Record("readback",external,checks,0,address);
        Record("lease",external,seconds,duration?0:-1);
        if((checks&7)!=7)return PortCheck::Mismatch;
        return duration?PortCheck::Match:PortCheck::Unknown;
    }
public:
    bool Discover(std::uint32_t) {
        Close();
        if (owner_.empty()){Record("owner_unavailable");return false;}
        const auto url=DiscoverURL(route_,target_,discoveryPort_,stop_);
        Record("discovery",0,route_.index,Stopping()?-2:url.empty()?-1:0,route_.gateway);
        if (url.empty() || Stopping()) return false;
        char lan[64]{};
        const auto rc=UPNP_GetIGDFromUrl(url.c_str(),&urls_,&data_,lan,sizeof(lan));
        const bool valid=rc==1&&urls_.controlURL&&RouterURL(urls_.controlURL,route_.gateway)&&*Service();
        Record("gateway",0,unsigned(valid),rc);
        if(!valid){Close();return false;}
        local_=Dotted(route_.address);
        const bool ok=local_==lan;
        Record("adapter",0,unsigned(local_==lan),ok?0:-1,route_.address);
        return ok;
    }
    std::uint32_t External() const {
        char text[64]{}; in_addr address{};
        const auto rc=urls_.controlURL?UPNP_GetExternalIPAddress(urls_.controlURL,Service(),text):-1;
        const bool valid=!rc&&InetPtonA(AF_INET,text,&address)==1;
        Record("wan",0,unsigned(valid),rc,valid?ntohl(address.s_addr):0);
        if(!valid)return 0;
        return ntohl(address.s_addr);
    }
    AddResult Add(unsigned external, unsigned internal, unsigned lease) {
        const auto check=Inspect(external,internal,Query::BeforeAdd);
        if(check==PortCheck::Unknown||Stopping())return AddResult::Refused;
        const bool fresh=check==PortCheck::Missing;
        auto* slot=Added(fresh?0:external);
        if(!fresh&&!slot){
            if(fixedRoute_&&check==PortCheck::Match){
                Record("existing",external,internal);return AddResult::Ok;
            }
            Record("conflict",external,internal);return AddResult::Conflict;
        }
        if(!slot)return AddResult::Refused;
        const auto to=std::to_string(internal),from=std::to_string(external);
        const int error=UPNP_AddPortMapping(urls_.controlURL,Service(),from.c_str(),to.c_str(),local_.c_str(),
            owner_.c_str(),"UDP",nullptr,std::to_string(lease).c_str());
        Record(fresh?"add":"renew",external,internal,error);
        if(error==718){Disown(external);return AddResult::Conflict;}
        const bool uncertain=error==UPNPCOMMAND_HTTP_ERROR||error==UPNPCOMMAND_INVALID_RESPONSE||
                             error==UPNPCOMMAND_UNKNOWN_ERROR;
        if(fresh&&(!error||uncertain)){
            *slot={external,internal,{}};
            // Legacy COPY has no initial pair readback. Keep its exact-label guard.
            if(!fixedRoute_)slot->label=owner_;
        }
        // Rollback resolves an uncertain Add just like a normal close.
        if(uncertain)return AddResult::Uncertain;
        return error?AddResult::Refused:AddResult::Ok;
    }
    bool Remove(unsigned port) {
        auto* own=Added(port);
        if(!own)return true;
        const auto internal=own->internal;
        if(Inspect(port,internal,Query::Cleanup)==PortCheck::Unknown)return false;
        if(!Added(port))return true; // Missing, disabled or replaced.
        const int rc=UPNP_DeletePortMapping(urls_.controlURL,Service(),std::to_string(port).c_str(),"UDP",nullptr);
        Record("delete",port,0,rc);
        if(rc==714){Disown(port);return true;}
        if(rc)return false;
        // Retain ownership on a failed verification. ClearPorts must
        // look up the current entry again on its next attempt.
        return Inspect(port,internal,Query::Cleanup)!=PortCheck::Unknown&&!Added(port);
    }
};
}
