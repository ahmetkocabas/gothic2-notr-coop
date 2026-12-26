"""Shared time run: who jumped, who applied, and the day/time of both copies after each jump."""
import json, os, sys

def load(d):
    with open(os.path.join(d, "GothicCoopTest.log"), encoding="utf-8", errors="replace") as f:
        return [json.loads(l) for l in f if l.startswith("{")]

H, C = load(sys.argv[1]), load(sys.argv[2])
for label, log in (("host", H), ("client", C)):
    print(f"== {label}")
    for e in log:
        if e.get("event") in ("time_jump_sent", "time_applied", "exception", "exit_process") or (e.get("event") == "poke" and e.get("kind") in ("settime", "sleep")):
            extra = {k: e[k] for k in ("d", "h", "m", "time", "code") if k in e}
            print(f"   t={e.get('t', 0) // 1000}s {e['event']} {extra}")

def at(log, wall):
    s = [e for e in log if e.get("event") == "state" and "time" in e and e["wall"] <= wall]
    return s[-1]["time"] if s else None

ok = True
for jumper, other, name in ((C, H, "client slept"), (H, C, "host slept")):
    p = next((e for e in jumper if e.get("event") == "poke" and e.get("kind") in ("settime", "sleep")), None)
    if not p:
        print(f"\n{name}: no jump found"); ok = False; continue
    t = p.get("time", {})
    moved = t.get("from") != t.get("to")
    ok = ok and moved
    print(f"\n{name}: {t.get('from')} -> {t.get('to')}{'' if moved else '  THE CLOCK DID NOT MOVE'}")
    for sec in (6, 70):
        after = p["wall"] + sec * 1000
        a, b = at(jumper, after), at(other, after)
        # the two readings are taken a moment apart: one or two game minutes may separate them
        same = bool(a and b) and abs((a[0] * 1440 + a[1] * 60 + a[2]) - (b[0] * 1440 + b[1] * 60 + b[2])) <= 2
        # and it must be the time slept to, not both back at the old one
        end = t.get("to")
        kept = bool(a and end) and 0 <= (a[0] * 1440 + a[1] * 60 + a[2]) - (end[0] * 1440 + end[1] * 60 + end[2]) <= sec
        last = max(e["wall"] for e in jumper if e.get("event") == "state")
        other_last = max(e["wall"] for e in other if e.get("event") == "state")
        covered = min(last, other_last) >= after
        ok = ok and same and kept and covered
        print(f"   {sec} s later: sleeper {a}, other {b} -> {'SAME' if same else 'DIFFERENT'}"
              f"{'' if kept else ', NOT THE TIME SLEPT TO'}{'' if covered else ', LOG ENDS EARLIER'}")
print("\nRESULT:", "PASS" if ok else "FAIL")
