"""Shared dialog run: what the talker sent and what the watcher got, showed and played."""
import json, math, sys

def load(p):
    with open(p, encoding="utf-8", errors="replace") as f:
        return [json.loads(l) for l in f if l.startswith("{")]

H, C = load(sys.argv[1]), load(sys.argv[2])
ev = lambda log, *names: [e for e in log if e.get("event") in names]

for e in ev(H, "talk_start", "talk_end"):
    print("host", e["event"], {k: e[k] for k in ("npc", "found", "ms", "timedOut") if k in e})
print("host picks:", [c.get("pick") for c in ev(H, "talk_choice")][:8])

starts = ev(H, "dialog_start_sent")
lines = ev(H, "dialog_line_sent")
print(f"\nhost sent: start {len(starts)}, lines {len(lines)} ({sum(1 for l in lines if l.get('text'))} with subtitle, "
      f"{sum(1 for l in lines if l.get('wav'))} with sound), choice lists {len(ev(H, 'dialog_choices_sent'))}, end {len(ev(H, 'dialog_end_sent'))}")
for l in lines[:4]:
    print(f"   {l.get('speaker')}: {l.get('text', '')[:70]!r}  [{l.get('wav')}]")
for c in ev(H, "dialog_choices_sent")[:2]:
    print("   choices:", c.get("items"))

got = ev(C, "dialog_line_received")
print(f"\nclient got: start {len(ev(C, 'dialog_start_received'))}, lines {len(got)}, "
      f"choice lists {len(ev(C, 'dialog_choices_received'))}, end {len(ev(C, 'dialog_end_received'))}")
for j in ev(C, "dialog_joined"):
    talker = [e for e in H if e.get("event") == "state" and abs(e["wall"] - j["wall"]) < 1000]
    d = math.dist(j["at"], talker[0]["me"]) / 100 if talker else float("nan")
    print(f"client joined next to the talker: {d:.1f} m away")
watched = [g for g in got if g.get("watching")]
print(f"client showed {sum(1 for g in watched if g.get('hasText'))} subtitled lines, played {sum(1 for g in watched if g.get('played'))} sounds "
      f"(of {len(watched)} lines while watching)")
st = [e for e in C if e.get("event") == "state"]
print(f"client still moving freely: hp {st[-1]['hp'] if st else '-'}, exceptions {len(ev(C, 'exception'))}, stuck {len(ev(C, 'main_thread_stuck'))}")

# rewards (RewardShare.cpp)
def xp_at(log, wall):
    s = [e for e in log if e.get("event") == "story" and e["wall"] <= wall]
    return s[-1]["xp"] if s else None
for e in ev(H, "reward_sent"):
    print(f"\nhost reward_sent: mode {e.get('mode')}, xp {e.get('xp')}, players {e.get('players')}, items {e.get('items')}, "
          f"host kept {e.get('xpKept')} XP, trade {e.get('trade')}")
for e in ev(C, "reward_applied"):
    print(f"client reward_applied: mode {e.get('mode')}, xp {e.get('xp')}, items {e.get('items')}")
hs = [e for e in H if e.get("event") == "story"]
cs = [e for e in C if e.get("event") == "story"]
if hs and cs:
    print(f"xp at the end: host {hs[-1]['xp']}, client {cs[-1]['xp']}")
