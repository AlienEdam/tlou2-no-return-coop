#pragma once
namespace r192_tests {
inline void Run(){
    standalone::signed_stage::Trace trace{};
    standalone::signed_stage::Trace::Sample sample{};
    sample.horizontal=1.5f;sample.playerGeneration=8;
    trace.Sampled(sample);
    sample.horizontal=2.5f;sample.playerGeneration=9;
    trace.Sampled(sample);
    Check(trace.first.horizontal==1.5f&&trace.final.horizontal==2.5f&&trace.first.playerGeneration==8&&trace.final.playerGeneration==9,"retain first and final independent samples");
    std::puts("PASS r192 signed stage refusal and wait journals");
}
}
