"""Watching from far away, sound, sitting talk partner: see run_talk.ps1."""
import json, math, os, sys

def load(d):
    with open(os.path.join(d, "GothicCoopTest.log"), encoding="utf-8", errors="replace") as f:
        return [json.loads(l) for l in f if l.startswith("{")]

H, C = load(sys.argv[1]), load(sys.argv[2])
t0 = min(e["wall"] for e in H if "wall" in e)
T = lambda e: (e["wall"] - t0) / 1000
import csv
root = os.path.dirname(os.path.dirname(os.path.abspath(sys.argv[1].rstrip("\\/"))))
for label, log in (("host", H), ("friend", C)):
    for e in log:
        if "wall" in e and (e["event"] in ("poke", "teleport", "talk_start", "talk_end") or e["event"].startswith("dialog_")):
            print(f"  {T(e):5.0f}s {label} {e['event']}", {k: v for k, v in e.items() if k in ("name", "npc", "at", "ou", "handle", "played", "watching", "items", "found")})
j = [e for e in C if e.get("event") == "dialog_joined"]
if j:
    h = min((e for e in H if e.get("event") == "state"), key=lambda e: abs(e["wall"] - j[0]["wall"]))
    d = math.dist(j[0]["at"], h["me"]) / 100
    print("PASS" if d < 5 else "FAIL", f"joined {d:.1f} m from the talker")
rows = list(csv.DictReader(open(os.path.join(root, "audio_meter.csv"), encoding="utf-8-sig")))
for e in C:
    if e.get("event") == "dialog_line_received":
        w = e["wall"]
        during = [r for r in rows if w + 200 < int(r["wall"]) < w + 3500]
        before = [r for r in rows if w - 1500 < int(r["wall"]) < w]
        pk = lambda rs: round(max((float(r["peakB"]) for r in rs), default=-9), 4)
        print(f"  line {e['ou']} handle {e.get('handle')}: friend's sound before {pk(before)} during {pk(during)}, in front: {sorted({r['front'] for r in during})}")
print("Wolf on the friend's screen (animation, dialog open, body state, script state, hero marked by the talk script):")
near = lambda e: [n for n in e.get("near", []) if n["n"] == "SLD_811_WOLF"]
wolf = [n["ani"] for e in C if e.get("event") == "state" for n in near(e) if n.get("state") == "ZS_TALK"]
opened = any(e.get("event") == "dialog_start_sent" and e.get("npc") == "Wolf" for e in C)
print("PASS" if opened else "FAIL", "the talk with Wolf opened")
print("PASS" if wolf and all(a.startswith("S_BENCH") for a in wolf) else "FAIL", f"seated in {sum(a.startswith('S_BENCH') for a in wolf)}/{len(wolf)} samples of the talk script")
last = None
for e in C:
    if e.get("event") == "state":
        for n in e.get("near", []):
            if n["n"] == "SLD_811_WOLF":
                now = (n["ani"], e["talking"], n.get("bs"), n.get("state"), e.get("untouchable"))
                if now != last:
                    print(f"  {T(e):5.0f}s {now} at {n['p']}")
                    last = now
