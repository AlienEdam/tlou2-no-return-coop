#pragma once
#include <cstdint>

namespace standalone::status_writer {
// Use the normal session pass interval. A slow single status field can exceed it.
class FrameService {
    std::uint64_t last;
public:
    explicit FrameService(std::uint64_t startUs):last(startUs){}
    bool Due(std::uint64_t nowUs) const {return nowUs-last>=15000;}
    void Served(std::uint64_t nowUs){last=nowUs;}
};
}
