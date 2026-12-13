"""NPC identity across copies: for the NPCs around the client, does the host's world have the same
NPC (same instance, within 3 m) under the same unique name? Reads a run_range.ps1 -SpawnAround run.
usage: analyze_identity.py <host log> <client log>"""
import bisect, collections, json, math, sys

def load(p):
    with open(p, encoding="utf-8", errors="replace") as f:
        return [json.loads(l) for l in f if l.startswith("{")]

H = [e for e in load(sys.argv[1]) if e.get("event") == "state" and e.get("nearFriend")]
C = [e for e in load(sys.argv[2]) if e.get("event") == "state" and e.get("near")]
hw = [e["wall"] for e in H]
stats = collections.Counter()
examples = collections.defaultdict(list)
for c in C:
    i = bisect.bisect_left(hw, c["wall"])
    if i >= len(H) or abs(H[i]["wall"] - c["wall"]) > 1500:
        continue
    host_npcs = [n for v in H[i]["nearFriend"].values() for n in v["npcs"]]
    for n in c["near"]:
        if "u" not in n:
            stats["client NPC without a unique name"] += 1
            continue
        same_kind = [h for h in host_npcs if h["n"] == n["n"]]
        if not same_kind:
            stats["no NPC of that kind in the host's world nearby"] += 1
            continue
        best = min(same_kind, key=lambda h: math.dist(h["p"], n["p"]))
        d = math.dist(best["p"], n["p"])
        if d > 300:
            stats["host has that kind, but not within 3 m"] += 1
            examples["far"].append((n["u"], best.get("u"), round(d)))
        elif best.get("u") == n["u"]:
            stats["same NPC, same name"] += 1
        else:
            stats["same NPC, DIFFERENT name"] += 1
            examples["different"].append((n["u"], best.get("u")))
        stats["client copy driven by host" if n.get("synced") else "client copy NOT driven by host"] += 1

for k, v in stats.most_common():
    print(f"{v:6}  {k}")
for kind, ex in examples.items():
    uniq = list(dict.fromkeys(map(tuple, ex)))[:12]
    print(f"\n{kind} (examples, client name -> host name):")
    for e in uniq:
        print("   ", e)
