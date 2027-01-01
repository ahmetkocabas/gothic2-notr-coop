"""A guide over a load and a restart: see run_guide_save.ps1."""
import json, math, os, sys

L = "VLK_449_LARES-1"
def load(name):
    with open(os.path.join(sys.argv[1], name), encoding="utf-8", errors="replace") as f:
        return [json.loads(l) for l in f if l.startswith("{")]
lares = lambda e: e.get("watch", {}).get(L)
def check(name, ok, info=""): print("PASS" if ok else "FAIL", name, info)

for part, title in (("A", "saved and loaded while playing"), ("B", "both games started again from the save")):
    H, C = load(part + "_1.log"), load(part + "_2.log")
    SH, SC = [e for e in H if e.get("event") == "state" and lares(e)], [e for e in C if e.get("event") == "state"]
    t0 = SH[0]["wall"]
    at = lambda s, wall: min(s, key=lambda e: abs(e["wall"] - wall))
    print("==", part, title)
    for log in (H, C):
        for e in log:
            if e.get("event", "").startswith(("npc_owners", "npc_claim", "npc_put", "coop_load", "coop_save", "dialog_start_sent", "dialog_end_sent")):
                print(f"  {(e['wall'] - t0) / 1000:5.0f}s {e['nick']} {e['event']}", {k: v for k, v in e.items() if k in ("mine", "others", "npcs", "done", "slot", "from")})
    last = None
    for e in SH:
        l, c = lares(e), at(SC, e["wall"])
        near = abs(c["wall"] - e["wall"]) < 2500
        row = (l["state"], l["inWorld"], round(math.dist(l["p"], c["me"]) / 100) if near else -1)
        if last is None or row[:2] != last[:2] or abs(row[2] - last[2]) > 4:
            last = row
            print(f"  {(e['wall'] - t0) / 1000:5.0f}s Lares {l['state']}, in the world: {l['inWorld']}, {row[2]} m from the friend")
    done = next((e["wall"] for e in C if e.get("event") == "coop_load_done"), 0)
    follow = [e["wall"] for e in C if e.get("event") == "poke" and e["kind"] == "goto" and e["wall"] > done]
    if part == "A":
        w = [e for e in SH if done + 3000 < e["wall"] < follow[0]]
    else:
        alone = [e for e in SH if e["wall"] < next(c["wall"] for c in C if c.get("event") == "session_started")]
        saved = lares(at([e for e in load("A_1.log") if e.get("event") == "state" and lares(e)], next(e["wall"] for e in load("A_1.log") if e.get("event") == "coop_save_sent")))["p"]
        d = max(math.dist(lares(e)["p"], saved) for e in alone) / 100
        check("he waits while the friend is not connected", d < 5, f"at most {d:.0f} m from where he was saved, {len(alone)} s")
        joined = next(e["wall"] for e in C if e.get("event") == "session_started")
        w = [e for e in SH if joined + 3000 < e["wall"] < follow[0]]
    seen = [e for e in w if lares(e).get("body", {}).get("inWorld") and math.dist(lares(e)["body"]["p"], at(SC, e["wall"])["me"]) < 500]
    check("the friend has a body in the host's world, 300 m from the host", len(seen) > len(w) - 6, f"{len(seen)} of {len(w)} s")
    cams = [math.dist(e["camera"], e["me"]) / 100 for e in SC if e.get("camera") and e["wall"] > done + 2000]
    check("the friend's camera is at the friend", cams and max(cams) < 15, f"at most {max(cams, default=-1):.0f} m away")
    far = max(math.dist(lares(e)["p"], at(SC, e["wall"])["me"]) for e in w) / 100
    check("he is in the host's world and waits for the friend", far < 15 and all(lares(e)["inWorld"] for e in w[-5:]), f"at most {far:.0f} m away in {len(w)} s")
    a, b = lares(at(SH, follow[0] - 1000))["p"], lares(SH[-1])["p"]
    end = math.dist(b, SC[-1]["me"]) / 100
    check("he goes on when the friend comes, and waits again", math.dist(a, b) > 800 and end < 15, f"{math.dist(a, b) / 100:.0f} m further, {end:.0f} m from the friend")
