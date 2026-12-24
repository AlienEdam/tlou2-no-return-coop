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
PENDING = sid("nr-theater-pending")


class Fight(Vm):
    arithmetic = {**Vm.arithmetic, 38: operator.le, 90: operator.ne}

    def __init__(self, sub, local=0, host=0):
        super().__init__()
        self.sub, self.local, self.host = sub, local, host
        self.memory[4096] = 4
        self.fields[WAVE] = 0
        self.frames = 0
        self.stalled = set()
        self.results, self.transitions, self.clamps, self.queries = [], [], [], []
        self.ordinals = Counter()
        self.arrays[sid("grp-wave-count-map-courthouse-carpark")] = list(range(101, 106))
        self.arrays.update({i + 201: group for i, group in enumerate(WAVES)})
        self.arrays[sid("all-enemy-npcs")] = []
        self.phase = self.groups = self.reserves = 0
        self.visible = False
        self.wait = 0
        self.hp = 3200
        self.shared = 1

    def call(self, name, args):
        if self.sub == COURT and name == sid("get-script-state"):
            return sid("phase-two" if self.clamps else "phase-one")
        if self.sub == COURT and name == sid("send-event"):
            if args[0] == sid("nr-boss-phase"):
                _, room, step, *values = args
                assert room == COURT
                # Another edit is in progress. Each step must ask again next frame.
                if step not in self.stalled:
                    self.stalled.add(step)
                    return PENDING
                if step == 1:
                    assert values[1] == values[2] == self.fields[sid("total-health")]
                    return int(bool(values[3]) and not self.health)
                if step == 3:
                    assert values[:2] == values[2:] == self.life
                    self.confirmed = getattr(self, "confirmed", 0) + 1
                    return 0
                if step == 16:
                    self.last_poll = values[3]
                    return 1
                if step == 9:
                    assert self.last_poll == values[0] and self.phase >= values[0]
                    if getattr(self, "refuse", False):
                        self.refuse = False
                        return 0
                    return 1
                if step == 15:
                    assert len(self.clamps) == values[3]
                    return 0
                raise AssertionError(args)
            if args[0] == sid("nr-boss-readback"):
                assert args[2] == sid("npc-infected-bloater-king-carpark-1")
                assert args[3:5] == args[5:] == self.life
                self.published = getattr(self, "published", 0) + 1
                return PENDING if self.published == 1 else 0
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
            if op == 8:
                return index >= self.fields[WAVE]
            if op == 12:
                return index == self.fields[WAVE] and index < 5
            if op in (9, 10, 11):
                return 0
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


class Blocked(Exception):
    pass


class Court(Fight):
    flag = sid("wave-requested?")
    thresholds = (.9, .75, .6, .45, .3)

    def __init__(self, local, host):
        super().__init__(COURT, local, host)
        self.fallback = False
        self.lookups = []
        self.requests = 0

    def call(self, name, args):
        if name == sid("get-object-health-percentage"):
            return self.pct
        if name == sid("get-float"):
            return {sid(f"wave-{i+1}-health"): t for i, t in enumerate(self.thresholds)}[args[0]]
        if name == sid("broadcast-event") and args == [sid("boss-request-wave")]:
            self.fields[self.flag] = True
            self.requests += 1
            return 0
        if name == sid("darray-at") and args[0] == sid("grp-wave-count-map-courthouse-carpark"):
            assert args[1] < 5
            self.lookups.append(args[1])
        if name == sid("send-event") and args[0] == sid("nr-scripted-boss") and args[2] == 1 and self.fallback:
            return 2
        if name == sid("wait-one-frame") or (name == sid("wait-boolean") and not self.fields.get(self.flag)):
            raise Blocked
        if name == sid("wait-boolean"):
            return 1
        return super().call(name, args)


def waves(action):
    opening, wait, members, request = map(action, (30, 31, 32, 44))

    def consume(c):
        try:
            c.run(wait, 0)
        except Blocked:
            return False
        c.fields[c.flag] = False
        c.run(members, 0)
        return True

    for host in range(6):
        for local in range(6):
            for count in range(1, 6):
                for schedule_first in (False, True):
                    for fallback in (False, True):
                        c = Court(local, host)
                        c.run(opening, 0)
                        for i, pct in enumerate(c.thresholds[:count]):
                            c.pct = pct - .01
                            if not schedule_first:
                                c.run(request, 0)
                                assert c.fields[c.flag] and not consume(c)
                            c.groups += 1
                            assert consume(c)
                            c.fallback = fallback and i == count - 1
                            if schedule_first:
                                c.run(request, 0)
                            assert c.fields[sid(f"wave-{i+1}-spawned")] and not c.fields[c.flag]
                            assert not consume(c)
                        assert c.lookups == list(range(count))
                        assert len(c.results) == host // 2 + sum(map(len, WAVES[:count]))
                        if count == 5:
                            c.run(members, 0)
                            assert len(c.lookups) == c.fields[WAVE] == 5
                        elif fallback:
                            c.pct = c.thresholds[count] - .01
                            c.run(request, 0)
                            assert consume(c) and not consume(c)
            c = Court(local, host)
            c.run(opening, 0)
            c.fallback = True
            c.pct = .2
            c.run(request, 0)
            c.run(request, 0)
            assert c.requests == 2 and consume(c) and not consume(c) and c.lookups == [0]
    print("PASS 720 Courthouse release orders and fallback cases, 36 coalesced requests, no sixth lookup")


def combat(action):
    poll, death, tension = map(action, (36, 37, 38))
    for event in (death, tension):
        for mode in ("lost", "host", "repeat", "local"):
            d = Fight(DUO)
            for at in range(2000, 12001, 20):
                # State::Decide timings and retry are exercised separately in C++.
                d.phase = int(at >= {"lost": 5300, "host": 5100, "repeat": 5300, "local": 2000}[mode]
                              and not d.transitions)
                d.run(event if at == 2000 or (at == 6000 and mode == "repeat") else poll, 0)
            assert d.transitions == [sid("combat-start")]
    print("PASS both combat events and six controls through 12000 ms with simulated schedule replies")


class Rat(Fight):
    arithmetic = {**Fight.arithmetic, 6: operator.sub}
    main, detached = sid("npc-ratking-bloater-1"), sid("npc-superstalker-2")

    def __init__(self, scale, start, damage):
        super().__init__(RAT)
        self.settings[4] = scale
        self.lives = {self.main: [1900*scale, 950*scale-damage], self.detached: [start, start]}
        self.damage = damage
        self.writes, self.received, self.published, self.bars = [], {}, {}, {}
        self.applied = set()
        self.pending_prior = False
        self.updates = 0
        self.offers = []
        self.fake = 950*scale

    def call(self, name, args):
        if name == sid("send-event") and args[0] == sid("nr-scripted-boss"):
            assert len(args) <= 7
            _, _, op, body, stock, *tail = args
            if op == 7:
                return stock
            if op == 9:
                assert self.lives[body] == tail
                self.published[body] = tail
                return 1
            if op == 10:
                self.offers.append((body, *tail))
                if tail[0]:
                    assert tail[1] == (self.lives[self.main][1] if body == self.detached else 0)
                if tail[0] == 2 and not self.pending_prior:
                    return 0
                if body not in self.received:
                    return 0
                if body in self.applied:
                    return 0x7fffffff if tail[0] and not self.pending_prior else 0
                return self.received[body][0]
            if op == 11:
                assert tail == self.lives[body] and body not in self.applied
                self.applied.add(body)
                return 0x7fffffff if tail == self.received[body] else self.received[body][1]
            raise AssertionError(args)
        if name == sid("disallow-invisible-while-prone/f"):
            self.updates += 1
            return 0
        if name == sid("event-arg-symbol"):
            return self.main
        if name == sid("event-object-damage"):
            return self.damage
        if name == sid("get-float"):
            return self.fake
        if name == sid("set-float"):
            self.fake = args[1]
            return 0
        if name == sid("t2r-ratking-calculate-stalker-damage-share"):
            return .75 * args[0]
        if name == sid("round-float-up"):
            return int(args[0] + .999999)
        if name == sid("get-object-health-percentage"):
            maximum, hp = self.lives[args[0]]
            return hp / maximum
        if name in (sid("get-object-health"), sid("get-object-max-health")):
            return self.lives[args[0]][int(name == sid("get-object-health"))]
        if name == sid("set-health-parameters"):
            self.lives[args[0]] = args[-2:]
            self.writes.append(tuple(args))
            return 0
        if name == sid("hud-boss-set-progress"):
            self.bars[args[0]] = args[2]
            return 0
        return super().call(name, args)


def rat_health(action):
    attack, reset, main_bar, detached_bar, update = map(action, (16, 17, 45, 46, 47))
    for bar in (main_bar, detached_bar):
        assert sid("set-health-parameters") not in bar[1] and sid("nr-scripted-boss") not in bar[1]
    for scale in (1, 2, 8):
        for base in (400, 600, 800):
            for hit in (20, 40, 48):
                for body, effect, bar in ((Rat.detached, attack, detached_bar), (Rat.main, reset, main_bar)):
                    h = Rat(scale, base*scale, hit)
                    h.run(effect, 0)
                    h.run(bar, 0)
                    assert len(h.writes) == 1 and h.published[body] == h.lives[body]
                    if body == Rat.detached:
                        assert h.lives[body] == [base*scale-3*hit//4]*2
                    if body == Rat.main and scale == 1 and hit == 40:
                        assert h.lives[body] == [1043, 500]
                    for order in ("result", "hp first", "bar first", "update first", "late", "absent", "host only"):
                        g = Rat(scale, base*scale, hit)
                        if order == "hp first":
                            g.lives[body][1] = h.lives[body][1]
                        if order not in ("absent", "late"):
                            g.received.update(h.published)
                        if order == "bar first":
                            g.run(bar, 0)
                            assert not g.writes and not g.offers
                        if order == "update first":
                            g.run(update, 0)
                            assert len(g.writes) == g.updates == 1
                        if order != "host only":
                            g.run(effect, 0)
                        if order == "late":
                            g.received.update(h.published)
                        before = len(g.writes)
                        g.run(bar, 0)
                        assert len(g.writes) == before
                        g.run(update, 0)
                        g.run(update, 0)
                        assert g.updates == 2 + (order == "update first")
                        g.run(bar, 0)
                        g.run(bar, 0)
                        assert g.writes == h.writes and g.lives == h.lives and g.bars == h.bars
                        if body == Rat.detached and order != "host only":
                            assert g.fake == h.fake
    print("PASS 27 Rat King cases, shared loss and phase reset, seven orders each, matching HP and read-only HUD fractions")


def rat_corrections(action):
    attack, update = map(action, (16, 47))
    body = Rat.detached
    host, guest = Rat(1, 400, 40), Rat(1, 400, 40)
    host.lives[body][1] = 380
    host.run(attack, 0)
    guest.run(attack, 0)
    assert guest.lives[body] == [370, 370] and host.lives[body] == [368, 350]
    guest.received.update(host.published)
    for _ in range(3):
        guest.run(update, 0)
    assert guest.lives == host.lives and len(guest.writes) == 2

    # Deliver the previous result before either scaled comparison, with
    # main HP already reflecting the next attack. Exercise both boundaries.
    for scale in (1, 2, 8):
        for combined in (False, True):
            for offset in (-1, 0, 1):
                g = Rat(scale, 400*scale, 40)
                g.lives[body][1] = 320*scale
                if combined:
                    g.lives[Rat.main][1] = 292*scale + offset
                    g.received[body] = [308*scale, 308*scale]
                else:
                    g.received[body] = [362*scale, 300*scale + offset]
                g.pending_prior = True
                g.run(attack, 0)
                assert len(g.writes) == 1 + (offset > 0)
                assert len(g.transitions) == (offset <= 0)
                if offset <= 0:
                    assert g.lives[body] == g.received[body]
    print("PASS Rat King 350/368 wound correction and 18 pending results across both scaled cutoffs")


def rat_main_only(action):
    attack, reset, main_bar, update = map(action, (16, 17, 45, 47))

    class MainOnly(Rat):
        def call(self, name, args):
            if name == sid("event-arg-symbol"):
                return self.detached
            if name == sid("send-event") and args[0] == sid("nr-scripted-boss") and args[2] == 7:
                body, stock = args[3:5]
                self.queries.append(body)
                if body == self.main:
                    assert not stock
                    return 3 if self.paired else 0
            return super().call(name, args)

    # The detached actor gives only the original local decision. Check that
    # the main still gets a say at either side of the scaled cutoff.
    for scale in (1, 2, 8):
        for initial in (480, 500, 950):
            for hit in (20, 40):
                for offset in (-1, 0, 1):
                    for paired in (True, False):
                        g = MainOnly(scale, 400*scale, 20*scale-offset)
                        g.paired = paired
                        g.lives[g.main][1] = initial*scale
                        g.lives[g.detached][1] = 300*scale + offset
                        g.run(attack, 0)
                        assert g.queries == [g.detached] + ([g.main] if offset <= 0 else [])
                        assert len(g.transitions) == int(not paired and offset <= 0)
                        if g.transitions:
                            g.run(reset, 0)
                        assert len(g.writes) == int(bool(g.transitions) and initial > 500)
                        if g.writes:
                            assert g.lives[g.main] == [1000*scale, 500*scale]
                        g.paired = True
                        g.received[g.main] = [1900*scale, (initial-hit)*scale]
                        before = len(g.writes)
                        for _ in range(4):
                            g.run(update, 0)
                            g.run(main_bar, 0)
                            assert g.lives[g.main] == g.received[g.main] and len(g.writes) == before+1
                            assert list(g.bars.values()) == [(initial-hit)/1900]
    print("PASS Rat King 54 main-only cutoffs and 54 gap controls, first update restores both health values")


def run(folder):
    def action(index):
        return program(next(folder.glob(f"*-{index}.bin")))

    waves(action)
    combat(action)
    rat_health(action)
    rat_corrections(action)
    rat_main_only(action)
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
            c.phase, c.refuse = 1, True
            c.run(action(33), 0)
            assert not c.clamps and not c.refuse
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
    assert c.health[0][0] == sid("self") and c.confirmed == 1 and c.published == 2
    assert c.stalled == {1, 3} and c.frames == 3
    print("PASS r813 Courthouse self setter once, each busy step retried without a second setter, refused claim then two clamps")
    for r.shared, end in ((0, 91), (1, 19)):
        r.reg[0] = True
        assert r.run(action(16), 18, 91, 19) == end
    print("PASS guarded duo and garage setters, wrong targets, Rat King shared loss and phase exit")
    print("PASS 36 Courthouse and duo difficulty pairs, 180 groups, both clamps, 48 reserve decisions and split handover")


if __name__ == "__main__":
    run(Path(sys.argv[1]))
