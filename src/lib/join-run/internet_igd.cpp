#include "internet_igd.hpp"
#include "main_adapter.hpp"
#include "session_code.hpp"
#include "direct_service.hpp"
#include "direct_dns.hpp"
#include <chrono>
#include <condition_variable>
#include <mutex>

namespace native_join::internet {
static void ServeHost(std::stop_token stop,std::uint16_t base,bool enabled,auto pause,const std::atomic<std::uint64_t>* cleanupDeadline){
    while(!stop.stop_requested()){
        const auto ticket=setup::requested.load();
        if(!ticket){pause();continue;}
        if(enabled)hosted=true;
        Route previous{};
        const auto route=SystemRoute(&previous);
        join_observation::Context(ticket);
        join_observation::Note(join_observation::Gateway,"route",route.address,base,route.index);
        join_observation::Note(join_observation::Gateway,"copy_adapter",previous.address,base,
            unsigned(previous.address==route.address&&previous.gateway==route.gateway));
        join_observation::Note(join_observation::Gateway,"copy_gateway",previous.gateway);
        // The LAN listener is ready before discovery, mapping and SOAP readback.
        // Publish the adapter now. Waiting is distinct from a completed lookup
        // with no forward, and only a checked route loss publishes address zero.
        if(stop.stop_requested()||setup::requested!=ticket)continue;
        setup::gateway.store(std::make_shared<const setup::GatewayResult>(
            setup::GatewayResult{ticket,route.address,{}}));
        Gateway router(stop,route,cleanupDeadline);
        Mapping mapping(router,base,enabled&&route.address!=0,true);
        setup::Tick recheck{},readback{};
        while(!stop.stop_requested()&&setup::requested==ticket){
            const bool changed=mapping.Tick(GetTickCount64(),true);
            if(changed||GetTickCount64()>=recheck){
                recheck=GetTickCount64()+1000;
                const auto currentRoute=SystemRoute(&previous);
                if(currentRoute!=route){
                    join_observation::Note(join_observation::Gateway,"route_changed",currentRoute.address,base,currentRoute.index);
                    auto current=ticket;
                    if(setup::requested.compare_exchange_strong(current,0))
                        setup::gateway.store(std::make_shared<const setup::GatewayResult>(setup::GatewayResult{ticket,0,{}}));
                    break;
                }
            }
            const bool check=mapping.Get().state==State::Ready&&(changed||GetTickCount64()>=readback);
            if((changed||check)&&setup::requested==ticket&&!stop.stop_requested()){
                auto result=mapping.Get();
                if(check){
                    result.gameplay=router.Readback(result.port+1,base+1);
                    if(setup::requested!=ticket||stop.stop_requested())break;
                    result.control=router.Readback(result.port+2,base+2);
                    readback=GetTickCount64()+15000;
                    // SOAP can outlast an adapter change or a cancelled dialog.
                    if(setup::requested!=ticket||stop.stop_requested())break;
                    if(SystemRoute(&previous)!=route){
                        join_observation::Note(join_observation::Gateway,"route_changed");
                        auto current=ticket;
                        if(setup::requested.compare_exchange_strong(current,0))
                            setup::gateway.store(std::make_shared<const setup::GatewayResult>(setup::GatewayResult{ticket,0,{}}));
                        break;
                    }
                }
                join_observation::Note(join_observation::Gateway,Name(result.state),result.routerWan,result.port,result.refusedPort);
                setup::gateway.store(std::make_shared<const setup::GatewayResult>(
                    setup::GatewayResult{ticket,route.address,std::move(result)}));
            }
            pause();
        }
    }
}
void Serve(std::stop_token stop,std::uint16_t base,bool enabled,const std::atomic<bool>& hostBoard,
           const std::atomic<bool>& canHost,const std::atomic<std::uint64_t>* cleanupDeadline) {
    try {
        networkActivity.Begin();
        if(!leaseFile.empty()&&GetFileAttributesW(leaseFile.c_str())!=INVALID_FILE_ATTRIBUTES)
            Gateway(stop,MainRoute(),cleanupDeadline).Discover(0);
        std::mutex mutex;
        std::condition_variable_any wake;
        std::unique_lock lock(mutex);
        auto pause=[&]{wake.wait_for(lock,stop,std::chrono::milliseconds(100),[]{return false;});};
        if(setup::enabled){ServeHost(stop,base,enabled,pause,cleanupDeadline);return;}
        Gateway router(stop);
        router.Lan(); // INVITE is available before the board opens or mapping finishes.
        Mapping mapping(router,base,enabled);
        while (!stop.stop_requested()) {
            if (mapping.Tick(GetTickCount64(),hostBoard.load()||!enabled,canHost.load()))
                published.store(std::make_shared<const Snapshot>(mapping.Get()));
            // Keep the display lookup independent of mapping lifetime and ownership.
            RefreshAddress([]{return LocalRoute().address;});
            pause();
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
        started.store({seen,GetTickCount64()});
        for(std::size_t i=0;i<std::size(servers)&&!stop.stop_requested()&&generation==seen;++i)
            resolved->endpoints[i]=ResolveStunServer(servers[i].name,servers[i].port,stop);
        result.store(std::move(resolved));
    }
}
}
