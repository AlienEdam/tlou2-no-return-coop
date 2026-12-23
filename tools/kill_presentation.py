"""Join observed physical kills to the other seat's archived local death and stage receipts."""
import argparse
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[0]))
import recording_names

LIFE = ("hostBoot", "guestBoot", "run", "encounter", "spawner", "occurrence", "hostId", "guestId")
STAGE = ("hostBoot", "guestBoot", "run", "encounter", "hostId", "guestId", "episode", "phase")


def identity(row, fields):
    try:
        return tuple(int(row[field]) for field in fields)
    except (KeyError, ValueError, TypeError):
        return None


def unique(rows):
    return rows[0] if len(rows) == 1 else {}


def analyze(owner, observer):
    dispatches = owner["infectedLethalBlows"]["dispatches"]["rows"]
    observer_blows = observer["infectedLethalBlows"]
    roster = observer["enemies"]["roster"]
    result = []
    for physical in dispatches:
        if not (physical["physical"] and physical["hpBefore"] > 0 and physical["hpAfter"] == 0):
            continue
        life = identity(physical, LIFE)
        if life is None:
            raise ValueError("Physical kill lacks its signed life")

        def matches(rows):
            return [r for r in rows if identity(r, LIFE) == life]

        settles = matches(roster["deathSettlements"]["rows"])
        settle = unique(settles)
        notices = matches(roster["guestDeathNotices"])
        notice = unique([r for r in notices if r.get("received")])
        pages = matches(roster["hostDeathPages"]["rows"])
        page = unique([r for r in pages if r.get("received")])
        tick = settle.get("noticeTick") or notice.get("firstTick") or page.get("firstTick")
        cause = physical["cause"]
        stock = [r for r in matches(observer_blows["dispatches"]["rows"])
                 if not r["physical"] and r["cause"] == cause and r["zeroHp"]]
        terminal = unique([r for r in matches(observer_blows["terminalFinishers"]["rows"])
                           if cause == 4 and r["hit"] and r["wire"] and r["episode"]])
        # Decisions carry a signed episode/phase/wire but omit the spawner. Require
        # a unique terminal life carrying that same signed identity in this session.
        decision = {}
        if terminal:
            signed = identity(terminal, STAGE)
            lives = {identity(r, LIFE) for r in observer_blows["terminalFinishers"]["rows"]
                     if identity(r, STAGE) == signed and r["wire"] == terminal["wire"] and r["hit"]}
            if lives == {life}:
                decision = unique([r for r in observer["enemies"]["signedStageDecisions"]
                                   if identity(r, STAGE) == signed and r["wireSerial"] == terminal["wire"]])
        arrived = decision.get("arrival")
        started = decision.get("branch") == "started"
        start = decision.get("tick") if started else None
        branch = decision.get("branch")
        resolution = ("started" if started else "refused" if branch == "preserved"
                      else "unmeasured")
        if terminal and terminal.get("events", {}).get("stockEntry") and stock:
            path = "terminal finisher stock entry"
        elif stock:
            path = "nonphysical stock entry"
        elif settle.get("deadTick") and not settle.get("issuedTick"):
            path = "death observed without settlement issue tick"
        else:
            path = "unmeasured"
        # These status formats have no timestamped second-reaction or death-animation signal.
        # A selector call or a zero clip ID cannot fill either field.
        result.append(dict(life=dict(zip(LIFE, life)), ownerRole=owner["role"], cause=cause,
                           observerGeneration=terminal.get("generation") or settle.get("generation")
                           or unique(stock).get("generation"),
                           ownerZeroTick=physical["tick"], observerNoticeTick=tick, path=path,
                           stockZeroEntries=len(stock), stageWire=terminal.get("wire"),
                           stageArrivalTick=arrived, stageDecisionTick=decision.get("tick"),
                           finalStageResult=resolution, stageReason=decision.get("reason"),
                           waitingAtNotice=bool(arrived <= tick < decision["tick"])
                           if tick and arrived and decision else None,
                           startMinusNoticeMs=start - tick if start is not None and tick else None,
                           lastSettlementGate=settle.get("lastGate"),
                           terminalEvents=terminal.get("events"), noticeAdvancedRoster=notice.get("advancedRoster"),
                           secondReactionStarted=None, secondDeathAnimationStarted=None))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path, help="Closed paired archive with PC1 and LAN status files")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    statuses = [json.loads((recording_names.recorded(args.archive / seat / "NoReturnCoop.status.json")).read_bytes())
                for seat in ("PC1", "LAN")]
    if {s["role"] for s in statuses} != {"host", "guest"}:
        raise ValueError("Expected one host and one guest")
    rows = analyze(*statuses) + analyze(*reversed(statuses))
    args.output.write_text(json.dumps(rows, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
