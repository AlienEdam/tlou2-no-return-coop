"""Replay the r489 positive control and the later r503 pair from copied status files."""
import argparse
import json
from pathlib import Path


BRICK = 0xF9236D1E24832C9A
BOTTLE = 0xE11ACA4625D26FA9


def check(condition, description):
    if not condition:
        raise ValueError(description)
    print("PASS " + description)


def rows(status, journal):
    return status["inventoryTrace"][journal]["rows"]


def in_hand(sample, item):
    return sample["handKnown"] and int(sample["hand"]) == item


def guest_control(status):
    physical = {r["ms"]: r for r in rows(status, "physical") if r["valid"]}
    takes = [r for r in rows(status, "actions") if int(r["item"]) == BOTTLE
             and r["action"] == "stockPickup" and r["result"] == 1]
    check(status["processId"] == 101208 and status["role"] == "guest"
          and any(r["ticket"] == 11 and r["ms"] == 1025057609 for r in takes)
          and physical[1025057171]["bottle"] == 0 and in_hand(physical[1025057625], BOTTLE),
          "r489 guest picked up a bottle on ticket 11 and held it 16 ms later")
    stowed = physical[1025058656]
    released = physical[1025066906]
    notices = status["guestEnemyHits"]["thrownImpactTrace"]["rows"]
    check(in_hand(stowed, 0) and stowed["bottle"] == stowed["bottleLive"] == 1
          and in_hand(physical[1025066421], BOTTLE)
          and any(r["outcome"] == "hand release notice" and r["physicalOwner"]
                  and r["item"] == BOTTLE and r["tick"] == released["ms"] for r in notices)
          and released["bottle"] == released["bottleLive"] == 0,
          "the same guest had an empty hand, redrew a bottle, and stock consumed it on release")


def later_pair(guest, host):
    check(guest["processId"] == 113928 and guest["processCreationFiletime"] == 134418026149369481
          and guest["role"] == "guest" and host["processId"] == 15444 and host["role"] == "host"
          and host["processCreationFiletime"] == 134418025743766349
          and all(guest["playerTraversal"][key] == host["playerTraversal"][key]
                  for key in ("hostBoot", "guestBoot")),
          "both r503 captures identify the later guest and host session")
    physical = rows(guest, "physical")
    first = physical[0]
    check(len(physical) == 64 and guest["inventoryTrace"]["physical"]["overwritten"] == 96
          and first["ms"] == 1121122578 and in_hand(first, 0)
          and all(r["valid"] and r["bottle"] == r["bottleLive"] == 1 and not r["brick"] for r in physical),
          "the first retained stock sample already had the bottle and all 64 retained it")
    check(all(len(r["slots"]) == 4 and "throwableWheelItem" not in r and "bottleInstance" not in r
              for r in physical),
          "the saved four gun slots omit the throwable wheel result and the bottle handle identity")
    actions = rows(guest, "actions")
    preceding = [r for r in actions if r["ms"] <= first["ms"]]
    check(guest["inventoryTrace"]["actions"]["overwritten"] == 57 and actions[0]["ms"] == 1120709828
          and not any(int(r["item"]) in (BOTTLE, BRICK) for r in actions)
          and preceding[-1]["action"] == "stockBoxSpawn" and first["ms"] - preceding[-1]["ms"] == 7422,
          "the nearest recorded resource event was a box spawn and no retained action took a bottle")
    throws = guest["guestEnemyHits"]["thrownImpactTrace"]
    check(not throws["rows"] and throws["overwritten"] == throws["contended"] == 0
          and guest["playerGunfire"]["throwRelease"]["captured"] == 1
          and guest["molotovImpacts"]["projectiles"] == guest["molotovImpacts"]["ownerImpacts"] == 1
          and guest["throwBodiesCreated"] == 0,
          "the guest release counter is accounted for by a Molotov")
    releases = [r for r in host["guestEnemyHits"]["thrownImpactTrace"]["rows"]
                if r["outcome"] == "hand release notice" and r["physicalOwner"]]
    check(len(releases) == 1 and releases[0]["item"] == BRICK and releases[0]["tick"] == 351922109
          and all(r["brick"] == r["brickLive"] == 1 and not r["bottle"]
                  for r in rows(host, "physical") if r["valid"]),
          "the signed brick release belongs to the host and its retained stock contains a brick")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for capture in ("r489_guest", "r503_guest", "r503_host"):
        parser.add_argument(capture, type=Path)
    paths = parser.parse_args()
    guest_control(json.loads(paths.r489_guest.read_bytes()))
    later_pair(json.loads(paths.r503_guest.read_bytes()), json.loads(paths.r503_host.read_bytes()))


if __name__ == "__main__":
    main()
