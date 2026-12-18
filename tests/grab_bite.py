# SPDX-License-Identifier: GPL-3.0-only
"""Run with the same Idle MSVC shell and arguments as grab_timing.py."""
from pathlib import Path
import runpy
import subprocess
import sys

TESTS = Path(__file__).resolve().parent
timing = runpy.run_path(str(TESTS / "grab_timing.py"))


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
        if(!Observer && !Role(clip) && fault=="allocate"){++refusals;return false;}
        if(!verify())return false;
        if(!Observer && !Role(clip) && fault=="submitted"){++refusals;return false;}""")
    (out / "grab_timing_seat.inl").write_text(seat)
    main = (TESTS / "grab_timing.cpp").read_text()
    main = main[:main.index("int main(")].replace("namespace owner {", """
std::string_view fault;
unsigned refusals{};
namespace owner {""")
    main += r"""
int main(int argc,char** argv){
    Check(argc==4,"seat fault outcome");
    const bool host=std::string_view(argv[1])=="host";
    owner::room.link.host=host;helper::room.link.host=!host;
    const std::string_view mode=argv[3];
    helper::Frame();Run(850);
    gr::enabled=mode!="off";gr::peerScope=1;
    fixtureStruggle=5996787383996192422ULL;
    {
        injuries::Damage hit({"physical hit",871,host?31u:45u,host?45u:31u,7,3});
        Knock();
    }
    const auto start=clockMs;
    const auto episode=patient.Inspect(clockMs).localEpisode;
    fault=argv[2];fixtureStruggle=0;Step(15);
    Check(refusals==unsigned(gr::enabled)&&!owner::plays&&!helper::plays,"first role fault");
    Check(patient.Inspect(clockMs).patientOffer,"help unavailable before submission");
    if(mode=="timeout")Run(gr::AcquireMs-15);
    if(mode=="help"){helper::interact=true;Run(200);Check(patient.Inspect(clockMs).beingHelped,"help denied");}
    if(mode=="replaced")owner::foreignOpponent=true;
    fault={};Step(16);owner::foreignOpponent=false;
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
    (out / "grab_timing.cpp").write_text(main)
    compile_vm = timing["build"]
    compile_vm.__globals__["TESTS"] = out
    return compile_vm(cl, out, "r559d", src)


def main(cl, folder):
    exe = build(cl, Path(folder).resolve(), TESTS.parent / "src")
    for seat in ("host", "guest"):
        for fault in ("scan", "allocate"):
            for outcome in ("play", "timeout", "replaced", "help", "off"):
                subprocess.run([exe, seat, fault, outcome], check=True)
        subprocess.run([exe, seat, "submitted", "decline"], check=True)


if __name__ == "__main__":
    main(*sys.argv[1:])
