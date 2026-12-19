# SPDX-License-Identifier: GPL-3.0-only
"""Exercise the existing helper only against isolated fixture processes."""
import ctypes
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import zipfile

from freeze_ring import decode
from evidence.partner_motion import receipt as read_exit


def check_dump(data, kind):
    header, _, count, directory, _, _, flags = struct.unpack_from("<6IQ", data)
    assert header == 0x504D444D and not flags and len(data) < 256 * 1024
    read = ctypes.WinDLL("Dbghelp.dll").MiniDumpReadDumpStream
    pointer = ctypes.c_void_p
    read.argtypes = [pointer, ctypes.c_ulong, ctypes.POINTER(pointer),
                     ctypes.POINTER(pointer), ctypes.POINTER(ctypes.c_ulong)]
    buf = ctypes.create_string_buffer(data)
    streams = {}
    for i in range(count):
        stream, length, offset = struct.unpack_from("<III", data, directory + 12 * i)
        assert offset + length <= len(data)
        entry, content, size = pointer(), pointer(), ctypes.c_ulong()
        assert read(buf, stream, ctypes.byref(entry), ctypes.byref(content), ctypes.byref(size))
        assert size.value == length and content.value == ctypes.addressof(buf) + offset
        streams[stream] = offset
    expected = {3, 4, 7, 10}
    assert count == len(expected) and set(streams) == expected
    threads, = struct.unpack_from("<I", data, streams[3])
    assert 0 < threads <= 16
    for i in range(threads):
        thread = streams[3] + 4 + 48 * i
        assert struct.unpack_from("<QII", data, thread + 24) == (0, 0, 0)
        size, context = struct.unpack_from("<II", data, thread + 40)
        assert context + size <= len(data)
        # AMD64 CONTEXT retains only ContextFlags and the synthetic control PC.
        raw = bytearray(data[context:context + size])
        pc, = struct.unpack_from("<Q", raw, 248)
        raw[48:52] = bytes(4)
        raw[248:256] = bytes(8)
        assert not any(raw)
    if kind == "crash":
        assert threads == 1 and pc and b"unconfirmed" in data[streams[10]:]


def exercise(build, root, kind):
    folder = root / kind
    folder.mkdir()
    runner = "standalone-tests.exe"
    for name in (runner, "NoReturnFreezeCapture-r206.exe"):
        shutil.copyfile(build / name, folder / name)
    (folder / "NoReturnStandalone.ini").write_text(
        "[NoReturnStandalone]\nCrashUpload=1\nCrashUploadDsn=\nUser=PrivateFixture\nEnemyCopyMotion=hybrid\n")
    child = subprocess.run([str(folder / runner), "report-child", kind], cwd=folder, timeout=35)
    assert child.returncode == {"crash": 0xC0000005, "negative": 0xFFFFFFFF}.get(kind, 0)
    # The helper runs out of process. Windows keeps its image in use until exit.
    helper = folder / "NoReturnFreezeCapture-r206.exe"
    deadline = time.monotonic() + 20
    while True:
        try:
            helper.unlink()
            break
        except PermissionError:
            if time.monotonic() >= deadline:
                raise
            time.sleep(0.1)
    assert decode(next(p for p in folder.glob("*.bin") if not p.name.endswith(".exit.bin")))
    receipt, = folder.glob("*.exit.bin")
    raw = receipt.read_bytes()
    assert len(raw) == 4056 and struct.unpack_from("<Q", raw)[0] == 0x3454495845524e
    fields = struct.unpack_from("<29Q", raw)
    assert fields[14:16] == (1, child.returncode) and fields[25]
    if kind != "freeze":
        assert fields[17] == 0xc0000005
    assert fields[21:24] == ((1, 1, 1) if kind == "crash" else (0, 0, 0))
    assert struct.unpack_from("<Q", raw, 2312)[0] == 0
    reports = list((folder / "NoReturnCrashReports").glob("*.zip"))
    assert len(reports) == (0 if kind in ("normal", "negative") else 1)
    if not reports:
        return
    report, = reports
    assert report.with_suffix(".state").exists() and not report.with_suffix(".partial").exists()
    # Upload=1 without a DSN must never enqueue the incident.
    state = report.with_suffix(".state").read_bytes()
    assert len(state) == 336 and struct.unpack_from("<III", state, 320) == (1, 0, 0)
    with zipfile.ZipFile(report) as archive:
        assert archive.testzip() is None
        assert set(archive.namelist()) == {"report.dmp", "report.json", "settings.ini", "status.json", "trace.json"}
        meta = json.loads(archive.read("report.json"))
        assert meta["event"] == ("abnormal-exit" if kind == "crash" else kind)
        assert not meta["confirmedFatal"]
        assert meta["exitCode"] == (0xC0000005 if kind == "crash" else None)
        assert "workerExceptionHint" not in meta
        assert b"CrashUpload" not in archive.read("settings.ini")
        local = json.loads(reports[0].with_suffix(".local.json").read_bytes())
        assert local == {"iniUploadEnabledAndDsnPresentAtSave": False, "queuedAtCapture": False,
                         "exitCode": 0xC0000005 if kind == "crash" else 0}
        if kind == "crash":
            assert "unconfirmed" in meta["evidence"] and meta["exception"] == 0xC0000005
        assert meta["gameSha256"] == "a" * 64 and meta["pluginSha256"] == "b" * 64
        assert b"PrivateFixture" not in archive.read("settings.ini")
        assert b"EnemyCopyMotion=hybrid" in archive.read("settings.ini")
        status = json.loads(archive.read("status.json"))
        assert status["role"] == "host" and status["encounterSequence"] == 4
        assert json.loads(archive.read("trace.json"))[-1]["op"] == "vm-callback"
        check_dump(archive.read("report.dmp"), kind)
    if kind == "freeze":
        snapshots = list(folder.glob("*.json"))
        assert len(list(folder.glob("*.dmp"))) == len(snapshots) == 2
        assert all(json.loads(path.read_bytes())["dumpClosed"] for path in snapshots)


def exit_case(build, root, kind):
    folder = root / ("exit-" + kind)
    folder.mkdir()
    for name in ("standalone-tests.exe", "NoReturnFreezeCapture-r206.exe", "exit-caller.dll"):
        shutil.copyfile(build / name, folder / name)
    if kind == "close":
        # Genuine completed v4 layouts with different launch identities.
        for birth in range(1, 15):
            raw = bytearray(4056)
            struct.pack_into("<3Q", raw, 0, 0x3454495845524e, 17, birth)
            struct.pack_into("<Q", raw, 25 * 8, 1 if birth != 14 else 0)
            (folder / f"NoReturnStandalone.freeze.17.{birth}.exit.bin").write_bytes(raw)
        (folder / "unrelated.exit.bin").write_bytes(b"private")
    with subprocess.Popen([str(folder / "standalone-tests.exe"), "exit-child", kind],
                          cwd=folder, stdout=subprocess.PIPE) as child:
        if kind == "external":
            assert child.stdout.readline().strip() == b"ready"
            child.kill()
        assert child.wait(timeout=30) == (0xc0000005 if kind == "unhandled" else 1), (kind, child.returncode)
    deadline = time.monotonic() + 25
    while True:
        try:
            (folder / "NoReturnFreezeCapture-r206.exe").unlink()
            break
        except PermissionError:
            if time.monotonic() >= deadline:
                raise
            time.sleep(0.1)
    path, = folder.glob(f"NoReturnStandalone.freeze.{child.pid}.*.exit.bin")
    r = read_exit(path.read_bytes())
    assert r["finished"] and r["channelReady"] and r["exitCode"] == child.returncode
    assert r["gameTick"] and (r["scene"], r["encounter"], r["down"]) == ("encounter", 7, True)
    assert r["heartbeat"] and r["privateBytes"] and r["workingSetBytes"] and r["freeCommitBytes"]
    assert r["eligible"] == (kind == "unhandled")
    calls = r["selfTermination"]
    if kind in ("close", "quit", "unhandled"):
        faults = [x for x in r["exceptions"] if x.get("address") == 0x1234]
        assert len(faults) == 1 and faults[0]["access"] == ("read" if kind == "unhandled" else "write")
        fault = faults[0]
        assert fault["label"] == "first chance, unconfirmed" and fault["module"] == "standalone-tests.exe"
        assert fault["tick"] and fault["pc"] and fault["offset"] and fault["thread"]
    if kind in ("close", "quit"):
        assert r["messageTick"] and r["message"] == ("WM_CLOSE" if kind == "close" else "WM_QUIT")
        assert r["observations"] == "window close or quit observed"
    if kind in ("close", "quit", "direct", "module", "orderly"):
        assert len(calls) == 1 and not r["outsidePossible"], (kind, calls)
        call, = calls
        assert call["api"] == ("TerminateProcess" if kind in ("direct", "module") else "ExitProcess")
        assert call["code"] == 1 and call["thread"] and call["tick"] and call["offset"] and call["pc"]
        assert call["module"] == ("exit-caller.dll" if kind in ("module", "orderly") else "standalone-tests.exe")
        if kind in ("direct", "module", "orderly"):
            assert not r["messageTick"] and r["observations"].startswith("self-termination")
    if kind == "external":
        assert r["outsidePossible"] and not calls and not r["messageTick"] and not r["exceptions"]
    if kind == "close":
        assert len(list(folder.glob("NoReturnStandalone.freeze.*.exit.bin"))) == 13
        assert (folder / "NoReturnStandalone.freeze.17.14.exit.bin").exists()
        assert not (folder / "NoReturnStandalone.freeze.17.2.exit.bin").exists()
        assert (folder / "unrelated.exit.bin").read_bytes() == b"private"
    if kind == "unhandled":
        assert not r["outsidePossible"] and r["observations"] == "Windows fault or crash exit code"
    else:
        assert not list((folder / "NoReturnCrashReports").glob("*.zip"))
    print("PASS r624", kind, r["exitCode"], r["observations"], [c["module"] for c in calls])


if __name__ == "__main__":
    output = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(dir=output, prefix="crash-tests-") as scratch:
        base = Path(scratch)
        subprocess.run([str(output / "standalone-tests.exe"), "crash-reports", str(base / "unit")],
                       cwd=base, check=True, timeout=75)
        for kind in ("close", "quit", "unhandled", "module", "orderly", "direct", "external"):
            exit_case(output, base, kind)
        for event in ("normal", "negative", "crash", "freeze"):
            exercise(output, base, event)
            print(f"PASS report helper {event} exit and evidence")
