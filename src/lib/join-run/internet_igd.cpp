#include "internet_igd.hpp"
#include <chrono>
#include <condition_variable>
#include <mutex>

namespace native_join::internet {
void Serve(std::stop_token stop,std::uint16_t base,bool enabled,const std::atomic<bool>& hostBoard,
           const std::atomic<bool>& canHost) {
    try {
        Gateway router(stop);
        Mapping mapping(router,base,enabled);
        std::mutex mutex;
        std::condition_variable_any wake;
        std::unique_lock lock(mutex);
        while (!stop.stop_requested()) {
            if (mapping.Tick(GetTickCount64(),hostBoard.load()||!enabled,canHost.load()))
                published.store(std::make_shared<const Snapshot>(mapping.Get()));
            if (!enabled) return;
            wake.wait_for(lock,stop,std::chrono::milliseconds(100),[]{return false;});
        }
    } catch (const std::exception&) {
        auto failed=std::make_shared<Snapshot>();
        failed->state=State::Unavailable;
        published.store(std::move(failed));
    }
}
}
