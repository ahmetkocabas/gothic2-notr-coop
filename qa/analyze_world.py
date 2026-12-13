"""World state run: monsters of one kind around the client, alive on each side over time."""
import json, sys

def load(p):
    with open(p, encoding="utf-8", errors="replace") as f:
        return [json.loads(l) for l in f if l.startswith("{")]

H, C = load(sys.argv[1]), load(sys.argv[2])
kind = sys.argv[3].upper()
ev = lambda log, name: [e for e in log if e.get("event") == name]

def wall_of(log, name):
    e = ev(log, name)
    return e[0]["wall"] if e else None

c_tp = ev(C, "teleport")
h_tp = ev(H, "teleport")
kill = [e for e in ev(H, "poke") if e.get("kind") == "kill"]
print("client teleport at", c_tp[0]["t"] // 1000 if c_tp else "-", "s; host teleport at", h_tp[0]["t"] // 1000 if h_tp else "-",
      "s; host kill:", kill[0].get("killed") if kill else "none")

def counts(e):
    group = [n for n in e.get("near", []) if n["n"].upper() == kind]
    return sum(1 for n in group if n["hp"] > 0), len(group), sum(1 for n in group if n.get("synced"))

marks = []
if c_tp:
    marks.append(("client arrived (+8 s)", c_tp[0]["wall"] + 8000))
if h_tp:
    marks.append(("host arrived (+3 s)", h_tp[0]["wall"] + 3000))
    marks.append(("host arrived (+15 s)", h_tp[0]["wall"] + 15000))
if kill:
    marks.append(("kill (+3 s)", kill[0]["wall"] + 3000))
    marks.append(("kill (+15 s)", kill[0]["wall"] + 15000))
sc = [e for e in C if e.get("event") == "state"]
sh = [e for e in H if e.get("event") == "state"]
for label, w in marks:
    c = min(sc, key=lambda e: abs(e["wall"] - w)) if sc else None
    h = min(sh, key=lambda e: abs(e["wall"] - w)) if sh else None
    ca, ct, cs = counts(c) if c else (0, 0, 0)
    ha, ht, _ = counts(h) if h else (0, 0, 0)
    print(f"{label:22} host {kind}: alive {ha}/{ht}   client: alive {ca}/{ct}, driven by host {cs}")
print(f"\nclient: {len(ev(C, 'npc_died_from_host'))} NPCs died because the host said so, {len(ev(C, 'orphan_removed'))} extra copies removed")
for e in ev(C, "orphan_removed")[:6]:
    print("   removed", e["npc"])
print(f"exceptions host {len(ev(H, 'exception'))}, client {len(ev(C, 'exception'))}; stuck host {len(ev(H, 'main_thread_stuck'))}, client {len(ev(C, 'main_thread_stuck'))}")
