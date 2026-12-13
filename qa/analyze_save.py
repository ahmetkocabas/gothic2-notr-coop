"""Shared saves run: save/load events on both sides, where the client was, story state at the end."""
import json, math, os, sys

def load(d):
    with open(os.path.join(d, "GothicCoopTest.log"), encoding="utf-8", errors="replace") as f:
        return [json.loads(l) for l in f if l.startswith("{")]

H, C = load(sys.argv[1]), load(sys.argv[2])
keep = ("coop_save_sent", "coop_save_done", "coop_load_sent", "coop_load_start", "coop_load_done", "coop_load_missing",
        "story_resync_sent", "story_resync_asked", "story_sent_full", "teleport", "exception", "exit_process")
for label, log in (("host", H), ("client", C)):
    print(f"== {label}")
    for e in log:
        if e.get("event") in keep or (e.get("event") == "poke" and e.get("kind") in ("save", "load", "int")):
            extra = {k: e[k] for k in ("slot", "me", "kind", "name", "value", "code", "at") if k in e}
            print(f"   t={e.get('t', 0) // 1000}s {e['event']} {extra}")
    for e in log:
        if e.get("event") == "story_applied" and e.get("full"):
            print(f"   t={e['t'] // 1000}s story_applied full from {e.get('from')} ints {e.get('ints')}")

cs = [e for e in C if e.get("event") == "state"]
save = next((e for e in H if e.get("event") == "coop_save_sent"), None)
done = next((e for e in C if e.get("event") == "coop_load_done"), None)
if save and done and cs:
    at_save = min(cs, key=lambda e: abs(e["wall"] - save["wall"]))["me"]
    before = [e for e in cs if e["wall"] < done["wall"] - 1500]
    print(f"\nclient position at the host's save {at_save}, before the load {before[-1]['me'] if before else '-'}, "
          f"after the load {done['me']} -> {math.dist(at_save, done['me']) / 100:.1f} m from where it saved")

def story(d):
    p = os.path.join(d, "GothicCoopStory.json")
    return json.load(open(p, encoding="utf-8")) if os.path.exists(p) else None
hs, cst = story(sys.argv[1]), story(sys.argv[2])
if hs and cst:
    local = lambda k: k in ("ZSTALKBUGFIX", "BELIARWEAPNEXTLVL", "BELIARNEXTDAMAGECHANCE", "BELIARWEAPCURRENTLVL") or k.startswith(("PLAYER_TALENT", "PLAYER_MOBSI"))
    diff = [(k, hs["ints"][k], cst["ints"].get(k)) for k in hs["ints"] if cst["ints"].get(k) != hs["ints"][k] and not local(k)]
    print(f"story at the end: shared globals differing {len(diff)} {diff[:10]}; "
          f"MIS_ADDON_CAVALORN_THEHUT host {hs['ints'].get('MIS_ADDON_CAVALORN_THEHUT')} client {cst['ints'].get('MIS_ADDON_CAVALORN_THEHUT')}")
