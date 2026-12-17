#pragma once
#include "../src/hideout_positions.hpp"
#include "../src/partner_flashlight.hpp"
#include <stdexcept>
#include <string_view>
#include <thread>

namespace standalone::hideout_positions {
struct ContentionTest {
    static void Run(){
        Journal busy;
        unsigned clocks{},cameras{};
        const auto tick=[&](Id now){
            busy.Observe(true,true,now,{0,0,0,1,0,0,0,1},[&]{++clocks;return now;},
                [&]{++cameras;return std::array{0.f,0.f,1.f};});
        };
        {
            std::lock_guard writer(busy.lock_);
            std::thread frames([&]{for(Id now=100;now<1100;++now)tick(now);});
            frames.join();
        }
        if(clocks!=1||cameras!=1||busy.count_)throw std::runtime_error("capture repeated during contention");
        tick(1100);
        if(clocks!=2||cameras!=2||busy.count_!=1||busy.rows_[0].uptime!=1100)
            throw std::runtime_error("capture after contention");
        std::puts("PASS hideout writer contention bounds UTC and camera reads to one attempt per second");
    }
};
}

namespace hideout_position_tests {
inline void Run(){
    using namespace standalone::hideout_positions;
    ContentionTest::Run();
    Journal history;
    const auto require=[](bool ok){if(!ok)throw std::runtime_error("hideout positions");};
    const auto heading=[](const std::string& json,std::string_view key,double expected){
        const auto at=json.find(key);
        return at!=std::string::npos&&std::abs(std::stod(json.substr(at+key.size()))-expected)<.0001;
    };
    unsigned reads{};
    std::array<float,8> root{3,10,-4,1,0,.70710678f,0,.70710678f};
    const auto tick=[&](Id now,bool ready,bool aquarium,bool camera=true){
        history.Observe(ready,aquarium,now,root,[&]{return 1797450000000ULL+now;},[&]{
            ++reads;
            return camera?standalone::partner_flashlight::CameraAim({0,-.70710678f,0,.70710678f}):
                          standalone::partner_flashlight::Aim{};
        });
    };
    tick(100,true,true);tick(101,true,true);tick(1099,true,true);tick(1100,true,true,false);
    tick(3000,false,false);
    history.enabled=false;tick(4000,true,false);history.enabled=true;
    require(reads==2);
    root[0]=50;tick(5000,true,false);
    const auto log=history.Json();
    require(log.find("\"total\":3")!=std::string::npos&&log.find("\"utcMs\":1797450000100")!=std::string::npos&&
            log.find("\"hub\":\"Aquarium\",\"xyz\":[3,10,-4]")!=std::string::npos&&
            log.find("\"hub\":\"Theater\",\"xyz\":[50,10,-4]")!=std::string::npos&&
            heading(log,"\"yawDeg\":",90)&&log.find("\"cameraHeadingDeg\":null")!=std::string::npos);
    for(Id i=1;i<=600;++i)history.Observe(true,false,5000+1000*i,root,[&]{return 1797450005000ULL+1000*i;},
        []{return standalone::partner_flashlight::CameraAim({0,-.70710678f,0,.70710678f});});
    const auto full=history.Json();
    require(full.find("\"total\":603,\"samples\":[{\"uptimeMs\":6000,")!=std::string::npos&&
            heading(full,"\"cameraHeadingDeg\":",-90)&&full.find("Aquarium")==std::string::npos);
    std::puts("PASS one-second physical hideout roots and independent camera heading with UTC, travel, disabled and bounded history");
}
}
