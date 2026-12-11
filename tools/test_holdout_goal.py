"""Connect the Defense setup, reinforcement requests, compiled roster and completion predicate."""
from test_encounter_buddy import DEFENSE, Module, Replay
from test_encounter_scaling_vm import program, roster, sid
from test_encounter_spawn import Entry


def check(fixtures, stock_path, defense_path, entry_path, wave):
    modules = {p.stem: Module(p) for p in fixtures.glob("*.bin")}
    modules[DEFENSE] = Module(defense_path)
    goal_field = sid("defense-target-kills-for-complete")
    kills_field = sid("defense-kills-so-far")

    class Director(Replay):
        def call(self, name, args):
            if name == 0x0e83fdaada3acd23 and args == [sid("ss-wave-manager-1")]:
                return 1
            if name == 0x8f0a73d29016daa7 and not args:
                return 0
            if name in modules[DEFENSE].actions:
                return self.execute(modules[DEFENSE].get(name), args)
            return super().call(name, args)

    receipts = []
    for factor in (1, 2):
        director = Director(modules, None)
        director.action(DEFENSE, "defense-setup-level", 20)
        director.action(DEFENSE, "defense-setup-level", 21)
        stock = director.fields[goal_field]
        assert stock == 12
        entry = Entry("player-spawn-points-defense", True, (), (), Module(stock_path))
        entry.goal, entry.negotiated = stock, factor > 1
        entry.run(program(entry_path), 0)
        director.fields[goal_field] = entry.goal
        director.stage, director.current = "prep", 0
        director.result(lambda: [director.action(DEFENSE, "defense-preparation", i) for i in range(18)])
        director.stage = "wave"
        track = "defense-active-track"
        director.action(DEFENSE, "defense-wave-active", 9, track=track)
        groups = []
        for _ in range(12):
            before = director.spawned
            outcome = director.result(lambda: director.action(DEFENSE, "defense-wave-active", 11, track=track))
            if outcome == sid("defense-complete-success"):
                break
            assert outcome == "spawn acknowledged"
            # Replace the single dummy actor of the native call with every actor
            # emitted by the compiled stock/expanded constructor for this request.
            count = len(roster(wave, 2, used=before, factor=factor).spawned)
            assert count == 3 * factor
            groups.append(count)
            director.spawned = before + count
            director.alive = 0
            director.fields[kills_field] = director.spawned
        assert outcome == sid("defense-complete-success")
        assert director.spawned == director.fields[kills_field] == entry.goal == 12 * factor
        receipts.append(dict(stock=stock, factor=factor, goal=entry.goal, groups=groups, births=director.spawned))
    print("PASS r391 Holdout Defense requests twenty-four constructed enemies and completes at twenty-four kills")
    return receipts
