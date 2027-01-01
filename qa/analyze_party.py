"""Playing apart and falling: see run_party.ps1."""
import json, math, os, sys

def load(d):
    with open(os.path.join(d, "GothicCoopTest.log"), encoding="utf-8", errors="replace") as f:
        return [json.loads(l) for l in f if l.startswith("{")]

H, C = load(sys.argv[1]), load(sys.argv[2])
t0 = min(e["wall"] for e in H if "wall" in e)
T = lambda e: (e["wall"] - t0) / 1000
SHEEP = "SHEEP-NW_XARDAS_TOWER_04-1"
for label, log in (("host", H), ("friend", C)):
    print("==", label)
    last = None
    for e in log:
        if "wall" not in e:
            continue
        if e["event"] in ("poke", "teleport", "far_kill_xp", "npc_died_from_host", "revive_sent", "revived_here", "exit_process"):
            print(f"  {T(e):5.0f}s {e['event']}", {k: v for k, v in e.items() if k not in ("event", "wall", "t", "nick", "role")})
        elif e["event"] == "state":
            other = e["players"][0] if e["players"] else {}
            now = (e["hp"], e["xp"], other.get("hp"), str(e.get("watch", {}).get(SHEEP, {}).get("hp")), e.get("watch", {}).get(SHEEP, {}).get("inWorld"))
            if now != last:
                d = math.dist(other["pos"], e["me"]) / 100 if other else -1
                print(f"  {T(e):5.0f}s hp {e['hp']} xp {e['xp']} other hp {other.get('hp')} at {d:.0f} m, sheep {e.get('watch', {}).get(SHEEP)}")
                last = now

def at(log, t):
    return min((e for e in log if e.get("event") == "state"), key=lambda e: abs(T(e) - t))

def check(name, ok, info=""):
    print("PASS" if ok else "FAIL", name, info)

print()
a, b = at(H, 47), at(C, 47)
check("far kill: same XP", a["xp"] == b["xp"] and a["xp"] > 0, f"{a['xp']} / {b['xp']}")
a, b = at(H, 60)["watch"].get(SHEEP), at(C, 60)["watch"].get(SHEEP)
check("friend finds the body", bool(a and b) and b["hp"] == 0 and b["inWorld"] and math.dist(a["p"], b["p"]) < 300, f"{a} / {b}")
a, b = at(H, 70), at(C, 70)
check("friend down on both", b["hp"] == 0 and a["players"][0]["hp"] == 0, f"{b['hp']} / {a['players'][0]['hp']}")
a, b = at(H, 82), at(C, 82)
check("the level-up while down gave it no hit points", any(e.get("event") == "hero_stays_down" for e in C) and at(C, 70)["xp"] >= at(C, 60)["xp"] + 3000, f"xp {at(C, 60)['xp']} -> {at(C, 70)['xp']}")
check("friend up again on both", b["hp"] > 0 and a["players"][0]["hp"] > 0, f"{b['hp']} / {a['players'][0]['hp']}")
a, b = at(H, 92), at(C, 92)
d = math.dist(a["players"][0]["pos"], b["me"]) / 100 if a["players"] else -1
check("host has the friend's body far away", 0 <= d < 5, f"{d:.1f} m off, players {math.dist(a['me'], b['me']) / 100:.0f} m apart")
for p in [e for e in C if e.get("event") == "poke" and e["kind"] == "slay"]:
    if not p.get("npc"):
        print("   no goblin left to kill:", p); continue
    seen = {}
    for e in H:
        if e.get("event") == "state" and e["wall"] > p["wall"] + 1500:
            for n in e.get("nearFriend", {}).get("FRIEND_1", {}).get("npcs", []):
                if n.get("u") == p["npc"]:
                    seen[round(T(e))] = n["hp"]
    check("friend's far kill dies on the host", bool(seen) and list(seen.values())[0] == 0, f"{p['npc']} {list(seen.items())[:3]}")
check("strong hero (F7, G) has speed potions", any(e.get("event") == "dev_strong" and e.get("speed") == 20 for e in C))
