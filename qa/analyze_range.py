"""Per client hop of run_range.ps1: what the client sees around itself and what it costs the host."""
import json, math, sys

def load(p):
    with open(p, encoding="utf-8", errors="replace") as f:
        return [json.loads(l) for l in f if l.startswith("{")]

H, C = load(sys.argv[1]), load(sys.argv[2])
w = next((e for e in H if e.get("event") == "world_loaded"), {})
print(f"host: broadcastDistance {w.get('broadcastDistance')}, spawn insert {w.get('spawnInsertRange')}, remove {w.get('spawnRemoveRange')}")
st = lambda log: [e for e in log if e.get("event") == "state"]
hops = [e for e in C if e.get("event") == "teleport"]
ends = [h["wall"] for h in hops[1:]] + [st(C)[-1]["wall"] if st(C) else 0]
host_me = st(H)[-1]["me"] if st(H) else None

for hop, end in zip(hops, ends):
    w0, w1 = hop["wall"] + 8000, end          # let the area spawn and sync first
    cs = [e for e in st(C) if w0 <= e["wall"] <= w1]
    hs = [e for e in st(H) if w0 <= e["wall"] <= w1]
    if not cs:
        continue
    dist = math.dist(hop["me"], host_me) / 100 if host_me else float("nan")
    first, moved, seen = {}, set(), set()
    synced, animated, counts = [], [], []
    for e in cs:
        near = e.get("near", [])
        counts.append(len(near))
        synced.append(sum(1 for n in near if n.get("synced")))
        animated.append(sum(1 for n in near if n.get("ani")))
        for n in near:
            key = (n["n"], round(n["p"][0] / 300), round(n["p"][2] / 300)) if n["n"] not in first else n["n"]
            seen.add(n["n"])
            if n["n"] in first and math.dist(first[n["n"]], n["p"]) > 100:
                moved.add(n["n"])
            first.setdefault(n["n"], n["p"])
    host_world = [len(v["npcs"]) for e in hs for v in e.get("nearFriend", {}).values()]
    fps = sorted(e.get("fps", 0) for e in hs)
    bc = [e.get("broadcastNpcs", 0) for e in hs]
    q = [e.get("sendQueue", 0) for e in hs]
    print(f"\nclient at {hop['me']} ({dist:.0f} m from the host), {len(cs)} s")
    print(f"  client: NPCs near {min(counts)}-{max(counts)}, synced {min(synced)}-{max(synced)}, animated {min(animated)}-{max(animated)}, "
          f"{len(moved)}/{len(seen)} kinds moved > 1 m")
    print(f"  host world around the client: {min(host_world) if host_world else '-'}-{max(host_world) if host_world else '-'} NPCs")
    print(f"  host: broadcasting {min(bc) if bc else '-'}-{max(bc) if bc else '-'} NPCs, fps median {fps[len(fps) // 2] if fps else '-'} min {fps[0] if fps else '-'}, "
          f"send queue max {max(q) if q else '-'}")
c_fps = sorted(e.get("fps", 0) for e in st(C))
print(f"\nclient fps median {c_fps[len(c_fps) // 2] if c_fps else '-'}; host exceptions {sum(1 for e in H if e.get('event') == 'exception')}, "
      f"stuck {sum(1 for e in H if e.get('event') == 'main_thread_stuck')}; client stuck {sum(1 for e in C if e.get('event') == 'main_thread_stuck')}")
