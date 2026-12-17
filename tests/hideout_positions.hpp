#pragma once
#include "../src/hideout_positions.hpp"
#include "../src/partner_flashlight.hpp"
#include <stdexcept>
#include <string_view>

namespace hideout_position_tests {
inline void Run(){
    using namespace standalone::hideout_positions;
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
