# SPDX-License-Identifier: GPL-3.0-only
"""Run with the same Idle MSVC shell and arguments as grab_timing.py."""
from pathlib import Path
import io
import json
import runpy
import subprocess
import sys
import zipfile

tests = Path(__file__).resolve().parent
timing = runpy.run_path(str(tests / 'grab_timing.py'))
base = 'df9b1639305d1890255e363750101fd3d3dcbe47'


def build(cl, out, src, control):
    out.mkdir(exist_ok=True, parents=True)
    timing['extract'](src, out)
    # Keep the physical fall entry, stance command, control mask, stock
    # selection, signed channel and health path. Stub the renderer and VM.
    pose = (src / 'coop_revive_play.hpp').read_text(encoding='utf8')
    guards = (src / 'coop_revive_performers.hpp').read_text(encoding='utf8')
    adapter = (tests / 'grab_fall_pose.inl').read_text()
    adapter = adapter.replace('// GUARDS', guards[guards.index('enum class Mode'):guards.index('enum class RiseResult')])
    adapter = adapter.replace('// FALL', pose[pose.index('    if(performers::FirstDown'):pose.index('    const performers::Pair patients')])
    adapter = adapter.replace('// COMMANDS', pose[pose.index('    if(view.localDown){'):pose.index('    }else if(view.helping)')] + '    }')
    seat = (tests / 'grab_timing_seat.inl').read_text()
    seat = seat[:seat.index('void Present(')] + adapter + seat[seat.index('\n}\nnamespace coop_revive_interact'):]
    seat = seat.replace('return obj==10;', 'return obj==10&&!lostContext;').replace('return fn();', 'return !lostContext&&fn();')
    seat = seat.replace('inline bool missingPartner', 'inline bool lostContext{};\ninline bool missingPartner')
    seat = seat.replace('12,{13,1,2},4', '8083828409592569798ULL,{13,1,2},4')
    seat = seat.replace('1111,{13,1,2},15', '8083828409592569798ULL,{13,1,2},15')
    seat = seat.replace('(role?111:222)', '(role?11386280692515484533ULL:7550877424118519227ULL)')
    seat = seat.replace('clip==111?', 'clip==11386280692515484533ULL?')
    (out / 'grab_timing_seat.inl').write_text(seat)
    main = (tests / 'grab_timing.cpp').read_text()
    main = main[:main.index('int main(')] + (tests / 'grab_fall_cases.inl').read_text()
    (out / 'fall.cpp').write_text(main)
    exe = out / 'fall.exe'
    subprocess.run([cl, '/nologo', '/std:c++20', '/EHsc', '/Od', '/bigobj', '/MT', '/utf-8',
                    '/W4', '/WX', '/DNOMINMAX', '/DPLAYBACK', '/DCONTROL=' + str(int(control)),
                    '/I' + str(out), '/I' + str(src), 'fall.cpp', '/Fefall.exe'], cwd=out, check=True)
    return exe


def main(cl, folder):
    root = Path(folder).resolve()
    root.mkdir(exist_ok=True, parents=True)
    archive = subprocess.check_output(['git', 'archive', '--format=zip', base, 'src'], cwd=tests.parent)
    with zipfile.ZipFile(io.BytesIO(archive)) as tree:
        assert tree.comment.decode() == base
        tree.extractall(root / 'parent')
    for control in (True, False):
        src = (root / 'parent' if control else tests.parent) / 'src'
        exe = build(cl, root / ('control' if control else 'candidate'), src, control)
        for seat in ('guest', 'host'):
            for hit in ('605', '1031'):
                for mode in ('loss', 'stock', 'independent', 'timeout', 'help', 'context', 'interrupt', 'fall'):
                    args = [seat, hit, mode]
                    trace = subprocess.check_output([exe, *args], text=True)
                    (exe.parent / ('-'.join(args) + '.json')).write_text(trace)
                    events = json.loads(trace)
                    if not control:
                        rows = events['records']
                        assert not events['missed'] and not events['overwritten']
                        assert all(r['hit'] == int(hit) and r['episode'] == rows[0]['episode']
                                   and r['victim'] == 21 and r['n'] == i for i, r in enumerate(rows, 1))
                        assert rows[1]['deferred'] and not rows[1]['proneRequested']
                        assert rows[1]['proneReadback'] == 'not prone'
                        assert rows[1]['victimMove'] == rows[1]['attackerMove'] == 5996787383996192422
                        assert rows[1]['victimActionGeneration'] == rows[1]['attackerActionGeneration'] == 4
                        last = rows[-1]
                        if mode in ('loss', 'stock'):
                            assert last['result'] == 'stock successor'
                            assert last['victimClip'] == 11386280692515484533 and last['attackerClip'] == 7550877424118519227
                            assert last['victimStep'] == last['attackerStep'] == 1
                        else:
                            assert last['result'] == dict(independent='no victim selection', timeout='stock selection deadline',
                                help='rescue accepted', context='owner context unavailable', interrupt='attacker action unreadable',
                                fall='no victim selection')[mode], last
                            if mode in ('independent', 'timeout', 'interrupt'):
                                assert last['proneRequested'] and last['proneReadback'] == 'prone observed'
                    print('PASS', exe.parent.name, *args, flush=True)
        if not control:
            check_owner_frames(exe)


def check_owner_frames(exe):
    common = {'zero': 'patient has no health', 'dead': 'stock patient is dead',
               'vitals': 'patient vitals unreadable', 'death-read': 'patient death predicate unreadable',
               'replacement': 'patient has no health', 'local-stun': 'attacker stunned',
               'stun-read': 'holder stun unreadable', 'partner': 'partner health binding unavailable',
               'shared': 'presentation not shared', 'first-scan': 'stock successor', 'prepare': 'stock successor'}
    for seat in ('host', 'guest'):
        reasons = common.copy()
        if seat == 'guest':
            reasons.update({'guest-stun': 'guest stun fact active', 'fact-read': 'guest stun fact unreadable'})
        for hit in ('605', '1031'):
            for mode, expected in reasons.items():
                args = [seat, hit, mode]
                trace = subprocess.check_output([exe, *args], text=True)
                (exe.parent / ('-'.join(args) + '.json')).write_text(trace)
                events = json.loads(trace)
                assert not events['missed'] and not events['overwritten']
                injury, first, last = events['records']
                assert first['deferred'] and not first['proneRequested'] and first['result'] == 'same struggle'
                assert last['episode'] == injury['episode'] and last['at'] == first['at'] + 16
                assert last['result'] == expected and not last['deferred'], last
                assert last['proneRequested'] and last['proneReadback'] == 'prone observed', last
                print('PASS owner frame', *args, flush=True)


if __name__ == '__main__':
    main(*sys.argv[1:])
