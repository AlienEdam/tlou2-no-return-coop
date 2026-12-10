"""Run both roles through real UDP on loopback. Game scenes and script callbacks are fixtures."""
import json
import os
import random
import re
import socket
import subprocess
import sys
import time
from pathlib import Path

def port():
    for _ in range(100):
        base=random.SystemRandom().randrange(32000,54000)
        sockets=[]
        try:
            for offset in (1,2,6,7):
                s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
                sockets.append(s)
                s.bind(("127.0.0.1",base+offset))
            return str(base)
        except OSError:
            pass
        finally:
            for s in sockets: s.close()
    raise RuntimeError("loopback fixture ports unavailable")

READBACK = re.compile(
    r"savedPreset=(\d+) committed=(\d+(?:,\d+){5}) runPreset=(\d+) seed=(\d+) "
    r"boardWrites=(\d+) boardDigest=([0-9a-f]{64})$"
)


COMMANDS = re.compile(r"command(\w+)=([A-Za-z0-9]+)")
MOVES = {"haymaker": 0x99D38B85DDD14D84, "stomp": 0x84D44B34B17C778C,
         "changed": 0x84D44B34B17C778C, "expired": 0x99D38B85DDD14D84}


def command_readback(owner, joined, scenario):
    host, guest = (dict(COMMANDS.findall(line)) for line in (owner, joined))
    fields = {"Scenario", "Move", "Initial", "Offered", "Victim", "Resumed", "Ordered", "Late",
              "Buffered", "Hidden", "Draws", "Frozen", "Invalidated", "NoReopen"}
    if not fields <= host.keys() or not fields <= guest.keys():
        raise RuntimeError("an endpoint omitted its animation ordering receipt")
    if host["Scenario"] != scenario or guest["Scenario"] != scenario:
        raise RuntimeError(f"the peers ran a different ordering scenario: {host}, {guest}")
    for record in (host, guest):
        record.pop("Scenario")
        for field in record:
            record[field] = int(record[field])
    success = scenario in ("haymaker", "stomp")
    fingerprints = [host[k] for k in ("Initial", "Offered", "Resumed")]
    if (host["Move"] != MOVES[scenario] or guest["Move"] != MOVES[scenario] or
            len(set(fingerprints)) != 3 or not all(fingerprints) or
            fingerprints != [guest[k] for k in ("Initial", "Offered", "Resumed")] or
            any(host[k] != 1 for k in ("Ordered", "Late", "Buffered", "Hidden")) or
            host["Draws"] != int(success) or host["Frozen"] != int(success) or
            host["Invalidated"] != int(not success) or host["NoReopen"] != int(not success) or
            host["Victim"] != (host["Offered"] if success else 0)):
        raise RuntimeError(f"{scenario} failed its application-level draw contract: {host}, {guest}")
    return {"scenario": scenario, "move": f"0x{host['Move']:016x}", "initialHostList": host["Initial"],
            "guestVictimList": host["Offered"], "drawnVictimList": host["Victim"], "resumedHostList": host["Resumed"],
            "bufferedBeforeMove": True, "hiddenBeforeAnnouncement": True, "matchedDraws": host["Draws"],
            "ordinaryStreamFrozen": bool(host["Frozen"]), "reorderedListRefused": True, "lateListRefused": True,
            "changedParticipantRefused": scenario == "changed" and bool(host["Invalidated"]),
            "expiredWindowRefused": scenario == "expired" and bool(host["Invalidated"]),
            "replacementOrExpiryStayedClosed": bool(host["NoReopen"])}


def selector_readback(host_text, guest_text, expected_seat):
    def endpoint(line):
        fields = {name: int(value) for name, value in re.findall(r"selector([A-Za-z]+)=(\d+)", line)}
        needed = {"Phase", "Positive", "Clear", "SightSeat", "Packet", "Challenges", "Snapshots", "Veto", "False", "Occupied", "Opening", "OldCache", "Late"}
        if not needed <= fields.keys() or fields["Phase"] != 3 or fields["Challenges"] < 2:
            raise RuntimeError(f"incomplete two-process melee selection receipt: {fields}")
        return fields
    host, guest = endpoint(host_text), endpoint(guest_text)
    if (host["Snapshots"] < 3 or guest["Snapshots"] != 0 or not 0 < host["Positive"] < host["Clear"]
            or not host["Packet"] or host["SightSeat"] != expected_seat
            or any(host[k] != guest[k] for k in ("Positive", "Clear", "Packet", "SightSeat"))
            or any(guest[k] != 1 for k in ("Veto", "False", "Occupied", "Opening", "OldCache", "Late"))):
        raise RuntimeError(f"signed melee selection checks failed: {host}, {guest}")
    return {"hostSightPlayer":f"P{host['SightSeat']}", "hostSnapshots":host["Snapshots"], "hostReceivedChallenges":host["Challenges"],
            "guestIssuedChallenges":guest["Challenges"], "hostAcknowledgedGuestChecks":True,
            "signedExposedPacket":host["Packet"], "exposedRevision":host["Positive"], "clearRevision":host["Clear"],
            "exposedOffGuardVetoed":True, "stockNegativePreserved":True, "occupiedMovePreserved":True,
            "legitimateOpeningPreserved":True, "oldSelectorCacheReleased":True, "replayedExposureRejected":True}


def readback(output, saved, offered):
    result = READBACK.search(output.strip())
    if result is None:
        raise RuntimeError("endpoint omitted its native run readback")
    record = {
        "savedPreset": int(result[1]),
        "committed": [int(value) for value in result[2].split(",")],
        "runPreset": int(result[3]),
        "seed": int(result[4]),
        "boardWrites": int(result[5]),
        "boardDigest": result[6],
    }
    if record["savedPreset"] != saved or record["committed"] != [offered] * 6 or record["runPreset"] != offered:
        raise RuntimeError(f"wrong saved, committed or active difficulty: {record}")
    return record


def jackson_endpoints(exe, mode):
    base = port()
    with subprocess.Popen([exe, mode, "host", base], stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True) as host:
        try:
            time.sleep(0.2)
            guest = subprocess.run([exe, mode, "guest", base], capture_output=True, text=True, timeout=12)
            host_text = host.communicate(timeout=12)[0]
            if host.returncode or guest.returncode:
                raise RuntimeError(f"{mode} failed: host {host_text}, guest {guest.stdout} {guest.stderr}")
        finally:
            if host.poll() is None:
                host.kill()
                host.wait()
    logs = [json.loads(log) for log in (host_text, guest.stdout)]
    if mode == "scaled-assault":
        return logs
    if mode in ("enemy-stun-jackson", "wave-claim-combat", "wave-binding", "peer-deaths", "host-death-retries", "peer-death-damage", "shot20-nonlethal-host", "shot20-nonlethal-retry", "shot20-retired-readback") or mode.startswith(("infected-shared-death-", "clicker-", "twin-skeleton-", "enemy-clock-", "awareness-", "victim-combo-", "host-victim-", "runner-taunt-", "death-presentation-", "player-dodge-", "player-melee-", "guest-enemy-chain-", "enemy-weapon-", "enemy-shot-", "player-feedback-", "assault-wave-", "assault-clock-", "early-wave-")):
        return logs
    return [sorted(log, key=lambda hit: hit["serial"]) for log in logs]


def jackson_weapon_melee(exe):
    owner, joined = jackson_endpoints(exe, "jackson-melee")
    if len(owner) != 5 or len(joined) != 5:
        raise ValueError("Five Jackson weapon strikes were expected on each endpoint")
    shared = ("hostBoot", "guestBoot", "run", "encounter", "serial", "spawner", "occurrence",
              "hostId", "guestId", "weapon", "worldPoint", "direction", "attackType", "amount", "result")
    for i, (host_hit, guest_hit) in enumerate(zip(owner, joined)):
        if (not host_hit["host"] or guest_hit["host"] or host_hit["serial"] != i+1 or
                any(host_hit[name] != guest_hit[name] for name in shared) or host_hit["result"] != "applied" or
                not all(host_hit[field] for field in ("debitEntered", "debitReturned", "responseEntered", "responseReturned", "guestSource")) or
                host_hit["afterHp"] != host_hit["beforeHp"] - host_hit["amount"]):
            raise ValueError(f"Unmatched or incomplete Jackson strike {i+1}")
    if [hit["afterHp"] for hit in owner] != [150, 150, 150, 188, 176]:
        raise ValueError("The two separate switchblade hits must both debit the same enemy")
    return {"host": owner, "guest": joined, "duplicatedRequests": True, "firstHostReceiptDropped": True,
            "hostDamageCalls": 5, "hostResponseCalls": 5}


def jackson_world_bullets(exe):
    from compare_guest_bullets import compare
    from copy import deepcopy
    owner, joined = jackson_endpoints(exe, "jackson-bullets")
    snapshots = [{"build":"standalone-r35", "guestEnemyHits":{"bulletHistory":rows}} for rows in (owner, joined)]
    result = compare(*snapshots)
    if (len(owner) != 2 or len(joined) != 2 or result["matched"] != 2 or
            [(r["hostId"], r["amount"]) for r in owner] != [(31364,1020),(58900,900)] or
            any(r["outcome"] != "matched with host-confirmed guest bullet death" or r["hostDispatch"]["reactionDebitsBlocked"] != 1
                for r in result["events"])):
        raise ValueError(f"Incomplete two-process gunshot replay: {result}")
    wrong = deepcopy(snapshots[0])
    wrong["guestEnemyHits"]["bulletHistory"][1]["dispatch"]["responsePoint"][0] += .58
    if compare(wrong, snapshots[1])["matched"] != 1:
        raise ValueError("A displaced host reaction must fail comparison")
    print("PASS r35 Jackson world-space bullet contacts, native reactions and once-only damage")
    return {"host":owner, "guest":joined, "comparison":result, "hostDamageCalls":2, "hostResponseCalls":2,
            "duplicatedRequests":True, "firstHostReceiptDropped":True, "simulatedNestedDebitsBlocked":2}


def host_enemy_wounds(exe):
    owner, joined = jackson_endpoints(exe, "host-wounds")
    expected = [
        (31338, "bullet", 0x70BA08B56A9B22DD, 30, 100.5, 70.5, 100.5, 70.5, "changed"),
        (31338, "melee", 0x06503CCFB2E00D21, 25, 70.5, 45.5, 70.5, 45.5, "changed"),
        (31386, "melee", 0x06503CCFB2E00D21, 25, 100.5, 75.5, 75.5, 75.5, "already-included"),
        (58884, "melee", 0x12058893DB29E333, 50, 100.5, 50.5, 100.5, 50.5, "changed"),
        (58917, "bullet", 0x70BA08B56A9B22DD, 30, 100.5, 70.5, 60.25, 60.25, "already-included"),
    ]
    assert len(owner) == len(joined) == len(expected)
    shared = ("hostBoot", "guestBoot", "run", "encounter", "serial", "spawner", "occurrence",
              "hostId", "guestId", "result", "attack", "weaponId", "rawAmount", "hostBeforeHp", "hostAfterHp", "amount")
    for serial, (p1, p2, want) in enumerate(zip(owner, joined, expected), 1):
        assert p1["host"] and not p2["host"] and p2["serial"] == serial and p2["result"] == "applied"
        assert all(p1[k] == p2[k] for k in shared)
        actual = (p2["hostId"], p2["attack"], int(p2["weaponId"]), p2["rawAmount"], p2["hostBeforeHp"],
                  p2["hostAfterHp"], p2["guestBeforeHp"], p2["guestAfterHp"], p2["guestOutcome"])
        assert actual == want, (actual, want)
    print("PASS r41 two-process five Jackson host hits, prior roster, independent local wound and duplicate delivery")
    return {"host":owner, "guest":joined, "duplicatedHostRequests":True, "firstGuestReceiptDropped":True,
            "guestNativeDebits":3, "alreadyReflectedOnGuest":2, "healthBaselines":"simulated"}


def hardware_bullets(exe):
    host, guest = jackson_endpoints(exe, "hardware-bullets")
    source_serials = [5, 6, 16, 17, 18, 19]
    expected = [(46, 16, 30), (16, 0, 900), (70, 40, 30), (70, 0, 900), (40, 0, 900), (70, 0, 900)]
    assert len(host) == len(guest) == len(expected)
    for index, (h, g, (before, after, raw)) in enumerate(zip(host, guest, expected, strict=True), 1):
        assert h["host"] and not g["host"] and h["serial"] == index
        for field in ("serial", "hostId", "guestId", "spawner", "occurrence", "amount", "guestBeforeHp", "guestAfterHp",
                      "effectiveDamage", "weapon", "worldPoint", "worldRay", "reactionKind", "reactionZone", "result"):
            assert h[field] == g[field], (index, field)
        assert (g["guestBeforeHp"], g["guestAfterHp"], g["amount"], g["effectiveDamage"], g["result"]) == (
            before, after, raw, before-after, "applied")
        d = h["dispatch"]
        assert d["beforeHp"] == before and (d["nativeKilled"] if after == 0 else d["afterHp"] == after)
        assert d["responsePoint"] == g["worldPoint"] and d["responseRay"] == g["worldRay"]
        assert d["stockWeapon"] == g["weapon"] and d["stockAmount"] == raw
        assert d["stockSourceWasGuest"] and d["responseReturned"] and d["reactionDebitsBlocked"] == 1
    print("PASS r45 two-process six Hardware Store guest impacts, both attachment orders, duplicate requests and lost receipt")
    return {"host": host, "guest": guest, "sourceSerials": source_serials, "hostDamageCalls": 6,
            "hostResponseCalls": 6, "nestedDebitsBlocked": 6, "duplicatedRequests": True, "firstHostReceiptDropped": True}


def terminal_shot(exe):
    results = {}
    for case in ("hit-first", "death-first", "late-proof", "other-shot"):
        host, guest = jackson_endpoints(exe, "shot20-" + case)
        assert len(host) == len(guest) == 1
        h, g = host[0], guest[0]
        common = ("hostBoot", "guestBoot", "run", "encounter", "serial", "spawner", "occurrence",
                  "hostId", "guestId", "amount", "weapon", "worldPoint", "worldRay", "reactionKind",
                  "reactionZone", "guestBeforeHp", "guestAfterHp", "effectiveDamage", "result")
        assert all(h[k] == g[k] for k in common) and h["host"] and not g["host"]
        assert (h["serial"], h["amount"], h["effectiveDamage"], h["result"]) == (20, 1020, 100, "refused" if case=="other-shot" else "applied")
        d = h["dispatch"]
        assert d["debitEntered"] == d["debitReturned"] == (case=="hit-first")
        assert d["responseEntered"] == d["responseReturned"] == (case in ("hit-first","death-first"))
        assert d["responseAfterDeathOrder"] == (case=="death-first")
        assert d["damageWindowClosed"] == (case!="hit-first")
        if case=="other-shot":
            assert d["mirroredDeathShot"]==19 and not d["healthAlreadySettled"]
        if d["responseReturned"]:
            assert d["responsePoint"]==h["worldPoint"] and d["responseRay"]==h["worldRay"] and d["stockSourceWasGuest"]
            assert d["stockWeapon"]==h["weapon"] and d["stockAmount"]==1020
        if case in ("death-first","late-proof"):
            assert d["healthAlreadySettled"] and d["mirroredDeathShot"]==20 and d["nativeKilled"]
        results[case] = {"host":h, "guest":g}
    print("PASS Hardware Store shot 20 in four independent host/guest pairs with duplicate requests and a dropped receipt")
    return results


def main(exe, report):
    trace = report.with_name("human-melee-native.jsonl")
    subprocess.run([exe, "human-melee-trace", str(trace)], check=True)
    load_receipt = report.with_name("human-melee-load.json")
    subprocess.run([exe, "human-melee-load", str(load_receipt)], check=True)
    subprocess.run([sys.executable, str(Path(__file__).parent / "research/test_human_melee_load.py"), str(load_receipt)], check=True)
    subprocess.run([sys.executable, "-B", str(Path(__file__).with_name("research") / "test_human_melee_trace.py"), str(trace)], check=True)
    scaled, guest_scaled = jackson_endpoints(exe, "scaled-assault")
    if scaled != guest_scaled or len({tuple(row) for row in scaled["slots"]}) != 6 or scaled["deaths"] != 6 or scaled["waveEnds"] != 1:
        raise ValueError("Host and guest scaled Assault receipts differ")
    print("PASS r275 two-process signed mixed Assault wave, six slots, six deaths and one wave end")
    stun_host, stun_guest = jackson_endpoints(exe, "enemy-stun-jackson")
    expected = {"hostId": 31408, "readbacks": [0, 1, 1, 0]}
    if (stun_host != {**expected, "hostReads": 4, "writes": 0} or
            stun_guest != {**expected, "hostReads": 0, "writes": 2}):
        raise RuntimeError("Jackson host stun and guest fact readback differ")
    print("PASS r75 two-process Jackson zero-damage stun, readback, duplicate and clear")
    clocks = {}
    for scenario in ("jackson","reordered"):
        host, guest = jackson_endpoints(exe,"assault-clock-"+scenario)
        assert host["writes"] == guest["sent"] == 0
        assert host["sent"] == (6 if scenario == "jackson" else 10)
        assert guest["writes"] == 4 and guest["stateSkips"] >= 2
        assert scenario == "jackson" or (guest["serialSkips"] > 0 and guest["staleSkips"] > 0 and guest["multipleSkips"] > 0)
        assert [round(row["applied"],2) for row in guest["events"]] == [18.29,8.27,16.27,6.27]
        assert [row["restart"] for row in guest["events"]] == [2,1,2,1]
        for row in guest["events"]:
            assert row["ageMs"] == 100 and row["counting"]
            assert any(all(row[k] == p[k] for k in ("hostBoot","guestBoot","run","encounter","map","state","field","restart"))
                       and p["first"] <= row["sample"] <= p["last"] for p in host["published"])
        clocks[scenario] = {"host":host,"guest":guest}
    print("PASS r70 two-process Jackson Assault recovery clocks and stale, reused and reordered samples")
    feedback = {}
    for case in ("host-mirror", "guest-mirror"):
        sides = dict(zip(("host","guest"), jackson_endpoints(exe, "player-feedback-"+case), strict=True))
        mirror = case.split("-")[0]
        for role, row in sides.items():
            copy = role == mirror
            assert row["guestAttackStarts"] == 1 and row["stockHurtCalls"] == int(copy or case=="guest-mirror")
            assert row["mirror"] == copy and row["personalEffectsSkipped"] == 3*int(copy)
            assert row["localShakePlayed"] and row["eventAfter"] == 10
            assert row["stockAmount"] == (1 if copy else 10 if case=="guest-mirror" else None)
        feedback[case] = sides
    print("PASS r54 two-process player hit feedback in both roles")
    player_dodges = {}
    for case, enemy, duration in (("host-held",31338,562), ("host-changed",58884,563), ("host-natural",58933,656), ("guest-counter",58866,0)):
        host, guest = jackson_endpoints(exe,"player-dodge-"+case)
        owner, copy = (guest, host) if case == "guest-counter" else (host, guest)
        assert owner["source"] and not copy["source"] and owner["nativeStarts"] == 0
        assert all(x["enemy"] == enemy and x["sourceDuration"] == duration and x["phases"] == 3 and x["cancelled"] == 0 for x in (owner,copy))
        assert copy["nativeStarts"] == (3 if case == "guest-counter" else 2) and copy["held"] == (case == "host-held")
        assert copy["direction"] == owner["direction"] == (0x6B23A02247DD903D if case in ("guest-counter","host-natural") else 0xBCB5796B877673DB)
        player_dodges[case] = {"host":host,"guest":guest}
    print("PASS r53 two-process Jackson player dodges in both directions")
    death_presentation = {}
    for profile in ("jackson", "controls"):
        host, guest = jackson_endpoints(exe, "death-presentation-" + profile)
        expected = [31408,31442,31316,31338,31386,58884,58900,58933,58917,58853] if profile == "jackson" else [58853]
        assert host["ids"] == [row["hostId"] for row in guest["rows"]] == expected
        assert host["signedPages"] == 2 * len(expected) and host["commandLists"] == 2
        assert host["retail"] == guest["retail"] == bool(os.environ.get("NR_DEATH_TEST_RETAIL"))
        for row in guest["rows"]:
            assert row["nativeAfterDeath"] and row["released"] and row["noReopen"]
            assert row["activeAtOrder"] == (row["hostId"] == 58853)
            assert row["guestDiedBeforeHostOrder"] == (row["hostId"] in (31442,31386,58900))
        journal = guest["journal"]["history"]
        expected_events = ["host-death-while-drawing", "drawn-while-alive", "local-death", "native-returned", "binding-released"]
        assert [e["event"] for e in journal if e["hostId"] == 58853] == expected_events
        if profile == "jackson":
            assert [e["event"] for e in journal if e["hostId"] == 58900] == expected_events[2:]
            for actor in (31442,31386):
                stages = [e["event"] for e in journal if e["hostId"] == actor]
                assert stages in ([],expected_events[2:])
            assert all(e["hostId"] in (31442,31386,58853,58900) for e in journal)
        death_presentation[profile] = {"host":host,"guest":guest}
    print("PASS r52 two-process enemy presentation at local death, duplicate messages and replaced bindings")
    taunts = {}
    for scenario, host_owner, duration in (("jackson-c", True, 812), ("jackson-a", True, 594), ("guest-d", False, 219), ("guest-b", False, 2203)):
        host, guest = jackson_endpoints(exe, "runner-taunt-" + scenario)
        for row in (host, guest):
            assert row["hostOwner"] is host_owner and row["referenceDurationMs"] == duration
            assert row["starts"] == row["ends"] == 1 and row["alignmentWrites"] == 0
        owner, copy = (host, guest) if host_owner else (guest, host)
        assert owner["relocations"] == copy["alreadyOver"] == 1
        assert copy["relocations"] == owner["alreadyOver"] == 0
        assert host["move"] == guest["move"] and host["hostId"] == guest["hostId"] and host["guestId"] == guest["guestId"]
        taunts[scenario] = {"host":host, "guest":guest}
    print("PASS r63 paired runner taunts for both physical victims with relocation and independent native ends")
    clicker = {}
    for owner_role, host_enemy in (("host", 307523), ("guest", 307506)):
        host, guest = jackson_endpoints(exe, "clicker-" + owner_role)
        owner, copy = (host, guest) if owner_role == "host" else (guest, host)
        for side in (owner, copy):
            assert side["hostOwner"] == (owner_role == "host") and side["hostEnemy"] == host_enemy
            assert side["starts"] == side["ends"] == 2
        assert owner["held"] == owner["cancelled"] == owner["natural"] == 0
        assert copy["held"] == copy["cancelled"] == int(owner_role == "host")
        assert copy["natural"] == 2 - copy["cancelled"]
        clicker[owner_role] = {"host": host, "guest": guest}
    print("PASS r78 two-process directed clicker starts and timed endings for both victims")
    guest_chains = {}
    for scenario in ("recorded","local-grab"):
        host,guest = jackson_endpoints(exe,"guest-enemy-chain-"+scenario)
        protected = scenario=="local-grab"
        assert guest["initialRequests"]==1 and guest["localContinuations"]==(1 if protected else 3)
        assert guest["matched"]==guest["localContinuations"] and guest["alreadyPlaying"]==(0 if protected else 2)
        assert guest["waited"]==1 and guest["protected"]==guest["newerKept"]==int(protected)
        assert guest["ended"]==int(not protected) and set(host["history"][i]["phase"] for i in range(4))==set(range(4))
        guest_chains[scenario]={"host":host,"guest":guest}
    print("PASS r66 two-process guest-native runner combo and physical grab isolation")
    combo_ends = {}
    for scenario in ("local-ahead", "replaced", "counter-at-end"):
        host, guest = jackson_endpoints(exe, "guest-enemy-chain-"+scenario)
        stopped = scenario == "local-ahead"
        assert guest["initialRequests"] == 1 and guest["localContinuations"] == 4 and guest["matched"] == 3
        assert guest["ended"] == int(stopped) and guest["newerKept"] == int(not stopped)
        terminal = guest["history"][-1]
        assert terminal["episode"] == host["history"][-1]["episode"] and terminal["phase"] == 3
        assert terminal["event"] == ("guest-copy-ended" if stopped else "guest-copy-newer-kept")
        assert terminal.get("localMove") == (str(0x69544574EECBAC3F) if stopped else None)
        combo_ends[scenario] = {"host": host, "guest": guest}
    print("PASS r74 two-process runner combo endings, replaced action and physical counter")

    enemy_weapons = {}
    for scenario in ("tv-station", "police-basement"):
        host, guest = jackson_endpoints(exe, "enemy-weapon-" + scenario)
        assert host["rounds"] == guest["rounds"] and host["requests"] == 0
        history = guest["history"]["events"]
        assert all(row["hostId"] == (205978 if scenario == "tv-station" else 66119) for row in history)
        if scenario == "tv-station":
            assert guest["matches"] == 5 and guest["conflicts"] == 4 and guest["refusals"] == 0
            assert [r["waitMs"] for r in history if r["event"] == "guest-hands-matched"] == [0, 312, 1578, 954, 1922]
        else:
            assert guest["matches"] == 0 and guest["refusals"] == guest["requests"] == 2
        enemy_weapons[scenario] = {"host":host, "guest":guest}
    print("PASS r67 two-process TV Station weapon changes and Police Basement refused draws")
    enemy_shots = {}
    for scene, count, target in (("subway",6,0),("police-basement",1,1)):
        host, guest = jackson_endpoints(exe,"enemy-shot-"+scene)
        original, local = host["history"]["events"], guest["history"]["events"]
        assert len(original) == len(local) == guest["emits"] == guest["duplicatesBlocked"] == count
        for h, g in zip(original,local,strict=True):
            assert h["targetPlayer"] == g["targetPlayer"] == target and h["event"] == "host-emitted" and g["event"] == "guest-emitted"
            assert all(h[k] == g[k] for k in ("hostBoot","guestBoot","run","encounter","spawner","occurrence","hostId","guestId","shot","weapon"))
            assert abs(g["aimMovedM"]-(1.08 if target else 0)) < .0001
        enemy_shots[scene] = {"host":host,"guest":guest}
    print("PASS r68 two-process seven Hunted enemy shots, target/aim mapping and duplicate receipts")
    player_melee = {}
    for case,steps in (("guest-refused",2),("guest-sprint",5),("host-face",3)):
        sides = dict(zip(("host","guest"),jackson_endpoints(exe,"player-melee-"+case),strict=True))
        owner = "host" if case=="host-face" else "guest"
        copy = sides["guest" if owner=="host" else "host"]
        assert sides[owner]["source"] and not copy["source"] and copy["guardedNativeCalls"]==steps
        assert (copy["refused"],copy["advanced"])==(int(case=="guest-refused"),steps-1)
        assert (copy["held"],copy["cancelled"],copy["newerPreserved"])==(int(case=="guest-sprint"),int(case=="guest-sprint"),int(case!="guest-sprint"))
        assert sides["host"]["hostId"]==sides["guest"]["hostId"] and sides["host"]["guestId"]==sides["guest"]["guestId"]
        player_melee[case]=sides
    print("PASS r65 two-process Jackson player melee decisions, sprint branches and face-smash")
    host_victims = {}
    for scenario in ("clean", "busy"):
        host, guest = jackson_endpoints(exe, "host-victim-" + scenario)
        assert host["starts"] == guest["starts"] == host["ends"] == guest["ends"] == 1
        assert (host["hostId"], host["guestId"]) == (guest["hostId"], guest["guestId"]) == (58933, 58235)
        assert host["move"] == guest["move"] == "09FB8FC5557BA51B"
        assert guest["protected"] == int(scenario=="busy") and guest["newerKept"] == int(scenario=="busy")
        assert guest["cancelled"] == int(scenario=="clean") and guest["copyDefenderSeat"] == 1
        host_victims[scenario] = {"host":host, "guest":guest}
    print("PASS r62 Jackson host attack against P1 and guest copy with physical melee protection")
    combos = {}
    for profile in ("clean", "retry"):
        host, guest = jackson_endpoints(exe, "victim-combo-" + profile)
        for endpoint in (host, guest):
            assert (endpoint["hostId"], endpoint["guestId"], endpoint["steps"], endpoint["phases"], endpoint["ends"]) == (58866, 54788, [0, 1, 2, 3], 4, 1)
        assert (host["nativeCalls"], host["cancelled"], host["newerKept"]) == (4, int(profile == "clean"), int(profile == "retry"))
        assert guest["moves"] == host["moves"] == [0x5ddbc369556b8ed2, 0xdfa2ba6576015fd1, 0xfdeb2005dd285053, 0x7cd5306369fc0f4f]
        assert host["lineage"] == 0x1a00000000 and guest["lineage"] == 0x1e00000000 and guest["acknowledged"] == 5
        combos[profile] = {"host": host, "guest": guest}
    print("PASS r51 two-process Jackson guest attack combo and protected counter")
    awareness = {}
    for profile, count in (("jackson", 11), ("alerts", 8)):
        host, guest = jackson_endpoints(exe, "awareness-" + profile)
        assert len(host) == len(guest) == count
        for source, mirrored in zip(host, guest, strict=True):
            assert all(source[k] == mirrored[k] for k in ("line", "hostId", "guestId", "revision", "owner"))
            assert source["revision"] > 0
        if profile == "jackson":
            assert [r["calmedMask"] for r in guest] == [0, 3, 2, 0, 0, 0, 0, 0, 0, 0, 0]
            assert guest[7]["after"][:2] == [2, 0] and guest[8]["after"][:2] == [2, 255]
            assert all(r["raisedMask"] == 0 for r in guest)
        else:
            assert all((r["after"][:2], r["raisedMask"], r["spatialCalls"], r["localSeatMask"]) == ([2, 0], 1, 1, 2) for r in guest)
        awareness[profile] = {"host": host, "guest": guest}
    print("PASS r50 two-process Jackson player awareness and spatial alerts")
    playback = {}
    for profile in ("steady", "burst"):
        host, guest = jackson_endpoints(exe, "enemy-clock-" + profile)
        assert host["captures"] == guest["captures"] == 51
        assert len(guest["sourceUs"]) == len(guest["legacyUs"]) == 241
        assert guest["sameFrameDraws"] == len(guest["sourceUs"]) and guest["nativeCommandRootMatched"]
        assert guest["nativeCommandFrame"] > 2 and guest["nativeCommandFrame"] < 12
        playback[profile] = guest
    print("PASS r49 two-process signed enemy observations and matching native enemy command/root")
    terminal = terminal_shot(exe)
    hardware = hardware_bullets(exe)
    death_reports = dict(zip(("host", "guest"), jackson_endpoints(exe, "peer-deaths"), strict=True))
    for side, report_data in death_reports.items():
        rows = report_data["deathHistory"]
        assert report_data["deathHistoryTotal"] == len(rows) and not report_data["following"]
        assert report_data["retained"] and report_data["role"] == side
        assert (report_data["seq"], report_data["epoch"], report_data["spawned"],
                report_data["paired"], report_data["alive"], report_data["dead"], report_data["nativeDead"]) == (8, 1, 3, 3, 0, 3, 3)
        assert all((r["hostBoot"],r["guestBoot"],r["run"],r["encounter"],r["host"]) ==
                   (44001,44002,8,1,side=="host") for r in rows)
        assert {(r["hostId"],r["guestId"]) for r in rows if r["event"]=="dead"} == {(58933,58235),(31338,27002),(31386,27976)}
        assert sum(r["event"]=="dead" for r in rows)==3
        events = lambda enemy: [r["event"] for r in rows if r["hostId"]==enemy]
        if side=="guest":
            assert events(58933)==["replica_melee_released","kill_ordered","dead","kill_landed"]
            assert events(31338)==["kill_held_local_pair","dead"]
            release, = [r for r in rows if r["event"]=="replica_melee_released"]
            assert release["move"] == 0xB95B3C9AD7F94698
        else:
            assert events(31386)==["guest_death_received","guest_death_polled","kill_held_local_pair","kill_ordered","dead","kill_landed"]
    retained_rosters = {side: {key: roster[key] for key in
                         ("role", "retained", "following", "seq", "epoch", "spawned", "paired", "alive", "dead", "nativeDead")}
                       for side, roster in death_reports.items()}
    print("PASS r44 two-process peer death during local and partner-replica melee")
    shared_deaths = {}
    for scenario in ("physical", "partner", "unshared", "rescue-physical", "rescue-partner"):
        pair = dict(zip(("host", "guest"), jackson_endpoints(exe, "infected-shared-death-"+scenario), strict=True))
        for side, result in pair.items():
            host_id = 31386 if side == "host" else 31338
            history = [r for r in result["roster"]["deathHistory"] if r["hostId"] == host_id]
            events = [r["event"] for r in history]
            interrupted = scenario == "partner" and side == "guest"
            assert result["interruptedReads"] == int(interrupted)
            if interrupted:
                order, = [r for r in history if r["event"] == "kill_ordered"]
                assert len(order["hostDeathQueueTicks"]) == 5
            rescue = scenario.startswith("rescue-")
            if rescue:
                assert result["elapsed"] == 0
            if scenario == "unshared" or rescue:
                assert events.count("infected_death_action_released") == 1
                assert not any("held_" in e for e in events)
            else:
                held = "infected_death_held_"+scenario+"_action"
                assert events.count(held) == events.count("infected_death_action_ended") == 1
                assert events.index(held) < events.index("infected_death_action_ended") < events.index("kill_ordered")
                assert result["elapsed"] >= (2672 if scenario == "partner" else 937 if side == "guest" else 969)
                assert "infected_death_action_released" not in events
            assert events.count("kill_ordered") == events.count("kill_landed") == events.count("dead") == 1
            expected_move = 0x5338DE5A78A316A6 if rescue else 0x06D9D406D8847314
            assert all(r["move"] == expected_move for r in history if r["event"].startswith("infected_death_"))
            if os.getenv("NR_DEATH_TEST_RETAIL"):
                assert result["mapped"] and [r["peerDeathDamage"] for r in history if r["event"] == "kill_ordered"] == [
                    {"requested": 10000, "beforeHp": 105, "afterHp": 0}]
        shared_deaths[scenario] = pair
    print("PASS r135 two-process signed infected death, physical and partner finisher holds and unshared release")
    print("PASS r141 signed rescue death releases the standing struggle on both receivers")
    host_frame_checks = {}
    for scenario, expected in (("continuation", 500), ("paused-continuation", 532)):
        pair = dict(zip(("host", "guest"), jackson_endpoints(exe, "infected-shared-death-"+scenario), strict=True))
        for side, result in pair.items():
            assert result["elapsed"] == result["eligibleEnd"] == expected
            if side == "host":
                assert 0 < result["hostTargetChecks"] < 80
            target = 31386 if side == "host" else 31338
            rows = [r for r in result["roster"]["deathHistory"] if r["hostId"] == target]
            holds = [r["tick"] for r in rows if r["event"] == "infected_death_held_partner_action"]
            ended = [r["tick"] for r in rows if r["event"] == "infected_death_action_ended"]
            assert len(holds) == len(ended) == 1 and ended[0] - holds[0] == expected
            settlement, = [r for r in result["roster"]["deathSettlements"]["rows"] if r["hostId"] == target]
            assert settlement["samples"]["controller changed in hold"] >= 1
            assert [r["event"] for r in rows].count("kill_ordered") == [r["event"] for r in rows].count("kill_landed") == 1
            assert not any(r["event"] == "infected_death_action_released" for r in rows)
            if os.getenv("NR_DEATH_TEST_RETAIL"):
                assert result["mapped"] and [r["peerDeathDamage"] for r in rows if r["event"] == "kill_ordered"] == [
                    {"requested":10000,"beforeHp":105,"afterHp":0}]
        host_frame_checks[scenario] = pair
    print("PASS r136 host infected holds across a 437 ms move, 63 ms successor and pause on both signed receivers")
    proof_host, proof_guest = jackson_endpoints(exe, "assault-wave-guest-proof")
    target = 31386
    records = [r for r in proof_host["enemies"]["deathHistory"] if r["hostId"] == target]
    assert [r["event"] for r in records] == ["guest_death_received", "guest_death_polled", "kill_held_local_pair", "kill_ordered", "dead", "kill_landed"]
    assert records[0]["advancedRoster"] and records[0]["advancedPeerRoster"]
    assert records[0]["tick"] <= records[1]["tick"] <= records[-1]["tick"]
    for result, victim in ((proof_host, target), (proof_guest, 27976)):
        wave_events = result["assaultWaves"]["history"]
        credits = [r for r in wave_events if r.get("npcDiedVictim") == victim]
        assert len(credits) == 1 and credits[0]["value"] == 0
        assert [r["value"] for r in wave_events if "npcDiedVictim" in r] == [2, 1, 0]
        assert sum(r["kind"] == "end" for r in wave_events) == 1
    print("PASS r124 guest kill without a terminal roster row, exact local pair release and both simulated wave ends")
    impact_host, impact_guest = jackson_endpoints(exe, "measured-impacts")
    for rows in (impact_host, impact_guest):
        assert [row["guestId"] for row in rows] == [8419394187464436002,8419395286976064213,8419387590394666736,14514633795161380031]
        assert [row["guestBeforeHp"] for row in rows] == [70,70,70,100]
        assert all(row["guestAfterHp"] == 0 and row["result"] == "applied" for row in rows)
    for host, guest in zip(impact_host[1:], impact_guest[1:]):
        assert all(host[k] == guest[k] for k in ("serial","worldPoint","worldRay","reactionKind","reactionZone","effectiveDamage","amount"))
        assert host["dispatch"]["responsePoint"] == guest["worldPoint"] and host["dispatch"]["responseRay"] == guest["worldRay"]
        assert host["dispatch"]["reactionDebitsBlocked"] == 1 and host["dispatch"]["nativeKilled"]
    print("PASS r43 two-process recorded guest shots, measured damage, original available impacts and missing geometry")
    root_host, root_guest = jackson_endpoints(exe, "victim-roots")
    assert len(root_host) == len(root_guest) == 1
    for row in (root_host[0], root_guest[0]):
        assert (row["hostId"], row["guestId"], row["move"], row["offer"]) == (31386,27976,"C9D58241E8868CBF","2C2148BB41BE6B7E")
        assert row["starts"] == row["ends"] == 1
    assert root_host[0]["newerPreserved"] == 1
    print("PASS r42 two-process guest standing windup, different host proposal, duplicate starts and late end")
    wounds = host_enemy_wounds(exe)
    survivor_cases = {}
    if os.environ.get("NR_DEATH_TEST_RETAIL"):
        for case in ("nonlethal-host", "nonlethal-retry", "retired-readback"):
            host, guest = jackson_endpoints(exe, "shot20-" + case)
            h, = host["hits"]
            g, = guest["hits"]
            both = case == "nonlethal-retry"
            assert h["serial"] == g["serial"] == 20 and h["result"] == g["result"] == ("applied" if both else "refused")
            assert not h["dispatch"]["debitEntered"] and not h["dispatch"]["responseEntered"]
            assert host["peerDebits"] == (2 if both else 1) and host["hostFinishes"] == int(case == "nonlethal-host")
            history = host["enemies"]["deathHistory"]
            debits = [r["peerDeathDamage"] for r in history if r["event"] == "kill_ordered"]
            expected = [{"requested": 10000, "beforeHp": 100}] if case == "retired-readback" else [{"requested": 10000, "beforeHp": 12000, "afterHp": 2000}]
            if both:
                expected.append({"requested": 10000, "beforeHp": 2000, "afterHp": 0})
            assert debits == expected
            assert sum(r["event"] == "dead" for r in history) == 1
            assert sum(r["event"] == "kill_landed" for r in history) == int(both)
            survivor_cases[case] = {"host":host,"guest":guest}
        print("PASS r61 signed guest shot after a surviving peer debit, a terminal retry or a retired HP binding")
    peer_damage = dict(zip(("host", "guest"), jackson_endpoints(exe, "peer-death-damage"), strict=True))
    for role, endpoint in peer_damage.items():
        retail = bool(os.environ.get("NR_DEATH_TEST_RETAIL"))
        assert endpoint["retail"] == retail
        history = endpoint["enemies"]["deathHistory"]
        orders = [row for row in history if "peerDeathDamage" in row]
        assert len(orders) == int(retail)
        if retail:
            order, = orders
            target, hp = (31386, 150) if role == "host" else (58933, 70)
            assert order["event"] == "kill_ordered" and order["hostId"] == target
            assert order["peerDeathDamage"] == {"requested": 10000, "beforeHp": hp, "afterHp": 0}
            assert any(r["event"] == "dead" and r["hostId"] == target and r["tick"] >= order["tick"] for r in history)
    print("PASS r60 two-process signed peer deaths in both directions, retail NPC debit and independent death predicate")
    retry_host, retry_guest = jackson_endpoints(exe, "host-death-retries")
    host_deaths = {e["hostId"] for e in retry_host["deathHistory"] if e["event"] == "dead"}
    guest_deaths = [e for e in retry_guest["deathHistory"] if e["event"] == "dead"]
    assert len(guest_deaths) == len(host_deaths) == 7 and {e["hostId"] for e in guest_deaths} == host_deaths
    for seat, endpoint in (("host", retry_host), ("guest", retry_guest)):
        terminal = {r["hostId"]: r for r in endpoint["hostDeathPages"]["rows"]}
        assert set(terminal) == host_deaths
        for other in guest_deaths:
            page = terminal[other["hostId"]]
            if seat == "host":
                assert page["built"] >= 1 and not page["received"]
            else:
                assert page["received"] >= page["admitted"] >= 1 and page["guestId"] == other["guestId"]
    assert all("hostDeathQueueTicks" not in e for e in retry_host["deathHistory"])
    assert sum(len(e["hostDeathQueueTicks"])-1 for e in guest_deaths) == 6
    print("PASS r59 two-process Jackson host death queues and independent guest death confirmation")
    twin_skins = {}
    for enemy, profile in ((58866, "58866"), (58884, "58884"), (70001, "human")):
        host, guest = jackson_endpoints(exe, f"twin-skeleton-{profile}")
        assert host == {"enemy":enemy, "captures":6, "guest":False} and guest == {**host, "guest":True}
        twin_skins[str(enemy)] = {"host":host, "guest":guest}
    print("PASS r58 two-process Jackson runner skeleton checks and independent movement")
    opening_host, opening_guest = jackson_endpoints(exe, "twin-skeleton-opening")
    opening_status = opening_guest.pop("animation")
    assert opening_host == {"enemy":58866, "captures":6, "guest":False} and opening_guest == {**opening_host, "guest":True}
    opening = {k:opening_status["openingAnimation"+k] for k in ("Held","Stored","Expired","Discarded")}
    assert opening == {"Held":9,"Stored":4,"Expired":1,"Discarded":4}
    print("PASS r76 two-process opening enemy animation before its movement clock, binding changes and local ownership")
    clip_host, clip_guest = jackson_endpoints(exe, "twin-skeleton-layers")
    expected_clips = {key:"host" for key in ("baseOnly","globalOnly")}
    expected_clips.update({key:"hostAcrossHierarchy" for key in ("wrongGlobalThenLayer","wrongBaseThenLayer","otherClipHierarchy")})
    expected_clips.update({key:"native" for key in ("layerOnly","otherClipSource","missingAsset","differentSkin","localFight")})
    assert clip_guest["clipChoices"] == expected_clips, clip_guest
    print("PASS r73 two-process enemy clip lookup and ten native drawing cases")
    claim_host, claim_guest = jackson_endpoints(exe, "wave-claim-combat")
    claim_wave = claim_guest["waves"]
    claim_row = claim_wave["records"][7]
    assert claim_row["hostId"] == 58866 and claim_row["guestId"] == 54788 and claim_row["acceptedClaimGuestId"] == 8001
    assert claim_wave["guestClaimContactsTotal"] == 2 and claim_host["waves"]["guestClaimContactsTotal"] == 0
    contacts = claim_wave["guestClaimContacts"]
    assert [(c["order"], c["nominal"], c["beforeHp"], c["afterHp"]) for c in contacts] == [(1,30,100,70),(2,900,70,0)]
    assert all((c["slot"],c["guestId"],c["combatGuestId"],c["hostId"],c["attackType"]) == (8,8001,54788,58866,0) for c in contacts)
    assert claim_guest["localNativeContacts"] == claim_guest["pairedMeleeQueued"] == claim_guest["pairedMeleeAcknowledged"] == claim_host["pairedMeleeApplied"] == 2
    print("PASS r69 two-process Jackson distinct native runner, local bullet contacts and paired switchblade hits")
    bind_host, bind_guest = jackson_endpoints(exe, "wave-binding")
    bound = bind_guest["records"][6:]
    assert len(bound) == 6 and bind_guest["earlyPaired"] == 5 and bind_guest["backfilled"] == 1
    assert [r["earlySpawnSlot"] for r in bound] == [7,11,9,12,10,0]
    for r, h, distance in zip(bound, bind_host["records"][6:], [3.2,1.6,4.8,4.6,9.9,.6], strict=True):
        assert r["guestId"] > 0 and r["hostId"] == h["hostId"] and r["nativeClass"] == h["nativeClass"] == 0x02b9e658
        assert r["nativeSourceId"] == h["nativeSourceId"] == str(0x9ac5fba6ad7337b9)
        assert r["archetype"] == h["archetype"] == str(0xcde3f9e01b8bb326)
        assert r["combatBinding"] == ("identity" if r["earlySpawnSlot"] else "backfill-identity")
        assert abs(r["bindingDistance"]-distance) < .0001
    assert bound[1]["guestId"] == 54788 and len({r["guestId"] for r in bound}) == 6
    print("PASS r57 two-process Jackson wave combat bindings and host target lookup")
    guest_first = {}
    for case, prior, count in (("opening", 0, 3), ("second", 6, 6)):
        host, guest = jackson_endpoints(exe, "early-wave-" + case)
        assert host["guestSpawnClaimsReceived"] == host["guestSpawnClaimsApplied"] == guest["earlyPaired"] == guest["early"] == count
        for side in (host, guest):
            assert side["backfilled"] == 0 and len(side["records"]) == prior + count
        host_rows, guest_rows = host["records"][prior:], guest["records"][prior:]
        assert all(h["guestPointAtHostBirth"] and h["point"] == h["observed"] == g["point"] == g["earlyGuestConstructorPoint"] == g["observed"]
                   and h["hostId"] == g["hostId"] and g["guestId"] and h["hostId"] != g["guestId"]
                   for h, g in zip(host_rows, guest_rows, strict=True))
        guest_first[case] = {"host": host, "guest": guest}
    print("PASS r56 two-process early spawn points in both Jackson waves")
    assault_waves = {}
    for case in ("both","guest-only","event-id"):
        sides = dict(zip(("host","guest"),jackson_endpoints(exe,"assault-wave-"+case),strict=True))
        for role,side in sides.items():
            wave = side["assaultWaves"]
            history = wave["history"]
            assert wave["total"]==len(history) and [r["serial"] for r in history]==list(range(1,len(history)+1))
            assert all(r["host"]==(role=="host") and (r["hostBoot"],r["guestBoot"],r["run"],r["encounter"])==(44001,44002,8,1) for r in history)
            ends = [r for r in history if r["kind"]=="end"]
            assert len(ends)==(2 if role=="guest" or case!="guest-only" else 0)
            assert any(r["kind"]=="population" and r["value"]==0 for r in history)
            assert side["enemies"]["deathHistory"]
            if case=="event-id":
                ids=[r["npcDiedVictim"] for r in history if "npcDiedVictim" in r]
                assert sorted(ids)==sorted((58933,31338,31386) if role=="host" else (58235,27002,27976))
                assert all(row["kind"]=="population" for row in history if "npcDiedVictim" in row)
        assault_waves[case] = sides
    print("PASS r64 two-process Assault HUD observations retain the local NPC from each death event")
    print("PASS r55 two-process Assault wave boundaries with guest death, duplicate ends and one-sided progression")
    retired_wounds = {}
    for order in ("host-first", "local-first", "new-roster"):
        owner, joined = jackson_endpoints(exe, "retired-wound-" + order)
        assert len(owner) == len(joined) == 1
        host, guest = owner[0], joined[0]
        expected = "refused" if order == "new-roster" else "applied"
        assert host["result"] == guest["result"] == expected
        assert all(host[k] == guest[k] for k in ("hostBoot", "guestBoot", "run", "encounter", "serial", "hostId", "guestId", "spawner", "occurrence", "hostBeforeHp", "hostAfterHp", "rawAmount", "weaponId"))
        assert (guest["rawAmount"],guest["hostBeforeHp"],guest["hostAfterHp"],guest["guestBeforeHp"]) == (900,70,0,70)
        assert guest["guestRosterOnly"] and guest["guestAfterHp"] == (70 if order == "new-roster" else 0)
        assert guest["guestOutcome"] == ("waiting" if order == "new-roster" else "death-observed")
        retired_wounds[order] = {"host": host, "guest": guest}
    print("PASS r48 two-process terminal host wound, reversed death records and unrelated roster")
    spawn_host, spawn_guest = jackson_endpoints(exe, "jackson-wave")
    expected = [[-49.2, 0.4, 106.3], [-49.2, 0.4, 102.3]]
    for rows in (spawn_host, spawn_guest):
        if [r["hostId"] for r in rows] != [31316, 31338] or [r["occurrence"] for r in rows] != [0, 1]:
            raise ValueError("Jackson host identities or birth order changed")
        for row, point in zip(rows, expected):
            if int(row["spawner"]) != 0x74B9395B6091F8AA or max(abs(a-b) for a,b in zip(row["point"], point)) > 0.0001:
                raise ValueError("Jackson host type or immutable birth point changed")
    for row, point in zip(spawn_guest, expected):
        if (int(row["requested"]) != 0x4BB38FBA3A18CF80 or not row["passedToConstructor"] or not row["guestId"]
                or row["observed"] is None or max(abs(a-b) for a,b in zip(row["observed"], point)) > 0.0001):
            raise ValueError("Guest's original wave constructor did not produce the signed host type and location")
    print("PASS r40 two-process Jackson host spawn order, native type and initial position on both PCs")
    combat_host, combat_guest = jackson_endpoints(exe, "guest-combat")
    for journal in (combat_host, combat_guest):
        actual = [(r["serial"], r["attack"], r["guestBeforeHp"], r["guestAfterHp"], r["result"]) for r in journal]
        if actual != [(1, "bullet", 100.75, 72.25, "applied"), (2, "melee", 72.25, 0, "applied")]:
            raise ValueError(f"Unexpected guest combat outcome {actual}")
    print("PASS r39 two-process guest firearm wound and lethal melee under duplicate delivery")
    weapon_melee = jackson_weapon_melee(exe)
    world_bullets = jackson_world_bullets(exe)
    cases = []
    for hub, host_preset, guest_saved, ordering in (
        ("Theater", 2, 2, "haymaker"), ("Aquarium", 2, 2, "stomp"),
        ("Theater", 0, 2, "changed"), ("Aquarium", 0, 5, "expired"),
    ):
        args = [hub, port()]
        with subprocess.Popen([exe, "host", *args, str(host_preset), ordering], stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, text=True) as host:
            try:
                time.sleep(0.3)
                guest = subprocess.run([exe, "guest", *args, str(guest_saved), ordering], capture_output=True, text=True, timeout=22)
                host_text = host.communicate(timeout=22)[0]
                if guest.returncode or host.returncode:
                    raise RuntimeError(f"{hub} host={host_preset} guest={guest_saved}: guest {guest.stdout} {guest.stderr}; host {host_text}")
                owner = readback(host_text, host_preset, host_preset)
                joined = readback(guest.stdout, guest_saved, host_preset)
                if (owner["boardWrites"] != 0 or joined["boardWrites"] < 1 or
                        owner["boardDigest"] != joined["boardDigest"] or owner["seed"] != joined["seed"]):
                    raise RuntimeError(f"independent native boards did not converge: host {owner}, guest {joined}")
                melee = {}
                if hub == "Theater":
                    pattern = r"jacksonHp=(\d+),(\d+) jacksonTotal=(\d+) jacksonBlocked=(\d+)"
                    for role, output, blocked in (("host", host_text, 2), ("guest", guest.stdout, 0)):
                        result = re.search(pattern, output)
                        if result is None or tuple(map(int, result.groups())) != (88, 76, 3, blocked):
                            raise RuntimeError(f"{role} missed the Jackson hit ownership check")
                        first, second, receipts, duplicates = map(int, result.groups())
                        melee[role] = {"healthAfterHits":[first, second], "receiptsIncludingFinisher":receipts,
                                       "nativeReplicaContactsBlocked":duplicates}
                deaths = {}
                health_only = {}
                bullets = {}
                for role, output, mirrors in (("host", host_text, 1), ("guest", guest.stdout, 0)):
                    result = re.search(r"guestNativeKillSeen=(\d+) nativeKillMirrored=(\d+) localPairPolls=(\d+) proofDropped=(\d+) proofDuplicated=(\d+)", output)
                    if not result:
                        raise RuntimeError(f"Missing guest death receipt for {role}")
                    seen, applied, holds, dropped, duplicated = map(int, result.groups())
                    if seen != 1 or applied != mirrors or holds < 2 or dropped != int(role == "guest") or duplicated != dropped:
                        raise RuntimeError(f"Unexpected guest death or local pair result for {role}: {result.groups()}")
                    deaths[role] = {"nativeDeathConfirmed": True, "mirroredGuestKills": applied, "pollsDuringLocalPair": holds,
                                    "firstDeathPacketDropped": bool(dropped), "nextDeathPacketDuplicated": bool(duplicated)}
                    is_host = role == "host"
                    held = is_host and hub == "Theater"
                    stats = re.search(r"healthOnlyWrites=(\d+) rawReceipt=(\d+) proofAtWrite=(\d+) rawDuringPair=(\d+) receiptDuringPair=(\d+) requestDuplicated=(\d+) firstReceiptDropped=(\d+) rawReplicaBlocked=(\d+) healthReceipts=(\[.*?\])", output)
                    blocked = int(is_host) + int(held)
                    if not stats or tuple(map(int, stats.groups()[:8])) != (is_host, 1, held, held, held, not is_host, is_host, blocked):
                        raise RuntimeError(f"{role} failed the health-only ordering or retry checks: {output}")
                    journal = json.loads(stats[9])
                    if (len(journal) != 1 or journal[0]["host"] != is_host or journal[0]["amount"] != 50000 or
                            journal[0]["result"] != "applied" or (journal[0]["hostId"], journal[0]["guestId"],
                            journal[0]["spawner"], journal[0]["occurrence"]) != (31442, 1987, 921, 2)):
                        raise RuntimeError(f"{role} has an incorrect or duplicate health receipt: {journal}")
                    health_only[role] = {"receipt": journal[0], "hostHealthWrites": int(stats[1]), "deathProofAtWrite": bool(int(stats[3])),
                                         "writeDuringPair": bool(int(stats[4])), "retransmittedReceiptDuringPair": bool(int(stats[5])),
                                         "duplicatedRequest": bool(int(stats[6])), "droppedFirstReceipt": bool(int(stats[7])),
                                         "replicaContactsBlocked": int(stats[8])}
                    shot = re.search(r"bulletWrites=(\d+) bulletConfirmed=(\d+) bulletProofFirst=(\d+) duplicateBulletRequest=(\d+) lostBulletReceipt=(\d+) physicalBulletBlocked=(\d+) bulletReceipts=", output)
                    if not shot or tuple(map(int, shot.groups())) != (is_host, 1, held, not is_host, is_host, is_host):
                        raise RuntimeError(f"{role} failed the Jackson firearm ownership or ordering checks: {output}")
                    entries, _ = json.JSONDecoder().raw_decode(output[shot.end():])
                    first = hub == "Theater"
                    if len(entries) != 1 or entries[0]["result"] != "applied" or entries[0]["host"] != is_host:
                        raise RuntimeError(f"{role} did not confirm one firearm contact: {entries}")
                    item = entries[0]
                    expected = [.35, -.02, -.94] if first else [-1, -.01, .03]
                    if is_host:
                        call = item["dispatch"]
                        if not (call["entered"] and call["returned"] and call["beforeHp"] == 100 and call["afterHp"] == 0 and
                                all(abs(a-b) < .001 for a, b in zip(call["direction"], expected))):
                            raise RuntimeError(f"Host applied different firearm geometry or health: {call}")
                        length = sum(axis ** 2 for axis in call["direction"]) ** .5
                        if not (call["anonymousAtEntry"] and call["stockEventObserved"] and call["stockSourceWasGuest"] and
                                not call["withheld"] and call["stockWeapon"] == item["weapon"] and call["stockAmount"] == item["amount"] and
                                call["stockPoint"] == call["point"] and len(call["stockDirection"]) == 3 and
                                all(abs(a - b / length) < .001 for a, b in zip(call["stockDirection"], call["direction"], strict=True))):
                            raise RuntimeError(f"Host original damage handler received a different shooter, weapon or contact: {call}")
                    if (item["direction"] != expected or item["amount"] != (1020 if first else 900) or
                            item["weapon"] != 0x226CDCF298320A8C or item["hostId"] != (31364 if first else 58900) or
                            item["guestId"] != 3347 or item["spawner"] != 921 or item["occurrence"] != 3):
                        raise RuntimeError(f"{role} changed the Jackson bullet descriptor: {item}")
                    bullets[role] = {"receipt": item, "nativeDamageCalls": int(shot[1]), "bothEnemiesDead": True,
                                     "guestKillProofBeforeHostImpact": bool(int(shot[3])), "duplicatedRequest": bool(int(shot[4])),
                                     "firstReceiptDropped": bool(int(shot[5])), "replicaGunshotsBlocked": int(shot[6])}
                identity_fields = ("hostBoot", "guestBoot", "run", "encounter", "serial", "spawner", "occurrence", "hostId", "guestId")
                if any(health_only["host"]["receipt"][key] != health_only["guest"]["receipt"][key] for key in identity_fields):
                    raise RuntimeError("The independent host and guest journals acknowledged different hits")
                if any(bullets["host"]["receipt"][key] != bullets["guest"]["receipt"][key] for key in (*identity_fields, "localPoint", "direction", "weapon", "amount")):
                    raise RuntimeError("The independent host and guest journals acknowledged different bullet contacts")
                cases.append({"hostHideout": hub, "hostPreset": host_preset, "guestSavedPreset": guest_saved, "jacksonMelee":melee, "guestNativeDeath": deaths, "jacksonHealthOnly": health_only, "jacksonBullet":bullets,
                              "meleeSelector": selector_readback(host_text, guest.stdout, 1 if hub == "Theater" else 2),
                              "hostRun": owner, "guestRun": joined, "nativeEnemyCommands": command_readback(host_text, guest.stdout, ordering), "host": host_text.strip(), "guest": guest.stdout.strip()})
            finally:
                if host.poll() is None:
                    host.kill()
                    host.wait()
    report.write_text(json.dumps({"passed": True, "scaledAssault": scaled, "infectedSharedDeaths": shared_deaths, "infectedHostDeathFrames": host_frame_checks, "guestKillWithoutTerminalRoster": {"host": proof_host, "guest": proof_guest}, "transport": "two independent processes over IPv4 loopback",
        "engine": "simulated local scenes with retail menu slots, fresh-run seed, run-info and encounter dictionaries",
        "cases": cases, "runnerTaunts": taunts, "ordinaryHostVictimAttacks": host_victims, "survivingPeerDeaths": survivor_cases, "peerDeathDamage": peer_damage, "hostDeathRetries": {"host":retry_host["deathHistory"], "guest":retry_guest["deathHistory"]}, "ordinaryTwinSkeletons": twin_skins, "ordinaryEnemyClipLayers": {"host":clip_host,"guest":clip_guest}, "waveBinding": {"host": bind_host, "guest": bind_guest}, "earlySpawnClaims": guest_first, "ordinaryAssaultWaves": assault_waves, "ordinaryPlayerHitFeedback": feedback, "ordinaryPlayerDodges": player_dodges, "ordinaryEnemyDeathPresentation": death_presentation, "ordinaryGuestAttackCombos": combos, "ordinaryEnemyAwareness": awareness, "ordinaryEnemyPlayback": playback, "retiredHostWounds": retired_wounds, "terminalGuestShot": terminal, "hardwareGuestBullets": hardware, "jacksonPeerDeaths": {k:v["deathHistory"] for k,v in death_reports.items()}, "jacksonRetainedRosters": retained_rosters, "r42MeasuredImpacts":{"host":impact_host,"guest":impact_guest,"sourceSerials":[9,10,17,18],"geometryFromR42":False,
            "guestHealthFromR42":True,"firstNominalAmountSimulated":True,"hostDamageCalls":4,"hostReactionCalls":3,"duplicateDebits":0},
        "jacksonAssaultTimers": clocks, "jacksonLocalClaimHits": {"host":claim_host,"guest":claim_guest}, "enemyGunfire": enemy_shots, "enemyWeapons": enemy_weapons, "guestEnemyChains": guest_chains, "enemyComboEnds": combo_ends, "enemyStuns": {"host": stun_host, "guest": stun_guest}, "playerMelee": player_melee, "jacksonVictimRoots": {"host": root_host, "guest": root_guest}, "jacksonHostWounds": wounds, "jacksonWaveSpawns": {"host":spawn_host, "guest":spawn_guest, "reordered":True, "duplicates":True},
        "clickerFrenzy":clicker, "openingEnemyAnimation": opening, "jacksonWeaponMelee": weapon_melee, "jacksonWorldBullets": world_bullets,
        "guestCombat": {"host": combat_host, "guest": combat_guest, "hostWrites": 2, "firstReceiptDropped": True}}, indent=2) + "\n")
    print("PASS both mixed-character hideouts, signed encounter starts and disconnects, "
          "including Very Light hosts with Moderate and Grounded guest preferences")


if __name__ == "__main__":
    if len(sys.argv) > 3 and Path(sys.argv[3]).is_file():
        os.environ["NR_DEATH_TEST_RETAIL"] = str(Path(sys.argv[3]).resolve())
    main(sys.argv[1], Path(sys.argv[2]))
