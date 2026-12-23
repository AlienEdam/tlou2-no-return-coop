"""Collect two launches of the same PID and retain the current pair as the primary reports."""
import hashlib
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import session_digest as digest
import partner_motion
import struct


class SnapshotCollection(unittest.TestCase):
    def test_legacy_and_current_collections(self):
        with tempfile.TemporaryDirectory() as folder, patch.object(digest, "require_local_exit"):
            root = Path(folder)
            source, dest = root / "input", root / "saved"
            source.mkdir()
            expected = {}
            for stem, build, birth in (("NoReturnStandalone", "previous", 100), ("NoReturnCoop", "current", 200)):
                for suffix in ("status.json", "movement.json", "rescue-speech.json", "trace.17.200.bin",
                               "writer.17.200.json", "recovery.17.200.json", "shield.v2.17.200.bin",
                               "human-continuity.v2.17.200.bin", "combat-history.v1.17.200.jsonl"):
                    name = stem + "." + suffix
                    data = json.dumps(dict(build=build, processCreationFiletime=birth)).encode()
                    (source / name).write_bytes(data)
                    expected[name] = hashlib.sha256(data).hexdigest()
            (source / "NoReturnOther.trace.17.200.bin").touch()
            result = digest.collect(source, dest, 0, False, lambda: None)
            self.assertEqual(result["warnings"], [])
            files = {row["path"]: row for row in result["files"]}
            self.assertEqual({name: row["sha256"] for name, row in files.items()}, expected)
            for stem, build in (("NoReturnStandalone", "previous"), ("NoReturnCoop", "current")):
                name, _ = digest.select_status(dest, build, files)
                self.assertEqual(name, stem + ".status.json")
                self.assertEqual(digest.recording_names.companion(name, digest.MOVEMENT), stem + ".movement.json")
                self.assertEqual(files[stem + ".trace.17.200.bin"]["kind"], "meleeTrace")
            files[digest.STATUS]["afterInstall"] = False
            self.assertEqual(digest.select_status(dest, "current", files), (None, None))

    def test_birth_and_selection_streams(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            source = root / "saved"
            source.mkdir()
            payload = b'{"marker":777}\n'
            for kind in ("wave-gate", "spawn-choice"):
                name = "NoReturnCoop." + kind + ".17.300.jsonl"
                (source / name).write_bytes(payload)
                (source / (name + ".tmp")).touch()
                (source / name.replace(".17.", ".x.")).touch()
            found = {}
            for item, relative in digest.crash_files(source, False, 0, lambda: None, self.fail):
                record = digest.copy_evidence(item, root / "copy", relative, 0, lambda: None, True)
                self.assertEqual((root / "copy" / relative).read_bytes(), payload)
                self.assertEqual(record["sha256"], hashlib.sha256(payload).hexdigest())
                found[record["kind"]] = record["processId"], record["processCreationFiletime"]
            self.assertEqual(found, {"waveGate": (17, 300), "spawnChoice": (17, 300)})

    def test_exit_waits_and_times(self):
        data = bytearray(2312)
        def field(name, value):
            struct.pack_into("<Q", data, 8 * partner_motion.EXIT.index(name), value)
        field("magic", 0x3254495845524e)
        row = partner_motion.receipt(data)
        self.assertEqual(row["waitStatus"], "unconfirmed")
        self.assertIsNone(row["exitCode"])
        field("finished", 1)
        field("secondWait", 0xffffffff)
        field("exitTime", 500)
        struct.pack_into("<4Q", data, 2280, 900, 2, 5, 6)
        row = partner_motion.receipt(data)
        self.assertEqual((row["waitStatus"], row["secondWaitStatus"]), ("signalled", "failed"))
        self.assertEqual((row["timeError"], row["secondWaitError"]), (5, 6))
        self.assertIsNone(row["exitUTC"])
        self.assertTrue(row["observedUTC"])
        field("secondWait", 0)
        field("codeRead", 2)
        self.assertIsNone(partner_motion.receipt(data)["exitCode"])
        field("codeRead", 1)
        struct.pack_into("<4Q", data, 2280, 900, 1, 0, 0)
        row = partner_motion.receipt(data)
        self.assertEqual(row["exitCode"], 0)
        self.assertTrue(row["exitUTC"])
        self.assertNotEqual(row["exitUTC"], row["observedUTC"])
        field("magic", 0x3354495845524e)
        row = partner_motion.receipt(data + struct.pack("<4Q", 0xc0000005, 0x1246244, 1, 0))
        self.assertEqual((row["exitCode"], row["unhandledCode"], row["unhandledOffset"],
                          row["unhandledImage"], row["eventError"]), (0, 0xc0000005, 0x1246244, 1, 0))
        with self.assertRaises(ValueError):
            partner_motion.receipt(data)
        field("magic", 0x3154495845524e)
        self.assertIsNone(partner_motion.receipt(data[:2280])["exitUTC"])

    def test_motion_warnings_on_both_seats(self):
        with tempfile.TemporaryDirectory() as folder, patch.object(digest, "require_local_exit"), \
                patch.dict(digest.os.environ, {}, clear=True):
            root = Path(folder)
            for seat, local in (("PC1", True), ("PC3", False)):
                source, destination = root / seat, root / "out" / seat
                source.mkdir()
                for stem in (digest.STATUS, digest.MOVEMENT):
                    (source / stem).write_text("{}")
                prefix = "NoReturnCoop.partner-input.17.300.motion-"
                expected = {}
                for binary in ("partner-input.17.300.motion.bin", "freeze.17.300.exit.bin"):
                    (source / ("NoReturnCoop." + binary)).write_bytes(b"private")
                for index in range(1, 9):
                    name = f"{prefix}{index}.jsonl"
                    body = (json.dumps({"seat": seat, "window": index}) + "\n").encode()
                    (source / name).write_bytes(body)
                    expected[name] = body
                for suffix in ("0.jsonl", "x.jsonl", "1.jsonl.tmp"):
                    (source / (prefix + suffix)).touch()
                stale = source / "NoReturnCoop.partner-input.17.200.motion-1.jsonl"
                stale.touch()
                digest.os.utime(stale, (100, 100))
                (source / "nested").mkdir()
                (source / "nested" / (prefix + "1.jsonl")).touch()
                result = digest.collect(source, destination, 200, local, lambda: None)
                self.assertEqual(result["warnings"], [])
                files = [r for r in result["files"] if r.get("kind") == "motionWarning"]
                self.assertEqual(len(result["files"]), 12)
                for kind in ("partnerMotion", "exitReceipt"):
                    row, = [r for r in result["files"] if r.get("kind") == kind]
                    self.assertEqual((row["processId"], row["processCreationFiletime"]), (17, 300))
                    self.assertEqual((destination / row["path"]).read_bytes(), b"private")
                self.assertEqual({r["path"] for r in files}, set(expected))
                for r in files:
                    data = expected[r["path"]]
                    self.assertEqual((r["processId"], r["processCreationFiletime"]), (17, 300))
                    self.assertEqual(r["window"], json.loads(data)["window"])
                    self.assertEqual(r["sha256"], hashlib.sha256(data).hexdigest())
                    self.assertEqual((destination / r["path"]).read_bytes(), data)

    def test_rescue_speech(self):
        with tempfile.TemporaryDirectory() as folder, patch.object(digest, "require_local_exit"):
            root = Path(folder)
            source = root / "source"
            source.mkdir()
            current = "NoReturnCoop.rescue-speech.json"
            rotated = "NoReturnCoop.rescue-speech.17.300.json"
            for name in (digest.STATUS, digest.MOVEMENT, current, rotated, current + ".tmp"):
                (source / name).write_bytes(b"{}")
            result = digest.collect(source, root / "out", 0, False, lambda: None)
            rows = {r["path"]: r for r in result["files"]}
            self.assertEqual(set(rows), {digest.STATUS, digest.MOVEMENT, current, rotated})
            self.assertEqual(rows[current]["kind"], "rescueSpeech")
            self.assertEqual(rows[rotated]["processCreationFiletime"], 300)
            self.assertEqual((root / "out" / current).read_bytes(), b"{}")

    def test_relaunch(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            source, destination = root / "source", root / "collected"
            source.mkdir()
            expected = {}
            for stem in (digest.STATUS, digest.MOVEMENT):
                for birth in (100, 200, None):
                    name = stem.replace(".json", f".17.{birth}.json") if birth else stem
                    data = json.dumps({"processId": 17, "processCreationFiletime": birth or 300}).encode()
                    (source / name).write_bytes(data)
                    expected[name] = hashlib.sha256(data).hexdigest()
            (source / "NoReturnCoop.status.17.invalid.json").touch()
            # All inputs are disposable. Avoid checking any machine running a game.
            with patch.object(digest, "require_local_exit"):
                result = digest.collect(source, destination, 0, False, lambda: None)
            self.assertEqual(result["warnings"], [])
            self.assertEqual({r["path"]: r["sha256"] for r in result["files"]}, expected)
            self.assertCountEqual([r["kind"] for r in result["files"] if "kind" in r],
                                  ["statusSnapshot", "movementSnapshot"] * 2)
            for report in result["files"]:
                if "kind" in report:
                    self.assertEqual(report["processId"], 17)
                    self.assertIn(report["processCreationFiletime"], (100, 200))
            self.assertFalse(any("firstError" in r for r in result["files"]))

    def test_build_matched_status_reaches_every_digest_reader(self):
        expected = "standalone-r339"
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            session = root / "saved"
            machines = {}
            snapshots = {}
            def write(seat, name, build, role, after_install=True):
                path = session / seat / name
                path.parent.mkdir(parents=True, exist_ok=True)
                payload = {"build": build, "role": role, "enemies": {"wholePairedActions": {}}}
                path.write_text(json.dumps(payload), encoding="utf-8")
                machines[seat]["files"].append({"path": name, "modifiedUtc": "2026-12-08", "afterInstall": after_install})
                snapshots[path] = path.read_bytes()
            for seat, role in (("PC1", "guest"), ("LAN", "host")):
                machines[seat] = {"state": "collected", "warnings": [], "files": []}
                write(seat, digest.STATUS, "standalone-r327", "host")
                for pid, creation, build in [(17, 90, expected), (6612, 1000, expected),
                                              (99, 2000, "standalone-r320"), (0, 3000, expected)]:
                    write(seat, f"NoReturnCoop.status.{pid}.{creation}.json", build, role)
            chosen = "NoReturnCoop.status.6612.1000.json"
            lines = digest.digest("r339", "", session, session, machines, expected, root, host="LAN")
            for seat in machines:
                self.assertEqual(machines[seat]["selectedStatus"], chosen)
                self.assertTrue(any(line.startswith(seat + " ") and chosen in line for line in lines))
            self.assertTrue((session / "paired-actions.json").is_file())
            manifest = {"revision": "r339", "machines": machines}
            (session / "manifest.json").write_text(json.dumps(manifest), encoding="utf-8")
            # An extra matching report copied into the archive later cannot replace its recorded source.
            extra = session / "PC1" / "NoReturnCoop.status.55.2100.json"
            extra.write_text(json.dumps({"build": expected, "role": "host", "enemies": {"wholePairedActions": {}}}))

            self.assertEqual(digest.melee_digest(session), digest.retained_melee_lines(digest.read_json(session / "paired-actions.json")))
            self.assertTrue(all(p.read_bytes() == original for p, original in snapshots.items()))
            # The main report is ranked by its own creation time against the snapshots.
            main = session / "PC1" / digest.STATUS
            main.write_text(json.dumps({"build": expected, "role": "guest", "processCreationFiletime": 5000}), encoding="utf-8")
            self.assertEqual(digest.select_status(session / "PC1", expected)[0], digest.STATUS)
            main.write_text(json.dumps({"build": expected, "role": "guest", "processCreationFiletime": 10}), encoding="utf-8")
            self.assertEqual(digest.select_status(session / "PC1", expected)[0], "NoReturnCoop.status.55.2100.json")
            files = {row["path"]: row for row in machines["LAN"]["files"]}
            files[chosen]["afterInstall"] = False
            self.assertEqual(digest.select_status(session / "LAN", expected, files)[0],
                             "NoReturnCoop.status.17.90.json")
            self.assertEqual(digest.select_status(session / "LAN", "standalone-r999", files), (None, None))

    def test_enemy_motion_file(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder)
            src=root/"NoReturnCoop.enemy-motion.17.200.jsonl"
            src.write_bytes(b'{}\n')
            self.assertIn((src,Path(src.name)),list(digest.crash_files(root,False,0,lambda:None,lambda e:None)))
            r=digest.copy_evidence(src,root/"saved",Path(src.name),0,lambda:None,True)
            self.assertEqual((r["kind"],r["processId"],r["processCreationFiletime"]),("enemyMotion",17,200))

    def test_player_traversal_journal(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            path = root/"NoReturnCoop.player-traversal.17.200.jsonl"
            path.write_bytes(b'{"v":1}\n')
            self.assertIn((path,Path(path.name)),list(digest.crash_files(root,False,0,lambda:None,lambda e:None)))
            row = digest.copy_evidence(path,root/"saved",Path(path.name),0,lambda:None,True)
            self.assertEqual((row["kind"],row["processId"],row["processCreationFiletime"]),("playerTraversal",17,200))

    def test_unattributed_legacy_snapshot(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            source = root / "NoReturnCoop.status.0.500.json"
            source.write_bytes(b'{"build":"legacy"}')
            report = digest.copy_evidence(source, root / "copy", Path(source.name), 0, lambda: None, True)
            self.assertIsNone(report["processId"])
            self.assertEqual(report["previousWriteFiletime"], 500)
            self.assertNotIn("processCreationFiletime", report)


if __name__ == "__main__":
    unittest.main()
