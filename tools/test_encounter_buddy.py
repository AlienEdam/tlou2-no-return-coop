"""Replay the installed buddy action and Holdout instructions with retail DC00 managers."""
import struct
import sys
from pathlib import Path
from test_encounter_scaling_vm import Vm, program, sid


def unpack(data, fmt, at):
    return struct.unpack_from("<" + fmt, data, at)


class Module:
    def __init__(self, path):
        self.raw = data = path.read_bytes()
        self.actions = {}
        count, root = unpack(data, "IQ", 20)
        for i in range(count):
            name, kind, item = unpack(data, "QQQ", root + 24*i)
            if kind == sid("script-lambda"):
                self.actions[name] = item
            if kind != sid("state-script"):
                continue
            states, size = unpack(data, "QH", item + 40)
            for j in range(size):
                state, blocks, table = unpack(data, "QQQ", states + 24*j)
                for k in range(blocks):
                    block = table + 80*k
                    event_kind, _, event = unpack(data, "IIQ", block)
                    tracks, = unpack(data, "H", block + 34)
                    start, = unpack(data, "Q", block + 40)
                    for t in range(tracks):
                        track, _, length, _, actions = unpack(data, "QHHIQ", start + 24*t)
                        for index in range(length):
                            self.actions[name, state, event_kind, event, track, index], = unpack(data, "Q", actions + 16*index)

    def get(self, key):
        code, symbols, _, size = unpack(self.raw, "QQQQ", self.actions[key])
        count = (symbols-code)//8
        ops = list(struct.iter_unpack("<4BI", self.raw[code:symbols]))
        pool = list(unpack(self.raw, "Q"*((size-12)//4-count), symbols))
        for op, _, a, _, _ in ops:
            if op == 63 and 0x80000000 <= pool[a] <= 0xffffffff:
                pool[a] -= 1 << 32
        return ops, pool

    def action(self, owner, state, index, track="main", kind=0, event=0):
        return self.get((sid(owner), sid(state), kind, sid(event) if event else 0, sid(track), index))


class Outcome(Exception):
    pass


class Replay(Vm):
    def __init__(self, modules, receiver):
        super().__init__()
        self.modules = modules
        self.receiver = receiver
        self.marker = []
        self.marked = True
        self.current = sid("lev")
        self.stage = "setup"
        self.alive = self.spawned = self.requests = 0
        self.pending = False
        self.calls = []
        self.events = []
        self.broadcasts = []
        self.stats = {}
        self.death = []
        self.fields = {sid("defense-prep-time"): 2, sid("defense-target-kills-for-complete"): 20,
                       sid("defense-enemies-active-target-base"): 3, sid("defense-max-time"): 240,
                       sid("def-wounded-health-current"): 100, sid("is-setup-finished"): 1,
                       sid("darray-special-waves-indices-available"): sid("special-indices")}
        # These are the manager's boolean initializers even when no NPC has spawned.
        for name, offset in (("requested-wave-has-spawned", 0x5350), ("requested-special-wave-has-spawned", 0x5380)):
            raw = modules["ss-wave-manager"].raw
            key, _, kind, _, ptr = unpack(raw, "5Q", offset)
            assert key == sid(name) and kind == sid("boolean") and unpack(raw, "QQ", ptr-8) == (kind, 1)
            self.fields[key] = 1

    def execute(self, action, args=()):
        saved = self.reg
        self.reg = [0]*64
        self.reg[49:49+len(args)] = args
        try:
            returns = [i for i, op in enumerate(action[0]) if op[0] == 0]
            pc = self.run(action, 0, *returns)
            return self.reg[action[0][pc][1]]
        finally:
            self.reg = saved

    def action(self, module, state, index, **kwargs):
        return self.execute(self.modules[module].action(module, state, index, **kwargs))

    def result(self, fn):
        try:
            fn()
        except Outcome as stop:
            return stop.args[0]
        return "returned"

    def call(self, name, args):
        self.calls.append(name)
        if name == sid("broadcast-event") and args == [sid("ready-for-buddy")]:
            self.marker = [0x4e42] if self.marked else []
            self.buddy_state = self.result(lambda: self.execute(self.receiver))
            return 0
        if name == sid("broadcast-event"):
            self.broadcasts.append(args)
            return 0
        if name == sid("event-arg-count"): return len(self.marker)
        if name == sid("event-arg-int32"): return self.marker[args[0]]
        if name == sid("event-arg-symbol"): return self.death[args[0]]
        if name == sid("go"): raise Outcome(args[0])
        if name == sid("get-symbol") and args[0] == sid("current-buddy"): return self.current
        if name == sid("set-symbol") and args[0] == sid("current-buddy"):
            assert args[2] == sid("self")
            self.current = args[1]
            return 0
        if name in (sid("get-boolean"), sid("get-int32"), sid("get-symbol")): return self.fields.get(args[0], 0)
        if name in (sid("set-boolean"), sid("set-int32"), sid("set-symbol")):
            self.fields[args[0]] = args[1]
            return 0
        if name in (sid("wave-manager-is-ready?"), sid("wave-manager-has-requested-wave-spawned?"),
                    sid("wave-manager-spawn-next-wave!"), sid("wave-manager-spawn-next-special-wave!")):
            assert args == [sid("ss-wave-manager-1")]
            return self.execute(self.modules["wave-manager-funcs"].get(name), args)
        if name in (sid("defense-infected-target-default"), sid("def-stalker-check-overwhelm")):
            return self.execute(self.modules["ss-prep-defense-manager"].get(name))
        if name == sid("rogue-get-current-buddy"):
            return self.execute(self.modules["script-funcs-rogue"].get(name))
        if name == sid("buddy--get-current-buddy"):
            return self.execute(self.modules["rogue-buddy-script-funcs"].get(name))
        if name in (sid("get-svar"), sid("get-svar-as-boolean")): return self.stats.get(args[0], 0)
        if name in (sid("increment-svar"), sid("increment-stat")):
            self.stats[args[0]] = self.stats.get(args[0], 0) + args[1]
            return self.stats[args[0]]
        if name == sid("entity-exists?"): return args == [sid("ss-buddy-manager-1")]
        if name == sid("object-spawned?"): return args == [sid("ss-wave-manager-1")]
        if name == sid("wave-manager-get-total-wave-count"): return 8
        if name == sid("wave-manager-get-npc-alive-count"): return self.alive
        if name == sid("wave-manager-get-npc-alive-group"): return sid("active-group")
        if name == sid("darray-count"):
            return {sid("active-group"): self.alive, sid("group-npcs-spawned-by-wave-manager"): self.spawned,
                    sid("special-indices"): 2}[args[0]]
        if name == sid("darray-at"):
            group, index = args
            assert group == sid("active-group") and 0 <= index < self.alive
            ptr = 8192 + 16 * index
            self.memory[ptr], self.memory[ptr+12] = sid("stalker"), 7
            return ptr
        if name == sid("npc-stalker?"): return args == [sid("stalker")]
        if name == sid("send-event") and args[0] == sid("enable-overwhelm"):
            self.events.append(args)
            return 0
        if name == sid("send-event") and args[0] in (sid("spawn-next-wave"), sid("spawn-next-special-wave")):
            assert args[1:] == [sid("ss-wave-manager-1")]
            self.requests += 1
            special = args[0] == sid("spawn-next-special-wave")
            event = "spawn-next-special-wave" if special else "spawn-next-wave"
            self.action("ss-wave-manager", "--script--", 1, kind=2, event=event)
            self.pending = "requested-special-wave-has-spawned" if special else "requested-wave-has-spawned"
            assert self.fields[sid(self.pending)] == 0
            return 0
        if name == sid("wait-one-frame"):
            if self.stage == "wave" and self.pending:
                self.alive += 1  # Model the constructor. The acknowledgment is the stock wave-manager action.
                self.spawned += 1
                self.fields[sid("is-spawning-special-wave")] = self.pending == "requested-special-wave-has-spawned"
                self.action("ss-wave-manager", "set-npc-awareness", 2)
                assert self.fields[sid(self.pending)] == 1
                self.pending = False
                raise Outcome("spawn acknowledged")
            raise Outcome("waiting")
        if name == sid("!"): return not args[0]
        if name == sid("is-final-build?"): return 1
        if name in MOCKED_NATIVES: return 0
        raise AssertionError(("unexpected VM call", hex(name), args, self.stage))


# Timing, UI and engine work outside these directors. An NPC-only native or a
# request targeting a player is an error unless the scenario explicitly handles it.
MOCKED_NATIVES = set(map(sid, (
    "begin-foreach", "end-foreach", "interactable-disable", "hud-message-timer-show", "send-event",
    "rogue-ui--get-t2r-timer-path", "new-boxed-value", "start-timer", "signal", "timer-done?",
    "text-to-speech-playing?", "hud-tutorial-active?", "wait", "hud-siege-destroy", "npc-set-global-combat-params",
    "t2r-meta-trial-updates-add"
)))
DEFENSE = "ss-prep-defense-manager"
SOURCES = (
    ("ss-assault-manager", "ss-assault-manager", "assault-setup-level", "main", 18),
    ("ss-survival-manager", "ss-survival-manager", "survival-setup-level", "main", 27),
    ("ss-siege-manager", "ss-siege-manager", "siege-setup-level", "main", 16),
    (DEFENSE, DEFENSE, "defense-setup-level", "main", 33),
    ("ss-boss-manager", "ss-boss-manager", "wait-for-dead", "buddy", 2),
)


def main(fixtures, output):
    modules = {p.stem: Module(p) for p in fixtures.glob("*.bin")}
    retail = modules[DEFENSE]
    modules[DEFENSE] = Module(output/"defense.bin")
    receiver = program(output/"ready.bin")
    zone_exit = program(output/"zone-exit.bin")
    for module, owner, state, track, index in SOURCES:
        source = modules[module].action(owner, state, index, track)
        for assigned in (0, sid("lev"), sid("jesse")):
            v = Replay(modules, receiver)
            v.current = assigned
            v.fields[sid("show-buddy-marker?")] = 1
            v.execute(source)
            assert v.buddy_state == sid("no-buddy") and v.current == 0 and v.fields[sid("ready-for-buddy")]
            assert not v.fields[sid("show-buddy-marker?")]
            v.execute(zone_exit)
            v.action("ss-buddy-manager", "--script--", 0, kind=3)
            assert not v.fields[sid("show-buddy-marker?")] and sid("gui2-show-attachable-widget/f") not in v.calls
            assert v.result(lambda: v.action("ss-buddy-manager", "spawn-buddy", 0)) == sid("no-buddy")
            assert v.execute(modules["script-funcs-rogue"].get(sid("rogue-get-current-buddy"))) == 0
            if module == "ss-survival-manager":
                v.action(module, "survival-complete-success", 8)
            v = Replay(modules, receiver)
            v.current, v.marked = assigned, False
            v.execute(source)
            assert v.buddy_state == "returned" and v.current == assigned and v.fields[sid("ready-for-buddy")]
            v.execute(zone_exit)
            assert bool(v.fields[sid("show-buddy-marker?")]) == bool(assigned)
            v.marker = [99]
            assert v.result(lambda: v.execute(receiver)) == "returned" and v.current == assigned

    # Run the stock outgoing completion event for each mode after its buddy-ready delivery.
    endings = (
        ("assault-complete-success", 13, "main", "encounter-complete"),
        ("survival-complete-success", 19, "main", "encounter-complete"),
        ("siege-complete-success", 19, "main", "encounter-complete"),
        ("defense-complete-success", 15, "main", "encounter-complete"),
        ("cleanup", 6, "fade-out", "run-complete"),
    )
    for (module, owner, start, track, index), (end, step, finish_track, event) in zip(SOURCES, endings, strict=True):
        v = Replay(modules, receiver)
        v.execute(modules[module].action(owner, start, index, track))
        if module == "ss-siege-manager":
            v.fields[sid("siege-crate-time")] = 30
            assert v.result(lambda: v.action(module, "enemies-defeated-wait-safe", 0)) == sid(end)
            assert v.fields[sid("force-open")] and v.fields[sid("auto-open-safe?")]
            v.fields[sid("siege-safe-open")] = 1
        v.action(module, end, step, track=finish_track)
        assert v.current == 0 and v.broadcasts == [[sid(event)]]

    def active(v):
        return v.result(lambda: v.action(DEFENSE, "defense-wave-active", 11, track="defense-active-track"))

    v = Replay(modules, receiver)
    v.fields[sid("is-setup-finished")] = 0
    assert v.result(lambda: [v.action(DEFENSE, "defense-setup-level", i) for i in range(30, 34)]) == "waiting"
    assert sid("broadcast-event") not in v.calls and not v.requests
    v.fields[sid("is-setup-finished")] = 1
    for step in range(30, 34): v.action(DEFENSE, "defense-setup-level", step)
    assert v.buddy_state == sid("no-buddy") and not v.current
    v.stage = "prep"
    # Control: the retail preparation waits on the absent actor before it can signal the countdown.
    assert v.result(lambda: v.execute(retail.action(DEFENSE, "defense-preparation", 5))) == "waiting"
    assert not v.requests and not v.alive and not v.spawned
    assert v.result(lambda: [v.action(DEFENSE, "defense-preparation", i) for i in range(18)]) == sid("defense-wave-active")
    assert sid("signal") in v.calls
    v.stage = "wave"
    v.action(DEFENSE, "defense-wave-active", 9, track="defense-active-track")
    v.fields[sid("requested-wave-has-spawned")] = 0
    assert active(v) == "waiting" and not v.requests
    v.fields[sid("requested-wave-has-spawned")] = 1
    assert active(v) == "spawn acknowledged" and (v.requests, v.spawned, v.alive) == (1,1,1)
    v.alive = 0
    v.fields[sid("defense-kills-so-far")] = 1
    assert active(v) == "spawn acknowledged" and v.requests == 2
    v.spawned = 4
    v.alive = 0
    assert active(v) == "spawn acknowledged" and sid("wave-manager-spawn-next-special-wave!") in v.calls
    v.alive = 0
    v.fields[sid("defense-kills-so-far")] = 20
    assert active(v) == sid("defense-complete-success")
    finish = lambda: v.action(DEFENSE, "--all--", 0, kind=2, event="all-waves-completed")
    assert v.result(finish) == sid("defense-complete-success")
    v.fields[sid("run-failed-disabled-win")] = 1
    assert v.result(finish) == "returned"
    # With five kills remaining a real stalker still gets its stock overwhelm event.
    v.alive = 1
    v.fields[sid("defense-kills-so-far")] = 15
    v.execute(modules[DEFENSE].get(sid("def-stalker-check-overwhelm")))
    assert v.events == [[sid("enable-overwhelm"), sid("stalker")]]
    assert sid("npc-set-zone-region") not in v.calls
    # A winning encounter with no ally cannot satisfy the ally-health trophy.
    trophy = sid("trophy-holdout-ally")
    for health, credit in ((69, 0), (70, 1)):
        v.fields[sid("def-wounded-health-current")] = health
        v.execute(retail.action(DEFENSE, "defense-complete-success", 0, "holdout-trophy"))
        assert v.stats.get(trophy, 0) == credit
    v.stats.clear()
    v.action(DEFENSE, "defense-complete-success", 0, track="holdout-trophy")
    assert trophy not in v.stats

    death = lambda: v.action("ss-game-over", "alive", 0, kind=2, event="npc-died")
    for victim in ("player", "partner", "lev", "stalker"):
        v.death = [sid(victim)]
        assert v.result(death) == "returned"
    assert v.result(lambda: v.action("ss-game-over", "alive", 0, kind=2, event="player-died")) == sid("game-over")
    v.current = v.death[0] = sid("lev")
    assert v.result(death) == sid("game-over")
    v.current = 0
    v.fields[sid("kills-required")] = 1
    lev_kill = lambda: v.action("ss-meta-yara-lev-kill-enemies", "tracking", 0, kind=2, event="npc-died")
    for killer in ("player", "partner", "lev"):
        v.death = [sid("stalker"), sid(killer)]
        assert v.result(lev_kill) == (sid("completed") if killer == "lev" else "returned")
        assert v.stats.get(sid("meta-yara-lev-kills-count"), 0) == int(killer == "lev")
    # Recreate the widget as the retail creator leaves it: the root is hidden but
    # both default ally children would draw when the whole root fades in.
    class HudReplay(Replay):
        def call(self, name, args):
            if getattr(self, "record_title", False):
                self.first_title_call = name
                self.record_title = False
            if name == sid("hud-defense-create"):
                self.visible = dict.fromkeys(self.children, True)
                self.shown = False
            elif name == sid("gui2-set-widget-visible"):
                child, visible = args
                assert child in self.visible
                self.visible[child] = bool(visible)
            elif name == sid("hud-defense-fade-in"):
                self.shown = True
                self.first_draw = self.visible.copy()
            elif name == sid("menu2-player-menu-active?"):
                return False
            else:
                return super().call(name, args)
            return 0

    # The compiled fixture refused the seventh title edit and kept refusing
    # that action through fallback. Follow the resulting script to first use.
    refused = Module(output/"refused-defense.bin")
    assert refused.raw == modules[DEFENSE].raw
    for assigned in ("lev", "jesse"):
        hud = HudReplay({**modules, DEFENSE: refused}, receiver)
        hud.current = sid(assigned)
        hud.action(DEFENSE, "defense-setup-level", 33)
        assert hud.buddy_state == sid("no-buddy") and not hud.current
        hud.stage = "prep"
        assert hud.result(lambda: [hud.action(DEFENSE, "defense-preparation", i) for i in range(18)]) == sid("defense-wave-active")
        hud.stage = "wave"
        hud.children = [sid("canvas.hudRoot.hud-defense1.group.name-group")]
        for step in (0, 1, 2):
            hud.record_title = step == 2
            hud.action(DEFENSE, "defense-wave-active", step, track="defense-active-track")
        assert hud.first_title_call == sid("gui2-set-widget-visible") and not hud.visible[hud.children[0]]
    print("PASS r611 persistent refusal reaches the wave and calls gui2-set-widget-visible first for Lev and Jesse")

    for seat in ("host", "guest"):
        hud = HudReplay(modules, receiver)
        root = "canvas.hudRoot.hud-defense1.group."
        name, bar, alert, background = hud.children = [sid(root + part) for part in
            ("name-group", "health-bar-group", "alert-group", "background")]
        for step in range(5):
            hud.action(DEFENSE, "defense-wave-active", step, track="defense-active-track")
        assert hud.shown and hud.first_draw == {name: False, bar: False, alert: True, background: True}
        hud.action(DEFENSE, "defense-wave-active", 0, kind=2, event="backpack-closed")
        assert hud.visible == hud.first_draw
    print("PASS r315 Holdout hides only the ally name and bar before the stock HUD fade")
    print("PASS r284 five retail ready events, empty Holdout countdown, reinforcements, victory and failure")


if __name__ == "__main__":
    main(*(Path(arg) for arg in sys.argv[1:]))
