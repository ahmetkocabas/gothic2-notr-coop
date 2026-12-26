"""World change run: every 5 s, side by side, the world each copy is in and what it shows of the other."""
import json, math, os, sys

def load(d):
    with open(os.path.join(d, "GothicCoopTest.log"), encoding="utf-8", errors="replace") as f:
        return [json.loads(l) for l in f if l.startswith("{")]

H, C = load(sys.argv[1]), load(sys.argv[2])
t0 = min(e["wall"] for e in H if "wall" in e)
for label, log in (("host", H), ("friend", C)):
    print("==", label)
    for e in log:
        if e.get("event") in ("poke", "teleport", "exception", "exit_process", "main_thread_stuck", "story_applied", "story_sent", "story_sent_full", "coop_save_sent", "coop_load_sent", "coop_save_done", "coop_load_start", "coop_load_done", "coop_load_missing",
                              "level_change_sent", "level_change_received", "level_changed", "chapter_started_here"):
            x = {k: e[k] for k in ("kind", "name", "done", "code", "at", "full", "level", "follow", "following", "chapter") if k in e}
            if e["event"] == "story_sent":
                x["ints"] = dict(list(e.get("ints", {}).items())[:12])
            w = e.get("wall")
            print(f"   {(w - t0) // 1000 if w else '?'}s {e['event']} {x}")

def states(log):
    return [e for e in log if e.get("event") == "state"]

def short(w):
    return os.path.basename(w.replace("\\\\", "/").replace("\\", "/")).upper().replace(".ZEN", "")

SH, SC = states(H), states(C)
end = max(SH[-1]["wall"], SC[-1]["wall"])
print("\n  s | world, NPCs in world, synced/broadcast, the other player's body (distance from own hero) | same for the friend")
ghost = blind = both = 0
for w in range(t0, end, 5000):
    row = []
    pick = []
    for s in (SH, SC):
        near = [e for e in s if w - 2500 <= e["wall"] < w + 2500]
        e = min(near, key=lambda e: abs(e["wall"] - w)) if near else None
        pick.append(e)
        if not e:
            row.append("-")
            continue
        seen = [f"{p['name']} {math.dist(p['pos'], e['me']) / 100:.0f}m" for p in e.get("players", [])]
        row.append(f"{short(e['world'])} npcs {e['worldNpcs']} {e['syncNpcs']}/{e['broadcastNpcs']} me {e['me']} sees {seen or 'nobody'}")
    print(f"{(w - t0) // 1000:4d} | {row[0]} | {row[1]}")
    a, b = pick
    if a and b and a["session"] != "none" and b["session"] != "none":
        close = math.dist(a["me"], b["me"]) < 4000
        body = any(math.dist(p["pos"], a["me"]) < 4500 for p in a["players"]) or any(math.dist(p["pos"], b["me"]) < 4500 for p in b["players"])
        if a["world"] != b["world"]:
            ghost += body
        elif close:
            both += 1
            blind += not body
print(f"\nin different worlds but a body of the other player was shown nearby: {ghost} samples")
print(f"in the same world and close to each other: {both} samples, other player missing in {blind}")

apart = [abs(a["wall"] - t0) // 1000 for a in SH for b in [min(SC, key=lambda e: abs(e["wall"] - a["wall"]))]
         if a["world"] != b["world"] and abs(a["wall"] - b["wall"]) < 700]
a, b = SH[-1], SC[-1]
print(f"seconds spent in different worlds: {len(apart)}")
print(f"at the end: {short(a['world'])} / {short(b['world'])}, NPCs {a['worldNpcs']} / {b['worldNpcs']}")
print("still marked untouchable at the end:", a.get("untouchable"), "/", b.get("untouchable"))
