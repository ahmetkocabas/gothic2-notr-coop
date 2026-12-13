"""Chests and doors run: what each side changed, sent and applied."""
import json, sys

def load(p):
    with open(p, encoding="utf-8", errors="replace") as f:
        return [json.loads(l) for l in f if l.startswith("{")]

for label, log in (("host", load(sys.argv[1])), ("client", load(sys.argv[2]))):
    print(f"== {label}")
    for e in log:
        ev = e.get("event")
        if ev == "world_indexed":
            print(f"   indexed {e['chests']} chests, {e['doors']} doors")
        elif ev == "poke" and e.get("kind") in ("chestTake", "doorToggle", "unlock"):
            print(f"   t={e['t'] // 1000}s poke {e['kind']}: {e.get('world')}")
        elif ev == "world_mob_sent":
            print(f"   t={e['t'] // 1000}s SENT {e['mob']} state={e['state']} locked={e['locked']} items={len(e.get('items', [])) if 'items' in e else '-'}")
        elif ev == "world_mob_applied":
            print(f"   t={e['t'] // 1000}s APPLIED {e['mob']} found={e['found']} state={e.get('state')} locked={e.get('locked')} itemKinds={e.get('itemKinds')}")
        elif ev in ("exception", "main_thread_stuck"):
            print(f"   {ev} {e.get('code', '')} {e.get('at', '')}")
