# Testing

The plugin has a test bot that drives two real game clients on one PC. It is compiled in
but stays off unless `GothicCoopConfig.json` has an `"autotest"` object.

## Test copies

Never test in your real install or with your saves. Make two copies of the game folder
(without `Saves`), for example `<root>\G2A-1` (server) and `<root>\G2A-2` (client), and in
each copy:

- Install Union (copy the Workshop item's `Data` and `System` files over the copy).
- Put `Bin\GothicCoop.dll` into `System\Autorun\`.
- In `System\Gothic.ini`: `zStartupWindowed=1`, a small resolution, `playLogoVideos=0`.
- Move `_work\Data\Video\Intro.bik` and `Intro_Addon.bik` out of the copy. A new game
  plays them and the game loop does not run meanwhile, which looks like a freeze.

`Gothic2.exe -nomenu` starts a new game in NEWWORLD without the menu.

## Running

```
powershell -File qa\run_suite.ps1 -Root <root>
```

builds the DLL, runs `qa\run_pair.ps1` three times (150 s each) and one negative control
with the client on the wrong port. Windows open on screen, so run it when nobody uses the PC.

`qa\check_pair.py` compares both logs on the shared wall clock:

- both copies run to the end, worlds load, sessions start, heroes never die;
- the client measures a ping; each side sees the other player;
- position follow both ways: 90% of samples within 200 units (2 m), up to 1.5 s lag;
- each teleport reaches the other side within 2 s;
- a far client teleport (75 m up, held) drops the client's synced NPCs, and they come back.

The negative control must fail every connection check.

## Bot config

```json
"autotest": {
  "role": "server" | "client" | "manual",
  "allowMultiInstance": true,
  "startAfterMs": 5000,
  "reportEveryMs": 500,
  "teleports": [[45000, 600, 0, 0], [95000, 0, 7500, 0, 1], [110000, 0, 0, 0]]
}
```

- `server` / `client`: the bot ends the opening dialog, starts the session after
  `startAfterMs`, and does the teleports (`[ms, dx, dy, dz]`; `[ms, 0, 0, 0]` goes back;
  a fifth value `1` holds the hero there).
- `manual`: a person plays; the bot only writes the log. Compare a session with
  `python -I qa\compare_manual.py <host log> <friend log> [clock_offset_ms]`.
- `allowMultiInstance`: lets a second copy start on the same PC. The exe refuses a second
  copy through a named file mapping `Lock_Gothic II`; the plugin renames it per process.

The log (`System\GothicCoopTest.log`) also records slow frames, fatal exceptions, who
called `ExitProcess`, and a watchdog stack of the main thread if `Game_Loop` stops for 3 s.
`qa\symbolize.py` maps `Gothic2.exe+0x...` addresses to the nearest ZenGin function
(approximate).

## Results

2026-11-16: 21/21, 21/21, 21/21; negative control 8/18 (all connection checks failed, as
they must). No slow frames, watchdog reports or unexpected exits.

2026-11-23 (after the story probes and the client dialog changes): 21/21, 21/21, 21/21; negative
control 8/18. No slow frames, watchdog reports or unexpected exits.

2026-12-13 (v0.2.0: story sync on in pair runs, NPCs shared around every player, dialog join off):
21/21, 21/21, 21/21; negative control 8/18. No slow frames, watchdog reports or unexpected exits.

## Shared-story research run

```
powershell -File qa\run_story.ps1 -Root <root> [-ClientPausesForTalk]
```

Both copies log story snapshots (`storyEveryMs`), nearby NPCs (`nearRadius`) and run scripted
talks (`talks`: walk up to an NPC, open its infos the way `ZS_Talk` does, pick options by name).
`qa\analyze_story.py` reports what each side saw during the talks, the NPCs around a client far
from the host, and how the two `GothicCoopStory.json` files differ. Findings: [SHARED-STORY.md](SHARED-STORY.md).

## Other runs

- `qa\run_range.ps1 -Root <root> [-Range cm] [-Broadcast cm]`: the client hops to 75, 132,
  197 and 251 m from the host; `qa\analyze_range.py` reports synced and moving NPCs around the
  client, the host's world there, frame rates and the send queue (results in
  [SHARED-STORY.md](SHARED-STORY.md#6d-npc-range-measured)).
- `qa\run_dialog.ps1 -Root <root>`: a host dialog with the client set to join it
  (`joinDialogs`); `qa\analyze_dialog.py` reads it. Bots cannot open the dialog once a client
  is connected, so this run does not test dialog joining yet.
- `"loadSave": <slot>` in `autotest` loads that save right after the start, e.g. a save made
  after the opening talk with Xardas (copy the same `Saves\savegameN` into both test copies).
- `qa\run_npc.ps1 -Root <root> [-Off] [-FightOnly]`: what dialogs do to NPCs, guild, fights and
  spawns; `qa\analyze_npc.py` prints PASS/FAIL. After a bot teleport the engine needs up to 15 s to
  put people back who were there before: wait before poking them.
- `qa\run_guide.ps1 -Root <root>`: a guide waits for the player it guides, stays with that player
  after a fall, fights what it sees and goes on. `-Dll <older build>` shows the checks failing.
- `qa\run_guide_save.ps1 -Root <root> [-Talk] [-OnlyB]`: the same guide over a shared save and load, and
  after both games were started again from that save. `-Talk`: the friend is in a dialog meanwhile.
- State lines also carry `fps` and `sendQueue`.
