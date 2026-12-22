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
            if command == sid("nr-boss-factor"):
                return self.settings[4] if values == [4] else 1
            if command == sid("nr-boss-secondary"):
                _, maximum, hp = values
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


def main(directory, roster_file):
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
        v.reg[4:6]=[125,84];v.run(f,count-7,count-6);assert v.reg[4:6]==[375,252]
    garage = program(next(directory.glob("*-11.bin")))
    v.reg[2] = 150
    v.run(garage, 11, 12)
    assert v.reg[2] == 450
    for idx, pc in ((12, 4), (13, 8)):
        f = program(next(directory.glob(f"*-{idx}.bin")))
        v.life, v.target_max, v.health = [100.0, 30.5], 0, []
        v.run(f, pc)
        assert v.life == [300, 91]
        v.run(f, pc)
        assert len(v.health) == 1
    for idx,pc,reg in ((14,15,1),(16,5,1),(16,17,1),(17,5,1),(17,12,1),(17,23,7)):
        f=program(next(directory.glob(f"*-{idx}.bin")))
        v.reg[reg]=100.;v.reg[0]=1.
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
