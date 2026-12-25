"""Shared time run: who jumped, who applied, and the day/time of both copies after each jump."""
import json, os, sys

def load(d):
    with open(os.path.join(d, "GothicCoopTest.log"), encoding="utf-8", errors="replace") as f:
        return [json.loads(l) for l in f if l.startswith("{")]

H, C = load(sys.argv[1]), load(sys.argv[2])
for label, log in (("host", H), ("client", C)):
    print(f"== {label}")
    for e in log:
        if e.get("event") in ("time_jump_sent", "time_applied", "exception", "exit_process") or (e.get("event") == "poke" and e.get("kind") == "settime"):
            extra = {k: e[k] for k in ("d", "h", "m", "time", "code") if k in e}
            print(f"   t={e.get('t', 0) // 1000}s {e['event']} {extra}")

def at(log, wall):
    s = [e for e in log if e.get("event") == "state" and "time" in e and e["wall"] <= wall]
    return s[-1]["time"] if s else None

ok = True
for jumper, other, name in ((C, H, "client slept"), (H, C, "host slept")):
    p = next((e for e in jumper if e.get("event") == "poke" and e.get("kind") == "settime"), None)
    if not p:
        print(f"\n{name}: no jump found"); ok = False; continue
    after = p["wall"] + 6000
    a, b = at(jumper, after), at(other, after)
    # the two readings are taken a moment apart: one or two game minutes may separate them
    same = bool(a and b) and abs((a[0] * 1440 + a[1] * 60 + a[2]) - (b[0] * 1440 + b[1] * 60 + b[2])) <= 2
    ok = ok and same
    print(f"\n{name}: 6 s later the jumper shows {a}, the other shows {b} -> {"SAME (within 2 game minutes)" if same else "DIFFERENT"}")
print("\nRESULT:", "PASS" if ok else "FAIL")
