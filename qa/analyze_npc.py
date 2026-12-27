"""What dialogs do to NPCs, for both players: see run_npc.ps1."""
import json, math, os, sys

def load(d):
    with open(os.path.join(d, "GothicCoopTest.log"), encoding="utf-8", errors="replace") as f:
        return [json.loads(l) for l in f if l.startswith("{")]

H, C = load(sys.argv[1]), load(sys.argv[2])
t0 = min(e["wall"] for e in H if "wall" in e)
T = lambda e: (e["wall"] - t0) / 1000

for label, log in (("host", H), ("friend", C)):
    print("==", label)
    last = {}
    for e in log:
        if "wall" not in e:
            continue
        if e["event"] in ("poke", "guild_applied", "exit_process") or e["event"].startswith("npc_"):
            print(f"  {T(e):5.0f}s {e['event']}", str({k: v for k, v in e.items() if k not in ("event", "wall", "t", "nick", "role", "id", "type")})[:230])
        elif e["event"] == "state":
            for n, w in e.get("watch", {}).items():
                now = (w["rtn"], w["state"], w["party"], w["enemy"], w.get("goal"))
                if now != last.get(n):
                    last[n] = now
                    print(f"  {T(e):5.0f}s   {n} {now} at {w['p']}")

ev = lambda log: [e for e in log if e.get("event") == "state"]
def at(log, wall): return min(ev(log), key=lambda e: abs(e["wall"] - wall))
def poke(log, part):
    return next(e["wall"] for e in log if e.get("event") == "poke" and part in e["name"] and e["kind"] == "info")
def check(name, ok, info=""): print("PASS" if ok else "FAIL", name, info)

print()
L, R, A, B, O = "VLK_449_LARES-1", "BAU_936_ROSI-1", "VLK_432_MOE-1", "VLK_440_BARTOK-1", "PAL_203_LOTHAR-1"
def same_routine(name, wall, n):
    a, b = at(H, wall)["watch"].get(n, {}), at(C, wall)["watch"].get(n, {})
    check(name, a.get("rtn") == b.get("rtn") and a.get("party") == b.get("party"), f"host {a.get('rtn')} / friend {b.get('rtn')}, party {a.get('party')} / {b.get('party')}")
w = poke(C, "MOE")
there = all(at(x, w - 1000)["watch"][A]["inWorld"] for x in (H, C))
check("Moe is there on both when he is provoked (or the next check says nothing)", there)
hs = [s for s in ev(H) if w < s["wall"] < w + 12000]
check("Moe attacks the friend in the host's world", any("ATTACK" in s["watch"].get(A, {}).get("state", "") and s["watch"][A]["enemy"] == "FRIEND_1" for s in hs))
hp = [s["hp"] for s in ev(C) if s["wall"] > w - 2000]
check("Moe hits the friend", min(hp) < hp[0], f"friend's hp {hp}")
if any(e.get("event") == "poke" and "LARES" in e["name"] for e in C):    # not with -FightOnly
    w = poke(C, "LARES")
    same_routine("Lares: same routine", w + 3000, L)
    a, b = at(H, w)["watch"][L]["p"], at(H, w + 17000)["watch"][L]["p"]
    check("Lares walks ahead in the host's world", math.dist(a, b) > 2000, f"{math.dist(a, b) / 100:.0f} m in 17 s")
    w = poke(C, "ANDRE")
    check("same guild", at(H, w + 3000)["guild"] == at(C, w + 3000)["guild"] == [2, 2], f"{at(H, w + 3000)['guild']} / {at(C, w + 3000)['guild']}")
    same_routine("Lothar: same routine", w + 3000, O)
    w = poke(C, "ROSI")
    same_routine("Rosi: same routine", w + 2000, R)
    e = at(C, w + 17000)
    d = math.dist(at(H, w + 17000)["watch"][R]["p"], e["me"]) / 100
    check("Rosi follows the friend", d < 8, f"{d:.1f} m from the friend after it went away twice")
    goals = {s["watch"].get(R, {}).get("goal") for s in ev(H) if w + 1500 < s["wall"] < w + 17000} - {None}
    check("Rosi walks to the friend, not to the host", goals == {"FRIEND_1"}, goals)
    w = poke(H, "BARTOK")
    same_routine("Bartok: same routine", w + 3000, B)
    dh = at(H, w + 4000)["worldNpcs"] - at(H, w - 1500)["worldNpcs"]; dc = at(C, w + 4000)["worldNpcs"] - at(C, w - 1500)["worldNpcs"]
    check("the wolves of the hunt on both", dh == dc >= 3, f"new NPCs: host {dh}, friend {dc}")
