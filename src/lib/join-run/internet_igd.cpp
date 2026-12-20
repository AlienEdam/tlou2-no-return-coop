#include "internet_igd.hpp"
#include "main_adapter.hpp"
#include "session_code.hpp"
#include "direct_service.hpp"
#include "direct_dns.hpp"
#include <chrono>
#include <condition_variable>
#include <mutex>

namespace native_join::internet {
static void ServeHost(std::stop_token stop,std::uint16_t base,bool enabled){
    std::mutex mutex;
    std::condition_variable_any wake;
    std::unique_lock lock(mutex);
    while(!stop.stop_requested()){
        const auto ticket=setup::requested.load();
        if(!ticket){
            wake.wait_for(lock,stop,std::chrono::milliseconds(100),[]{return false;});
            continue;
        }
        if(enabled)hosted=true;
        const auto route=MainRoute();
        Gateway router(stop,route);
        Mapping mapping(router,base,enabled&&route.address!=0,true);
        setup::Tick recheck{};
        while(!stop.stop_requested()&&setup::requested==ticket){
            const bool changed=mapping.Tick(GetTickCount64(),true);
            if(changed||GetTickCount64()>=recheck){
                recheck=GetTickCount64()+1000;
                if(MainRoute()!=route){
                    auto current=ticket;
                    if(setup::requested.compare_exchange_strong(current,0))
                        setup::gateway.store(std::make_shared<const setup::GatewayResult>(setup::GatewayResult{ticket,0,{}}));
                    break;
                }
            }
            if(changed&&setup::requested==ticket)
                setup::gateway.store(std::make_shared<const setup::GatewayResult>(
                    setup::GatewayResult{ticket,route.address,mapping.Get()}));
            wake.wait_for(lock,stop,std::chrono::milliseconds(100),[]{return false;});
        }
        // Mapping's destructor removes only this attempt's owned port pair.
    }
}
void Serve(std::stop_token stop,std::uint16_t base,bool enabled,const std::atomic<bool>& hostBoard,
           const std::atomic<bool>& canHost) {
    try {
        networkActivity.Begin();
        if(!leaseFile.empty()&&GetFileAttributesW(leaseFile.c_str())!=INVALID_FILE_ATTRIBUTES)
            Gateway(stop,MainRoute()).Discover(0);
        if(setup::enabled){ServeHost(stop,base,enabled);return;}
        Gateway router(stop);
        router.Lan(); // INVITE is available before the board opens or mapping finishes.
        Mapping mapping(router,base,enabled);
        std::mutex mutex;
        std::condition_variable_any wake;
        std::unique_lock lock(mutex);
        while (!stop.stop_requested()) {
            if (mapping.Tick(GetTickCount64(),hostBoard.load()||!enabled,canHost.load()))
                published.store(std::make_shared<const Snapshot>(mapping.Get()));
            // Keep the display lookup independent of mapping lifetime and ownership.
            RefreshAddress([]{return LocalRoute().address;});
            wake.wait_for(lock,stop,std::chrono::milliseconds(100),[]{return false;});
        }
    } catch (const std::exception&) {
        if(setup::enabled)setup::gatewayFailed=true;
        auto failed=std::make_shared<Snapshot>();
        failed->state=State::Unavailable;
        published.store(std::move(failed));
    }
}
}

namespace native_join::direct {
void Resolver::Run(std::stop_token stop) {
    struct Server {const wchar_t* name;std::uint16_t port;};
    constexpr Server servers[]={{L"stun.cloudflare.com",3478},{L"stun.l.google.com",19302},{L"stun.nextcloud.com",443}};
    std::uint64_t seen{};
    while(!stop.stop_requested()){
        {std::unique_lock lock(mutex);
         wake.wait(lock,stop,[&]{return generation.load()!=seen;});}
        if(stop.stop_requested())break;
        auto resolved=std::make_shared<Resolution>();resolved->generation=seen=generation.load();
        for(std::size_t i=0;i<std::size(servers)&&!stop.stop_requested()&&generation==seen;++i)
            resolved->endpoints[i]=ResolveStunServer(servers[i].name,servers[i].port,stop);
        result.store(std::move(resolved));
    }
}
}
