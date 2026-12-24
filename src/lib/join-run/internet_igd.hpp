#pragma once
#include "igd_soap.hpp"
#include "join_observation.hpp"
#include <optional>
#include <bcrypt.h>
#include <miniupnpc.h>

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
    static constexpr igd::Deadline CleanupMs=1250;
    enum class Query { Periodic, BeforeAdd, Cleanup };
    // Polls can fall back to the router table on a SOAP fault. Mutations
    // always require a complete, specific response from this gateway.
    int Call(const char* action,const std::string& arguments,igd::Fields& fields,igd::Deadline cleanupEnd=0)const{
        if(!urls_.controlURL)return -1;
        const auto end=cleanupEnd?(std::min)(cleanupEnd,GetTickCount64()+250):0;
        fields.clear();
        return igd::Call(route_,urls_.controlURL,Service(),action,arguments,fields,end,
                         cleanupEnd?std::stop_token{}:stop_);
    }
    PortCheck Inspect(unsigned external,unsigned expected,Query query,igd::Deadline end=0){
        igd::Fields fields;
        auto rc=Call("GetSpecificPortMappingEntry",igd::Key(external),fields,end);
        Record(query==Query::Periodic?"specific":"lookup",external,expected,rc);
        // A complete ActionFailed fault supplied no entry. Retry that
        // refusal once on exit, never a timeout or an incomplete reply.
        if(query==Query::Cleanup&&Stopping()&&rc==501){
            rc=Call("GetSpecificPortMappingEntry",igd::Key(external),fields,end);
            Record("lookup",external,expected,rc);
        }
        if(rc==714){Disown(external);Record("readback",external,0,rc);return PortCheck::Missing;}
        // A listing has a short window to start new requests. Each admitted
        // lookup still gets the ordinary, interruptible receive timeout.
        const auto hasRoute=[&]{
            for(auto key:{"NewInternalClient","NewInternalPort","NewEnabled"})
                if(!fields.contains(key)||fields.at(key).empty())return false;
            return true;
        };
        if(query==Query::Periodic&&(rc>0||(!rc&&!hasRoute()))){
            bool completeList=rc>0;
            const auto until=GetTickCount64()+1500;
            bool found=false;
            for(unsigned i=0;i<32&&!Stopping()&&GetTickCount64()<until;++i){
                rc=Call("GetGenericPortMappingEntry",
                    "<NewPortMappingIndex>"+std::to_string(i)+"</NewPortMappingIndex>",fields);
                Record("generic",external,i,rc);
                if(rc&&rc!=igd::RouteOnly)break;
                if(!fields.contains("NewExternalPort")||!fields.contains("NewProtocol"))return PortCheck::Unknown;
                if(rc||!fields.contains("NewRemoteHost"))completeList=false;
                const auto& remote=fields["NewRemoteHost"];
                if(fields.at("NewExternalPort")==std::to_string(external)&&
                   !_stricmp(fields.at("NewProtocol").c_str(),"UDP")&&(remote.empty()||remote==Dotted(0))){
                    if(!completeList)rc=igd::RouteOnly;
                    found=true;break;
                }
            }
            if(!found){
                Record("readback",external,0,rc?rc:-1);
                if(rc==713&&completeList){Disown(external);return PortCheck::Missing;}
                return PortCheck::Unknown;
            }
        }else if(rc&&rc!=igd::RouteOnly){Record("readback",external,0,rc);return PortCheck::Unknown;}

        if(!hasRoute())return PortCheck::Unknown;
        const auto& client=fields.at("NewInternalClient");
        const auto& enabled=fields.at("NewEnabled");
        const bool active=enabled=="1"||!_stricmp(enabled.c_str(),"true");
        unsigned port{},seconds{};
        in_addr addr{};
        if(InetPtonA(AF_INET,client.c_str(),&addr)!=1||(!active&&enabled!="0"&&_stricmp(enabled.c_str(),"false"))||
           !igd::Number(fields.at("NewInternalPort"),port)||!port||port>65535){
            Record("readback",external,0,-1);return PortCheck::Unknown;
        }
        const bool duration=fields.contains("NewLeaseDuration")&&igd::Number(fields.at("NewLeaseDuration"),seconds);
        const bool verified=!rc&&duration&&fields.contains("NewPortMappingDescription");
        // Route evidence alone cannot bind, release or replace a tracked
        // lease. A failed renewal retains the previous expiry and retries.
        auto* own=Added(external);
        if(!verified&&(query==Query::Cleanup||(query==Query::BeforeAdd&&own)))return PortCheck::Unknown;
        const auto& description=fields["NewPortMappingDescription"];
        const unsigned checks=(local_==client?1u:0u)|(expected==port?2u:0u)|
            (active?4u:0u)|(owner_==description?8u:0u);
        if(verified&&own){
            // We only request finite leases. A permanent entry can be a
            // usable route, but cannot be ours, even with a copied label.
            if(!seconds||(checks&7)!=7||expected!=own->internal||(own->label&&*own->label!=description))
                *own={};
            else if(!own->label)own->label.emplace(description);
        }
        if(query==Query::Periodic){
            Record("readback",external,checks,0,ntohl(addr.s_addr));
            Record("lease",external,seconds,duration?0:-1);
            if(fields.contains("NewLeaseDuration")&&!duration)return PortCheck::Unknown;
        }
        return (checks&7)==7?PortCheck::Match:PortCheck::Mismatch;
    }
public:
    bool Discover(std::uint32_t) {
        Close();
        if (owner_.empty()){Record("owner_unavailable");return false;}
        const auto url=DiscoverURL(route_,target_,discoveryPort_,stop_);
        Record("discovery",0,route_.index,Stopping()?-2:url.empty()?-1:0,route_.gateway);
        if (url.empty() || Stopping()) return false;
        std::string xml;
        const int rc=igd::Connection(0,stop_).Request(route_,url,{},xml);
        if(rc==200){
            parserootdesc(xml.data(),static_cast<int>(xml.size()),&data_);
            GetUPNPUrls(&urls_,&data_,url.c_str(),0);
        }
        const bool valid=rc==200&&urls_.controlURL&&RouterURL(urls_.controlURL,route_.gateway)&&*Service();
        Record("gateway",0,unsigned(valid),rc==200?1:0);
        if(!valid){Close();return false;}
        // The description connection is bound to this adapter.
        local_=Dotted(route_.address);
        Record("adapter",0,1,0,route_.address);
        return !local_.empty();
    }
    std::uint32_t External() const {
        igd::Fields fields;
        in_addr address{};
        const auto rc=Call("GetExternalIPAddress",{},fields);
        const bool valid=(!rc||rc==igd::RouteOnly)&&InetPtonA(AF_INET,fields["NewExternalIPAddress"].c_str(),&address)==1;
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
        igd::Fields fields;
        const int error=Call("AddPortMapping",igd::Key(external)+
            "<NewInternalPort>"+std::to_string(internal)+"</NewInternalPort><NewInternalClient>"+local_+
            "</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>"+owner_+
            "</NewPortMappingDescription><NewLeaseDuration>"+std::to_string(lease)+"</NewLeaseDuration>",fields);
        Record(fresh?"add":"renew",external,internal,error);
        if(error==718){Disown(external);return AddResult::Conflict;}
        const bool uncertain=error<0;
        if(fresh&&(!error||uncertain)){
            *slot={external,internal,{}};
            // Legacy COPY has no initial pair readback. Keep its exact-label guard.
            if(!fixedRoute_)slot->label=owner_;
        }
        // Rollback resolves an uncertain Add just like a normal close.
        if(uncertain)return AddResult::Uncertain;
        return error?AddResult::Refused:AddResult::Ok;
    }
    bool Remove(unsigned port,igd::Deadline end=GetTickCount64()+CleanupMs) {
        auto* own=Added(port);
        if(!own)return true;
        const auto internal=own->internal;
        if(Inspect(port,internal,Query::Cleanup,end)==PortCheck::Unknown)return false;
        if(!Added(port))return true; // Missing, disabled or replaced.
        igd::Fields fields;
        const int rc=Call("DeletePortMapping",igd::Key(port),fields,end);
        Record("delete",port,0,rc);
        if(rc==714||(!rc&&Stopping())){Disown(port);return true;}
        if(rc||Stopping())return false;
        // Cancel and rollback can verify deletion and retry within the
        // same budget. Exit never performs a post-delete lookup.
        return Inspect(port,internal,Query::Cleanup,end)!=PortCheck::Unknown&&!Added(port);
    }
    bool ClearPorts(unsigned base,bool verify){
        const auto end=GetTickCount64()+CleanupMs;
        bool game{},control{};
        for(unsigned i=0;i<3&&GetTickCount64()<end;++i){
            if(!game)game=Remove(base+1,end);
            if(!control)control=Remove(base+2,end);
            if(!verify||(control&&game))return true;
            if(Stopping())break;
        }
        return false;
    }
};
}
