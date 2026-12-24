#pragma once
#include "internet_ssdp.hpp"
#include "join_observation.hpp"
#include <charconv>
#include <bcrypt.h>
#include <fstream>
#include <miniupnpc.h>
#include <upnpcommands.h>

namespace native_join::internet {
class Gateway {
    std::stop_token stop_;
    const std::atomic<std::uint64_t>* cleanupDeadline_{};
    bool CleanupExpired() const {
        const auto end=cleanupDeadline_?cleanupDeadline_->load():0;
        return end&&GetTickCount64()>=end;
    }
    Route route_{};
    std::uint32_t target_{0xeffffffa};
    unsigned short discoveryPort_{1900};
    bool fixedRoute_{};
    UPNPUrls urls_{};
    IGDdatas data_{};
    std::string local_, owner_;
    unsigned long long nonce_{};
    static std::string Label(unsigned long long id){return "No Return Standalone "+std::to_string(id);}
    const char* Service() const { return data_.first.servicetype; }
    void Record(const char* event,unsigned port=0,unsigned detail=0,int result=0,unsigned ip=0)const{
        if(fixedRoute_&&join_observation::attempt)
            join_observation::Note(join_observation::Gateway,event,ip,port,detail,result);
    }
    int Lookup(unsigned port, char* client, char* internal, char* description) const {
        char enabled[8]{}, lease[32]{};
        const int rc=UPNP_GetSpecificPortMappingEntry(urls_.controlURL,Service(),std::to_string(port).c_str(),
            "UDP",nullptr,client,internal,description,enabled,lease);
        Record("lookup",port,0,rc);
        return rc;
    }
public:
    explicit Gateway(std::stop_token stop = {}) : stop_(stop) {
        if(BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(&nonce_),sizeof(nonce_),BCRYPT_USE_SYSTEM_PREFERRED_RNG)>=0)
            owner_=Label(nonce_);
    }
    Gateway(std::stop_token stop,Route route,const std::atomic<std::uint64_t>* deadline=nullptr) : Gateway(stop) {
        route_=route;fixedRoute_=true;cleanupDeadline_=deadline;
    }
    Gateway(Route route, std::uint32_t target, unsigned short port,std::stop_token stop={},const std::atomic<std::uint64_t>* deadline=nullptr) : Gateway(stop,route,deadline) {
        target_=target; discoveryPort_=port;
    }
    Gateway(const Gateway&)=delete;
    ~Gateway(){ Close(); }
    bool Stopping() const { return stop_.stop_requested(); }
    std::uint32_t Lan() {
        if (!fixedRoute_) route_=LocalRoute();
        if(!fixedRoute_)localAddress.store(route_.address);
        return route_.address;
    }
    void Close(){ FreeUPNPUrls(&urls_); urls_={}; data_={}; }
    // Record the external pair before either Add, including an Add whose reply never arrives.
    bool Remember(unsigned base)const{
        if(Stopping())return false;
        if(leaseFile.empty())return true;
        std::ofstream out(leaseFile.c_str());
        out<<base<<' '<<nonce_;out.close();
        Record("lease_saved",base,0,out.good()?0:-1);
        return out.good();
    }
    void Forget()const{if(!leaseFile.empty())DeleteFileW(leaseFile.c_str());}
    bool Recover(){
        if(!fixedRoute_||leaseFile.empty())return true;
        unsigned base{};unsigned long long id{};
        if(!(std::ifstream(leaseFile.c_str())>>base>>id)||!base||base>65533)return true;
        auto previous=std::exchange(owner_,Label(id));
        const bool clear=ClearPorts(*this,base,true);
        owner_=std::move(previous);
        Record("lease_recovered",base,0,clear?0:-1);
        if(clear)Forget();
        return clear;
    }
    // Check the pair independently of the success response. A generic listing
    // is bounded and read-only. Never use a listed record to claim or delete a lease.
    PortCheck Readback(unsigned external,unsigned expected)const{
        if(!urls_.controlURL||Stopping())return PortCheck::Unknown;
        char client[64]{},port[16]{},description[256]{},enabled[8]{},lease[32]{};
        const auto key=std::to_string(external);
        auto rc=UPNP_GetSpecificPortMappingEntry(urls_.controlURL,Service(),key.c_str(),
            "UDP",nullptr,client,port,description,enabled,lease);
        Record("specific",external,expected,rc);
        if(rc==714){Record("readback",external,0,rc);return PortCheck::Missing;}
        const auto routeChecks=[&]{
            return (local_==client?1u:0u)|(std::to_string(expected)==port?2u:0u)|
                (!std::strcmp(enabled,"1")||!_stricmp(enabled,"true")?4u:0u);
        };
        const auto incomplete=[&]{return !*client||!*port||!*enabled||(!*description&&routeChecks()!=7);};
        if(rc>0||(!rc&&incomplete())){
            // Do not multiply a transport timeout into a long enumeration.
            const auto end=GetTickCount64()+1500;
            bool found=false;
            for(unsigned i=0;i<32&&!Stopping()&&GetTickCount64()<end;++i){
                char ext[16]{},protocol[8]{},remote[128]{};
                *client=*port=*description=*enabled=*lease=0;
                rc=UPNP_GetGenericPortMappingEntry(urls_.controlURL,Service(),std::to_string(i).c_str(),
                    ext,client,port,protocol,description,enabled,remote,lease);
                Record("generic",external,i,rc);
                if(rc)break;
                if(key==ext&&!_stricmp(protocol,"UDP")&&(!*remote||!std::strcmp(remote,"0.0.0.0"))){
                    found=true;break;
                }
            }
            if(!found){Record("readback",external,0,rc?rc:-1);return rc==713?PortCheck::Missing:PortCheck::Unknown;}
        }else if(rc){Record("readback",external,0,rc);return PortCheck::Unknown;}
        const unsigned checks=routeChecks()|(owner_==description?8u:0u);
        unsigned seconds{};
        const auto end=lease+std::strlen(lease);
        const auto parsed=std::from_chars(lease,end,seconds);
        const bool duration=parsed.ec==std::errc{}&&parsed.ptr==end;
        in_addr addr{};
        const auto address=InetPtonA(AF_INET,client,&addr)==1?ntohl(addr.s_addr):0;
        Record("readback",external,checks,0,address);
        Record("lease",external,seconds,duration?0:-1);
        if(incomplete())return PortCheck::Unknown;
        // A router can rewrite the label. Only the first three fields decide routing.
        if((checks&7)!=7)return PortCheck::Mismatch;
        return duration?PortCheck::Match:PortCheck::Unknown;
    }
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
        const bool ok=local_==lan&&Recover();
        Record("adapter",0,unsigned(local_==lan),ok?0:-1,route_.address);
        return ok;
    }
    std::uint32_t External() const {
        if(Stopping())return 0;
        char text[64]{}; in_addr address{};
        const auto rc=urls_.controlURL?UPNP_GetExternalIPAddress(urls_.controlURL,Service(),text):-1;
        const bool valid=!rc&&InetPtonA(AF_INET,text,&address)==1;
        Record("wan",0,unsigned(valid),rc,valid?ntohl(address.s_addr):0);
        if(!valid)return 0;
        return ntohl(address.s_addr);
    }
    AddResult Add(unsigned external, unsigned internal, unsigned lease) const {
        if (Stopping() || !urls_.controlURL) return AddResult::Refused;
        char client[64]{}, port[16]{}, description[256]{};
        const auto lookup=Lookup(external,client,port,description);
        const auto to=std::to_string(internal), from=std::to_string(external);
        if (!lookup && (local_!=client || to!=port)){Record("conflict",external,internal);return AddResult::Conflict;}
        if (!lookup && owner_!=description){Record("relabeled",external,internal);return AddResult::Relabeled;}
        if (lookup && lookup!=714) return AddResult::Refused;
        if(Stopping())return AddResult::Refused;
        const int error=UPNP_AddPortMapping(urls_.controlURL,Service(),from.c_str(),to.c_str(),local_.c_str(),
            owner_.c_str(),"UDP",nullptr,std::to_string(lease).c_str());
        Record(!lookup?"renew":"add",external,internal,error);
        if(error==725)return AddResult::LeaseRefused;
        return error==0 ? AddResult::Ok : error==718 ? AddResult::Conflict : AddResult::Refused;
    }
    bool Remove(unsigned port) const {
        if(!urls_.controlURL||CleanupExpired())return false;
        char client[64]{}, internal[16]{}, description[256]{};
        const auto status=Lookup(port,client,internal,description);
        if(status){Record("delete_lookup",port,0,status);return status==714;}
        if(local_!=client||owner_!=description){Record("delete_other_owner",port);return true;} // Never delete a replacement owner.
        if(CleanupExpired())return false;
        const int rc=UPNP_DeletePortMapping(urls_.controlURL,Service(),std::to_string(port).c_str(),"UDP",nullptr);
        Record("delete",port,0,rc);
        if(rc)return false;
        return !fixedRoute_||(!CleanupExpired()&&Lookup(port,client,internal,description)==714);
    }
};
}
