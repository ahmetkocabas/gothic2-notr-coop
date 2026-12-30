"""A guide and the player it guides, for both players: see run_guide.ps1."""
import json, math, os, sys

def load(d):
    with open(os.path.join(d, "GothicCoopTest.log"), encoding="utf-8", errors="replace") as f:
        return [json.loads(l) for l in f if l.startswith("{")]

H, C = load(sys.argv[1]), load(sys.argv[2])
L = "VLK_449_LARES-1"
state = lambda log: [e for e in log if e.get("event") == "state"]
SH, SC = state(H), state(C)
t0 = SH[0]["wall"]
at = lambda s, wall: min(s, key=lambda e: abs(e["wall"] - wall))
lares = lambda e: e.get("watch", {}).get(L, {})
def pokes(log, kind): return [e["wall"] for e in log if e.get("event") == "poke" and e["kind"] == kind]
def check(name, ok, info=""): print("PASS" if ok else "FAIL", name, info)

print("host's world: second, Lares' state, in the world, m to the friend, m to the host, friend's hp")
last = None
for e in SH:
    l, c = lares(e), at(SC, e["wall"]) if SC else None
    if not l or not c or e["wall"] < SC[0]["wall"]:
        continue
    row = (l["state"], l["inWorld"], round(math.dist(l["p"], c["me"]) / 100), round(math.dist(l["p"], e["me"]) / 100), c["hp"])
    if last is None or row[:2] != last[:2] or abs(row[2] - last[2]) > 5 or row[4] != last[4]:
        last = row
        print(f"  {(e['wall'] - t0) / 1000:5.0f}s", *row)
print()

go, stop, die = pokes(C, "info")[0], pokes(C, "goto")[3], pokes(C, "die")[0]
check("Lares shows the way in the host's world", "GUIDE" in lares(at(SH, go + 3000)).get("rtn", ""))
w = [e for e in SH if stop + 5000 < e["wall"] < die]
far = max(math.dist(lares(e)["p"], at(SC, e["wall"])["me"]) for e in w) / 100
check("he waits for the friend who stopped", far < 15, f"at most {far:.0f} m away in {len(w)} s")
come = pokes(H, "goto")[0]
w = [e for e in SH if die + 2000 < e["wall"] < come]
check("he stays with the fallen friend", w and all(lares(e)["inWorld"] and math.dist(lares(e)["p"], at(SC, e["wall"])["me"]) < 2500 for e in w))
e = at(SH, come + 3000)
check("the host finds him there", lares(e)["inWorld"] and math.dist(lares(e)["p"], e["me"]) < 1500, f"{math.dist(lares(e)['p'], e['me']) / 100:.0f} m, in the world: {lares(e)['inWorld']}")
gob = pokes(H, "spawn")[0]
check("he fights the goblin", any("ATTACK" in lares(e)["state"] for e in SH if gob < e["wall"] < gob + 12000))
strong = [e for e in H + C if e.get("event") == "dev_strong"]
check("strong hero on both (F7, G)", len(strong) == 2 and all(e["hp"] == 2000 and e["armor"] and e["weapon"] for e in strong), [(e["nick"], e["hp"], e["armor"], e["weapon"], e["edge"]) for e in strong])
up = pokes(C, "strong")
again = pokes(C, "goto")[4:]
check("the friend is up again", up and at(SC, up[0] + 2000)["hp"] > 0, f"hp {at(SC, die + 3000)['hp']} -> {at(SC, up[0] + 2000)['hp'] if up else '?'}")
a, b = lares(at(SH, again[0] - 1000))["p"], lares(at(SH, again[-1] + 4000))["p"]
check("Lares goes on", math.dist(a, b) > 800, f"{math.dist(a, b) / 100:.0f} m")
