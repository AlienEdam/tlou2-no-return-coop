#pragma once
#include "hit_types.hpp"

namespace standalone::r17_contact {
using Id=std::uint64_t;
using Key=nr_runner::Key;
using Vec=nr_runner::Vec;
inline constexpr std::array HandProps{nr_runner::Sid("l_hand_prop_attachment"),nr_runner::Sid("r_hand_prop_attachment")};
inline constexpr std::array Wrists{nr_runner::Sid("l_wrist"),nr_runner::Sid("r_wrist")};

template<class Joint> bool ReadJoints(nr_runner::Frame& frame,Id source,Id victim,Id move,Id impactJoint,Joint read){
    if(!source||!victim||source==victim||!hits::OpeningMove(move)||
       !read(victim,nr_runner::Sid("pelvis"),frame.pelvis)||!read(victim,nr_runner::Sid("neck"),frame.neck)||
       !nr_runner::Torso(frame))return false;
    const bool blade=nr_runner::BladeOpener(move);
    const int known=(impactJoint==HandProps[0]||impactJoint==Wrists[0])?0:
                    (impactJoint==HandProps[1]||impactJoint==Wrists[1])?1:-1;
    for(unsigned i=0;i<2;++i){
        frame.have[i]=false;
        if(known>=0?i!=static_cast<unsigned>(known):blade&&i==0)continue;
        const auto hand=[&](Id joint){
            if(!read(source,joint,frame.hand[i]))return false;
            const float d=nr_runner::Norm2(nr_runner::Sub(frame.hand[i],frame.self));
            return d>.05f&&d<5.f;
        };
        const Id first=known>=0?impactJoint:HandProps[i];
        frame.have[i]=hand(first)||(first!=Wrists[i]&&hand(Wrists[i]));
    }
    return frame.have[0]||frame.have[1];
}
inline bool Recent(Id time,Id now,Id life){return time&&now>=time&&now-time<=life;}
inline bool MeasuredOpening(const nr_runner::Stroke& stroke,Key target,Key visible,Id offeredAt,Id now){
    return target&&target==visible&&target==stroke.target&&hits::OpeningMove(stroke.move)&&stroke.source&&stroke.sourceGeneration&&
        Recent(stroke.start,now,510)&&Recent(stroke.touchAt,now,150)&&Recent(offeredAt,now,180);
}
}
