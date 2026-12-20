#pragma once
#include "internet_ssdp.hpp"
#include <bcrypt.h>
#include <fstream>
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
    unsigned long long nonce_{};
    static std::string Label(unsigned long long id){return "No Return Standalone "+std::to_string(id);}
    const char* Service() const { return data_.first.servicetype; }
    int Lookup(unsigned port, char* client, char* internal, char* description) const {
        char enabled[8]{}, lease[32]{};
        return UPNP_GetSpecificPortMappingEntry(urls_.controlURL,Service(),std::to_string(port).c_str(),
            "UDP",nullptr,client,internal,description,enabled,lease);
    }
public:
    explicit Gateway(std::stop_token stop = {}) : stop_(stop) {
        if(BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(&nonce_),sizeof(nonce_),BCRYPT_USE_SYSTEM_PREFERRED_RNG)>=0)
            owner_=Label(nonce_);
    }
    Gateway(std::stop_token stop,Route route) : Gateway(stop) {route_=route;fixedRoute_=true;}
    Gateway(Route route, std::uint32_t target, unsigned short port) : Gateway() {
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
    void Close(){ FreeUPNPUrls(&urls_); urls_={}; data_={}; }
    // Record the external pair before either Add, including an Add whose reply never arrives.
    bool Remember(unsigned base)const{
        if(leaseFile.empty())return true;
        std::ofstream out(leaseFile.c_str());
        out<<base<<' '<<nonce_;out.close();return out.good();
    }
    void Forget()const{if(!leaseFile.empty())DeleteFileW(leaseFile.c_str());}
    bool Recover(){
        if(!fixedRoute_||leaseFile.empty())return true;
        std::ifstream in(leaseFile.c_str());
        unsigned base{};unsigned long long id{};
        if(!(in>>base>>id)||!base||base>65533)return true;
        in.close();
        auto previous=std::exchange(owner_,Label(id));
        const bool clear=ClearPorts(*this,base,true);
        owner_=std::move(previous);
        if(clear)Forget();
        return clear;
    }
    bool Discover(std::uint32_t) {
        Close();
        if (owner_.empty()) return false;
        const auto url=DiscoverURL(route_,target_,discoveryPort_,stop_);
        if (url.empty() || Stopping()) return false;
        char lan[64]{};
        if (UPNP_GetIGDFromUrl(url.c_str(),&urls_,&data_,lan,sizeof(lan))!=1 ||
            !urls_.controlURL || !RouterURL(urls_.controlURL,route_.gateway) || !*Service()) { Close(); return false; }
        local_=Dotted(route_.address);
        return local_==lan&&Recover();
    }
    std::uint32_t External() const {
        char text[64]{}; in_addr address{};
        if (!urls_.controlURL || UPNP_GetExternalIPAddress(urls_.controlURL,Service(),text)!=0 ||
            InetPtonA(AF_INET,text,&address)!=1) return 0;
        return ntohl(address.s_addr);
    }
    AddResult Add(unsigned external, unsigned internal, unsigned lease) const {
        if (Stopping() || !urls_.controlURL) return AddResult::Refused;
        char client[64]{}, port[16]{}, description[256]{};
        const auto lookup=Lookup(external,client,port,description);
        const auto to=std::to_string(internal), from=std::to_string(external);
        if (!lookup && (local_!=client || to!=port || owner_!=description)) return AddResult::Conflict;
        if (lookup && lookup!=714) return AddResult::Refused;
        const int error=UPNP_AddPortMapping(urls_.controlURL,Service(),from.c_str(),to.c_str(),local_.c_str(),
            owner_.c_str(),"UDP",nullptr,std::to_string(lease).c_str());
        return error==0 ? AddResult::Ok : error==718 ? AddResult::Conflict : AddResult::Refused;
    }
    bool Remove(unsigned port) const {
        if(!urls_.controlURL)return false;
        char client[64]{}, internal[16]{}, description[256]{};
        const auto status=Lookup(port,client,internal,description);
        if(status)return status==714;
        if(local_!=client||owner_!=description)return true; // Never delete a replacement owner.
        if(UPNP_DeletePortMapping(urls_.controlURL,Service(),std::to_string(port).c_str(),"UDP",nullptr))return false;
        return !fixedRoute_||Lookup(port,client,internal,description)==714;
    }
};
}
