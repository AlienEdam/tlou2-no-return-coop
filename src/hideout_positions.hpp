#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <vector>

namespace standalone::hideout_positions {
using Id=std::uint64_t;
using Rotation=std::array<float,4>;
struct Sample {
    Id uptime{},utcMs{};
    bool aquarium{};
    std::array<float,3> position{};
    Rotation rotation{};
    float cameraX{},cameraZ{};
};
// Heading is in degrees from world +Z toward +X. A vertical camera has no heading.
inline void Heading(std::ostream& out,float x,float z){
    if(std::isfinite(x)&&std::isfinite(z)&&x*x+z*z>1.e-8f)out<<std::atan2(x,z)*57.29577951308232;
    else out<<"null";
}
class Journal {
    friend struct ContentionTest;
    static constexpr unsigned capacity=600;
    std::array<Sample,capacity> rows_{};
    Id count_{},next_{}; // next_ belongs to the serialized physical frame only
    std::mutex lock_;
public:
    std::atomic<bool> enabled{true};
    template<class Clock,class Camera>
    void Observe(bool hub,bool aquarium,Id now,const std::array<float,8>& root,Clock utc,Camera camera){
        if(!enabled||!hub||now<next_)return;
        // Back off even if the writer owns the ring when the sample is ready.
        next_=now+1000;
        // The caller supplies a fresh, validated physical body, never a retransmit.
        Sample row{now,utc(),aquarium,{root[0],root[1],root[2]},{root[4],root[5],root[6],root[7]}};
        const auto aim=camera();
        row.cameraX=aim[0];row.cameraZ=aim[2];
        std::unique_lock guard(lock_,std::try_to_lock);
        if(!guard)return;
        rows_[count_++%capacity]=row;
    }
    std::string Json(){
        std::vector<Sample> copy;
        copy.reserve(capacity);
        Id total{};
        {
            std::lock_guard guard(lock_);
            total=count_;
            for(Id i=total>capacity?total-capacity:0;i<total;++i)copy.push_back(rows_[i%capacity]);
        }
        std::ostringstream out;
        out<<std::setprecision(9)<<"{\"enabled\":"<<enabled.load()<<",\"capacity\":"<<capacity
           <<",\"total\":"<<total<<",\"samples\":[";
        bool comma=false;
        for(const auto& row:copy){
            if(comma)out<<',';
            comma=true;
            const auto& p=row.position;
            const auto& q=row.rotation;
            out<<"{\"uptimeMs\":"<<row.uptime<<",\"utcMs\":"<<row.utcMs
               <<",\"hub\":\""<<(row.aquarium?"Aquarium":"Theater")<<"\",\"xyz\":["<<p[0]<<','<<p[1]<<','<<p[2]
               <<"],\"rotationXYZW\":["<<q[0]<<','<<q[1]<<','<<q[2]<<','<<q[3]<<"],\"yawDeg\":";
            Heading(out,2*(q[0]*q[2]+q[3]*q[1]),q[3]*q[3]+q[2]*q[2]-q[0]*q[0]-q[1]*q[1]);
            out<<",\"cameraHeadingDeg\":";Heading(out,row.cameraX,row.cameraZ);
            out<<'}';
        }
        out<<"]}";return out.str();
    }
};
inline Journal journal;
}
