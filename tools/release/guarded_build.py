"""Build and verify the commit with private, explicitly supplied offline fixtures."""
import ctypes
from ctypes import wintypes as wt
from datetime import datetime, timezone
from hashlib import sha256
import json
import os
from pathlib import Path
import subprocess
import sys


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def git(*args):
    return subprocess.check_output(["git", *args])


def source_fingerprint():
    paths = git("ls-files", "-co", "--exclude-standard", "-z").split(b"\0")
    files = {os.fsdecode(p) for p in paths if p}
    files.update(p.as_posix() for p in Path("src/third_party/minhook").rglob("*") if p.is_file())
    summed = sha256()
    for name in sorted(files):
        summed.update(name.encode() + b"\0" + bytes.fromhex(digest(Path(name))))
    return summed.hexdigest()


def idle_job():
    # Assign this coordinator before its first subprocess. All compilers and
    # fixtures inherit the job priority even when a child requests Normal.
    class Limits(ctypes.Structure):
        _fields_ = [("times", ctypes.c_longlong * 2), ("flags", wt.DWORD),
                    ("minimum", ctypes.c_size_t), ("maximum", ctypes.c_size_t),
                    ("active", wt.DWORD), ("affinity", ctypes.c_size_t),
                    ("priority", wt.DWORD), ("scheduling", wt.DWORD)]
    lib = ctypes.WinDLL("kernel32", use_last_error=True)
    lib.CreateJobObjectW.restype = wt.HANDLE
    lib.SetInformationJobObject.argtypes = [wt.HANDLE, ctypes.c_int, ctypes.c_void_p, wt.DWORD]
    lib.AssignProcessToJobObject.argtypes = [wt.HANDLE, wt.HANDLE]
    job = lib.CreateJobObjectW(None, None)
    limit = Limits()
    limit.flags, limit.priority = 0x20, 0x40
    if not job or not lib.SetInformationJobObject(job, 2, ctypes.byref(limit), ctypes.sizeof(limit)):
        raise ctypes.WinError(ctypes.get_last_error())
    if not lib.AssignProcessToJobObject(job, wt.HANDLE(-1)):
        raise ctypes.WinError(ctypes.get_last_error())
    return job


def main():
    job = idle_job()
    config = json.loads(Path(sys.argv[1]).read_bytes())
    evidence = Path(config["evidence"])
    retail = Path(config["retail"])
    if digest(retail) != "5bab2dccf313b1b89f41957aab679a618be8a135e65cff9bfd40ce0069ec8d31":
        raise ValueError("Offline retail image fingerprint mismatch")
    for name, expected in config["fixtureHashes"].items():
        if digest(Path(name)) != expected:
            raise ValueError(f"Fixture fingerprint mismatch: {Path(name).name}")
    if git("status", "--porcelain").strip():
        raise ValueError("Commit the build inputs on the feature branch first")
    before = source_fingerprint()
    branch = git("branch", "--show-current").decode().strip()
    version = Path("VERSION").read_text(encoding="ascii").rstrip("\n")
    expected_branch = config.get("featureBranch", version)
    if branch != expected_branch:
        raise ValueError("Checked-out branch differs from the requested build")
    if expected_branch != version:
        subprocess.run(["git", "merge-base", "--is-ancestor", "refs/tags/" + version, "HEAD"], check=True)
    started = datetime.now(timezone.utc).isoformat()
    executable = sys.argv[2]
    running = subprocess.check_output([executable, "-NoProfile", "-Command",
        "@(Get-Process -Name tlou-ii -ErrorAction SilentlyContinue).Count"],
        text=True).strip()
    env = os.environ.copy()
    env.update(config["environment"])
    env["NR_ENEMY_MOTION_FIXTURE"] = str(evidence / "enemy-motion-fixture")
    env["NR_R202_FINGERPRINT"] = before
    env["NR_PARTNER_VELOCITY_FIXTURE"] = str(evidence / "partner-velocity-fixture.bin")
    env["NR_FIT_EVIDENCE_FIXTURE"] = str(evidence / "worker-fit-fixture.bin")
    log = evidence / "verified-build.log"
    argv = [executable, "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "Build.ps1",
            "-Python", sys.executable, "-RetailExecutable", str(retail),
            "-HardwareRootReplay", config["hardwareReplay"]]
    if config.get("faceArchiveRoot"):
        argv.extend(["-FaceArchiveRoot", config["faceArchiveRoot"]])
    with log.open("wb") as stream:
        result = subprocess.run(argv, env=env, stdout=stream, stderr=subprocess.STDOUT)
        if result.returncode == 0:
            result = subprocess.run([sys.executable, "-E", "-B", "tools/test_replication_scorecard.py"],
                                    env=env, stdout=stream, stderr=subprocess.STDOUT)
            if result.returncode == 0:
                stream.write(b"PASS offline replication scorecard tests\n")
                stream.flush()
                result = subprocess.run([sys.executable, "-E", "-B", "tools/test_partner_velocity_evidence.py",
                                         env["NR_PARTNER_VELOCITY_FIXTURE"], str(retail)],
                                        env=env, stdout=stream, stderr=subprocess.STDOUT)
                if result.returncode == 0:
                    result = subprocess.run([sys.executable, "-E", "-B", "tools/test_worker_fit_evidence.py",
                                             env["NR_PARTNER_VELOCITY_FIXTURE"],env["NR_FIT_EVIDENCE_FIXTURE"]],
                                            env=env, stdout=stream, stderr=subprocess.STDOUT)
    lines = log.read_text(encoding="utf-8-sig", errors="replace").splitlines()
    if result.returncode:
        raise RuntimeError("\n".join(lines[-16:]))
    required = Path(__file__).with_name("required-markers.txt").read_text(encoding="utf-8").splitlines()
    required = [s.replace("@VERSION@", version) for s in required]
    missing = [s for s in required if not any(line.startswith(s) for line in lines)]
    if missing or not any(s.startswith("PASS " + version + " ") for s in required):
        raise ValueError(f"Missing required revision checks: {missing}")
    if before != source_fingerprint():
        raise ValueError("Source changed during compilation")
    receipt = dict(passed=True, revision=version, branch=branch, commit=git("rev-parse", "HEAD").decode().strip(),
                   sourceTree=before, retailSha256=digest(retail), pluginSha256=digest(Path("build/NoReturnStandalone.asi")),
                   helperSha256=digest(Path("build/NoReturnFreezeCapture-r206.exe")), requiredPassMarkers=len(required),
                   passLines=sum(x.startswith("PASS ") for x in lines), startedUtc=started,
                   completedUtc=datetime.now(timezone.utc).isoformat(), activeGames=int(running),
                   logSha256=digest(log), jobPriority="Idle", gameplayMeasured=False,
                   faceStreamBanks=next(s.rsplit(" ", 1)[-1] for s in lines if s.startswith("Offline face stream banks ")))
    (evidence / "build-receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
    print(f"{version} built at Idle priority, {len(required)} required markers, {receipt['passLines']} PASS lines")


if __name__ == "__main__":
    main()
