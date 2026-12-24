"""Exercise the emitted boss actions with simulated native calls and schedule replies."""
import operator
import sys
from collections import Counter
from pathlib import Path

from test_encounter_scaling_vm import Vm, program, sid


COURT = sid("t2r-courthouse-carpark")
DUO = sid("t2r-brute-archer-fight")
RAT = sid("t2r-ratking-fight")
LEVELS = [sid(s) for s in ("ultra-easy", "easy", "normal", "hard", "survivor", "grounded")]
SOURCES = {
    sid(f"npc-infected-{kind}-courthouse-carpark-{i}"): f"npc-infected-{kind}-courthouse-carpark-{i}"
    for kind, count in (("runner", 4), ("stalker", 2), ("clicker", 1))
    for i in range(1, count + 1)
}
R1, R2, R3, R4, S1, S2, C1 = SOURCES
WAVES = ((R1, R2), (R1, R2, R3), (R4, S1), (S1, S2), (S1, C1))
WAVE = sid("wave-count")


class Fight(Vm):
    arithmetic = {**Vm.arithmetic, 38: operator.le, 90: operator.ne}

    def __init__(self, sub, local=0, host=0):
        super().__init__()
        self.sub, self.local, self.host = sub, local, host
        self.memory[4096] = 4
        self.fields[WAVE] = 0
        self.frames = 0
        self.results, self.transitions, self.clamps, self.queries = [], [], [], []
        self.ordinals = Counter()
        self.arrays[sid("grp-wave-count-map-courthouse-carpark")] = list(range(101, 106))
        self.arrays.update({i + 201: group for i, group in enumerate(WAVES)})
        self.arrays[sid("all-enemy-npcs")] = []
        self.phase = self.groups = self.reserves = 0
        self.visible = False
        self.wait = 0
        self.hp = 3200
        self.shared = 2

    def call(self, name, args):
        if name == sid("send-event") and args[0] == sid("nr-scripted-boss"):
            _, sub, op, index, raw, *tail = args
            assert sub == self.sub
            self.queries.append((op, index, raw))
            if op == 0:
                if self.frames < self.wait:
                    return 3
                if sub == DUO:
                    assert raw == (self.local > 1)
                    return self.host > 1
                assert raw == LEVELS[self.local]
                return LEVELS[self.host]
            if op == 1:
                assert raw == 2
                return int(index < self.groups)
            if op == 2:
                assert self.spawned[-1] == (raw, tail[0])
                self.results.append((index, raw, *tail))
                return 0
            if op in (3, 4):
                return index <= self.phase
            if op == 5:
                assert raw == (len(self.arrays[sid("all-enemy-npcs")]) < 6 - index and not self.visible)
                return (self.reserves >> (index - 1)) & 1
            if op == 6:
                return 3 if self.frames < self.wait else 1
            if op == 7:
                return self.shared
            raise AssertionError(args)
        if name == sid("wait-one-frame"):
            self.frames += 1
            if self.frames > 32:
                raise AssertionError("unexpected repeat")
            return 0
        if name == sid("get-difficulty-setting-enemies"):
            return self.local
        if name == sid("ss-bloater-king-infected-waves--current-difficulty-to-symbol"):
            return LEVELS[self.local]
        if name in (sid("tag-symbol"), sid("object-spawned?")):
            return 1
        if name == sid("set-symbol"):
            self.fields[args[0]] = args[1]
            return 0
        if name == sid("get-symbol"):
            return self.fields[args[0]]
        if name == sid("ddict-get") and args[0] in range(101, 106):
            assert args[1] == LEVELS[self.host]
            self.memory[16000], self.memory[16012] = args[0] + 100, 7
            return 16000
        if name in (sid("begin-foreach"), sid("end-foreach")):
            return 0
        if name == sid("++"):
            self.fields[args[0]] += 1
            return self.fields[args[0]]
        if name in (sid("spawn-entity"), sid("wait-spawn-entity")):
            source = args[0]
            result = sid(f"{SOURCES[source]}-{self.ordinals[source]}") if source in SOURCES else source
            self.ordinals[source] += 1
            self.spawned.append((source, result))
            return result
        if name == sid("go"):
            self.transitions.append(args[0])
            return 0
        if name == sid("get-object-health"):
            return self.hp if not self.health else self.life[1]
        if name == sid("get-float"):
            return {sid("phase-two-transition-health"): 2134, sid("phase-three-transition-health"): 1068}[args[0]]
        if name == sid("set-object-health"):
            self.clamps.append(args[1])
            return 0
        if name == sid("is-spawner-on-screen?"):
            return self.visible
        if name in (sid("npc-set-script-high-priority"), sid("npc-set-script-low-priority"),
                    sid("disallow-unaware-tension"), sid("broadcast-event")):
            return 0
        if name == sid("tension-mode-is?"):
            return True
        return super().call(name, args)


def run(folder):
    def action(index):
        return program(next(folder.glob(f"*-{index}.bin")))

    for local in range(6):
        for host in range(6):
            c = Fight(COURT, local, host)
            c.wait = 2
            c.run(action(30), 0)
            opening = host // 2
            assert len(c.results) == opening and c.frames == 2
            for wave, group in enumerate(WAVES):
                c.groups = wave + 1
                c.run(action(31), 0)
                c.run(action(32), 0)
                assert c.fields[WAVE] == wave + 1
                for slot, (index, source, result, member) in enumerate(c.results[-len(group):]):
                    assert wave == index and member == slot and source == group[slot] and result
            assert len(c.spawned) == len(c.results) == opening + 11
            assert c.ordinals[S1] == 3 and c.ordinals[R1] == c.ordinals[R2] == 2
            # Simulate overshoot, then an above-threshold guest with both host clamps.
            c.hp = 1
            c.run(action(33), 0)
            assert not c.clamps
            c.hp = 3200
            for c.phase in (1, 2, 2):
                c.run(action(33), 0)
            assert c.clamps == [2134, 1068]
            d = Fight(DUO, local, host)
            d.wait = 2
            d.run(action(35), 0, 22)
            assert len(d.results) == int(host > 1) and d.frames == 2
            for i in (36, 37, 38):
                for phase in (0, 1):
                    d.phase = phase
                    d.transitions.clear()
                    d.run(action(i), 0)
                    assert d.transitions == [sid("combat-start")] * phase
    for count in (3, 4, 5):
        for visible in (False, True):
            for mask in range(4):
                for i in range(2):
                    d = Fight(DUO)
                    d.arrays[sid("all-enemy-npcs")] = [1] * count
                    d.visible, d.reserves = visible, mask
                    end = d.run(action(39 + 2*i), 0, 14, 17)
                    assert end == (17 if mask & (1 << i) else 14)
                    if end == 17:
                        d.run(action(40 + 2*i), 0)
                        assert len(d.results) == 1 and d.results[0][0] == i + 1
    r = Fight(RAT)
    r.wait = 3
    r.run(action(43), 0)
    assert r.frames == 3
    for idx, target in ((5, "npc-scar-bow-boss-1"), (6, "npc-scar-brute-boss-1")):
        for wrong in (False, True):
            d = Fight(DUO)
            tag = sid("unrelated" if wrong else target)
            for _ in range(2):
                d.reg[:6] = [sid("set-health-parameters"), tag, 0., 0., 240, 230]
                d.run(action(idx), 29)
            assert d.life == ([240, 230] if wrong else [720, 690])
            assert len(d.health) == (2 if wrong else 1)
    c = Fight(COURT)
    c.fields[sid("total-health")] = 3200
    c.run(action(34), 0)
    c.run(action(34), 0)
    assert c.life == [3200, 3200] and len(c.health) == 1
    for r.shared, end in ((0, 91), (1, 19), (2, None)):
        r.reg[0] = True
        assert r.run(action(16), 18, 91, 19) == end
    print("PASS guarded duo and garage setters, wrong targets, Rat King shared loss and phase exit")
    print("PASS 36 Courthouse and duo difficulty pairs, 180 groups, both clamps, 48 reserve decisions and split handover")


if __name__ == "__main__":
    run(Path(sys.argv[1]))
