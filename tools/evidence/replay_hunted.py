"""Extract signed births, final native rosters and visibility samples from a collected paired session."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import recording_names


def read(path):
    return json.loads(path.read_bytes())


def replay(session, output):
    manifest = read(session / "manifest.json")
    seats = {}
    verified = 0
    for seat, machine in manifest["machines"].items():
        for item in machine["files"]:
            path = session / seat / Path(item["path"]).name
            data = path.read_bytes()
            if len(data) != item["bytes"] or sha256(data).hexdigest() != item["sha256"]:
                raise ValueError(f"Collector readback differs for {seat}/{path.name}")
            verified += 1
        status = read(recording_names.recorded(session / seat / "NoReturnCoop.status.json"))
        wave = status["enemies"]["waveSpawnOrder"]
        role = "host" if wave["host"] else "guest"
        if role in seats:
            raise ValueError("Ambiguous recorded roles")
        seats[role] = (seat, status, wave)
    _, host, hw = seats["host"]
    guest_seat, guest, gw = seats["guest"]
    scope_fields = ("hostBoot", "guestBoot", "run", "encounter")
    scope = [hw[k] for k in scope_fields]
    if scope != [gw[k] for k in scope_fields]:
        raise ValueError("Different signed rooms")
    def key(row):
        return int(str(row["spawner"]), 0), row["occurrence"]
    hr = {key(r): r for r in host["enemies"]["roster"]["list"]}
    gr = {key(r): r for r in guest["enemies"]["roster"]["list"]}
    by_slot = {r["serial"]: r for r in hw["records"]}
    movement = read(recording_names.recorded(session / guest_seat / "NoReturnCoop.movement.json"))["playerMovementTrace"]
    times = sorted((tick, row[index]) for name, index in (("owners", 2), ("receivers", 4))
                   for tick, row in zip(movement["sampleUptimeMs"][name], movement[name]))
    rows, lines = [], [" ".join(map(str, scope))]
    for g in gw["records"]:
        b = by_slot[g["serial"]]
        if any(b[k] != g[k] for k in ("hostId", "spawner", "occurrence", "location", "point", "archetype", "nativeClass")):
            raise ValueError("Different signed birth")
        hk = hr[key(b)]
        if int(hk["id"], 0) != b["hostId"]:
            raise ValueError("Host roster identity differs")
        seat = gr.get(key(b))
        if (int(seat["id"], 0) if seat else 0) != g["guestId"]:
            raise ValueError("Guest roster identity differs")
        check = g["mismatchAt"]
        lo = max((t for t in times if t[0] < check), default=None)
        hi = min((t for t in times if t[0] > check), default=None)
        rows.append(dict(slot=b["serial"], occurrence=b["occurrence"], spawner=b["spawner"], hostState=hk["state"],
                         guestState=seat["state"] if seat else None, guestId=g["guestId"], stockId=g["stockConstructorId"],
                         constructorTick=g["stockReturnedAt"] or None, lastMismatch=check or None,
                         mismatchFrameBounds=[lo[1], hi[1]] if lo and hi else None))
        lines.append(" ".join(map(str, [b["serial"], b["spawner"], b["occurrence"], b["location"], b["hostId"],
            b["nativeClass"], b["nativeSourceId"], b["archetype"], *b["point"], g["stockConstructorId"],
            g["expectedGeneration"], g["stockReturnedAt"], check, g["guestId"], int(hk["state"] == "dead")])))
    visibility = []
    for receipt in guest["enemies"]["renderedStageReceipts"]:
        for moment, sample in receipt.items():
            if not isinstance(sample, dict):
                continue
            infected = sample.get("infected") or {}
            if infected.get("objectVisible") is False and infected.get("activeViews") and infected.get("viewMask") == 0:
                visibility.append(dict(wire=receipt["wireSerial"], moment=moment, id=infected["id"],
                                       generation=infected["generation"], frame=infected["renderFrame"]))
    result = dict(revision=manifest["revision"], collectorFiles=verified, signedRoom=scope, births=rows,
                  hostDeaths=sum(r["hostState"] == "dead" for r in rows),
                  guestDeaths=sum(r["guestState"] == "dead" for r in rows), hiddenDraws=visibility,
                  savedSettings={role: status["encounterScaling"] for role, (_, status, _) in seats.items()},
                  recordedLiveSettings=None)
    output.mkdir(parents=True, exist_ok=True)
    (output / "births.tsv").write_text("\n".join(lines) + "\n", encoding="ascii")
    (output / "archive.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(f"{verified} collector files, {len(rows)} signed births, {len(gr)} guest bindings, "
          f"{result['hostDeaths']}/{result['guestDeaths']} recorded host/guest native deaths")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("session", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    replay(args.session, args.output)
