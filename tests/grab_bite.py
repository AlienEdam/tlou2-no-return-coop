# SPDX-License-Identifier: GPL-3.0-only
"""Run with the same Idle MSVC shell and arguments as grab_timing.py."""
from pathlib import Path
import runpy
import subprocess
import sys

TESTS = Path(__file__).resolve().parent
timing = runpy.run_path(str(TESTS / "grab_timing.py"))


def ordinary_source(out, src, seat):
    def section(name, start, end=None):
        text = (src / name).read_text(encoding="utf-8-sig")
        i = text.index(start)
        return text[i:text.index(end, i) if end else None]

    native = "bystander_native.hpp"
    (out / "source.inl").write_text(
        section(native, "struct Source {", "// The health receipt") +
        section(native, "inline void ClearSource()", "inline evidence::Bodies Traced"))
    (out / "ordinary_release.inl").write_text(
        section("paired_down_publish.inl", "inline void PublishEnd(") +
        section(native, "inline void EndSource(", "// All four roles"))
    (out / "switch.inl").write_text(section(
        native, "    if(source.last.sequence&&(source.last.move.target!=target", "    // Read loss"))
    (out / "pose.inl").write_text(section(
        native, "    Pose displayed{};\n    const bool freshDisplay=Displayed(enemy,infected,displayed);",
        "    unsigned measuredRoles{};"))
    (out / "publish.inl").write_text(section(
        native, "    source.lastPlaced=lastPlaced;", "    if(melee_trace::memory.load())"))
    (out / "wire.inl").write_text(section("bystander_wire.hpp", "namespace standalone::bystander {"))
    for name in ("grab_bite_source.inl", "grab_bite_observer.inl"):
        (out / name).write_bytes((TESTS / name).read_bytes())
    target = "coop_revive_target.hpp"
    (out / "patients.inl").write_text(
        section(target, "struct Patient{", "inline SRWLOCK frameLock") +
        "inline Frame frame{}; void Store(Frame f){frame=f;} void Clear(){frame={};}\n" +
        section(target, "inline void Publish(", "inline Frame CurrentFrame("))
    seat = seat.replace('#include "target.inl"', '#include "target.inl"\ninline std::atomic<bool> downedNoTarget{true};')
    seat = seat.replace("namespace coop_revive_target {void Publish(hp::Pair,rv::View,U){} void Clear(){}}",
                        'namespace coop_revive_target {using Ptr=hp::Ptr;\n#include "patients.inl"\n}')
    a = seat.index("struct Pair {Actor defender")
    b = seat.index("struct Reference", a)
    seat = seat[:a] + '#include "grab_bite_source.inl"\n' + seat[b:]
    stub = "void EndSource(bystander::clips::Script&,U,U){}"
    assert seat.count(stub) == 1
    return seat.replace(stub, "")


def build(cl, out, src):
    # Inject faults only at simulated engine calls. Keep the original two
    # channels, signed transport, driver, HP protection and restore path.
    out.mkdir(parents=True, exist_ok=True)
    seat = (TESTS / "grab_timing_seat.inl").read_text()
    before = "if(complete)*complete=true;"
    assert seat.count(before) == 1
    seat = seat.replace(before, """
    if(!Observer && !Role(clip) && fault=="scan"){
        ++refusals;if(complete)*complete=false;return {};
    }
    """ + before)
    before = "if(!verify())return false;"
    assert seat.count(before) == 1
    seat = seat.replace(before, """
        if(!Observer && !Role(clip) && holdFault=="late-switch")switched=true;
        if(!Observer && !Role(clip) && fault=="allocate"){++refusals;return false;}
        if(!Observer && !Role(clip) && fault=="final"){
            ::standalone::actors::departing=true;
            const bool allowed=verify();
            ::standalone::actors::departing=false;
            if(allowed)std::abort();
            ++refusals;return false;
        }
        if(!verify())return false;
        if(!Observer && !Role(clip) && fault=="submitted"){++refusals;return false;}""")
    (out / "grab_timing_seat.inl").write_text(ordinary_source(out, src, seat))
    main = (TESTS / "grab_timing.cpp").read_text()
    main = main.replace("namespace nr_runner {constexpr U Sid(std::string_view){return 1234;}}", "")
    main = main[:main.index("int main(")].replace("struct Handle {", """
#include "pair_reference.hpp"
#include "terminal_tracks.hpp"
#include "engaged_interrupt.hpp"
#include "lib/enemy/pose_wire.hpp"
#include <deque>
#include <bit>
// No native hook or trace sink in the simulated VMs.
namespace standalone::melee_trace {
using H=unsigned short;
std::atomic<bool> memory{};
constexpr int Ticket=0;
U Pack(unsigned,unsigned){return 0;}
void Edge(int,H,U,U,std::array<U,5>,U){}
}
namespace standalone::r28_grab {
enum class Phase {Connected,Escape};
Phase Classify(U){return Phase::Connected;}
bool Holds(Phase){return true;}
}
namespace standalone::bystander {bool ReadAttackMode(U,U,bool){return false;}}
#include "knee_reaction.hpp"
#include "wire.inl"
std::string_view fault;
unsigned refusals{};
struct Handle {""")
    main += r"""
#include "grab_bite_observer.inl"
int main(int argc,char** argv){
    Check(argc==4,"seat fault outcome");
    const bool host=std::string_view(argv[1])=="host";
    owner::room.link.host=host;helper::room.link.host=!host;
    const std::string_view mode=argv[3];
    const bool ordinaryCase=mode.starts_with("ordinary");
    const bool local=mode.starts_with("local-");
    if(local){
        standalone::bite_down::enabled=true;
        standalone::deadly_bite::enabled=true;standalone::deadly_bite::local=&patient.Bite();
    }
    if(ordinaryCase){
        standalone::playback_options::Configure(L"reference",L"",L"");
        standalone::paired_down::enabled=false;
        owner::hp::downedNoTarget=false;helper::hp::downedNoTarget=false;
    }
    helper::Frame();Run(850);
    gr::enabled=mode!="off";gr::peerScope=1;
    fixtureStruggle=mode=="local-direct"?0:5996787383996192422ULL;
    if(local){owner::health=3;gr::peerScope=0;gr::enabled=false;}
    {
        injuries::Damage hit({"physical hit",871,host?31u:45u,host?45u:31u,7,3,0,local?11.2f:0.f});
        Knock();
    }
    const auto start=clockMs;
    const auto episode=patient.Inspect(clockMs).localEpisode;
    fault=argv[2];fixtureStruggle=0;
    if(ordinaryCase){
        ordinary::RunCase(mode);
        return 0;
    }
    if(local){
        fault={};
        if(mode=="local-declined")owner::released=true;
        if(mode=="local-stun")owner::holdFault="local-stun";
        if(mode=="local-read")owner::holdFault="first-scan";
        owner::grab_replay::live=1;Step(15);
        const bool defer=mode=="local-stock"||mode=="local-direct"||mode=="local-help";
        Check(owner::coop_revive_play::deferred==defer,"unexpected deferral");
        Check(owner::health==1&&patient.Inspect(clockMs).patientOffer&&peer.Inspect(clockMs).remoteDown&&
              !owner::plays&&!helper::plays,"local HP, offer, wire or paired play changed");
        if(mode=="local-help"){
            helper::interact=true;Run(250);
            Check(patient.Inspect(clockMs).beingHelped&&!owner::coop_revive_play::deferred,"help did not win");
        }else{
            Run(1800);
            Check(owner::coop_revive_play::deferred==defer,"lost local layer or restarted");
            owner::grab_replay::live=0;Step(16);
            Check(!owner::coop_revive_play::deferred&&Write(0)&&owner::health==1&&
                  patient.Inspect(clockMs).bleedRemainingMs==rv::InitialBleedMs-1831,"failed fall handback or deadline");
        }
        Rescue(1);
        Check(!owner::plays&&!helper::plays&&!owner::fades&&!helper::fades&&!stockDeadNow&&!votes&&
              owner::health==40&&!peer.Inspect(clockMs).remoteDown,"unexpected playback, kill or stale rescue");
        std::cout<<"PASS r755 local VM "<<argv[1]<<" "<<mode<<" 3 to 1 to 40, no paired play or vote\n";
        return 0;
    }
    Step(15);
    Check(refusals==unsigned(gr::enabled)&&!owner::plays&&!helper::plays,"first role fault");
    Check(patient.Inspect(clockMs).patientOffer,"help unavailable before submission");
    if(mode=="timeout")Run(gr::AcquireMs-15);
    if(mode=="help"){helper::interact=true;Run(200);Check(patient.Inspect(clockMs).beingHelped,"help denied");}
    if(mode=="replaced")owner::foreignOpponent=true;
    if(mode.starts_with("hold-"))owner::holdFault=mode.substr(5);
    owner::released=mode=="empty";
    const auto prepared=owner::grab_replay::lookups;
    fault={};Step(16);owner::foreignOpponent=false;
    if(mode.starts_with("hold-")){
        Check(!owner::grab_replay::driver.play.request.cue.episode,"lost proof retained retry");
        if(owner::holdFault=="late-switch")Check(owner::switched,"allocation did not switch");
        else Check(owner::grab_replay::lookups==prepared,"prepared without proof");
        owner::switched=false;owner::holdFault={};
    }
    if(mode=="empty"){
        Check(owner::grab_replay::lookups==prepared&&!owner::grab_replay::driver.play.request.cue.episode,
              "empty controller retained retry");
        owner::released=false;
    }
    if(mode=="decline")Check(owner::grab_replay::lookups==prepared,"retried after refusal");
    if(mode=="play"){
        constexpr std::array<unsigned,2> once{1,1};
        Check(owner::starts==once&&helper::starts==once,"missing bite at +31 ms");
        Check(owner::firstPhase>0&&owner::firstPhase==helper::firstPhase,"phase restarted");
        Check(Write(0)&&owner::health==1,"lethal write escaped protection");
        Run(3000-31);
        Check(owner::starts==once&&helper::starts==once&&owner::fades==3&&helper::fades==3,"bite repeated or retained");
    }else{
        Run(100);
        Check(!owner::plays&&!helper::plays,"unexpected bite");
    }
    const auto v=patient.Inspect(clockMs);
    Check(v.localDown&&v.localEpisode==episode&&!v.terminal&&peer.Inspect(clockMs).remoteDown,"patient changed");
    if(mode!="help")Check(v.patientOffer&&v.bleedRemainingMs==rv::InitialBleedMs-(clockMs-start)+(mode=="play"?3000:0),"help or deadline");
    Rescue(1);
    Check(!peer.Inspect(clockMs).remoteDown&&!stockDeadNow&&!owner::hp::terminalCalls&&!votes,"death or missed restore");
    std::cout<<"PASS protected bite "<<argv[1]<<" "<<argv[2]<<" "<<mode<<" "<<refusals<<" refusals, one revive, zero kills\n";
}
"""
    # Supply the platform aliases and a simulated clock before including any
    # native fragments, even in a plain MSVC shell without a forced header.
    prefix = """#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <combat_observation.hpp>
namespace obs=standalone::obs;
namespace history_log=standalone::history_log;
#define GetTickCount64 FixtureClockMs
"""
    (out / "grab_timing.cpp").write_text(prefix + main)
    compile_vm = timing["build"]
    compile_vm.__globals__["TESTS"] = out
    return compile_vm(cl, out, "r559d", src)


def main(cl, folder):
    exe = build(cl, Path(folder).resolve(), TESTS.parent / "src")
    for seat in ("host", "guest"):
        for outcome in ("direct", "stock", "help", "declined", "stun", "read"):
            subprocess.run([exe, seat, "none", "local-" + outcome], check=True)
        for fault in ("scan", "allocate"):
            for outcome in ("play", "timeout", "replaced", "help", "off", "empty",
                            "ordinary-switch", "ordinary-switch-stale", "ordinary-switch-missing-pose",
                            "hold-attack-read", "hold-victim-read", "hold-victim-empty", "hold-attack-move",
                            "hold-victim-move", "hold-victim-stage", "hold-both-stage", "hold-other-patient",
                            "hold-victim-holder", "hold-attack-roles", "hold-victim-roles", "hold-late-switch"):
                subprocess.run([exe, seat, fault, outcome], check=True)
            for mode in ("ordinary-recover", "ordinary-timeout"):
                for suffix in ("", "-twice"):
                    subprocess.run([exe, seat, fault, mode + suffix], check=True)
        for fault in ("submitted", "final"):
            subprocess.run([exe, seat, fault, "decline"], check=True)


if __name__ == "__main__":
    main(*sys.argv[1:])
