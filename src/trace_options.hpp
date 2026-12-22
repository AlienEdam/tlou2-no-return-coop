// SPDX-License-Identifier: GPL-3.0-only
#pragma once

namespace standalone::trace_options {
// Set once before callbacks start. These control only recording. The spawn
// dispatcher, damage, stun ownership and animation decisions stay active.
inline bool placement=true,wave=true,bite=true,knee=true,wound=true;
template<class Option> void Configure(Option option){
    placement=option(L"TraceSpawnPlacement")!=0;
    wave=option(L"TraceWaveGate")!=0;
    bite=option(L"TraceBite")!=0;
    knee=option(L"TraceKnee")!=0;
    wound=option(L"TraceWoundDecisions")!=0;
}
}
