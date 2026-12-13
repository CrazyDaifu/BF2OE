#pragma once

namespace SwimArmDepthPolicy {
constexpr float BeginDepth = .03f;
constexpr float FullDepth = .16f;

inline float weight(unsigned diving,float eyeDepth) {
    if(diving!=1||!(eyeDepth>BeginDepth&&eyeDepth<=1000.f))return 0.f;
    if(eyeDepth>=FullDepth)return 1.f;
    const float t=(eyeDepth-BeginDepth)/(FullDepth-BeginDepth);
    return t*t*(3.f-2.f*t);
}
}
