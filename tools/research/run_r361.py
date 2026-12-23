"""Reproduce the serial research receipts from closed archives. No game or build entry points."""
import argparse
import hashlib
import json
import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import recording_names


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--build-root",type=Path,default=Path("D:/TLOU2-build"))
    ap.add_argument("--r356-host-session",type=Path,help="optional readable original closed host-mode session")
    ap.add_argument("--out",type=Path,default=Path("private-evidence/finisher-rescue"))
    a=ap.parse_args()
    if os.name=="nt":
        import ctypes
        from ctypes import wintypes
        kernel=ctypes.WinDLL("kernel32",use_last_error=True)
        kernel.GetCurrentProcess.restype=wintypes.HANDLE
        kernel.SetPriorityClass.argtypes=(wintypes.HANDLE,wintypes.DWORD)
        if not kernel.SetPriorityClass(kernel.GetCurrentProcess(),0x40):
            raise ctypes.WinError(ctypes.get_last_error())
    scripts=Path(__file__).resolve().parent
    tmp=a.build_root/"temp";work=a.build_root/"worktrees"
    local=tmp/"r356/infected-local";latest=tmp/"r357/play2";retail=tmp/"r339/retail/tlou-ii.exe"
    a.out.mkdir(parents=True,exist_ok=True)
    def run(tool,*args):
        command=[sys.executable,"-B",str(scripts/tool),*map(str,args)]
        subprocess.run(command,check=True,creationflags=getattr(subprocess,"IDLE_PRIORITY_CLASS",0))
    directories=[d for rev in ("r340","r342","r348") for d in sorted((work/rev/"private-evidence/sessions").iterdir()) if d.is_dir()]
    if a.r356_host_session:
        for side in ("LAN","PC1"):
            with (recording_names.recorded(a.r356_host_session/side/"NoReturnCoop.status.json")).open("rb") as f:
                f.read(1)
        directories.append(a.r356_host_session)
    directories.extend([tmp/"r356/humans1",local,latest])
    run("finisher_archive.py",a.out/"cohort.json",*directories)
    for root,seat,ep,actor,generation,start,end in (
        (latest,"LAN",119,8419393087952807791,167833,82524,82595),
        (latest,"PC1",119,8419393087952807791,27861,10714,10776),
        (local,"LAN",149,8419394187464436002,35845,11391,11410)):
        run("finisher_witness.py",root,seat,ep,actor,generation,start,end,a.out/f"{ep}-{seat}.json")
    run("finisher_native.py",retail,a.out)
    run("finisher_rule_replay.py",a.out/"cohort.json",a.out/"rule-replay.json",
        "--frozen-host",tmp/"r356/play1-score/scorecard.json")
    run("rescue_worker_entry.py",retail,tmp/"r340/fixtures/buddy-melee-struggle-saves.bin",
        tmp/"r352/melee-script-funcs-impl.bin",latest,a.out/"rescue.json")
    names=("cohort","119-LAN","119-PC1","149-LAN","native-finisher","rule-replay","rescue")
    checks={}
    for name in names:
        with (a.out/(name+".json")).open("rb") as f:
            h=hashlib.sha256()
            for block in iter(lambda:f.read(131072),b""):
                h.update(block)
            checks[name]=h.hexdigest()
    (a.out/"checksums.json").write_text(json.dumps(checks,indent=2)+"\n",encoding="utf8")


if __name__=="__main__":
    main()
