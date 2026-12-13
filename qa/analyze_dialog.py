"""Shared dialog run: did the host's talk work, did the client get start/lines/end, join and play them."""
import json, sys

def load(p):
    with open(p, encoding="utf-8", errors="replace") as f:
        return [json.loads(l) for l in f if l.startswith("{")]

H, C = load(sys.argv[1]), load(sys.argv[2])
ev = lambda log, *names: [e for e in log if e.get("event") in names]

for e in ev(H, "talk_start", "talk_end"):
    print("host", e["event"], {k: e[k] for k in ("npc", "found", "ms", "timedOut") if k in e})
picks = [c.get("pick") for c in ev(H, "talk_choice")]
print("host picks:", picks[:8])
sent = ev(H, "dialog_start_sent", "dialog_line_sent", "dialog_end_sent")
print(f"host sent: start {len(ev(H, 'dialog_start_sent'))}, lines {len(ev(H, 'dialog_line_sent'))}, end {len(ev(H, 'dialog_end_sent'))}")
for e in ev(H, "dialog_line_sent")[:6]:
    print("   line", e.get("speaker"), e.get("name"), repr(e.get("text", ""))[:60])
print(f"client got: start {len(ev(C, 'dialog_start_received'))}, lines {len(ev(C, 'dialog_line_received'))}, end {len(ev(C, 'dialog_end_received'))}")
for e in ev(C, "dialog_joined"):
    print("client joined:", {k: e[k] for k in ("npc", "found")})
played = [e for e in ev(C, "dialog_line_received") if e.get("played")]
nospeaker = [e for e in ev(C, "dialog_line_received") if e.get("joined") and not e.get("speakerFound")]
print(f"client played {len(played)} lines; joined but speaker missing for {len(nospeaker)}")
st = [e for e in C if e.get("event") == "state"]
talking = sum(1 for e in st if e.get("talking"))
print(f"client samples in dialog camera: {talking}")
print("story sync:", f"host sent {len(ev(H, 'story_sent'))}, client applied {len(ev(C, 'story_applied'))}")
