"""Execute the compiled encounter overlays with the retail instruction encoding and simulated VM natives."""
import operator
import os
import struct
import sys
from pathlib import Path


def sid(text):
    value = 0xcbf29ce484222325
    for ch in text.encode():
        value = (value ^ ch) * 0x100000001b3 & 0xffffffffffffffff
    return value


def program(path):
    raw = path.read_bytes()
    count, = struct.unpack_from("<I", raw)
    ops = list(struct.iter_unpack("<4BI", raw[4:4+8*count]))
    assert all(ext == 0 for *_, ext in ops)
    return ops, [x for x, in struct.iter_unpack("<Q", raw[4+8*count:])]


class Vm:
    arithmetic = {1: operator.add, 2: operator.sub, 3: operator.mul, 5: operator.add, 7: operator.mul,
                  8: operator.truediv, 29: operator.eq, 30: operator.gt, 31: operator.ge, 32: operator.lt,
                  33: operator.le, 34: operator.eq, 35: operator.gt, 37: operator.lt, 39: operator.mod, 54: lambda a, b: a and b}

    def __init__(self):
        self.reg = [0] * 64
        self.memory = {4096: 0, 4108: 2}
        self.arrays = {11: [4, 8, 8], 12: [14, 18, 18], 13: [100, 102, 103, 104]}
        self.points = {100: (10, 2, 0), 102: (14, 3.5, 0), 103: (10, 3.51, 0), 104: (42, 2, 0)}
        self.settings = [2, 2, 1.5, 2, 3, 2]
        self.used = 0
        self.time = 0.0
        self.tick_due = False
        self.life = [100.0, 30.5]
        self.target_max = 0
        self.fail = False
        self.spawned = []
        self.fields = {}
        self.health = []
        self.hud = []
        self.commands = []
        self.lease = True

    def call(self, name, args):
        if name == sid("send-event"):
            command, *values = args
            self.commands.append((command, values))
            if command in (sid("nr-wave-door-check"), sid("nr-wave-anchor-check"),
                           sid("nr-wave-picked-marker"), sid("nr-wave-missing-locator")):
                return 0
            if command == sid("nr-wave-clear-begin"):
                self.clear_list = []
                return int(bool(getattr(self, "clear", None)))
            if command == sid("nr-wave-clear-point"):
                self.clear_list.append(values)
                return 0
            if command == sid("nr-wave-clear-pick"):
                return self.clear(values[0], self.clear_list)
            if command == sid("nr-encounter-row-factor"):
                if not self.lease: return 0
                return {0:self.settings[1], 3:self.settings[0], 2:self.settings[5], 1:1}.get(values[0], 0)
            if command == sid("nr-encounter-roster-scope"):
                return 13
            if command == sid("nr-assault-scale-begin"):
                return int(values == [0])
            if command == sid("nr-holdout-group-size"):
                assert values[1] == self.settings[5] or not self.lease
                assert values[2] == (min(values[0]*values[1], 128-self.used) if values[1] else values[0])
                return 0
            if command == sid("nr-encounter-row-limit"):
                return min(values[0]*values[1], 128-self.used)
            if command == sid("nr-encounter-roster-current"):
                return self.lease and values[0] == 13
            if command == sid("nr-encounter-door-near"):
                x, y, z, px, py, pz = values
                return (x-px)**2+(z-pz)**2 <= 16 and abs(y-py) <= 1.5
            if command in (sid("nr-encounter-authored-marker"),sid("nr-assault-scale-end"),sid("nr-boss-reset")):
                return 0
            if command == sid("nr-hunted-rate"):
                return self.settings[2]
            if command == sid("nr-hunted-recheck-cap"):
                return bool(values[0])
            if command == sid("nr-hunted-cap-factor"):
                return self.settings[3]
            if command == sid("nr-hunted-cap"):
                factor = values[1] if len(values) >= 2 else self.settings[3]
                return values[0] * factor
            if command == sid("nr-hunted-reinforcement-admission"):
                return self.settings[3] if len(values) == 4 and hasattr(self, "live_at_request") else 0
            if command == sid("nr-hunted-tick"):
                assert values == [self.time, self.fields[sid("survival-time-countdown")], values[2]]
                return self.tick_due and values[2]
            if command == sid("nr-boss-setup"):
                route, mode, target, maximum, hp, living = values
                if not self.lease or mode != 4 or not living or not 0 < hp <= maximum: return 1
                if getattr(self, "setup", None) == (route, target): return 0
                self.setup = (route, target)
                return self.settings[4]
            if command == sid("nr-boss-readback"):
                assert values[2:4] == values[4:] == self.life
                return 0
            if command == sid("nr-boss-factor"):
                assert len(values) == 1 or (len(values) == 2 and 1 <= values[1] <= 6)
                return self.settings[4] if values[0] == 4 else 1
            if command == sid("nr-boss-phase"):
                room, step, *args = values
                assert room in (sid("t2r-ratking-fight"), sid("t2r-courthouse-carpark"))
                if step in (0, 1, 2):
                    mode, maximum, hp = args
                    factor = self.settings[4] if mode == 4 else 1
                    if step == 1 and room == sid("t2r-courthouse-carpark"): return 1
                    if step == 2:
                        if factor == 1 or maximum == self.target_max: return 0
                        self.target_max = int(maximum * factor)
                    return factor
                if step in (3, 4):
                    assert args[:2] == args[2:] == self.life
                    return 0
                raise AssertionError(("unexpected phase step", step))
            if command == sid("nr-boss-secondary"):
                _, maximum, hp, factor = values
                assert factor == self.settings[4]
                if hp <= 0 or maximum == self.target_max:
                    return 0
                self.target_max = int(maximum*self.settings[4])
                return 1
            raise AssertionError(("unexpected encounter command", command))
        if name == sid("encounter--get-current-encounter-ddict"): return 4000
        if name == sid("ddict-is-valid?"): return args == [4000]
        if name == sid("ddict-get"):
            assert args == [4000, sid("mode")]
            return 4096
        if name == sid("darray-count"): return len(self.arrays[args[0]])
        if name == sid("darray-at"):
            group, index = args
            self.memory[8192] = self.arrays[group][index]
            self.memory[8204] = 7
            return 8192
        if name == sid("get-spawner-locator"):
            assert args[1] == 1
            return args[0] if args[0] in self.points else 0
        if name == sid("get-locator-position"):
            for i, v in enumerate(self.points[args[0]]): self.memory[12288+4*i] = v
            return 12288
        if name == sid("wait-spawn-npc"):
            self.spawned.append(tuple(args))
            return 0 if self.fail else 900 + len(self.spawned)
        if name in (sid("get-int32"),sid("get-boolean")):
            assert args[1] == sid("self")
            return self.fields.get(args[0], 0)
        if name in (sid("set-int32"),sid("set-boolean")):
            assert args[2] == sid("self")
            self.fields[args[0]] = args[1]
            return 0
        if name == sid("wave-manager-get-npc-alive-count"): return self.live_at_request
        if name == sid("get-current-time"): return self.time
        if name in (sid("hud-survival-update-spawn-countdown"),sid("hud-survival-set-spawn-countdown")):
            self.hud.append(args)
            return 0
        if name == sid("npc-alive?"): return self.life[1] > 0
        if name == sid("get-object-max-health"): return self.life[0]
        if name == sid("get-object-health"): return self.life[1]
        if name == sid("set-health-parameters"):
            self.health.append(args)
            self.life = list(args[-2:])
            return 0
        raise AssertionError(("unhandled native", hex(name), args))

    def run(self, program, pc, *stops):
        ops, pool = program
        r = self.reg
        for _ in range(5000):
            if pc in stops: return pc
            op, d, a, b, _ = ops[pc]
            pc += 1
            if op == 0: return None
            if op in self.arithmetic: r[d] = self.arithmetic[op](r[a],r[b])
            elif op == 12: r[d] = a + (b << 8)
            elif op in (21,63,74): r[d] = pool[a]
            elif op == 64: r[d] = struct.unpack("<f", struct.pack("<I",pool[a]))[0]
            elif op in (14,78,79,81): r[d] = self.memory[r[a]]
            elif op == 25: r[d] = int(r[a])
            elif op == 26: r[d] = float(r[a])
            elif op in (27,28): r[d] = self.call(r[a], list(r[49:49+b]))
            elif op == 45 or op == 46 and r[a] or op == 47 and not r[a]: pc = d+(b<<8)
            elif op in (46,47): pass
            elif op == 48: r[d] = not r[a]
            elif op == 59: r[d] = r[a]+b
            elif op == 60: r[d] = r[a]-b
            elif op == 67: r[d] = r[a]
            elif op == 93: assert r[d] in self.memory
            else: raise AssertionError(("unhandled opcode", op, pc-1))
        raise AssertionError("VM action did not return")


def roster(program, mode, used=0, lose_after=100, failed_first=False, factor=2):
    vm = Vm()
    vm.reg[2:5] = [11, 12, 13]
    vm.settings[5] = factor
    vm.used = used
    vm.memory[4096] = mode
    vm.run(program, 160, 161)
    count = vm.reg[24]
    for i in range(count+1):
        vm.reg[7] = vm.reg[8] = i
        if vm.run(program, 185, 197, 571) == 571: break
        schema = vm.memory[vm.reg[8]]
        vm.run(program, 238, 244)
        recipe = vm.memory[vm.reg[9]]
        assert recipe == schema + 10
        vm.reg[9], vm.reg[10] = recipe, (100 if i == 0 else (102 if failed_first and i==1 else 104))
        vm.lease = i < lose_after
        vm.fail = failed_first and i==0
        if vm.run(program, 298, 306, 557) == 306: vm.run(program, 306, 307)
    vm.run(program, 571, 572)
    return vm


class Theater(Vm):
    """Run the emitted instructions with simulated native returns at both thresholds."""
    arithmetic = {**Vm.arithmetic, 38: operator.le}

    def __init__(self, phase, repeats, fault=None):
        super().__init__()
        self.phase, self.repeats, self.fault = phase, repeats, fault
        runner, stalker, clicker = 0x72869bcb2f45e204, 0xd77e65ec54cef8ba, 0xfe1ee49a9990090d
        self.arrays = {1: [stalker,runner,clicker], 2:[clicker,clicker,stalker], 3:[]}
        self.clearance = self.waits = self.completed = self.combat = self.stock = 0
        self.pending = set()

    def call(self, name, args):
        if name == sid("get-symbol"):
            assert args[1] == sid("self")
            return 3 if args[0] == 0x841c9885ce33d25e else self.phase
        if name == 0x7e9b258728a55b2f:
            assert args == [self.phase]
            self.stock += 1
            return 0
        if name == sid("send-event"):
            cmd, *values = args
            if cmd == sid("nr-theater-open"):
                assert values == [self.phase]
                return 25 if self.repeats else 0
            token, phase, index, source, copy = values[:5]
            assert token == 25 and phase == self.phase and self.arrays[phase][index] == source
            if cmd == sid("nr-theater-before"):
                if self.fault == "closed" and copy: return 0
                if self.fault == "spent" and copy == 1: return 3 if phase == 1 or index == 0 else 0
                if (index,copy) not in self.pending:
                    self.pending.add((index,copy))
                    return 2
                self.fail = self.fault == "failed" and bool(copy)
                return 1
            assert cmd == sid("nr-theater-append")
            if not values[-1]: return 0
            assert values[-1] == self.arrays[3][-1]
            return int(copy < (2 if phase == 1 or index == 0 else 1))
        if name == 0x332313ec0e2cb328: return args[1]
        if name == 0x2e1754e916bac4f7:
            assert args[0] == 3 and args[1] and args[2] == 1
            self.arrays[3].append(args[1])
            return 1
        if name in (0x8067a910027e351a,0x1991ec40aa470114,0x3ecb7f69984e7aff,0x112e1f2d6043b09d):
            assert args[0] == self.arrays[3][-1]
            self.combat += 1
            return 1
        if name == 0xda32fa0240df12: return args[0]
        if name == 0x2659575c9085b5dd:
            self.clearance += 1
            return 2. if self.clearance % 2 else 0.
        if name == sid("wait-one-frame"):
            self.waits += 1
            return 0
        if name == 0x6ea932f74d4e2d09:
            assert args == [0xd3b25472fd7bc9a1]
            self.completed += 1
            return 1
        return super().call(name,args)


def theater(directory):
    for phase in (1,2):
        code = program(directory / f"ss-theater-infected-fight-{23+phase}.bin")
        solo = Theater(phase,False)
        solo.run(code,0)
        assert solo.stock == 1 and not solo.spawned
        for fault in (None,"failed","closed","spent"):
            vm = Theater(phase,True,fault)
            vm.run(code,0)
            expected = (6 if phase == 1 else 4) if fault == "spent" else 3 if fault else 9 if phase == 1 else 7
            assert len(vm.arrays[3]) == expected and vm.combat == 4*expected
            assert vm.clearance == 2*expected and vm.waits == len(vm.pending)+expected
            assert vm.completed == 1 and vm.stock == 0
            assert all(args[1:] == (0,0) for args in vm.spawned)
    print("PASS r782 compiled Theater loops, native arguments, append, combat, wait, failure, closure and phase end")


class HostRun(Vm):
    """A guest in the hideout before the host's run arrives."""
    def __init__(self, asks):
        super().__init__()
        self.asks, self.order, self.vendor = asks, [], 2
        self.create, self.custom, self.entering = False, False, 0
        self.own = {sid("darray-run-structure"): 71, sid("template"): 5}

    def call(self, name, args):
        if name == sid("send-event"):
            assert args == [sid("nr-await-host-run"), self.entering]
            self.order.append("ask")
            self.asks -= 1
            return sid("nr-theater-pending") if self.asks >= 0 else int(self.create)
        if name == sid("wait-one-frame"):
            self.order.append("frame")
            return 0
        if name == sid("is-script-running?"):
            self.vendor -= 1
            return int(self.vendor < 0)
        if name == sid("get-symbol"):
            assert args[1] == sid("self")
            return self.own[args[0]]
        if name in (sid("set-symbol"), sid("set-int32")):
            assert args[2] == sid("self")
            self.own[args[0]] = args[1]
            return 0
        self.order.append((name, *args))
        return {sid("run-gen--has-custom-run?"): int(self.custom), sid("run-gen--roll-template"): 9,
                sid("template--get-run-length"): 6, sid("encounter--player-in-hub?"): 1,
                sid("is-final-build?"): 1}.get(name, 0)


def host_run(directory):
    paths = sorted(directory.glob("ss-encounter-manager-*.bin"), key=lambda p: int(p.stem.rsplit("-", 1)[1]))
    wait, enter = map(program, paths[-2:])
    run = [(sid(n), *a) for n, *a in (
        ("run-gen--reset-run-svars",), ("run-gen--has-custom-run?",), ("run-gen--roll-template",),
        ("remove-treasure", sid("collectible-rogue-test-note")), ("run-gen--generate-run", 71, 9),
        ("template--get-run-length", 9), ("rogue-set-run-info", 9, 71))]
    custom = [(sid(n), *a) for n, *a in (
        ("run-gen--reset-run-svars",), ("run-gen--has-custom-run?",), ("run-gen--generate-curated-run", 71),
        ("rogue-set-run-info", 5, 71))]
    for asks in (0, 1, 300):
        for create, made in ((False, None), (True, False), (True, True)):
            v = HostRun(asks)
            v.create, v.custom = create, bool(made)
            v.run(wait, 0)
            tail = [] if not create else custom if made else run
            assert v.order == ["frame"]*2+["ask", "frame"]*asks+["ask"]+tail
            assert v.own.get(sid("run-length")) == (6 if create and not made else None)
    for asks, create, enters in ((1, False, False), (0, True, False), (0, False, True)):
        v = HostRun(asks)
        v.create, v.entering = create, 1
        v.run(enter, 0)
        assert v.order.count("ask") == 1 and "frame" not in v.order
        assert ((sid("go"), sid("respite"), 1) in v.order) == enters
        assert ((sid("rogue-set-run-active"), 1) in v.order) == enters
    print("PASS r827 the guest waits with a run of its own, then makes the run once with stock calls and enters the hideout")


class Progress(Vm):
    saved = {sid("encounter-depth"): 3, sid("completed-encounters"): 21, sid("encounter-index"): 4}

    def __init__(self):
        super().__init__()
        self.order = []

    def call(self, name, args):
        if name == sid("get-svar"): return self.saved[args[0]]
        if name == sid("rogue-get-is-resumed-run"): return 1
        self.order.append((name, *args))
        return 0


def run_progress(directory):
    paths = sorted(directory.glob("ss-encounter-manager-*.bin"), key=lambda p: int(p.stem.rsplit("-", 1)[1]))
    stock = ([(sid("broadcast-event"), sid("rogue-run-loaded"))], None, [(sid("rogue-force-remember-checkpoint"),)])
    assert len(paths) >= 5
    for place, (path, tail) in enumerate(zip(paths[-5:-2], stock, strict=True)):
        v = Progress()
        # The second action goes on to read an engine structure, so stop at its next stock step.
        end = v.run(program(path), 0, *(() if tail else (1,)))
        assert tail or end == 1 and v.reg[0] == sid("*encounter-tweaks*")
        assert v.order == [(sid("send-event"), sid("nr-run-progress"), place, 3, 21, 4, 1)] + (tail or []), v.order
    print("PASS r829 the run script reports its saved progress and keeps its stock steps")


def main(directory, roster_file):
    theater(directory)
    run_progress(directory)
    host_run(directory)
    wave = program(roster_file)
    for mode in (0, 2, 3):
        v = roster(wave, mode)
        assert [r for r, _, _ in v.spawned] == [14,18,18,14,18,18]
        assert [p for _, p, _ in v.spawned[:3]] == [100,104,104]
        assert all(p in (100,102) for _, p, _ in v.spawned[3:])
        assert any(p==102 for _, p, _ in v.spawned[3:])
    assert len(roster(wave, 0, used=124).spawned)==4
    assert len(roster(wave, 0, used=128).spawned)==0
    assert len(roster(wave, 0, lose_after=3).spawned)==3
    holdout=roster(wave,2,used=124)
    assert len(holdout.spawned)==4 and len(roster(wave,2,used=128).spawned)==0
    assert len(roster(wave,2,lose_after=3).spawned)==3
    assert (sid("nr-assault-scale-begin"),[2]) in holdout.commands
    assert not any(cmd==sid("nr-assault-scale-end") for cmd,_ in holdout.commands)
    print("PASS r381 compiled Holdout authored rows, remaining capacity and lease loss")
    f=roster(wave,0,failed_first=True)
    assert f.spawned[1][1] == 102 and f.reg[26] == 102
    assert [p for _,p,_ in roster(wave,1).spawned]==[100,104,104]

    hunted = program(directory/"ss-survival-manager-1.bin")
    v = Vm()
    left, base, next_spawn, stock_clock = map(sid,("survival-time-to-next-spawn","survival-time-to-next-spawn-start",
                                                  "survival-spawn-next-enemy?","survival-time-countdown"))
    v.fields.update({left:3,base:3, stock_clock:90,sid("survival-wave-active?"):1})
    for i in range(1,4):
        v.time=i/1.5;v.tick_due=True;v.reg[0:2]=[6,4]
        v.run(hunted,17,18)
        assert v.reg[0] and v.fields[stock_clock]==90 and bool(v.fields.get(next_spawn))==(i==3)
    assert v.fields[left]==3 and v.hud[-1]==[2.0,2.0]
    v.run(hunted,104,105)
    assert v.commands[-1] == (sid("nr-hunted-reinforcement-admission"), [4, 6, 8, 2])
    v.live_at_request = 9
    v.run(hunted,104,105)
    assert v.commands[-2:] == [(sid("nr-hunted-reinforcement-admission"), [4, 6, 8, 2]),
                               (sid("nr-hunted-reinforcement-admission"), [4, 9, 2])]
    v.reg[0:2]=[8,4];v.fields[next_spawn]=0
    v.run(hunted,17,18)
    assert not v.reg[0] and not v.fields[next_spawn]
    main_clock=program(directory/"ss-survival-manager-0.bin")
    assert v.run(main_clock,203,204,290)==290
    v.settings[2]=1
    assert v.run(main_clock,203,204,290)==204
    full=program(directory/"ss-survival-manager-2.bin")
    v.settings[3]=1;v.reg[0:2]=[7,4];v.run(full,10,11);assert v.reg[0]
    v.reg[0:2]=[3,4];v.run(full,10,11);assert not v.reg[0]

    v.memory[4096]=4
    for idx in (5,6,7,8,9,10,15):
        f=program(next(directory.glob(f"*-{idx}.bin")))
        # Last seven stock instructions marshal the two computed HP values.
        count={5:36, 6:36, 7:31, 8:31, 9:29, 10:31, 15:15}[idx]
        if idx in (5,6,7,8,9):
            boss = Vm()
            boss.memory[4096] = 4
            target = sid({5: "npc-scar-bow-boss-1", 6: "npc-scar-brute-boss-1", 7: "npc-super-slaver-1",
                          8: "npc-infected-super-stalker-3", 9: "npc-rog-arcade-bloater-1"}[idx])
            boss.reg[:6] = [sid("set-health-parameters"),target,0.,0.,125,84]
            boss.run(f,count-7)
            assert boss.health == [[target,0.,0.,375,252]]
            assert boss.commands[-1][0] == sid("nr-boss-readback")
            boss.reg[:6] = [sid("set-health-parameters"),target,0.,0.,125,84]
            boss.run(f,count-7)
            assert len(boss.health) == 1
        else:
            v.reg[4:6]=[125,84];v.run(f,count-7,count-6);assert v.reg[4:6]==[375,252]
    garage = program(next(directory.glob("*-11.bin")))
    v.reg[2] = 150
    v.run(garage, 11, 12)
    assert v.reg[2] == 450
    for idx, pc in ((12, 8), (13, 8)):
        f = program(next(directory.glob(f"*-{idx}.bin")))
        v.life, v.target_max, v.health = [100.0, 30.5], 0, []
        v.run(f, pc)
        assert v.life == [300, 91]
        v.run(f, pc)
        assert len(v.health) == 1
    for idx,pc,reg in ((14,15,1),(16,5,1),(16,17,1),(17,5,1),(17,12,1),(17,23,7)):
        f=program(next(directory.glob(f"*-{idx}.bin")))
        v.reg[reg]=100.;v.reg[0]=1.
        if idx == 14: v.reg[31] = v.settings[4]  # supplied by the gate before FAdd
        v.run(f,pc,pc+1)
        if idx==17 and pc==23: assert v.reg[7]==300
        elif idx==17 and pc==12: assert v.reg[1]==300. and v.reg[2]==1.
        else: assert v.reg[reg]==300.
    print("PASS r275 compiled roster, doorway, fractional reinforcement, HP and phase threshold instructions")


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]))
    if os.getenv("NR_BUDDY_MODULES") and os.getenv("NR_ENCOUNTER_START_MODULES"):
        from test_holdout_goal import check
        temp = Path(os.environ["TEMP"])
        check(Path(os.environ["NR_BUDDY_MODULES"]), Path(os.environ["NR_ENCOUNTER_START_MODULES"]) / "script-user-funcs-impl.bin",
              temp / "encounter-buddy-replay/defense.bin", temp / "encounter-spawn-replay/ss-prep-defense-manager.bin",
              program(Path(sys.argv[2])))
