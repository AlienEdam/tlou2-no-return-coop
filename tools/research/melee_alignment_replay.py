"""Replay an earlier owner landmark on the observer's current partner. All outputs are modeled."""
import argparse
from collections import defaultdict
import json
import math
from pathlib import Path

from melee_episode_score import key, poses
from melee_trace import metric
from read_human_melee_trace import pose
from session_digest import retained_actions


def multiply(a, b):
    x,y,z,w = a
    u,v,s,t = b
    return (w*u+x*t+y*s-z*v, w*v+y*t+z*u-x*s, w*s+z*t+x*v-y*u, w*t-x*u-y*v-z*s)


def unit(q):
    length = math.sqrt(sum(x*x for x in q))
    return tuple(x/length for x in q)


def inverse(q):
    return (-q[0],-q[1],-q[2],q[3])


def follower(reference, enemy, partner):
    """Carry the last owner player-to-enemy transform into the observer's current player frame."""
    turn = multiply(unit(partner[3:]),inverse(unit(reference[3:])))
    offset = tuple(y-x for x,y in zip(reference[:3],enemy[:3]))+(0,)
    xyz = multiply(multiply(turn,offset),inverse(turn))[:3]
    return tuple(x+y for x,y in zip(partner[:3],xyz))+multiply(turn,unit(enemy[3:]))


def eligible(previous, current, old_peer, peer):
    if not previous or not old_peer or key(previous)!=key(old_peer) or key(current)!=key(peer):
        return False
    if previous["move"]!=current["move"] or previous["wireSerial"]>=current["wireSerial"]:
        return False
    for old,new,player_slot in ((previous,current,"physical"),(old_peer,peer,"partner")):
        for name in (player_slot,"infected"):
            left = old.get("postPassRigs",{}).get(name) or {}
            right = new.get("postPassRigs",{}).get(name) or {}
            if any(not left.get(k) or left[k]!=right.get(k) for k in ("id","generation","handle")):
                return False
        if not (old.get("nativePairedRoles") and new.get("nativePairedRoles")):
            return False
        if old.get("verdict")!="all three rigs resolved and visible" or new.get("verdict")!=old["verdict"]:
            return False
        if not 0 < new["sampleTick"]-old["sampleTick"] <= 150:
            return False
    return True


def replay(folder):
    results = []
    for action in retained_actions(folder)["actions"]:
        owner = action["sides"].get("owner",{}).get("phases",[])
        remote = defaultdict(list)
        for stage in action["sides"].get("observer",{}).get("phases",[]):
            remote[key(stage)].append(stage)
        previous = old_peer = None
        seen = set()
        for current in sorted(owner,key=lambda p:p.get("wireSerial") or 0):
            choices = remote[key(current)]
            peer = choices[0] if len(choices)==1 and key(current) not in seen else {}
            seen.add(key(current))
            if eligible(previous,current,old_peer,peer):
                old_p,old_e = poses(previous,True)
                player,enemy = poses(peer,False)
                actual = poses(current,True)[1]
                old_remote_player = poses(old_peer,False)[0]
                current_player = poses(current,True)[0]
                if all(pose(p) for p in (old_p,old_e,player,enemy,actual,old_remote_player,current_player)):
                    expected = follower(old_p,old_e,player)
                    results.append(dict(life=[action[k] for k in ("hostBoot","guestBoot","run","encounter",
                        "spawner","occurrence","hostId","guestId")],owner=action["ownerRole"],channel=action["channel"],
                        episode=action["episode"],move=current["move"],previousWire=previous["wireSerial"],
                        wire=current["wireSerial"],ageMs=current["sampleTick"]-previous["sampleTick"],
                        before=metric(enemy,actual)[:2],after=metric(expected,actual)[:2],
                        commonEnemy=metric(follower(old_remote_player,enemy,old_p),actual)[:2],
                        playerBefore=metric(player,current_player)[:2],
                        commonPlayer=metric(follower(old_remote_player,player,old_p),current_player)[:2]))
            previous,old_peer = current,peer
    return results


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("archive",type=Path)
    cli.add_argument("output",type=Path)
    args = cli.parse_args()
    args.output.write_text(json.dumps(replay(args.archive),allow_nan=False),encoding="utf-8")
