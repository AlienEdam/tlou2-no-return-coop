"""Run real exiting processes, then collect their status files from disposable directories."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from unittest.mock import patch
import session_digest as collector


def verify(executable, root):
    for quit_mode, code in (("direct", 37), ("return", 37), ("self-success", 0), ("self-failure", 1)):
        folder = root / ("stalled-" + quit_mode)
        folder.mkdir()
        (folder / "offline.ini").write_text("[NoReturnCoop]\nStatusReport=0\n")
        with subprocess.Popen([executable, folder, "stalled", quit_mode],
                              stdin=subprocess.PIPE, stdout=subprocess.PIPE) as child:
            assert child.stdout.readline().strip() == b"writer entered"
            # Time forwarding only after the sleeping writer is in flight.
            child.stdin.write(b"q\n")
            child.stdin.flush()
            assert child.wait(timeout=3) == code, (quit_mode, child.returncode)
        assert not (folder / "completed.txt").exists()
        print(f"PASS r810 quiet status {quit_mode} forwards exit with a stalled writer")
    for pairing in ("paired", "still-connected"):
        for quit_mode in ("direct", "return", "self-success"):
            folder = root / (pairing + "-" + quit_mode)
            folder.mkdir()
            (folder / "offline.ini").write_text("[NoReturnCoop]\nStatusReport=0\n")
            (folder / collector.MOVEMENT).write_text("{}")
            # Model relaunch after a previous quiet terminal. Rotate must leave
            # the older launch collectible and assign the canonical name anew.
            older = folder / "NoReturnCoop.status.17.23.json"
            older.write_text('{"processId":17,"processCreationFiletime":23,"build":"old"}')
            (folder / collector.STATUS).hardlink_to(older)
            child = subprocess.Popen([executable, folder, pairing, quit_mode])
            assert child.wait(timeout=20) == (0 if quit_mode == "self-success" else 37)
            assert (folder / "completed.txt").read_text() == "1", folder
            named, = folder.glob(f"NoReturnCoop.status.{child.pid}.*.json")
            assert json.loads(older.read_bytes())["build"] == "old"
            assert named.samefile(folder / collector.STATUS)
            # Only fixture folders are collected.
            with patch.object(collector, "require_local_exit"):
                record = collector.collect(folder, folder / "collected", 0, False, lambda: None)
            assert not record["warnings"], record
            document = json.loads(named.read_bytes())
            files = {row["path"]: row for row in record["files"]}
            selected, parsed = collector.select_status(folder / "collected", document["build"], files)
            assert selected in (collector.STATUS, named.name) and parsed == document
            assert document["processId"] == child.pid
            assert named.name == f'NoReturnCoop.status.{child.pid}.{document["processCreationFiletime"]}.json'
            assert document["role"] == ("host" if pairing == "paired" else "guest")
            assert document["encounterSequence"] == 42 and "downAndRevive" in document
            print(f"PASS quiet status {pairing} {quit_mode}: one write, collected {named.name}")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        verify(Path(sys.argv[1]).resolve(), Path(temp))
