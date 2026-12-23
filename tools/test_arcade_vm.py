"""Replay the pinned Arcade actions using the existing offline instruction interpreter."""
from collections import Counter
import operator
from pathlib import Path
import subprocess
import sys

from test_encounter_scaling_vm import Vm, program, sid

R1, R2, R3, CLICKER, SHAMBLER = (
    "npc-rog-arcade-" + name for name in
    ("runner-reinf-1", "runner-reinf-2", "runner-reinf-3", "clicker-reinf-1", "shambler-reinf-1"))
LISTS = (((R1,), (R3, R2), (R1, SHAMBLER)), ((R1, R2), (R3, CLICKER), (R1, SHAMBLER)))
SOURCES = {sid(s): s for s in (R1, R2, R3, CLICKER, SHAMBLER)}
WAVE = sid("wave-count")
COUNT = sid("enemies-spawned-this-wave")
LIVE = sid("rog-arcade-bloater-reinf")
THRESHOLD = sid("current-threshold")


class Arcade(Vm):
    arithmetic = {**Vm.arithmetic, 38: operator.le}

    def __init__(self, local, host, guest, active, death, refusal):
        super().__init__()
        self.local, self.host, self.guest = local, host, guest
        self.active, self.death, self.refusal = active, death, refusal
        self.memory[4096] = 4
        self.fields.update({WAVE: 0, COUNT: 0})
        self.arrays[LIVE] = []
        self.floats = {sid(name): value for name, value in (
            ("wave-one-threshold", .95), ("wave-one-pre-meta-threshold", .85),
            ("wave-two-threshold", .75), ("wave-two-pre-meta-threshold", .625),
            ("wave-three-threshold", .4), ("respawn-cooldown", 12.),
            ("respawn-cooldown-pre-meta", 22.), ("seconds-between-enemy-spawns", 1.5))}
        for unlocked, waves in enumerate(LISTS):
            for wave, names in enumerate(waves):
                pre = "pre-meta-" if not unlocked and wave != 2 else ""
                symbol = "rog-arcade-bloater-reinf-spawners-" + pre + "wave-" + ("one", "two", "three")[wave]
                self.arrays[sid(symbol)] = list(map(sid, names))
        self.calls, self.recorded, self.pending = [], [], set()
        self.ordinals = Counter()
        self.frames = self.transitions = 0
        self.released = False

    def call(self, name, args):
        if name == sid("player-beat-arcade-in-meta?"):
            return self.local
        if name == sid("send-event"):
            cmd, *a = args
            if cmd == sid("nr-arcade-select"):
                assert a == [4, self.local] or (not self.fields[WAVE] and a == [4, self.local, 0])
                return 1 + self.host if self.active else 0
            if cmd == sid("nr-arcade-gate"):
                assert a[0] == self.fields[WAVE]
                return self.released if self.guest and self.active else a[1]
            if cmd == sid("nr-arcade-begin"):
                choice = 1 + self.host if self.active and self.fields[WAVE] < 2 else 0
                assert a == [self.fields[WAVE], 4, choice]
                return 39 if self.active else 0
            if cmd == sid("nr-arcade-before"):
                token, wave, index, source = a
                assert token == 39 and wave == self.fields[WAVE]
                assert source == sid(LISTS[self.host][wave][index])
                if self.guest and (wave, index) not in self.pending:
                    self.pending.add((wave, index))
                    return 2
                return int((wave, index) != self.refusal)
            if cmd == sid("nr-arcade-append"):
                token, wave, index, source, result, appended = a
                assert token == 39 and wave == self.fields[WAVE] and appended
                assert source == sid(LISTS[self.host][wave][index]) and result == self.arrays[LIVE][-1]
                self.recorded.append((source, result))
                return 1
        if name == sid("get-float"):
            return self.floats[args[0]]
        if name == sid("set-float"):
            self.floats[args[0]] = args[1]
            return 0
        if name == sid("get-object-health-percentage"):
            return self.percent
        if name == sid("timer-running?"):
            return self.timer
        if name == sid("go"):
            assert args == [sid("spawn-reinforcements"), 1]
            self.transitions += 1
            return 0
        if name == sid("spawn-entity"):
            source = args[0]
            assert args[1:] == [0, 0]
            entity = sid(f"{SOURCES[source]}-{self.ordinals[source]}")
            self.ordinals[source] += 1
            self.calls.append(("spawn", source, entity))
            return entity
        if name == sid("npc-set-force-drop-table"):
            assert args[1] == sid("*t2r-boss-support-ammo-only-drop-table*")
            self.calls.append(("drop", args[0]))
            return 0
        if name == sid("npc-set-zone-region"):
            assert args[1] == sid("rgn-zone-arcade-boss-fight-reinforcements-1")
            self.calls.append(("zone", args[0]))
            return 0
        if name == sid("new-boxed-value"):
            assert args[0] == 7
            return args[1]
        if name == sid("darray-append"):
            assert args[0] == LIVE and args[2] == 1
            self.calls.append(("append", args[1]))
            self.arrays[LIVE].append(args[1])
            return 0
        if name == sid("++"):
            assert args[0] == COUNT
            self.fields[COUNT] += 1
            return self.fields[COUNT]
        if name == sid("wait-one-frame"):
            self.frames += 1
            return 0
        if name == sid("wait"):
            assert args == [1.5]
            self.calls.append(("wait", 1.5))
            if self.death:
                # A1 removes the sole member and clears this counter.
                assert len(self.arrays[LIVE]) == 1
                self.arrays[LIVE].clear()
                self.fields[COUNT] = 0
            return 0
        if name == sid("start-timer"):
            assert args == [sid("respawn-timer"), 12. if self.host else 22., sid("self"), 1]
            return 0
        return super().call(name, args)


class TimedArcade(Arcade):
    """Replay C++ decisions. Only the retail VM calls and body observations are simulated."""

    def __init__(self, wave, host, local, guest, go, selected, token, first, second):
        super().__init__(local, host, guest, bool(token), False, None)
        self.fields[WAVE] = wave
        self.go, self.selected, self.token = go, selected, token
        self.results = [entity for entity in (first, second) if entity]
        self.events, self.cooldowns = [], []
        if wave == 2:
            self.ordinals[sid(R1)] = 1

    def call(self, name, args):
        if name == sid("start-timer"):
            self.cooldowns.append(args[1])
        if name == sid("send-event"):
            cmd, *a = args
            wave = self.fields[WAVE]
            if cmd == sid("nr-arcade-gate"):
                assert a == [wave, not self.timer and self.percent <= self.floats[THRESHOLD]]
                return self.go if self.guest else a[1]
            self.events.append(cmd)
            if cmd == sid("nr-arcade-select"):
                assert a == [4, self.local] or (not wave and a == [4, self.local, 0])
                return self.selected
            if cmd == sid("nr-arcade-begin"):
                assert a == [wave, 4, self.selected]
                return self.token
            assert a[:2] == [self.token, wave] and self.token
            index, source = a[2:4]
            assert index == len(self.recorded) and source == sid(LISTS[self.host][wave][index])
            if cmd == sid("nr-arcade-before"):
                assert len(a) == 4 and self.results[index]
                return 1
            assert cmd == sid("nr-arcade-append") and a[4:] == [self.results[index], 1]
            self.recorded.append(a[4])
            return 1
        return super().call(name, args)

    def replay(self, trigger, loop, recovery=None):
        wave = self.fields[WAVE]
        if recovery:
            select, threshold_choice, timer, timer_choice = recovery
            self.selected, member_choice = threshold_choice, self.selected
            self.run(select, 0)
            assert self.floats[THRESHOLD] == ((.85, .625, .4), (.95, .75, .4))[self.host][wave]
            assert self.events == ([sid("nr-arcade-select")] if wave < 2 else [])
            self.events.clear()
            self.selected = member_choice
            self.percent = (.80, .60, .40)[wave]
            if self.guest:
                # Both timers are off. The first result or fallback arrives at 10600.
                recovered = self.go
                self.timer, self.go = False, False
                self.run(trigger, 0)
                assert not self.transitions
                self.go = recovered
        else:
            self.floats[THRESHOLD] = self.percent = .4 if wave == 2 else .95
        if not self.guest:
            self.timer = True
            self.run(trigger, 0)
            assert not self.transitions
        self.timer = not recovery and self.guest and wave == 0
        self.run(trigger, 0)
        assert self.transitions == 1
        self.reg[31] = 99  # No save lookup in wave three.
        self.run(loop, 0)
        expected = []
        events = ["select", "begin"] if wave < 2 else ["begin"]
        for source in LISTS[self.host][wave]:
            entity = sid(f"{source}-{int(wave == 2 and source == R1)}")
            expected.extend([("spawn", sid(source), entity), ("drop", entity),
                             ("zone", entity), ("append", entity), ("wait", 1.5)])
            if self.token:
                events.extend(["before", "append"])
        if recovery:
            self.selected = timer_choice
            self.run(timer, 0)
            assert self.cooldowns == [12. if self.host else 22.]
            assert not self.frames and self.fields[COUNT] == len(LISTS[self.host][wave])
            events.append("select")
        assert self.events == [sid("nr-arcade-" + event) for event in events]
        assert self.calls == expected and self.recorded == self.results
        assert self.arrays[LIVE] == [row[2] for row in expected if row[0] == "spawn"]


def recovery_pair(row, select, trigger, loop, timer):
    age, renew, host, local, wave, go, hp, hs, ht, hc, gp, gs, gt, gc, first, second = row
    fallback = age > 500 and (not renew or wave < 2)
    assert go and (ht, gt) == ((0, 0) if fallback else (19, 39))
    seats = []
    for guest, save, threshold, choice, token, cooldown in (
            (False, host, hp, hs, ht, hc), (True, local, gp, gs, gt, gc)):
        vm = TimedArcade(wave, host, save, guest, go, choice, token, first, second)
        vm.replay(trigger, loop, (select, threshold, timer, cooldown))
        assert len(vm.recorded) == (0 if fallback else len(LISTS[host][wave]))
        seats.append(vm)
    assert seats[0].calls == seats[1].calls
    return seats


class ScheduleArcade(Arcade):
    """One guest VM across all waves, including a late first signed decision."""

    def __init__(self, row, window=None):
        if window == "B7":
            host, local, _, order, _, network, read, queued, *self.replies = row
            delay = read - 9990 if order <= 3 else 60000
            frames = 157 if order == 1 else 160 if order >= 5 else 158
            if order >= 5 or (read > 12490 or order == 4) and host != local:
                assert not any(self.replies[1::4]) and not any(self.replies[2::4])
        elif window:
            host, local, wave, point, age, network, read, queued, *self.replies = row
            delay = read - 9990 if window == "B6" else 10
            frames = 157 if window == "B6" else 1 + int(not wave and point <= 2)
        else:
            host, local, delay, order, frames, elapsed, *self.replies = row
            assert elapsed >= min(delay, 2500) and (elapsed <= 2500 or order == 1)
        super().__init__(local, host if delay <= 2500 else local, True, False, False, None)
        self.window = window
        self.polls = frames
        self.expected_frames = frames
        self.cooldowns = []
        self.before = self.paired = 0
        self.begins = []
        self.selecting = False
        assert bool(frames) == (delay != 0)

    def call(self, name, args):
        if name == sid("send-event"):
            cmd, *a = args
            wave = self.fields[WAVE]
            choice, token, mask, timer = self.replies[4*wave:4*wave+4]
            if cmd == sid("nr-arcade-gate"):
                assert a == [wave, 1]
                return 1
            if cmd == sid("nr-arcade-select"):
                assert a == [4, self.local] + ([0] if self.selecting and not wave else [])
                if self.selecting:
                    if self.polls:
                        assert not self.calls and not self.begins and self.frames + self.polls == self.expected_frames
                        self.polls -= 1
                        return 3
                    return choice
                return 0 if not wave and not self.begins else timer
            if cmd == sid("nr-arcade-begin"):
                assert a == [wave, 4, choice] and self.frames == self.expected_frames
                self.begins.append(wave)
                return token
            assert a[:2] == [token, wave] and (token == 39 or self.window == "B5" and token == 41)
            index = a[2]
            assert a[3] == sid(LISTS[self.host][wave][index])
            if cmd == sid("nr-arcade-before"):
                self.before += 1
                return int(bool(mask & (1 << index)))
            assert cmd == sid("nr-arcade-append") and mask & (1 << index)
            assert a[4:] == [self.arrays[LIVE][-1], 1]
            self.paired += 1
            return 1
        if name == sid("start-timer"):
            self.cooldowns.append(args[1])
        return super().call(name, args)

    def replay(self, select, trigger, loop, timer):
        expected, occurrences = [], Counter()
        callbacks = pairs = 0
        for wave, names in enumerate(LISTS[self.host]):
            self.fields[WAVE], self.fields[COUNT] = wave, 0
            self.run(select, 0)
            threshold = self.host if wave else self.local
            assert self.floats[THRESHOLD] == ((.85, .625, .4), (.95, .75, .4))[threshold][wave]
            self.timer, self.percent = False, (.8, .6, .4)[wave]
            self.run(trigger, 0)
            self.selecting = True
            self.run(loop, 0)
            self.selecting = False
            self.run(timer, 0)
            assert self.fields[COUNT] == len(names)
            _, token, mask, _ = self.replies[4*wave:4*wave+4]
            callbacks += len(names) if token else 0
            pairs += mask.bit_count()
            for source in names:
                entity = sid(f"{source}-{occurrences[source]}")
                occurrences[source] += 1
                expected.extend([("spawn", sid(source), entity), ("drop", entity), ("zone", entity),
                                 ("append", entity), ("wait", 1.5)])
            assert self.calls == expected and self.arrays[LIVE] == [c[2] for c in expected if c[0] == "spawn"]
            if not self.window:
                self.local ^= 1  # Later save queries cannot replace the first choice.
        assert self.transitions == 3 and self.begins == [0, 1, 2] and occurrences[R2] == 1
        assert self.cooldowns == [12. if self.host else 22.] * 3
        assert self.frames == self.expected_frames and not self.polls
        assert (self.before, self.paired) == (callbacks, pairs)
        return sum(occurrences.values())


def timing(executable, select, trigger, loop, timer):
    output = subprocess.check_output([executable, "arcade-timing"], text=True)
    ages, orders, recovery, schedules = [], [], [], []
    gaps, reads, races, requests = [], [], [], Counter()
    originals = 0
    for line in output.splitlines():
        if line.startswith("B1 "):
            age, host_token, go, guest_token, first, second = map(int, line.split()[1:])
            ages.append(age)
            for guest, token in ((False, host_token), (True, guest_token)):
                TimedArcade(2, 1, 1, guest, go, 0, token, first, second).replay(trigger, loop)
        elif line.startswith("B2 "):
            host, local, delta, go, choice, token, first, second = map(int, line.split()[1:])
            orders.append((host, local, delta))
            TimedArcade(0, host, local, True, go, choice, token, first, second).replay(trigger, loop)
        elif line.startswith("B3 "):
            row = tuple(map(int, line.split()[1:]))
            recovery.append(row[:5])
            recovery_pair(row, select, trigger, loop, timer)
        elif line.startswith("B4 "):
            row = tuple(map(int, line.split()[1:]))
            schedules.append(row[:4])
            originals += ScheduleArcade(row).replay(select, trigger, loop, timer)
        elif line.startswith(("B5 ", "B6 ", "B7 ")):
            window, *values = line.split()
            row = tuple(map(int, values))
            h, local, wave, point, age, network, read, queued = row[:8]
            if window == "B5":
                gaps.append((h, local, wave, point, age))
            elif window == "B6":
                reads.append((h, local, network, read, queued))
            else:
                races.append((queued, h, local, network, read, point))
            requests[window] += ScheduleArcade(row, window).replay(select, trigger, loop, timer)
    assert ages == [499, 500, 501, 550, 575]
    assert orders == [(h, g, d) for h in (0, 1) for g in (0, 1) for d in (0, 1, 16, 32)]
    print("PASS r793 Arcade 10 final-wave and 16 first-wave VM replays with C++ replies and exact side effects")
    assert recovery == [(a, r, h, g, w) for a in (499, 500, 501, 516, 550, 575) for r in (0, 1)
                        for h in (0, 1) for g in (0, 1) for w in range(3)]
    print("PASS r793 Arcade 144 recovery pairs, exact spawn IDs, drops, zones, appends, waits and cooldowns")
    assert schedules == [(h, g, d, order) for h in (0, 1) for g in (0, 1)
                         for d in (0, 8, 2400, 2500, 2600, 60000) for order in range(4)]
    assert originals == 528
    print("PASS r793 Arcade 96 three-wave VM schedules, one Runner 2 each, 528 originals with all effects")
    assert gaps == [(h, 1-h, w, p, age) for h in (0, 1) for w in range(3) for p in range(9)
                    for age in (15, 516) if not (p == 2 and w or p == 7 and not w and not h)]
    clocks = [(12480, 12496), (12496, 12480), (12480, 12480), (12496, 12496), (12490, 12490), (12491, 12491)]
    assert reads == [(h, g, n, r, q) for h in (0, 1) for g in (0, 1) for n, r in clocks for q in (0, 1)]
    assert requests["B5"] == 540 and requests["B6"] == 264
    print("PASS r793 Arcade 98 reconnect and 48 socket VM schedules, 804 originals with all effects")
    pairs = [(12480, 12480), (12480, 12488), (12488, 12488), (12488, 12490),
             (12490, 12490), (12496, 12480), (12496, 12496), (12480, 12496)]
    expected = []
    for q in (0, 1):
        for h in (0, 1):
            for g in (0, 1):
                expected.extend((q, h, g, n, r, order) for n, r in pairs for order in (1, 2, 3)
                                if order != 3 or h != g and max(n, r) <= 12490)
                expected.extend((q, h, g, 12488, 12488, order) for order in (4, 5, 6))
    assert races == expected and len(races) == 172 and requests["B7"] == 946
    print("PASS r793 Arcade 148 deadline and 24 invalid or stalled VM schedules, 946 originals with all effects")


def check(directory, executable=None):
    select, trigger, loop, timer = [
        program(directory / f"ss-t2r-flo-arcade-bloater-fight-reinforcements-{i}.bin")
        for i in (26, 27, 28, 29)]
    setup = program(directory / "ss-t2r-flo-arcade-bloater-fight-9.bin")
    target = sid("npc-rog-arcade-bloater-1")
    for mode in (0, 4, 255):
        vm = Vm()
        vm.memory[4096] = mode
        for _ in range(2):
            vm.reg[:6] = [sid("set-health-parameters"), target, 0., 0., 1200, 855]
            vm.run(setup, 22)
        expected = [[target, 0., 0., 3600, 2565]] if mode == 4 else [[target, 0., 0., 1200, 855]] * 2
        assert vm.health == expected and vm.commands[0][1][:3] == [sid("t2r-arcade-fight"), mode, target]
    # With no pairing token, a death during every wait can clear the
    # counter. The original array still ends after its last real member.
    for save, waves in enumerate(LISTS):
        vm = Arcade(save, save, True, False, True, None)
        for wave, names in enumerate(waves):
            vm.fields[WAVE] = wave
            vm.run(loop, 0)
            assert not vm.fields[COUNT] and not vm.arrays[LIVE]
        assert [SOURCES[c[1]] for c in vm.calls if c[0] == "spawn"] == [s for names in waves for s in names]
        assert [c[0] for c in vm.calls] == ["spawn", "drop", "zone", "append", "wait"] * (5 + save)
    print("PASS r793 Arcade both unpaired schedules keep each original once when deaths reset the counter")
    cases = 0
    for host in (0, 1):
        for active, guest in ((False, False), (True, False), (True, True)):
            for death in ((False, True) if active else (False,)):
                for refusal in ((None, (0, 0)) if active else (None,)):
                    v = Arcade(host ^ guest, host, guest, active, death, refusal)
                    expected, counts = [], Counter()
                    for wave, sources in enumerate(LISTS[host]):
                        v.fields[WAVE], v.fields[COUNT], v.released = wave, 0, False
                        v.run(select, 0)
                        threshold = ((.85, .625, .4), (.95, .75, .4))[host][wave]
                        assert v.floats[THRESHOLD] == threshold
                        v.timer, v.percent = False, threshold + .001
                        v.run(trigger, 0)
                        v.timer, v.percent = True, threshold
                        v.run(trigger, 0)
                        assert v.transitions == wave
                        v.timer = False
                        if guest:
                            v.run(trigger, 0)
                            assert v.transitions == wave
                            v.released, v.percent, v.timer = True, 1., True
                        v.run(trigger, 0)
                        assert v.transitions == wave + 1
                        v.run(loop, 0)
                        v.run(timer, 0)
                        for source in sources:
                            entity = sid(f"{source}-{counts[source]}")
                            counts[source] += 1
                            expected.extend([("spawn", sid(source), entity), ("drop", entity),
                                             ("zone", entity), ("append", entity), ("wait", 1.5)])
                        assert v.calls == expected
                    assert len(v.recorded) == (sum(counts.values()) - bool(refusal) if active else 0)
                    assert v.frames == (sum(counts.values()) if guest else 0)
                    cases += 1
    print(f"PASS r793 Arcade {cases} compiled VM cases, thresholds, timers, opposite saves, death during wait and stock calls")
    timing(executable or Path(__file__).resolve().parents[1] / "build/standalone-tests.exe", select, trigger, loop, timer)


if __name__ == "__main__":
    check(Path(sys.argv[1]), sys.argv[2] if len(sys.argv) > 2 else None)
