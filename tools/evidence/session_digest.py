"""Collect a closed Standalone session into its revision's private evidence."""

import argparse
from collections import Counter
from contextlib import contextmanager
import ctypes
from ctypes import wintypes
from datetime import datetime, timezone
import hashlib
import json
import math
import os
from pathlib import Path
import queue
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import time

sys.path.insert(0,str(Path(__file__).resolve().parent))
import startup_archive
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import recording_names

ROOT = Path(__file__).resolve().parents[2]
PC1 = Path(r"C:\Games\The Last of Us Part II Remastered")
LAN = Path(r"\\LAN-PC\d\Games\The Last of Us Part II Remastered")
STATUS, MOVEMENT = (f"NoReturnCoop.{kind}.json" for kind in ("status", "movement"))
PC3 = Path(r"\\VPN-PC\The Last of Us - Part II Remastered")

SPEECH = "NoReturnCoop.rescue-speech.json"
SPEECH_NAMES = {n.casefold() for n in recording_names.names(SPEECH)}
ARCHIVE_NAMES = {n.casefold() for key in (startup_archive.TRACE, startup_archive.CLOCK) for n in recording_names.names(key)}


def remote_seat(folder):
    choices = [name for name in ("LAN", "PC2", "PC3") if (folder / name).is_dir()]
    if len(choices) > 1:
        raise ValueError("ambiguous peer folders in this session")
    return choices[0] if choices else "LAN"


LAUNCH_FILE = re.compile(r"NoReturn(?:Coop|Standalone)\.(status|movement|rescue-speech|writer|recovery)\.(\d+)\.(\d+)\.json", re.I)
JOURNAL_FILE = re.compile(
    r"NoReturn(?:Coop|Standalone)\.(human-continuity|infected-continuity|rescue-alignment|shield|life-mirror)"
    r"\.v[123]\.(\d+)\.(\d+)\.bin", re.I)
HISTORY_FILE = re.compile(r"NoReturn(?:Coop|Standalone)\.(camera|combat)-history\.v1\.(\d+)\.(\d+)\.jsonl", re.I)
HANG_FILE = re.compile(r"NoReturn(?:Coop|Standalone)\.hang\.\d+\.\d+\.(json|dmp)", re.I)
INFECTED_BINDING_FILE = re.compile(r"NoReturn(?:Coop|Standalone)\.infected-binding\.v1\.([0-9]+)\.([0-9]+)\.bin", re.I)
MELEE_TRACE_FILE = re.compile(r"NoReturn(?:Coop|Standalone)\.trace\.\d+\.\d+\.bin", re.I)
PLAYER_TRAVERSAL_FILE = re.compile(r"NoReturn(?:Coop|Standalone)\.player-traversal\.(\d+)\.(\d+)\.jsonl", re.I)
PARTNER_JOURNAL_FILE = re.compile(r"NoReturn(?:Coop|Standalone)\.partner-input\.(\d+)\.(\d+)\.motion\.bin", re.I)
EXIT_RECEIPT_FILE = re.compile(r"NoReturn(?:Coop|Standalone)\.freeze\.(\d+)\.(\d+)\.exit\.bin", re.I)
MOTION_WARNING_FILE = re.compile(
    r"NoReturn(?:Coop|Standalone)\.partner-input\.(\d+)\.(\d+)\.motion-([1-9]\d*)\.jsonl", re.I
)
ENEMY_MOTION_FILE = re.compile(r"NoReturn(?:Coop|Standalone)\.enemy-motion\.(\d+)\.(\d+)\.jsonl", re.I)
SPAWN_CHOICE_FILE = re.compile(r"NoReturn(?:Coop|Standalone)\.spawn-choice\.(\d+)\.(\d+)\.jsonl", re.I)
WAVE_GATE_FILE = re.compile(r"NoReturn(?:Coop|Standalone)\.wave-gate\.(\d+)\.(\d+)\.jsonl", re.I)
FREEZE_FILE = re.compile(r"NoReturn(?:Coop|Standalone)\.freeze\.\d+\.\d+\.(?:bin|\d+\.[12]\.(?:dmp|json))", re.I)
TIMEOUT = 10
BLOCK = 1024 * 1024
LINE_LIMIT = 39
INVALID_HANDLE = ctypes.c_void_p(-1).value


class GameRunning(RuntimeError):
    pass


class ProcessEntry(ctypes.Structure):
    _fields_ = [
        ("size", wintypes.DWORD), ("usage", wintypes.DWORD), ("pid", wintypes.DWORD),
        ("heap", ctypes.c_size_t), ("module", wintypes.DWORD), ("threads", wintypes.DWORD),
        ("parent", wintypes.DWORD), ("priority", wintypes.LONG), ("flags", wintypes.DWORD),
        ("exe", wintypes.WCHAR * 260),
    ]


def winapi(name, result, *arguments):
    function = getattr(ctypes.WinDLL("kernel32", use_last_error=True), name)
    function.restype = result
    function.argtypes = arguments
    return function


def close_handle(handle):
    winapi("CloseHandle", wintypes.BOOL, wintypes.HANDLE)(handle)


def require_local_exit():
    snapshot = winapi("CreateToolhelp32Snapshot", wintypes.HANDLE,
                      wintypes.DWORD, wintypes.DWORD)(2, 0)
    if snapshot == INVALID_HANDLE:
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        entry = ProcessEntry()
        entry.size = ctypes.sizeof(entry)
        args = (wintypes.HANDLE, ctypes.POINTER(ProcessEntry))
        first = winapi("Process32FirstW", wintypes.BOOL, *args)
        next_process = winapi("Process32NextW", wintypes.BOOL, *args)
        found = first(snapshot, ctypes.byref(entry))
        while found:
            if entry.threads and entry.exe.lower() == "tlou-ii.exe":
                raise GameRunning(f"PC1 tlou-ii.exe is running (PID {entry.pid})")
            found = next_process(snapshot, ctypes.byref(entry))
        error = ctypes.get_last_error()
        if error != 18:  # ERROR_NO_MORE_FILES
            raise ctypes.WinError(error)
    finally:
        close_handle(snapshot)


@contextmanager
def exclusive_exe(folder):
    open_file = winapi(
        "CreateFileW", wintypes.HANDLE, wintypes.LPCWSTR, wintypes.DWORD,
        wintypes.DWORD, ctypes.c_void_p, wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE,
    )
    handle = open_file(str(folder / "tlou-ii.exe"), 0x80000000, 0, None, 3, 0x80, None)
    if handle == INVALID_HANDLE:
        error = ctypes.get_last_error()
        if error in (32, 33):  # Sharing or lock violation
            raise GameRunning(f"LAN tlou-ii.exe cannot be opened exclusively (Windows error {error})")
        raise ctypes.WinError(error)
    try:
        yield
    finally:
        close_handle(handle)


def read_json(path):
    with path.open(encoding="utf-8-sig") as source:
        return json.load(source)


def select_status(folder, build, files=None, warnings=None):
    """Pick the newest launch of the expected build: the main report or a per-process snapshot.

    The guest writes only per-process snapshots, and a short relaunch can replace the host's
    main report, so the main file is ranked by its own recorded process creation time.
    """
    names = files if files is not None else (p.name for p in recording_names.recordings(folder, "NoReturnCoop.status.*.json"))
    snapshots = []
    for name in names:
        match = LAUNCH_FILE.fullmatch(name)
        if match and match[1].lower() == "status" and int(match[2]) and int(match[3]):
            snapshots.append((int(match[3]), int(match[2]), name))
    for name in recording_names.names(STATUS):
        if files is not None and name not in files:
            continue
        main_created = -1
        try:
            main = read_json(folder / name)
            if isinstance(main, dict) and isinstance(main.get("processCreationFiletime"), int):
                main_created = main["processCreationFiletime"]
        except (OSError, ValueError):
            pass
        snapshots.append((main_created, 0, name))
    ranked = sorted(snapshots, key=lambda row: (*row[:2], row[2].startswith(recording_names.CURRENT)), reverse=True)
    for name in [item[2] for item in ranked]:
        if files is not None and (name not in files or not files[name]["afterInstall"]):
            continue
        try:
            status = read_json(folder / name)
            if not isinstance(status, dict):
                raise ValueError("expected a JSON object")
        except FileNotFoundError:
            continue
        except (OSError, ValueError) as error:
            if warnings is not None:
                warnings.append(f"{name}: {error}")
            continue
        if status.get("build") == build:
            return name, status
        if name in recording_names.names(STATUS) and warnings is not None:
            warnings.append(f"{name}: build={status.get('build', 'unknown')}, expected {build}")
    return None, None


def utc_time(timestamp):
    return datetime.fromtimestamp(timestamp, timezone.utc).isoformat(timespec="seconds")


def install_time(value):
    # Windows PowerShell emits a seventh fractional digit, beyond Python 3.10's precision.
    normalized = re.sub(r"(\.\d{6})\d+", r"\1", value).replace("Z", "+00:00")
    installed = datetime.fromisoformat(normalized)
    if installed.tzinfo is None:
        raise ValueError("installed-readback UTC has no time zone")
    return installed.timestamp()


def first_error(path):
    if path.suffix.lower() in {".dmp", ".mdmp", ".hdmp", ".cab", ".zip", ".bin"}:
        return "binary diagnostic"
    with path.open("rb") as source:
        sample = source.read(65536)
    encoding = "utf-16" if sample.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig"
    lines = [line.strip() for line in sample.decode(encoding, errors="replace").splitlines() if line.strip()]
    if path.suffix.lower() == ".wer":
        for index, line in enumerate(lines[:-1]):
            if re.fullmatch(r"Sig\.\d+\.Name=Exception Code", line, re.I):
                return f"Exception Code {lines[index + 1].partition('=')[2]}"
    return next(
        (line for line in lines if re.search(r"\b(error|exception|fatal|assert(?:ion)?|crash(?:ed)?|fault|failed)\b", line, re.I)),
        lines[0] if lines else "empty diagnostic",
    )


def copy_evidence(source, destination, relative, cutoff, pulse, diagnostic=False):
    pulse()
    info = source.stat()
    if diagnostic and info.st_mtime <= cutoff:
        return None
    target = destination / relative
    target.parent.mkdir(parents=True, exist_ok=True)
    digest = hashlib.sha256()
    try:
        with source.open("rb") as incoming, target.open("xb") as outgoing:
            while data := incoming.read(BLOCK):
                outgoing.write(data)
                digest.update(data)
                pulse()
        if source.stat().st_mtime_ns != info.st_mtime_ns or target.stat().st_size != info.st_size:
            raise OSError("source changed during collection")
    except OSError:
        target.unlink(missing_ok=True)
        raise
    record = {"path": relative.as_posix(), "sha256": digest.hexdigest(),
              "bytes": info.st_size, "modifiedUtc": utc_time(info.st_mtime),
              "afterInstall": info.st_mtime > cutoff}
    hang = HANG_FILE.fullmatch(source.name)
    if diagnostic and hang:
        record["kind"] = "hostHangReceipt" if hang[1].lower() == "json" else "hostHangDump"
    elif MELEE_TRACE_FILE.fullmatch(source.name):
        record["kind"] = "meleeTrace"
    elif traversal := PLAYER_TRAVERSAL_FILE.fullmatch(source.name):
        record.update(kind="playerTraversal", processId=int(traversal[1]), processCreationFiletime=int(traversal[2]))
    elif journal := PARTNER_JOURNAL_FILE.fullmatch(source.name):
        record.update(kind="partnerMotion", processId=int(journal[1]), processCreationFiletime=int(journal[2]))
    elif receipt := EXIT_RECEIPT_FILE.fullmatch(source.name):
        record.update(kind="exitReceipt", processId=int(receipt[1]), processCreationFiletime=int(receipt[2]))
        versions = {4056: (0x3454495845524e, 4), 5848: (0x3554495845524e, 5)}
        if info.st_size in versions:
            magic, version = versions[info.st_size]
            with target.open("rb") as stream:
                if stream.read(8) == struct.pack("<Q", magic):
                    record["receiptVersion"] = version
    elif warning := MOTION_WARNING_FILE.fullmatch(source.name):
        record.update(kind="motionWarning", processId=int(warning[1]),
                      processCreationFiletime=int(warning[2]), window=int(warning[3]))
    elif journal := JOURNAL_FILE.fullmatch(source.name):
        first, _, suffix = journal[1].lower().partition("-")
        record.update(kind=first + suffix.title(), processId=int(journal[2]), processCreationFiletime=int(journal[3]))
    elif history := HISTORY_FILE.fullmatch(source.name):
        record.update(kind=history[1].lower() + "History", processId=int(history[2]), tick=int(history[3]))
    elif binding := INFECTED_BINDING_FILE.fullmatch(source.name):
        record.update(kind="infectedBinding", processId=int(binding[1]), processCreationFiletime=int(binding[2]))
    elif motion := ENEMY_MOTION_FILE.fullmatch(source.name):
        record.update(kind="enemyMotion", processId=int(motion[1]), processCreationFiletime=int(motion[2]))
    elif choice := SPAWN_CHOICE_FILE.fullmatch(source.name):
        record.update(kind="spawnChoice", processId=int(choice[1]), processCreationFiletime=int(choice[2]))
    elif gate := WAVE_GATE_FILE.fullmatch(source.name):
        record.update(kind="waveGate", processId=int(gate[1]), processCreationFiletime=int(gate[2]))
    elif source.name.casefold() in SPEECH_NAMES:
        record["kind"] = "rescueSpeech"
    elif launch := LAUNCH_FILE.fullmatch(source.name):
        record["kind"] = launch[1].lower() + "Snapshot"
        pid, stamp = int(launch[2]), int(launch[3])
        record["processId"] = pid or None
        record["processCreationFiletime" if pid else "previousWriteFiletime"] = stamp
    elif diagnostic and FREEZE_FILE.fullmatch(source.name):
        record["kind"] = "freezeJournal" if source.suffix.lower()==".bin" else "freezeSample"
    elif diagnostic and source.name.casefold() in ARCHIVE_NAMES:
        record["kind"] = "archiveIO"
    elif diagnostic:
        record["firstError"] = first_error(target)
    return record


def walk_files(folder, pulse, on_error):
    for directory, dirs, files in os.walk(folder, onerror=on_error):
        pulse()
        base = Path(directory)
        # Skip junctions and symlinks, which can lead outside the evidence roots.
        dirs[:] = sorted(name for name in dirs if not (
            (base / name).lstat().st_file_attributes & 0x400
        ))
        for name in sorted(files):
            yield base / name


def crash_files(folder, local, cutoff, pulse, on_error):
    for path in walk_files(folder, pulse, on_error):
        relative = path.relative_to(folder)
        name = path.name.lower()
        if ((len(relative.parts) == 1 and (LAUNCH_FILE.fullmatch(name) or MOTION_WARNING_FILE.fullmatch(name) or
                                          JOURNAL_FILE.fullmatch(name) or HISTORY_FILE.fullmatch(name) or
                                          PARTNER_JOURNAL_FILE.fullmatch(name) or EXIT_RECEIPT_FILE.fullmatch(name) or
                                          WAVE_GATE_FILE.fullmatch(name) or SPAWN_CHOICE_FILE.fullmatch(name) or
                                          ENEMY_MOTION_FILE.fullmatch(name) or PLAYER_TRAVERSAL_FILE.fullmatch(name))) or
                (len(relative.parts) == 1 and INFECTED_BINDING_FILE.fullmatch(name)) or
                HANG_FILE.fullmatch(name) or FREEZE_FILE.fullmatch(name) or MELEE_TRACE_FILE.fullmatch(name) or
                name in ARCHIVE_NAMES | {"coop-crash.log", "t2r_fatal.txt"} or
                path.suffix.lower() in {".dmp", ".mdmp", ".hdmp"} or
                ("fatal" in name or "crash" in name or
                 any(re.search(r"crash|fatal", parent, re.I) for parent in relative.parts[:-1]))
                and path.suffix.lower() in {".log", ".txt", ".json", ".xml", ".wer", ".zip", ".cab", ".bin"}):
            yield path, relative
    if not local:
        return
    for variable in ("ProgramData", "LOCALAPPDATA"):
        if not os.environ.get(variable):
            continue
        wer = Path(os.environ[variable]) / "Microsoft" / "Windows" / "WER"
        for category in ("ReportArchive", "ReportQueue"):
            try:
                reports = sorted((wer / category).iterdir())
            except FileNotFoundError:
                continue
            except OSError as error:
                on_error(error)
                continue
            for report in reports:
                if not re.search(r"(?:^|_)tlou-ii\.exe(?:_|$)", report.name, re.I):
                    continue
                # Windows creates one directory per WER report. Keep access
                # failures for new entries, even when WER protects the contents.
                def report_error(error):
                    if report.stat().st_mtime > cutoff:
                        on_error(error)

                for path in walk_files(report, pulse, report_error):
                    yield path, Path("WER", variable, category) / path.relative_to(wer / category)
    if os.environ.get("LOCALAPPDATA"):
        dumps = Path(os.environ["LOCALAPPDATA"]) / "CrashDumps"
        if dumps.is_dir():
            for path in sorted(dumps.glob("tlou-ii.exe.*.dmp")):
                yield path, Path("CrashDumps") / path.name


def collect(folder, destination, cutoff, local, pulse):
    files, warnings = [], []

    def on_error(error):
        warnings.append(str(error))

    def capture(path, relative, diagnostic=False):
        require_local_exit()
        try:
            if path.lstat().st_file_attributes & 0x400:
                return
            record = copy_evidence(path, destination, relative, cutoff, pulse, diagnostic)
            if record:
                files.append(record)
        except OSError as error:
            on_error(error)

    for key in (STATUS, MOVEMENT, SPEECH):
        found = False
        for name in recording_names.names(key):
            if (folder / name).is_file():
                capture(folder / name, Path(name))
                found = True
        if not found and key != SPEECH:
            capture(folder / key, Path(key))
    for path, relative in crash_files(folder, local, cutoff, pulse, on_error):
        capture(path, relative, diagnostic=True)
    return {"state": "collected", "files": files, "warnings": warnings}


def lan_worker(destination, cutoff, peer="LAN"):
    share = PC3 if peer == "PC3" else LAN
    last_pulse = 0

    def pulse():
        nonlocal last_pulse
        now = time.monotonic()
        if now - last_pulse >= 0.25:
            print("", flush=True)
            last_pulse = now

    try:
        require_local_exit()
        with exclusive_exe(share):
            result = collect(share, destination, cutoff, False, pulse)
    except GameRunning as error:
        result = {"state": "refused", "reason": str(error)}
    except OSError as error:
        result = {"state": "unreachable", "reason": str(error)}
    print(json.dumps(result), flush=True)


def collect_lan(destination, cutoff, peer="LAN"):
    # Only the child touches the UNC path. A blocked SMB call can outlive a thread timeout.
    command = [sys.executable, "-I", str(Path(__file__).resolve()),
               "--lan-worker", str(destination), str(cutoff), peer]
    worker = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                              text=True, encoding="ascii")
    output = queue.Queue()

    def read_output():
        with worker.stdout as stream:
            for line in stream:
                output.put(line)
        output.put(None)

    threading.Thread(target=read_output, daemon=True).start()
    try:
        while True:
            line = output.get(timeout=TIMEOUT)
            if line is None:
                return {"state": "unreachable", "reason": "LAN collection worker ended without a result"}
            if line.strip():
                return json.loads(line)
    except queue.Empty:
        return {"state": "unreachable", "reason": f"share access timed out after {TIMEOUT} s"}
    finally:
        if worker.poll() is None:
            worker.kill()
        try:
            worker.wait(timeout=1)
        except subprocess.TimeoutExpired:
            pass


def counters(mapping, keys):
    return " ".join(f"{key}={mapping.get(key, 'n/a')}" for key in keys)


def successful_hits(hits, role):
    if role == "host":
        return hits.get("processed")
    acknowledged, refused = hits.get("acknowledged"), hits.get("refused")
    if type(acknowledged) is int and type(refused) is int:
        return acknowledged - refused
    return None


def reasons_in(value):
    if isinstance(value, dict):
        for key, item in value.items():
            if isinstance(item, str) and ("reason" in key.lower() or "refus" in key.lower()):
                if item.strip():
                    yield item.strip()
            elif isinstance(item, (dict, list)):
                yield from reasons_in(item)
    elif isinstance(value, list):
        for item in value:
            yield from reasons_in(item)


def session_span(movement, status_record):
    samples = movement.get("playerMovementTrace", {}).get("sampleUptimeMs", {})
    ticks = [value for series in samples.values() for value in series if type(value) is int and value > 0]
    if ticks:
        return (f"sampled {(max(ticks) - min(ticks)) / 1000:.2f} s "
                f"(uptime {min(ticks)}..{max(ticks)} ms), status {status_record['modifiedUtc']}")
    return f"trace span unavailable, status {status_record['modifiedUtc']}"


def encounter_outcome_lines(status):
    lines = []
    trace = status.get("encounterOutcome", {})
    for encounter in trace.get("encounters", []):
        events = encounter.get("events", {})
        def first(name):
            return events.get(name, {}).get("first", {})
        chronology = sorted((p["first"]["tick"], name) for name, p in events.items() if p.get("first"))
        last_banner = first("first return banner")
        seat = first("returned partner").get("partner", {})
        score = events.get("encounter score", {}).get("last", {}).get("argument")
        lines.append(f"  Encounter sequence {encounter['sequence']} (attempt {encounter['attempt']}) | "
                     f"score={score if score is not None else 'unobserved'} | "
                     f"returned partner={seat.get('id', 'unobserved')} generation={seat.get('generation', 'unobserved')} "
                     f"life={seat.get('life', 'unobserved')} hp={seat.get('hp', 'unobserved')}")
        if last_banner:
            cipher = last_banner.get("symbol")
            text = next((name for name in ("ENCOUNTER_MISSION_COMPLETE", "ENCOUNTER_MISSION_FAILED",
                        "ENCOUNTER_MISSION_TIME_EXPIRED") if sid(name) == str(cipher)), str(cipher))
            lines.append(f"    First return banner {text} at {last_banner['tick']} "
                         f"(live sequence {last_banner['liveSequence']})")
        lines.append("    " + " | ".join(f"{tick} {name}" for tick, name in chronology))
    return lines


def summarize_machine(pc, folder, result, build, selected=None):
    if result["state"] != "collected":
        return [f"{pc} {result['state']} | {result['reason']}"], None

    actor_lines = []
    files = {record["path"]: record for record in result["files"]}
    status_name, status = selected or select_status(folder / pc, build, files, result["warnings"])
    result["selectedStatus"] = status_name
    movement = {}
    movement_name = recording_names.companion(status_name, MOVEMENT)
    record = files.get(movement_name)
    if record:
        try:
            payload = read_json(folder / pc / movement_name)
            if not isinstance(payload, dict):
                raise ValueError("expected a JSON object")
            if payload.get("build") != build or not record["afterInstall"]:
                raise ValueError(f"build={payload.get('build', 'unknown')}, afterInstall={record['afterInstall']}")
            movement = payload
        except (OSError, ValueError) as error:
            result["warnings"].append(f"{movement_name}: {error}")
    if status is None:
        actor_lines.append(f"{pc} | {build} status unavailable")
        totals = None
    else:
        role = status.get("role", "unknown role")
        if movement and movement.get("role") != role:
            result["warnings"].append("movement role differs from status")
            movement = {}
        actor_lines.append(f"{pc} {build} {role} | {session_span(movement, files[status_name])} | {status_name}")
        actor_lines.extend(encounter_outcome_lines(status))
        enemies = status.get("enemies", {})
        hits = status.get("guestEnemyHits", {})
        roster = enemies.get("roster", {})
        histories = []
        for key, roots in enemies.items():
            if not key.lower().endswith("victimroots"):
                continue
            actor_lines.append(f"  {key}.stageInputs " + counters(roots.get("stageInputs", {}),
                               ("ownerOpenings", "ownerPhases", "placed", "unplaced")))
            actor_lines.append("  Starts/refusals " + counters(roots, (
                "observedHostStarts", "observedGuestStarts", "hostNativeStarts",
                "hostNativeRefusals", "guestNativeStarts", "guestNativeRefusals",
                "competingHostStartsBlocked",
            )))
            actor_lines.append("  runnerWindupRequests " + counters(roots.get("runnerWindupRequests", {}),
                               ("physicalPlayer", "stockAccepted", "stockDeclined", "partnerReplica")))
            if "history" in roots:
                histories.append(roots["history"])
            else:
                histories.extend(roots.get(name, []) for name in ("ordinaryAttackHistory", "standingGrabHistory"))
        histories.extend(enemies.get(name, []) for name in ("playerMeleeHistory", "playerDodgeHistory"))
        top = Counter(reasons_in(histories)).most_common(5)
        actor_lines.append("  Top attack reasons | " + ("; ".join(
            f"{short(reason, 43)} ({count})" for reason, count in top) or "none recorded"))
        actor_lines.append(f"  Guest hits acknowledged={hits.get('acknowledged', 'n/a')} "
                           f"refused={hits.get('refused', 'n/a')} host applied={hits.get('processed', 'n/a')} | "
                           f"guest deaths received by host={roster.get('guestNativeDeathsReceived', 'n/a')} "
                           f"host deaths confirmed={hits.get('confirmedHostDeaths', 'n/a')} | "
                           f"roster dead={roster.get('dead', 'n/a')}")
        totals = {
            "role": role, "enemy deaths (roster)": roster.get("dead"),
            "successful guest hits": successful_hits(hits, role),
            "boots": tuple(movement.get("playerMovementTrace", {}).get(key)
                           for key in ("hostBoot", "guestBoot")),
        }
    # The small receipt is durable before the dump starts. It can be newer than the last full status.
    described_dumps = set()
    for key, record in sorted(files.items()):
        if record.get("kind") != "freezeSample" or not key.endswith(".json"):
            continue
        try:
            s = read_json(folder/pc/key)
            m = s["marker"]
            marked = next((t for t in s["threads"] if "marked" in t["roles"]), {})
            dump = files.get(str(Path(key).with_suffix(".dmp")).replace("\\","/"), {})
            actor_lines.insert(1, f"  Freeze sample {s['sampleTick']-s['gameFrameTick']} ms | {m['open']} | "
                               f"invocation {m['invocationId']} wire {m['wire']} phase {m['phase']} | "
                               f"TID {m['threadId']} {len(marked.get('frames', []))} frames | "
                               f"dump {'collected' if dump.get('kind')=='freezeSample' else 'missing'}")
        except (OSError, ValueError, KeyError, TypeError) as error:
            result["warnings"].append(f"{key}: {error}")
    for key, record in sorted(files.items(), key=lambda item: item[1].get("modifiedUtc", "")):
        if record.get("kind") != "hostHangReceipt":
            continue
        try:
            incident = read_json(folder / pc / key)
            marker = incident["marker"]
            dump_key = Path(key).with_suffix(".dmp").as_posix()
            receipt_only = incident["dumpState"] == "receipt-only" and incident["dumpFile"] is None
            if not receipt_only and Path(dump_key).name != incident["dumpFile"]:
                raise ValueError("dump name differs from receipt")
            collected = files.get(dump_key, {}).get("kind") == "hostHangDump"
            frame_progress = incident["gameFrameTick"] > marker["gameFrameTickAtProgress"]
            frame_age = (f"{max(0, incident['detectedTick'] - incident['gameFrameTick'])} ms"
                         if incident["gameFrameTick"] else "unseen")
            actor_lines.insert(1, f"  Host hang PID {incident['processId']} | {marker['scope']} for "
                               f"{incident['staleMs']} ms, frame {marker['frameSerial']}, thread {marker['threadId']}, "
                               f"last completed {marker['lastCompletedSerial']}, game frame advanced={frame_progress} "
                               f"(age {frame_age}), paused={incident['paused']} foreground={incident['foreground']}, "
                               f"dump={incident['dumpState']} collected={collected}")
            if not receipt_only:
                described_dumps.add(dump_key)
        except (OSError, ValueError, KeyError, TypeError) as error:
            result["warnings"].append(f"{key}: {error}")
    for record in files.values():
        if record.get("kind") == "hostHangDump" and record["path"] not in described_dumps:
            watchdog = (status or {}).get("hostHangWatchdog")
            first = watchdog.get("firstStale") if isinstance(watchdog, dict) else None
            marker = first.get("marker") if isinstance(first, dict) and first.get("dumpFile") == Path(record["path"]).name else None
            scope = marker.get("scope") if isinstance(marker, dict) else None
            detail = f"status scope={scope}" if scope else "scope receipt unavailable"
            actor_lines.insert(1, f"  Host hang dump | {record['path']} collected | {detail}")
        if "firstError" in record:
            actor_lines.append(f"  {record['path']} | {record['firstError']}")
    if not any("firstError" in record for record in files.values()):
        actor_lines.append("  Crash/fatal files | none collected")
    warnings = result["warnings"]
    if warnings:
        more = f" (+{len(warnings) - 1} more in manifest)" if len(warnings) > 1 else ""
        actor_lines.append(f"  Collection warning | {short(warnings[0], 150)}{more}")
    return actor_lines, totals


def short(value, limit=280):
    indent = "  " if value.startswith("  ") else ""
    cleaned = " ".join("".join(c if c.isprintable() else " " for c in value).split())
    cleaned = indent + cleaned
    return cleaned if len(cleaned) <= limit else cleaned[:limit - 3] + "..."


def digest(revision, label, folder, staging, machines, build, workspace=ROOT, host=None):
    lines = [f"Standalone {revision} session {folder.name}" + (f" | {short(label, 120)}" if label else "")]
    sections, totals, selected = {}, {}, {}
    for pc, result in machines.items():
        if result["state"] == "collected":
            files = {row["path"]: row for row in result["files"]}
            selected[pc] = select_status(staging / pc, build, files, result["warnings"])
            if pc == host and (not selected[pc][1] or selected[pc][1].get("role") != "host"):
                raise ValueError(f"{pc} journal does not identify the requested host and build")
        sections[pc], totals[pc] = summarize_machine(pc, staging, result, build, selected.get(pc))
        if result["state"]=="collected":
            try:
                result["startupArchive"] = startup_archive.correlate(staging/pc)
                for row in result["startupArchive"]:
                    error = ", ".join(e["result"] for e in row["failedOpens"]) or "OS open result unavailable"
                    holders = ", ".join(f"{h['process']} PID {h['pid']}" for e in row["failedOpens"] for h in e["observedHolders"])
                    sections[pc].insert(1,f"  Startup WER PID {row['pid']} | modloader-merge.psarc | {error} | {holders or row['holderEvidence']}")
            except (OSError, ValueError, KeyError, UnicodeError, struct.error) as error:
                result["warnings"].append(f"Startup archive evidence: {error}")
    peer = next(pc for pc in machines if pc != "PC1")
    left, right = totals["PC1"], totals[peer]
    if left is None or right is None or {left["role"], right["role"]} != {"host", "guest"}:
        comparisons = ["Cross-PC totals unavailable | need a host and guest status"]
    elif all(left["boots"]) and all(right["boots"]) and left["boots"] != right["boots"]:
        comparisons = ["Cross-PC totals unavailable | movement traces identify different sessions"]
    else:
        comparisons = [
            f"Cross-PC {name} differ | PC1={left[name]} {peer}={right[name]}"
            for name in ("enemy deaths (roster)", "successful guest hits")
            if None not in (left[name], right[name]) and left[name] != right[name]
        ]
    whole = retained_actions(staging, build, selected)
    if whole is not None:
        (staging / "paired-actions.json").write_text(json.dumps(whole, indent=2) + "\n", encoding="utf-8")
        comparisons.append(f"Paired action evidence | {len(whole['actions'])} actions | paired-actions.json")
    max_per_pc = (LINE_LIMIT - len(lines) - len(comparisons) - 1) // len(sections)
    for section in sections.values():
        if len(section) > max_per_pc:
            omitted = len(section) - max_per_pc + 1
            section = section[:max_per_pc - 1] + [f"  {omitted} more lines in manifest/evidence"]
        lines.extend(section)
    lines.extend(comparisons)
    lines.append(f"Evidence | {folder.relative_to(workspace).as_posix()}/manifest.json")
    return [short(line) for line in lines]


MELEE_SCOPE = ("hostBoot", "guestBoot", "run", "encounter")
MELEE_IDENTITY = MELEE_SCOPE + ("spawner", "occurrence", "hostId", "guestId", "episode", "rootMove")
MELEE_GROUPS = ("Finishers", "Flinches", "Player melee")
MELEE_OUTCOMES = ("different move", "refused", "observer never started", "unknown", "unconfirmed", "coalesced", "matched")


def move_id(value):
    if not value or value == "0":
        return ""
    if str(value).startswith("0x"):
        return str(int(value, 16))
    return str(value)


def sid(name):
    value = 14695981039346656037
    for byte in name.encode("ascii"):
        value = ((value ^ byte) * 1099511628211) & ((1 << 64) - 1)
    return str(value)


# The status journal stores decimal SIDs. These sets cover the recorded
# infected reactions and knife finishers, including their intro/sync forms.
FINISHER_NAMES = (
    "switchblade-face-slash-back-stab", "switchblade-inf-head-stab-stun-finisher",
    "switchblade-left-neck-slice-finisher", "switchblade-chest-finisher",
    "switchblade-back-inf-back-head-stab-finisher", "switchblade-neck-finisher",
    "switchblade-neck-2-finisher", "switchblade-back-neck-stab-finisher",
    "switchblade-back-gut-to-neck-finisher", "switchblade-stab-chest-stun-finisher",
    "switchblade-stab-back-stun-finisher", "ellie-switchblade-knee-chest-stab-finisher",
)
FINISHER_IDS = {sid(name + suffix): name + suffix for name in FINISHER_NAMES for suffix in ("", "-sync")}
INFECTED_REACTION_IDS = {
    str(int(value, 16)) for value in (
        "04a5df6bbe745206", "04a5e46bbe745a85", "0e2d2f4aba5aa4aa", "0e8b1cf3dd93d156",
        "0ed874d208a221c9", "199b7aefcd0d29e5", "1d51b0fbbd0e63be", "26e0984f00cd72e5",
        "28e6734878a8daf7", "31dc908247d57cb3", "31dc918247d57e66", "4809ce45d8a344bf",
        "4dbd3382b04ea568", "4dbd3682b04eaa81", "633b8f149188e8cd", "65e6dd6bc76ccaf4",
        "65e6e06bc76dd0d", "664498d81cddf907", "664499d81cddfaba", "67d4edcd63842d7a",
        "7b298ee79dfa0617", "7b298fe79dfa07ca", "952edf57d07a7f90", "9e81519d3b9c6e16",
        "d02b61ee2930108e", "d0be8345472162f6", "d0be8445472164a9", "dcff336703a77bff",
        "ead0749748c1f7cf", "ead0759748c1f7cf",
    )
}
PLAYER_STARTS = {
    "copy-started", "copy-transitioned", "copy-phase-started-as-root",
    "copy-infected-flinch-started",
}
PLAYER_CONFIRMATIONS = {"copy-already-playing", "copy-victim-already-reacting", "copy-infected-action-evaluated"}
PLAYER_REFUSALS = {"native-refused", "other-fight-preserved"}
PLAYER_UNPLAYED = {"copy-phase-superseded-unplayed", "copy-phase-expired-unplayed"}
RUNNER_CONFIRMATIONS = {"guest-copy-native-landing", "host-phase", "guest-copy-phase"}
RUNNER_CONTACT_TERMINALS = {"host-contact-expired", "guest-copy-contact-expired", "runner-contact-superseded"}


def is_finisher(value):
    return value in FINISHER_IDS or (
        (value.startswith(("switchblade-", "ellie-switchblade-")) or "back-head" in value)
        and "finisher" in value and "-fail" not in value
    )


def melee_stages(statuses):
    stages = {}
    for role, status in statuses.items():
        enemies = status.get("enemies", {})
        roots = enemies.get("guestVictimRoots", {})
        # The two NPC journals overlap. Their serial belongs to this PC and journal.
        runner = {row["serial"]: row for key in ("history", "ordinaryAttackHistory")
                  for row in roots.get(key, []) if move_id(row.get("runnerReaction"))}
        for channel, rows in (("player", enemies.get("playerMeleeHistory", [])), ("runner", runner.values())):
            for row in rows:
                if not row.get("episode") or not row.get("spawner"):
                    continue
                if ("host" in row and row["host"] != (role == "host")):
                    raise ValueError(f"melee history role differs from {role} status")
                identity = tuple(str(row[k]) for k in MELEE_IDENTITY)
                key = (channel, identity, int(row["phase"]))
                stages.setdefault(key, {}).setdefault(role, []).append(row)
    return stages


def movement_clock_bounds(traces):
    # The receiver cannot sample a source sequence before the owner produced it.
    # Two directions bound guest uptime minus host uptime without assuming equal latency.
    limits = {}
    for source, target in (("host", "guest"), ("guest", "host")):
        owner, observer = traces[source], traces[target]
        times = owner.get("sampleUptimeMs", {})
        sent = {(tuple(map(str, owner["scopes"][row[0]])), row[1]): tick
                for row, tick in zip(owner.get("owners", []), times.get("owners", [])) if tick}
        times = observer.get("sampleUptimeMs", {})
        for row, tick in zip(observer.get("receivers", []), times.get("receivers", [])):
            scope = tuple(map(str, observer["scopes"][row[0]]))
            sent_at = sent.get((scope, row[2]))
            if sent_at and tick:
                # Journal run/encounter counters differ from the movement
                # scope IDs. The uptime offset only depends on the boot pair.
                limits.setdefault(scope[:2], {}).setdefault(source, []).append(tick - sent_at)
    return {scope: (-min(edges["guest"]), min(edges["host"])) for scope, edges in limits.items()
            if len(edges) == 2 and -min(edges["guest"]) <= min(edges["host"])}


def first_event(rows, events):
    return min((row for row in rows if row["event"] in events), key=lambda row: row["serial"], default=None)


def signed_stage_key(row, serial_field):
    fields = MELEE_SCOPE + ("hostId", "guestId", "episode", "phase", serial_field)
    if not move_id(row.get(serial_field)) or any(row.get(field) is None for field in fields):
        return None
    return tuple(str(row[field]) for field in fields)


def signed_stage_evidence(status):
    enemies = status.get("enemies", {})
    index = {}
    for journal, serial_field in (("signedStageDecisions", "wireSerial"), ("lethalStageTiming", "serial")):
        for row in enemies.get(journal, []):
            if journal == "lethalStageTiming" and row.get("event") not in {
                "confirmed-signed-visual-start", "signed-stage-arrival", "signed-contact-reach-wait"
            }:
                continue
            key = signed_stage_key(row, serial_field)
            if key is not None:
                index.setdefault(key, []).append(row)
    return index


def signed_playback(owner, index):
    expected = move_id(owner["move"])
    rows = [row for row in index.get(signed_stage_key(owner, "wireSerial"), ())
            if all(field not in row or str(row[field]) == str(owner.get(field))
                   for field in ("spawner", "occurrence"))]
    if not rows:
        return None
    inconsistent = next((row for row in rows if move_id(row.get("move")) != expected), None)
    if inconsistent:
        return "unconfirmed", "", "signed move and owner move disagree for this wire", None, inconsistent
    played = next((row for row in rows if row.get("event") == "confirmed-signed-visual-start"
                   or row.get("branch") == "started"), None)
    terminal = next((row for row in rows if row.get("branch") in {"expired", "preserved", "native-refused"}), None)
    if played and terminal:
        return "unconfirmed", "", "conflicting signed playback records", None, terminal
    if played:
        # Both logs report native readback. Neither supplies the exact onset or positions at start.
        return "matched", expected, "confirmed signed visual playback", None, played
    if terminal:
        outcome = "observer never started" if terminal["branch"] == "expired" else "refused"
        return outcome, "", terminal.get("reason") or terminal["branch"], None, terminal
    row = next((row for row in rows if row.get("branch")), rows[-1])
    outcome = "coalesced" if row.get("branch") == "coalesced" else "unconfirmed"
    return outcome, "", row.get("reason") or row.get("event") or outcome, None, row


def compare_melee(channel, owner, rows):
    if channel == "runner":
        # A received packet or copied follow-through carries the owner's
        # reaction hash. Only a local victim reaction readback proves playback.
        started = first_event(rows, {"victim-flinch-started"})
        confirmed = first_event([r for r in rows if move_id(r.get("localMove"))], RUNNER_CONFIRMATIONS)
        failure = first_event(rows, RUNNER_CONTACT_TERMINALS)
        expected = move_id(owner["runnerReaction"])
    else:
        started = first_event(rows, PLAYER_STARTS)
        confirmed = first_event(rows, PLAYER_CONFIRMATIONS)
        failure = first_event(rows, PLAYER_REFUSALS | PLAYER_UNPLAYED)
        expected = move_id(owner["move"])
    played = started or confirmed
    if played:
        local = move_id(played.get("localMove"))
        if channel == "player" and (not local or played.get("reason") == "partner's native finisher intro"):
            local = move_id(played["move"])
        outcome = "matched" if expected == local else "different move"
        return outcome, local, played.get("reason") or outcome, started, played
    if failure:
        event = failure["event"]
        outcome = "refused" if event in PLAYER_REFUSALS else (
            "observer never started" if event in PLAYER_UNPLAYED else "unknown")
        return outcome, move_id(failure.get("localMove")), failure.get("reason") or event, None, failure
    return "unknown", "", "no observer playback record", None, None


def melee_gap(owner, observer):
    for field in ("meleeBodyPositions", "swingBodyPositions"):
        a, b = owner.get(field, {}), observer.get(field, {})
        if a.get("seat") == 0 and b.get("seat") == 1:
            return ",".join(f"{body}={math.dist(a[body], b[body]):.3f}m" for body in ("enemy", "player"))
    return "?"


def melee_frames(owner, observer, contact_received):
    fields = (("infectedContactFrames", "contact"), ("knifeWindupFrames", "windup"),
              ("infectedStartFrame", "start-input"))
    parts = []
    for field, label in fields:
        copy = observer.get(field)
        if owner.get(field) or copy:
            used = copy.get("usedInCopy") if copy else None
            state = {True: "yes", False: "no"}.get(used, "?")
            parts.append(f"{label}:sent=yes/used={state}")
    if "contactQueued" in owner or contact_received:
        queued = {True: "yes", False: "no"}.get(owner.get("contactQueued"), "?")
        received = "yes" if contact_received else "?"
        parts.append(f"reaction-message:queued={queued}/received={received}")
    return ",".join(parts) or "sent=?/used=?"


def melee_detail(owner, observer, started, expected, local, outcome, reason, bounds, role,
                 contact_received=False):
    if started and bounds:
        low, high = bounds
        if role == "guest":
            low, high = -high, -low
        raw = started["tick"] - owner["tick"]
        delay = f"{raw - high}..{raw - low}ms"
    else:
        delay = "?"
    gap = melee_gap(owner, started) if started else "?"
    owner_move = FINISHER_IDS.get(expected, expected)
    local_move = FINISHER_IDS.get(local, local) or "?"
    observer = observer or {}
    other_id = observer.get("dodgeSelectedOtherLocalId")
    target = f" | other-observer-enemy={other_id}" if other_id else ""
    if observer.get("event") in RUNNER_CONTACT_TERMINALS and observer.get("targetEvidence"):
        target += f" | waiting-for={observer['targetEvidence']}"
    return short(f"phase {owner['phase']} {outcome} | owner={owner_move} observer={local_move} "
                 f"| reason={reason} | start-delay={delay} start-gap={gap} "
                 f"| frames={melee_frames(owner, observer, contact_received)}{target}", 800)


PAIR_TARGET = MELEE_SCOPE + ("spawner", "occurrence", "hostId", "guestId")


def participant_verdict(point):
    if not point:
        return {"verdict": "signed stage unobserved"}
    result = {k: point.get(k) for k in ("wireSerial", "phase", "move", "tick")}
    for k in ("decision", "reason", "decisionTick"):
        if k in point:
            result[k] = point[k]
    sample = point.get("sample")
    if not sample:
        return {**result, "verdict": "signed stage received without a post-pass sample"}
    reasons, positions = [], {}
    for name in ("infected", "physical", "partner"):
        body = sample.get(name) or {}
        pose = body.get("renderedXYZQuat")
        if not body.get("resolvedBody"):
            reasons.append(f"{name} body unresolved")
        elif not pose or len(pose) < 3 or not all(math.isfinite(x) for x in pose[:3]):
            reasons.append(f"{name} evaluated rig unreadable")
        else:
            positions[name] = pose[:3]
        visible = body.get("objectVisible")
        if visible is None:
            reasons.append(f"{name} visibility unreadable")
        elif not visible:
            reasons.append(f"{name} hidden")
    result.update(verdict=", ".join(reasons) or "all three rigs resolved and visible",
                  after=sample.get("after"), sampleTick=sample.get("tick"),
                  nativePairedRoles=bool(sample.get("nativePairedRoles")))
    result["postPassRigs"] = {name: {k: (sample.get(name) or {}).get(k) for k in
                              ("id", "handle", "generation", "renderedXYZQuat")}
                              for name in ("infected", "physical", "partner")}
    for name in ("physical", "partner"):
        if name in positions and "infected" in positions:
            result[name + "ToInfectedM"] = math.dist(positions[name], positions["infected"])
    return result


def phase_geometry(owner, observer):
    """Both array positions are stable: playable first, infected second."""
    if not owner:
        return {"verdict": "owner native output missing for this signed writer wire"}
    pairs = [owner["postRigs"], observer["postRigs"]]
    if any(len(side) != 2 or any(not b.get("xyzQuat") for b in side) for side in pairs):
        return {"verdict": "post-pass rig missing", "ownerPostRigs": pairs[0]}
    if any(side[0]["renderFrame"] != side[1]["renderFrame"] for side in pairs):
        return {"verdict": "participating rigs sampled on different render frames", "ownerPostRigs": pairs[0]}
    a, b = [[body["xyzQuat"] for body in side] for side in pairs]
    def vector(rigs):
        return [rigs[1][i] - rigs[0][i] for i in range(3)]
    def heading(rig):
        x, y, z, w = rig[3:]
        return math.degrees(math.atan2(2 * (x*z + w*y), 1 - 2 * (x*x + y*y)))
    roots = [math.dist(x[:3], y[:3]) for x, y in zip(a, b)]
    yaws = [abs((heading(x) - heading(y) + 180) % 360 - 180) for x, y in zip(a, b)]
    delta = math.dist(vector(a), vector(b))
    return dict(verdict="within tolerance" if max(delta, *roots) <= .3 and max(yaws) <= 15 else "outside tolerance",
                basis="same signed bystander wire, each pair measured on one local render frame",
                vectorM=delta, rootM=roots, yawDeg=yaws, ownerPostRigs=pairs[0])


def presentation_index(sides):
    by_wire, source, all_phases, combat = {}, {}, [], []
    owner_entries, owner_points, owner_exits = {}, {}, {}
    def room_index(table, trace):
        result = {}
        for collection in (table.get("actions", []), trace.get("leaseOccurrences", [])):
            for row in collection:
                room = tuple(int(row[k]) for k in MELEE_SCOPE)
                if all(room):
                    scope = int(row["scope"])
                    result[scope] = room if result.get(scope, room) == room else None
        return result
    for pc, _, table, trace, evidence, _ in sides.values():
        if evidence is None:
            continue
        rooms = room_index(table, trace)
        for f in evidence.get("ownerFrames", []):
            room = rooms.get(int(f["scope"]))
            if room and all(room):
                key = room + tuple(int(f[k]) for k in ("spawner","occurrence","hostId","guestId","action","stage","signedWire"))
                source[key] = f
        for phase in evidence.get("phases", []):
            room = rooms.get(int(phase["scope"]))
            if not room or not phase["owner"]:
                continue
            stage_key = room + tuple(int(phase[k]) for k in ("spawner", "occurrence", "hostId", "guestId", "action", "stage"))
            entry = phase.get("entry") or {}
            if "ownerTrackSlots" in entry:
                owner_entries[stage_key] = entry
            for mark in ("entry", "firstFull", "firstRefusal", "release"):
                point = phase.get(mark) or {}
                if "ownerTrackSlots" in point:
                    owner_points[stage_key + (point["signedWire"],)] = point
            release = phase.get("release") or {}
            if "evaluatedExitPhases" in release:
                owner_exits[stage_key + (release["signedWire"],)] = release
        combat.extend(dict(pc=pc, **c) for c in evidence.get("combatBits", []))
    for pc, _, table, trace, evidence, _ in sides.values():
        if evidence is None:
            continue
        rooms = room_index(table, trace)
        for p in evidence.get("phases", []):
            room = rooms.get(int(p["scope"]))
            target = tuple(int(p[k]) for k in ("spawner","occurrence","hostId","guestId"))
            result = dict(pc=pc, room=room, **p)
            result["missingOutputs"] = {}
            for mark in ("entry", "firstFull", "release"):
                if not p.get(mark):
                    refusal = p.get("firstRefusal") or {}
                    result["missingOutputs"][mark] = ("native owner blend weight unavailable" if mark == "firstFull" and p["owner"]
                        else refusal.get("reason") if mark == "firstFull" and refusal else "no matching native writer event")
            for point in ("entry", "firstFull", "release", "firstRefusal"):
                data = p.get(point)
                if data and not p["owner"]:
                    key = (room or ()) + target + (p["action"], p["stage"], data["signedWire"])
                    owner_frame = source.get(key)
                    owner_exit = owner_exits.get(key) if point == "release" else None
                    if owner_exit:
                        owner_frame = owner_exit
                    if (owner_frame and (len(owner_frame["postRigs"]) != 2 or owner_frame["postRigs"][1].get("id") != target[3]) or
                            len(data["postRigs"]) != 2 or data["postRigs"][1].get("id") != target[2]):
                        verdict = {"verdict": "paired infected identity missing or changed"}
                    else:
                        verdict = phase_geometry(owner_frame, data)
                    result[point] = dict(data, comparison=verdict)
                    stage_entry = owner_entries.get(key[:-1])
                    if stage_entry:
                        result[point]["ownerEntryRoleProof"] = stage_entry.get("ownerRoleProof")
                        result[point]["ownerEntryTrackSlots"] = stage_entry["ownerTrackSlots"]
                    role_point = owner_points.get(key)
                    if role_point:
                        result[point]["ownerRoleProof"] = role_point.get("ownerRoleProof")
                        result[point]["ownerTrackSlots"] = role_point["ownerTrackSlots"]
                    if point == "release" and "nextDrawRigs" in data:
                        result[point]["ownerEvaluatedExitPhases"] = owner_exit.get("evaluatedExitPhases") if owner_exit else None
                        result[point]["nextDrawComparison"] = next_release_draw(owner_exit, data, target)
                        if "ordinaryDrawProof" in data:
                            result[point]["firstOrdinaryComparison"] = first_ordinary_draw(owner_exit, data, target)
            index = len(all_phases)
            all_phases.append(result)
            for channel in ("player", "infected"):
                serial = p[channel + "Wire"]
                if serial:
                    key = (pc, int(p["scope"]), target, p["owner"], channel, int(serial))
                    by_wire.setdefault(key, []).append(index)
    return by_wire, all_phases, combat


def next_release_draw(owner, observer, target):
    if not owner:
        return {"verdict": "owner release unavailable for this signed wire"}
    for side, infected_id in ((owner, target[3]), (observer, target[2])):
        first, following = side["postRigs"], side["nextDrawRigs"]
        if len(first) != 2 or len(following) != 2 or int(first[1].get("id") or 0) != infected_id:
            return {"verdict": "release participants unavailable or changed"}
        for a, b in zip(first, following):
            if not a.get("xyzQuat") or not b.get("xyzQuat"):
                return {"verdict": "next evaluated rig missing", "drawState": side.get("releaseDrawState")}
            if any(not a.get(k) or a[k] != b.get(k) for k in ("id", "handle", "generation")):
                return {"verdict": "release generation changed"}
            if not a.get("renderFrame") or b.get("renderFrame") != a["renderFrame"] + 1:
                return {"verdict": "next render frame not retained"}
    result = phase_geometry({"postRigs": owner["nextDrawRigs"]}, {"postRigs": observer["nextDrawRigs"]})
    if "vectorM" in result:
        result["vectorAndBothYawsWithinLimits"] = result["vectorM"] <= .30 and max(result["yawDeg"]) <= 15
    return result


def first_ordinary_draw(owner, observer, target):
    """Require an actual ordinary writer and its evaluated result on each body and peer."""
    sides = ((owner, target[3]), (observer, target[2]))
    # A confirmed successor on either peer explains the missing two-peer ordinary geometry.
    for side, infected_id in sides:
        if not side:
            continue
        bodies = side.get("postRigs") or []
        proof = side.get("ordinaryDrawProof") or []
        if len(bodies) != 2 or len(proof) != 2 or bodies[1].get("id") != infected_id:
            continue
        for body, evidence in zip(bodies, proof):
            successor = evidence.get("successorSignedWire") or 0
            if (evidence.get("state") == "another signed writer" and successor > (side.get("signedWire") or 0)
                    and all(body.get(key) for key in ("id", "handle", "generation"))):
                return {"verdict": "superseded by signed writer", "signedWire": successor}
    if not owner:
        return {"verdict": "owner release unavailable for this signed wire"}
    for side, infected_id in sides:
        if not side:
            return {"verdict": "observer release unavailable for this signed wire"}
        first, ordinary, proof = (side.get(name) or [] for name in ("postRigs", "firstOrdinaryRigs", "ordinaryDrawProof"))
        if not all(len(rows) == 2 for rows in (first, ordinary, proof)) or first[1].get("id") != infected_id:
            return {"verdict": "ordinary writer or release identity unavailable"}
        for a, b, writer in zip(first, ordinary, proof):
            if writer.get("state") == "body identity changed":
                return {"verdict": "ordinary draw identity changed"}
            if writer.get("state") != "verified ordinary draw" or not writer.get("writerFrame"):
                return {"verdict": "ordinary draw unobserved", "drawState": proof}
            if not (a.get("xyzQuat") and b.get("xyzQuat") and a.get("renderFrame") and b.get("renderFrame")):
                return {"verdict": "ordinary evaluated rig missing"}
            if any(not a.get(k) or a[k] != b.get(k) for k in ("id", "handle", "generation")):
                return {"verdict": "ordinary draw identity changed"}
            if b["renderFrame"] <= a["renderFrame"] or b["renderFrame"] - writer["writerFrame"] not in (0, 1):
                return {"verdict": "ordinary writer outside evaluated frame"}
    result = phase_geometry({"postRigs": owner["firstOrdinaryRigs"]}, {"postRigs": observer["firstOrdinaryRigs"]})
    if "vectorM" in result:
        result["vectorAndBothYawsWithinLimits"] = result["vectorM"] <= .30 and max(result["yawDeg"]) <= 15
    return result


def retained_actions(folder, expected_build=None, selected=None):
    sides = {}
    for pc in ("PC1", remote_seat(folder)):
        if selected is not None:
            status = selected.get(pc, (None, None))[1]
        elif expected_build:
            _, status = select_status(folder / pc, expected_build)
        else:
            path = recording_names.recorded(folder / pc / STATUS)
            status = read_json(path) if path.is_file() else None
        if status is None:
            continue
        table = status.get("enemies", {}).get("wholePairedActions")
        if table is None:
            continue
        role = status.get("role")
        if role not in ("host", "guest") or role in sides or (expected_build and expected_build != status.get("build")):
            raise ValueError("whole-action status has a conflicting role or build")
        sides[role] = (pc, status.get("build"), table,
                       status.get("enemies", {}).get("infectedPlaybackTrace", {}).get("transitions", {}),
                       status.get("bystanderPairFrames", {}).get("phaseEvidence"), status.get("absorbedExceptionSites", []))
    if not sides:
        return None
    if len({side[1] for side in sides.values()}) != 1:
        raise ValueError("whole-action status builds differ")

    actions, host_writes, owner_hits, drift = {}, {}, {}, []
    by_wire, phases, combat = presentation_index(sides)
    leases, exceptions = [], {}
    missing_room = []
    for role, (pc, build, table, trace, evidence, faults) in sides.items():
        leases.extend(dict(pc=pc, **r) for r in trace.get("leaseOccurrences", []))
        exceptions[pc] = faults
        for hit in table.get("damage", []):
            victim = tuple(int(hit[k]) for k in PAIR_TARGET)
            serial = int(hit["hitSerial"])
            if role == "host":
                host_writes[victim, serial] = int(hit["writes"])
            if hit.get("episode"):
                key = victim, "player", role, int(hit["episode"])
                owner_hits.setdefault(key, {})[serial] = hit
        for row in table.get("actions", []):
            victim = tuple(int(row[k]) for k in PAIR_TARGET)
            owner = role if row["owner"] else ("host" if role == "guest" else "guest")
            key = victim, row["channel"], owner, int(row["episode"])
            if not all(victim[:4]):
                missing_room.append({"pc": pc, "scope": row.get("scope"), "episode": row["episode"],
                                     "channel": row["channel"], "reason": "shared encounter identity unavailable"})
                continue
            endpoints = {slot: participant_verdict(row.get(slot)) for slot in ("first", "contact", "release")}
            if not row.get("release"):
                endpoints["release"]["verdict"] = "no signed release before the last retained status"
            if not row.get("contact"):
                endpoints["contact"]["verdict"] = row.get("contactBasis") or "contact stage unobserved"
            endpoints.update(pc=pc, role=role, contactBasis=row.get("contactBasis"), decision=row.get("lastDecision"),
                             reason=row.get("reason"), decisionWire=row.get("decisionWire"), decisionPhase=row.get("decisionPhase"),
                             recordedStarts=row.get("nativeStarts"), phases=[participant_verdict(p) for p in row.get("phases", [])])
            if evidence is not None:
                prefix = (pc, int(row["scope"]), victim[-4:], row["owner"], row["channel"])
                for point in endpoints["phases"] + [endpoints["release"]]:
                    wire = int(point.get("wireSerial") or 0)
                    indexes = by_wire.get(prefix + (wire,), [])
                    release = point is endpoints["release"]
                    if release:
                        indexes = [i for i in indexes if phases[i].get("release")]
                    basis = "exact signed channel wire"
                    if release and not indexes and row.get("wireBeforeRelease") and wire:
                        prior = by_wire.get(prefix + (int(row["wireBeforeRelease"]),), [])
                        candidates = [i for i in prior if phases[i].get("release")]
                        if len(candidates) == 1:
                            indexes = candidates
                            basis = "unique paired release on the immediately preceding signed phase"
                    point["writerPhases"] = indexes
                    point["writerEvidence"] = basis if indexes else point.get("reason") or "matching writer output missing"
            actions.setdefault(key, {})["owner" if row["owner"] else "observer"] = endpoints
        for row in trace.get("actors", []):
            drift.append(dict(pc=pc, **row))

    joined = []
    for key, endpoints in sorted(actions.items()):
        victim, channel, role, episode = key
        result = dict(zip(PAIR_TARGET, victim))
        result.update(channel=channel, ownerRole=role, episode=episode, sides=endpoints)
        for side in ("owner", "observer"):
            if side not in endpoints:
                missing_role = role if side == "owner" else ("guest" if role == "host" else "host")
                endpoints[side] = {"missing": f"{missing_role} status unavailable" if missing_role not in sides
                                   else f"no matching {side} receipt for this action"}
        owner_detail = endpoints["owner"]
        owner_points = owner_detail.get("phases", []) + [owner_detail.get(slot, {}) for slot in ("first", "contact", "release")]
        result["damage"] = [{"hitSerial": serial, "phase": hit["phase"], "signedWire": hit["wireSerial"],
                             "ownerPhaseRetained": any(p.get("phase") == hit["phase"] for p in owner_points),
                             "exactOwnerWireRetained": any((p.get("phase"), p.get("wireSerial")) ==
                                                           (hit["phase"], hit["wireSerial"]) for p in owner_points),
                             "hostWrites": host_writes.get((victim, serial))}
                            for serial, hit in sorted(owner_hits.get(key, {}).items())]
        result["sameSignedEndpoints"] = {}
        for name in ("first", "contact", "release"):
            a, b = (endpoints[side].get(name, {}) for side in ("owner", "observer"))
            result["sameSignedEndpoints"][name] = bool(a.get("wireSerial") and
                all(a.get(k) == b.get(k) for k in ("wireSerial", "phase", "move")))
        joined.append(result)
    report = {"build": next(iter(sides.values()))[1], "actions": joined, "unresolvedRoutes": missing_room, "drift": drift,
              "overflow": {pc: {"actionsOrPhases": table.get("overflow", 0), "damage": table.get("damageOverflow", 0)}
                           for pc, _, table, _, _, _ in sides.values()}}
    if any(side[4] is not None for side in sides.values()):
        report.update(writerPhases=phases, combatBits=combat, leaseOccurrences=leases, absorbedExceptionSites=exceptions)
        for pc, _, _, trace, evidence, _ in sides.values():
            if evidence is not None:
                report["overflow"][pc].update({k: evidence.get(k,0) for k in ("lostPhases","lostOwnerFrames","lostCombat")})
                report["overflow"][pc]["leaseOccurrences"] = trace.get("occurrenceOverflow", 0)
    return report


def retained_melee_lines(report):
    lines = [f"{report['build']} | {len(report['actions'])} retained signed actions"]
    for row in report["actions"]:
        where = f"encounter {row['encounter']} occurrence {row['occurrence']} host {row['hostId']} guest {row['guestId']}"
        lines.append(f"{row['channel']} episode {row['episode']} | {where} | {row['ownerRole']} owner")
        for side, detail in row["sides"].items():
            if "missing" in detail:
                lines.append(f"  {side} | {detail['missing']}")
                continue
            def endpoint(point):
                gaps = " ".join(f"{seat}-infected {point[seat + 'ToInfectedM']:.3f} m"
                                for seat in ("physical", "partner") if seat + "ToInfectedM" in point)
                return f"{point['verdict']} {gaps}".strip()
            lines.append(f"  {detail['pc']} {side} | " + " | ".join(
                f"{name} {endpoint(detail[name])}" for name in ("first", "contact", "release")))
            lines.append(f"    decision {detail['decision']} ({detail['reason']}) | "
                         f"native starts recorded {detail['recordedStarts']}")
            for phase in detail["phases"]:
                lines.append(f"    phase {phase['phase']} wire {phase['wireSerial']} move {phase['move']} | {endpoint(phase)}")
            for point in detail["phases"] + [detail["release"]]:
                if "writerPhases" not in point:
                    continue
                points = []
                for index in point["writerPhases"]:
                    writer_phase = report["writerPhases"][index]
                    for mark in ("entry", "firstFull", "release", "firstRefusal"):
                        event = writer_phase.get(mark)
                        if event:
                            verdict = (event.get("comparison") or {}).get("verdict", "native owner sample")
                            points.append(f"{mark} {event['writer']} wire {event['signedWire']} blend {event['blend']} ({verdict})")
                lines.append(f"    signed wire {point.get('wireSerial')} | {point['writerEvidence']} | " + ", ".join(points))
        matches = [name for name, matched in row["sameSignedEndpoints"].items() if matched]
        lines.append("  Matching signed endpoints on both PCs | " + (", ".join(matches) or "none observed"))
        for hit in row["damage"]:
            writes = hit["hostWrites"]
            lines.append(f"  signed phase {hit['phase']} wire {hit['signedWire']} hit {hit['hitSerial']} | " +
                         ("host write unconfirmed" if writes is None else f"authoritative writes {writes}"))
        if not row["damage"]:
            lines.append("  No signed damage receipt joined to this action")
    for item in report["unresolvedRoutes"]:
        lines.append(f"{item['pc']} {item['channel']} episode {item['episode']} | {item['reason']}")
    for row in report["drift"]:
        lines.append(f"{row['pc']} occurrence {row['occurrence']} guest {row['guestId']} generation {row['generation']} | "
                     f"maximum stock-to-host drift {row['maxStockToHostMetres']:.3f} m over {row['driftSamples']} navigation samples")
    for pc, counts in report["overflow"].items():
        for row in report.get("leaseOccurrences", []):
            if row["pc"] != pc:
                continue
            step = row.get("largestRigStep")
            step_text = (f"{step['metres']:.3f} m on {step['from']['frame']} to {step['to']['frame']} by {step['writer']}"
                         if step else "consecutive post-pass rigs missing")
            lines.append(f"{pc} occurrence {row['occurrence']} | longest hold {row['longestHoldStreak']} admission passes | {step_text}")
        for site in report.get("absorbedExceptionSites", {}).get(pc, []):
            lines.append(f"{pc} SEH site {site['site']} | own read {site['guardedRead']} | inside engine {site['insideEngineCall']} | other {site['otherOrUnknown']}")
        if any(counts.values()):
            lines.append(f"{pc} retained journal capacity reached | {counts}")
    return lines


def melee_digest(folder):
    path = folder / "manifest.json"
    manifest = read_json(path) if path.is_file() else {}
    revision = manifest.get("revision")
    build = f"standalone-{revision}" if isinstance(revision, str) and re.fullmatch(r"r[1-9][0-9]*", revision) else None
    selected = None
    if build:
        selected = {}
        for pc in ("PC1", remote_seat(folder)):
            machine = manifest.get("machines", {}).get(pc, {})
            files = None
            if "selectedStatus" in machine:
                files = {row["path"]: row for row in machine["files"]}
            selected[pc] = select_status(folder / pc, build, files)
            if "selectedStatus" in machine and selected[pc][0] != machine["selectedStatus"]:
                raise ValueError(f"{pc} status differs from the session manifest")
    retained = retained_actions(folder, build, selected)
    if retained is not None:
        return retained_melee_lines(retained)
    return legacy_melee_digest(folder, selected)


def legacy_melee_digest(folder, selected=None):
    statuses, traces, pcs = {}, {}, {}
    for pc in ("PC1", remote_seat(folder)):
        status_name, status = selected[pc] if selected is not None else (recording_names.recorded(folder / pc / STATUS).name, None)
        if selected is None:
            status = read_json(folder / pc / status_name)
        if status is None:
            raise ValueError(f"{pc} has no matching session status")
        movement = read_json(folder / pc / recording_names.companion(status_name, MOVEMENT))
        role = status["role"]
        trace = movement["playerMovementTrace"]
        if (role not in {"host", "guest"} or role in statuses or movement["role"] != role
                or trace.get("role", role) != role or movement["build"] != status["build"]):
            raise ValueError("need matching status and movement files from one host and one guest")
        statuses[role], traces[role], pcs[role] = status, trace, pc
    if statuses["host"]["build"] != statuses["guest"]["build"]:
        raise ValueError("host and guest builds differ")
    sessions = {tuple(str(trace.get(field, "")) for field in MELEE_SCOPE[:2]) for trace in traces.values()}
    if len(sessions) != 1 or any(value in {"", "0"} for value in next(iter(sessions))):
        raise ValueError("movement traces must identify the same host and guest boots")
    session = next(iter(sessions))
    bounds = movement_clock_bounds(traces)
    signed = {role: signed_stage_evidence(status) for role, status in statuses.items()}
    episodes = {group: {} for group in MELEE_GROUPS}

    for (channel, identity, phase), by_role in melee_stages(statuses).items():
        if identity[:2] != session:
            continue
        for role, rows in by_role.items():
            events = {"owner-started", "owner-transitioned"} if channel == "player" else (
                {"host-owner-phase"} if role == "host" else {"guest-phase"})
            owner = first_event(rows, events)
            if owner is None:
                continue
            opposite = "guest" if role == "host" else "host"
            observers = by_role.get(opposite, [])
            # Host and guest can originate their own runner contacts.
            if channel == "runner":
                observers = [row for row in observers if row["event"] !=
                             ("host-owner-phase" if opposite == "host" else "guest-phase")]
            elif owner.get("wireSerial"):
                observers = [row for row in observers if not row["event"].startswith("owner-")
                             and (not row.get("wireSerial") or str(row["wireSerial"]) == str(owner["wireSerial"]))]
            expected = move_id(owner["runnerReaction"] if channel == "runner" else owner["move"])
            outcome, local, reason, started, observer = compare_melee(channel, owner, observers)
            if channel == "player" and outcome == "unknown":
                fallback = signed_playback(owner, signed[opposite])
                if fallback:
                    outcome, local, reason, started, observer = fallback
                elif owner.get("wireSerial") and any(row.get("wireSerial") for row in observers):
                    observer = next(row for row in observers if row.get("wireSerial"))
                    outcome, reason = "unconfirmed", observer.get("reason") or observer["event"]
            group = ("Flinches" if channel == "runner" or expected in INFECTED_REACTION_IDS
                     or expected.startswith("infected-hr-") else "Finishers" if is_finisher(expected) else "Player melee")
            key = channel, role, identity
            received = first_event(observers, {"runner-contact-received"}) is not None
            detail = melee_detail(owner, observer, started, expected, local, outcome, reason,
                                  bounds.get(identity[:2]), role, received)
            episodes[group].setdefault(key, []).append((phase, outcome, reason, detail))

            # The observer can retain a native finisher intro while committing
            # the signed infected flinch. Preserve the independent discrepancy.
            intro = first_event([r for r in observers if r.get("reason") == "partner's native finisher intro"],
                                PLAYER_STARTS | PLAYER_CONFIRMATIONS)
            if channel == "player" and group != "Finishers" and intro and is_finisher(move_id(intro.get("localMove"))):
                reason = intro["reason"]
                detail = melee_detail(owner, intro, None, expected, move_id(intro["localMove"]),
                                      "different move", reason, None, role)
                episodes["Finishers"].setdefault(key, []).append((phase, "different move", reason, detail))

    totals, details = [], []
    for group, items in episodes.items():
        count, reasons = Counter(), Counter()
        for (channel, role, identity), stages in sorted(items.items(), key=lambda item: int(item[0][2][-2])):
            outcome = min((stage[1] for stage in stages), key=MELEE_OUTCOMES.index)
            count[outcome] += 1
            disagreements = sorted(stage for stage in stages if stage[1] != "matched")
            if disagreements:
                reasons.update({stage[2] for stage in disagreements})
                host_id, guest_id, episode = identity[-4:-1]
                actor = f"runner targeting P{1 if role == 'host' else 2}" if channel == "runner" else (
                    f"P{1 if role == 'host' else 2}" + (" hit; infected reacts" if group == "Flinches" else ""))
                sides = f"{pcs['guest']} enemy={guest_id} {pcs['host']} enemy={host_id}"
                details.append(f"{group} | {actor} ({pcs[role]} owner) {sides} episode={episode} | "
                               + " || ".join(stage[3] for stage in disagreements))
        totals.append(f"{group} totals | " + " | ".join(
            f"{outcome}={count[outcome]}" for outcome in ("matched", *MELEE_OUTCOMES[:-1])
            if outcome not in {"unconfirmed", "coalesced"} or count[outcome]))
        top = sorted(reasons.items(), key=lambda item: (-item[1], item[0]))[:5]
        totals.append(f"{group} reasons | " + (" | ".join(f"{reason} ({count})" for reason, count in top) or "none"))
    header = f"{statuses['host']['build']} saved session {folder.name} | {pcs['host']}=P1 host {pcs['guest']}=P2 guest"
    room = 40 - 1 - len(totals)
    if len(details) > room:
        details = details[:room - 1] + [f"{len(details) - room + 1} episode lines omitted; totals include them"]
    return [header, *details, *totals]


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("revision", nargs="?", help="Standalone revision, e.g. r159")
    parser.add_argument("--workspace", type=Path, default=ROOT, help="Workspace containing the revision's features directory")
    parser.add_argument("--label", default="", help="Optional note for the digest and manifest")
    parser.add_argument("--melee", action="store_true", help="Compare melee in a saved session")
    parser.add_argument("--startup", action="store_true", help="Join a saved startup WER, archive-open result and observed file holders")
    parser.add_argument("--session", type=Path, help="Saved session folder with PC1 and LAN JSON files")
    parser.add_argument("--host", choices=("LAN", "PC3"), help="Remote host for this collection")
    args = parser.parse_args(argv)
    if args.host and (args.startup or args.melee or args.session):
        parser.error("--host selects a share for collection only")
    if args.startup:
        if not args.session or args.melee or args.revision or args.label:
            parser.error("--startup requires --session and takes no collection arguments")
        try:
            print(json.dumps({seat:startup_archive.correlate(args.session/seat) for seat in ("PC1",remote_seat(args.session))},indent=2))
        except (OSError, ValueError, KeyError, UnicodeError, struct.error) as error:
            print(f"Startup evidence unavailable | {error}",file=sys.stderr)
            return 1
        return 0
    if args.melee:
        if not args.session or args.revision or args.label:
            parser.error("--melee requires --session and takes no collection arguments")
        try:
            for line in melee_digest(args.session):
                print(line)
        except (OSError, ValueError, KeyError, TypeError, IndexError) as error:
            print(short(f"Melee digest unavailable | {error}"), file=sys.stderr)
            return 1
        return 0
    if args.session:
        parser.error("--session requires --melee")
    if not args.revision or not re.fullmatch(r"r[1-9][0-9]*", args.revision):
        parser.error("revision must be in the form r159")
    revisions = list((args.workspace / "features").glob(f"standalone-no-return-????????-{args.revision}"))
    if not revisions:
        revisions = list((args.workspace / "Temp").glob(f"standalone-no-return-????????-{args.revision}"))
    if len(revisions) != 1:
        parser.error(f"expected one feature directory for {args.revision}, found {len(revisions)}")
    if os.name != "nt":
        parser.error("collection requires Windows")

    evidence = revisions[0] / "private-evidence"
    receipt = evidence / "installed-readback.json"
    build = f"standalone-{args.revision}"
    try:
        peer = args.host or "LAN"
        sources = {}
        if peer == "PC3":
            for machine, names in (("PC1", ("installed-PC1.json",)), ("PC3", ("installed-PC3.json", "installed-PC3-manual.json"))):
                candidates = []
                for name in (*names, "installed-readback.json", "installed-pc1-pc2-readback.json"):
                    path = evidence / name
                    if not path.is_file():
                        continue
                    row = read_json(path)
                    if row.get("version") != build:
                        continue
                    if row.get("machine") == machine or machine in row.get("machines", {}):
                        candidates.append((install_time(row["utc"]), path))
                if not candidates:
                    raise ValueError(f"{machine} has no installation receipt for {build}")
                _, sources[machine] = max(candidates)
            receipt = max(sources.values(), key=lambda path: install_time(read_json(path)["utc"]))
        readback = read_json(receipt)
        if readback["version"] != build:
            raise ValueError(f"readback version is {readback['version']}, expected {build}")
        cutoff = install_time(readback["utc"])
        require_local_exit()

        sessions = evidence / "sessions"
        sessions.mkdir(exist_ok=True)
        now = datetime.now(timezone.utc)
        folder = sessions / now.strftime("%Y%m%dT%H%M%S%fZ")
        with tempfile.TemporaryDirectory(prefix=".collect-", dir=sessions) as staging:
            staging = Path(staging)
            lan = collect_lan(staging / peer, cutoff, peer)
            if lan["state"] == "refused":
                raise GameRunning(lan["reason"])
            if lan["state"] != "collected" and (staging / peer).exists():
                shutil.rmtree(staging / peer)
            require_local_exit()
            pc1 = collect(PC1, staging / "PC1", cutoff, True, lambda: None)
            machines = {"PC1": pc1, peer: lan}
            lines = digest(args.revision, args.label, folder, staging, machines, build, args.workspace, args.host)
            manifest = {
                "revision": args.revision, "collectedUtc": now.isoformat(), "label": args.label,
                "installedUtc": readback["utc"], "installedReadback": receipt.relative_to(args.workspace).as_posix(),
                "machines": machines, "digest": lines, "remoteMachine": peer,
                "installedReceipts": {k: p.relative_to(args.workspace).as_posix() for k, p in sources.items()},
            }
            (staging / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
            staging.rename(folder)
        for line in lines:
            print(line)
        return 0 if pc1["files"] or lan.get("files") else 1
    except (GameRunning, OSError, ValueError, KeyError) as error:
        print(short(f"Collection refused | {error}"), file=sys.stderr)
        return 1


if __name__ == "__main__":
    if len(sys.argv) in (4, 5) and sys.argv[1] == "--lan-worker":
        lan_worker(Path(sys.argv[2]), float(sys.argv[3]), sys.argv[4] if len(sys.argv) == 5 else "LAN")
    else:
        sys.exit(main())
