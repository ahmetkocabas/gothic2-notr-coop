# Shared story for Gothic II: research notes and design

Goal: both players play **one** story. When one player talks to an NPC, the other sees the
same dialog and ends up with the same quest state.

Everything under "Measured" comes from bot runs with two real game clients on one PC
(`qa/run_story.ps1`, `qa/analyze_story.py`, probes in `StoryProbe.cpp`), Steam Gold Classic
2.6 (fix), 2026-11-23. "Derived" means read from code or headers, not measured.

## 1. Where Gothic II keeps the story (measured)

| State | Where | Size in a new game |
|---|---|---|
| Script globals | Daedalus symbol table: non-const `int` variables (`MIS_*`, `Kapitel`, counters) | 2174 values |
| Dialog options | `oCInfoManager::infoList`, one `oCInfo` per option, `told` flag | 4139 infos |
| Quest log | `oCLogManager` topics (status running/success/failure) with text entries | 0 at start |
| Hero numbers | `experience_points`, `learn_points`, `level`, attributes, inventory | |
| NPCs | spawned only near the local hero; 1054 NPC instances, most not in the world | |

The story state is quiet: idle for 60 s, only 1 of 2174 globals changed (`ZSTALKBUGFIX`).

## 2. What one dialog changes (measured)

The host bot talked to Xardas (`DIA_XARDAS_TODO`, `ARTEFAKT`, `PALADIN`, `FIRSTEXIT`):

- 5 infos became `told`,
- a log topic "The Eye of Innos" with 1 entry was created,
- globals changed: `XP_AMBIENT` 0→50; while the menu was open the info conditions also set
  `BELIARWEAPNEXTLVL` 0→1 and `BELIARNEXTDAMAGECHANCE` 0→12 (condition functions have side
  effects),
- **nothing of this reached the client** (0 new told infos, no log topic, globals differ).
  At the end of every run the two copies differed in 3 globals, 5 told infos and 1 log topic.
- The client did not see the dialog: its copy of Xardas played walk and run animations
  (host-driven) instead of dialog gestures; no subtitles or speech on the client.

## 3. Distance (measured)

| Situation | Client sees | Host world |
|---|---|---|
| Client in the city market, host at the tower (~320 m) | 15 NPCs, **0 synced, 0 moved, no animation** (frozen) | **0 NPCs** around the client's position |
| Host joins the client in the city | 15 NPCs, all synced, same animations as the host (guard, walk, sweep, sit) | 15 NPCs, all broadcast |

The host only broadcasts NPCs within 45 m of **its own** hero, and the engine only spawns and
runs NPCs near the local hero. A client away from the host has nobody simulating the NPCs
around it. Shared story needs either "stay together" (tether) or area ownership (the client
simulates and publishes the NPCs near it).

## 4. Client dialogs (measured)

**A person playing the client can talk to a host-driven NPC.** In a human session
(2026-11-23, loaded save outside the tower, `qa/analyze_manual_talks.py`) the client talked
to Xardas seven times while Xardas was host-driven on the client; the infos
`DIA_XARDAS_PALADIN` and `DIA_XARDAS_EXIT` became told **on the client only**, nothing changed
on the host. A host prayer at a shrine (`PC_PRAYSHRINE_*`) likewise changed only the host.

The bot's scripted talk (sending `EV_PROCESSINFOS` to the NPC instead of the player's talk
action) opens the dialog camera on the client but never reaches the option menu. That is a
limitation of the bot, not of the mod: it works on the host and in single player. Bot runs
that tried to unblock it (no message clearing during a dialog, holding the NPC, pausing sync,
approaching from the other side) did not change it. To bot-test client dialogs the bot has to
start them the way the player does (focus the NPC and use the talk action).

The client also could not continue the opening dialog with Xardas when it connected while that
dialog was running (first human test, 2026-11-16): finish the opening talk before pressing F2.

One fix from that work stays: `oCAIHuman_StandActions` (client only) stopped the focused NPC's
animations and cleared its message queue every frame, also during an open dialog.

## 5. Design: host-authoritative story with effect capture

Following [effect-capture-story-sync](https://github.com/cranebeaker/coop-anything/blob/main/playbook/effect-capture-story-sync.md):
only the host runs story scripts; what they change is sent to clients as data.

**Dialogs stay where they are, their results are shared.** (Client dialogs with host-driven
NPCs already run locally; the gap is that the other side neither sees them nor gets their
results.)

**Optionally, dialogs are held on the host.**
- A client who presses "talk" on an NPC sends an *intent* (NPC id). The host opens the dialog
  for the client's puppet (or for its own hero while the client is the "acting player") and
  sends the menu (info names and descriptions) to the client.
- The client picks; the pick goes to the host as an intent; the host runs `OnInfo` there.
- The host captures each `EV_OUTPUT` (speaker, output unit name like `DIA_Xardas_TODO_15_00`)
  and sends it; every client plays that line on its copy of the speaker (sound + subtitle),
  so both players see and hear the same dialog.
- One dialog per NPC at a time ("dialog hold"); the second player sees it as a spectator.

**Story effects after each info (and on triggers, kills, item pickups):**

| Effect | How to capture | How to apply on clients |
|---|---|---|
| Script globals | Diff the 2174 ints before/after (cheap) or hook the parser's assignment op | Write the int, no script run |
| Told infos | Diff `told` flags | `SetTold(1)` |
| Log | Diff topics and entries, or hook `Log_CreateTopic`, `Log_SetTopicStatus`, `B_LogEntry` externals | `oCLogManager` add topic/entry |
| Items, gold | Hook `CreateInvItems`, `B_GiveInvItems`, `Npc_RemoveInvItems` externals | Give to the named recipient |
| XP, LP, attributes | Hook `B_GivePlayerXP` and attribute externals, send deltas | Add delta to each player (policy) |
| NPC changes | `Npc_ExchangeRoutine`, `AI_StartState`, `Wld_InsertNpc`, guild, attitude, death | Apply to the NPC copy |
| Chapter, cutscenes, world changes | `Kapitel`, `Wld_*` externals | Apply; cutscenes run for everyone |

Rules from the playbook that apply directly: one ordered story log with sequence numbers,
apply on the main thread, never run the story script on a client, deltas for numbers, a
digest of the shared state to detect drift (the 2174 ints + told flags + log fit in a few KB).

## 6. Smallest useful first step

1. **Story snapshot sync (done, see 6b):** after every host dialog (`OnInfoEnd`) diff globals, told flags and
   the log, and send the diff; clients apply it. No items or XP yet. This alone makes quest
   progress and the log shared for dialog-driven quests.
2. **Dialog mirroring:** send `EV_OUTPUT` lines from the host so the other player sees and hears
   them.
3. **Client-initiated dialogs through the host** (intent, menu, pick).
4. Items/XP routing, kill and pickup effects, tether or area ownership.

Each step gets a bot check in `qa/analyze_story.py`: after a host talk the two
`GothicCoopStory.json` files must not differ in globals, told infos or log topics.

## 6b. Step 1 done: story sync (`StorySync.cpp`, `"storySync": true`)

Every second each copy diffs its script globals, told infos and quest log against what the
others are known to have, and sends the changes as one `SYNC_STORY` packet (reliable channel,
protocol version 61). The receiver writes them directly, without running scripts, and takes
them into its baseline so nothing echoes. The server relays a client's changes to the other
clients. When a player joins, the host sends its whole story state (about 2000 globals, told
infos, log topics with entries). Loading a game takes the loaded state as the new baseline.

Not shared on purpose (player-local, configurable with `"storySyncIgnore"`): `ZSTALKBUGFIX`,
the Claw of Beliar globals, `PLAYER_TALENT*`, `PLAYER_MOBSI*`. Items, gold, XP, learned skills
and NPC routines are not part of this step (see 6l).

Measured (`qa/run_story.ps1 -StorySync`, two copies on one PC, 2026-11-23):

| Direction | What | Result |
|---|---|---|
| Join, host to client | 2017 globals, 6 told infos, log topic "The Eye of Innos" with its entry (from a host dialog before the join) | applied on the client |
| Client to host | a told info and a quest global changed on the client | applied on the host |
| Host to client while connected | a told info and a quest global changed on the host | applied on the client 2 ms after sending |
| End of run | story state of both copies | identical (only the 2 player-local globals differ) |

Not yet checked: a real dialog by a person on each side while connected (the bot's scripted
talk does not open the option menu once a client is connected, on either side), how the
journal shows a topic created by the sync, saving and loading with synced topics, items and XP
rewards from those dialogs (stay with the talker).

## 6c. Step 2: watching another player's dialog (`DialogShare.cpp`, experimental, off)

With `"dialogJoin": "key"` the talker's game sends `DIALOG_START` (NPC display name and
position, the talker's position), every line spoken by the NPC or the talker (`DIALOG_LINE`,
from an `oCNpc::EV_Output` hook: speaker name, subtitle text and sound file looked up in the
output-unit library via `csMan->LibValidateOU` / `LibGet`), the option list whenever the menu
is open (`DIALOG_CHOICES`, info descriptions or `Info_AddChoice` texts) and `DIALOG_END`.
Lines of other NPCs nearby (ambient talk) are not sent. A player who joins while a dialog runs
gets it announced again. A watcher presses F6: it is moved next to the **talker** (whose
position comes from the talker's game) and can still move and look around; the subtitles and
the options are drawn on its screen and the sound is played wherever its copy of the NPC is.
`"auto"` shows the dialog to players within `dialogJoinRange` without moving them. Protocol 63.

First human test (v1, 2026-12-13) failed: F6 moved the watcher to the harbour, because the
watcher's copy of the NPC was not loaded (position 0,0,0, which is at the harbour), the lines
were played on that far copy, and the watcher was held still. v2 above fixes all three.

Bot test of v2 (`qa/run_dialog.ps1 -SaveSlot 0`, host talks to Xardas, client joins during the
dialog): the host sent 13 lines, all with subtitle and sound file, and 6 option lists; the
client joined 1 m from the talker, showed 10 subtitled lines and played 10 sounds, no
exceptions. Not yet checked by people; the client-talks-host-watches direction runs through the
same code but bots cannot start a dialog once a client is connected.

Bot dialogs: the bot used to send `EV_PROCESSINFOS` with the hero as target, which made the
information manager take the hero as its NPC; it now targets the NPC. Bot dialogs started after a
client joined still never reach the first line (people are not affected).

## 6e. Rewards (`RewardShare.cpp`, `"rewardMode"`)

While a dialog is open the talker's game remembers the hero's XP and inventory; when it
closes, the XP and the items gained (quest rewards given by `B_GivePlayerXP`,
`CreateInvItems`, `B_GiveInvItems`) are sent as `SYNC_REWARD`. `"all"` (default): every other
player gets the same XP (through the game's `B_GivePlayerXP`, so the message and level-ups
work) and the same items. `"split"`: items stay with the talker, the XP is divided by the
number of players and the talker gives back the others' part. Items from a dialog that opened
the trade screen are not shared. Protocol 64.

Bot test (host bot dialog with Xardas, 100 XP, 50 gold and 2 health potions given during it):
`all` - the client got 100 XP and 52 items, both ended at 100 XP; `split` - the host kept
50 XP, the client got 50 XP and no items.

## 6d. NPC range (measured)

The engine keeps NPCs within `oCSpawnManager` insert/remove ranges of the local hero
(defaults 4500/5000 cm), so the host's world has nothing around a client 45 m away. Host at
the tower, client at 75, 132, 197 and 251 m (`qa/run_range.ps1`, one PC):

| Host spawn range | Broadcast | Around the client | NPCs broadcast | Host fps | Send queue |
|---|---|---|---|---|---|
| 45 m (default) | 45 m around the host | 0 synced at every stop | 7 | ~880 | 0 |
| 400 m | 400 m around the host | all synced | ~700 | 21 | up to 400 000 |
| 400 m | 45 m around every player | all synced | 11-54 | 34 | 0 |
| 200 m | 45 m around every player | synced up to ~200 m, frozen at 251 m | 11-17 | ~120 | 0 |

The broadcast now covers every player (`GetVisibleNpcs(centers)`). The remaining cost was the
engine running every NPC within the spawn range; `"spawnAroundPlayers": true` (`SpawnShare.cpp`)
fixes that: the host runs `oCSpawnManager::CheckInsertNpc` once more with the camera position set
to each other player, and `CheckRemoveNpc` keeps NPCs that are near any player. Default ranges:

| Host settings | Around the client (75 / 132 / 197 / 251 m) | Host fps | Send queue |
|---|---|---|---|
| `spawnAroundPlayers`, 45 m ranges | synced and animated at every stop (3/3, 2/2, 12-14, 15/15) | 184-445 | 0-3 |

## 6f. World state: NPC identity and deaths (measured)

NPCs are matched between copies by a unique name: object name, first routine waypoint and a
counter. Measured on one PC (`qa/analyze_identity.py`): over 1000 samples of the same NPC on both
copies carried the same name; only groups of one kind at one spawn point (sheep, bloodflies)
sometimes swap counters, which is harmless because positions come from the host. The real
problems were:

1. **Deaths not caused by a player did not reach the clients.** `RemoteNpc::UpdateHp` set a host
   NPC that dropped to 0 hit points to 1 on the client unless this client's player had killed it,
   so monsters killed by Cavalorn stayed alive on the client. Now the client NPC dies
   (`DoDie` with itself as the killer, so the client gets no experience). `"syncNpcDeaths"`.
2. **Extra copies.** A client that reaches an area first spawns its own monsters there; some have
   no counterpart on the host (5 against 2 goblins in a human test) and are never driven by the
   host. Once the host covers the area (it is near, or `spawnAroundPlayers` is on), group NPCs the
   host has not driven for 6 s are removed on the client; named NPCs are never touched.
   `"removeOrphanNpcs"`.

Bot tests (`qa/run_world.ps1`: the client goes to Cavalorn first, the host arrives later): with
the host killing the goblins on arrival, both client goblins died through the host's report
(2 of 2); with two extra goblins spawned on the client before the host came, both were removed
and both copies ended with the same two goblins.

## 6g. Chests and doors (`WorldShare.cpp`, `"worldSync"`)

Chests (`oCMobContainer`) and doors (`oCMobDoor`) are static world objects: both copies index
them with `SearchVobListByClass` (159 chests and 190 doors in NEWWORLD) and identify them by
kind and position rounded to 20 cm. Four times a second each copy compares the chests and doors within
15 m of its hero (door state, `locked`, chest `containList`) with its baseline and sends changes
as `WORLD_MOB`; the receiver sets the state (`SendStateChange`, so the door swings), the lock and
the chest contents (removing and creating items), wherever the object is. Protocol 65.

Bot test (`qa/run_world.ps1 -Mobs`, both players next to a chest at the city market): the host
took a mana potion, opened a door and unlocked the chest; the client saw the chest with one kind
fewer, the door open and the chest unlocked. The client then took the bolts and closed the door;
the host saw both. Not tested by people yet (real lock picking, a chest opened by both at once).

## 6h. Shared saves (`SaveShare.cpp`, `"sharedSaves"`)

A Gothic save holds the player's own hero inside the world, so sending the host's save file to
the clients would turn them into the host's hero. Instead saving and loading are coordinated:
hooks on `oCGame::WriteSavegame` and `oCGame::LoadSavegame` on the host send `COOP_SAVE` /
`COOP_LOAD` with the slot, and every client saves into / loads the same slot of its own game
(each keeps its own hero; the shared state was in sync when they saved). After a load the host
sends its whole story state again; a client that loads on its own asks for it (`STORY_RESYNC`).
A client without a save in that slot does not load and says so. Protocol 66.

Bot test (`qa/run_save.ps1`): the host saved into slot 6 and the client saved too; the client
then moved 20 m and set a quest variable (which story sync passed to the host); the host loaded
slot 6, the client loaded it as well and was back 0.1 m from where it had saved, and the quest
variable was 0 again on both; no shared global differed.

## 6i. Sleeping and the time of day (`TimeShare.cpp`, `"timeShare"`)

The host used to send its hour and minute once a minute and everybody followed it, so a friend
who slept until the evening was set back to the host's morning within a minute, and the day
number was never shared. Now every copy watches its own game time. When it moves by more than
8 game minutes within a quarter of a second (a sleep, or anything else that skips time) and
then comes to rest for 1.5 s, the copy sends day, hour and minute (`TIME_SET`); the host applies
a friend's time and the other friends get it through the relay. Receivers restart the NPC
routines, so everybody walks to the right place for the new time. While a jump is going on the
host's regular time packet is ignored, and applying that packet is not reported as a jump.
Protocol 67.

Bot test (`qa/run_time.ps1`): the client sleeps until 20:00, later the host until 08:00 of the
next day, both through `PC_Sleep`, the script function behind the bed menu. Both copies showed the
same day and time within a game minute, 6 s and again 70 s after each sleep.

## 7. Other findings

- `RemoteNpc` allocates a new `zVEC3` for every position packet and never frees the old one
  (`lastPositionFromServer = new zVEC3(...)`): a slow memory leak.
- `SafeQueue::isEmpty` reads the queue without the lock.
- Bot talks started after a client joined stall on both sides (see 6c); people are not affected.
- A malformed utotest config used to crash the game (a JSON exception in the bot); it now
  turns the bot off and logs utotest_config_error. Test logs are written with invalid UTF-8
  replaced, since game text is Windows-1252.

## 6j. Other worlds and new chapters (`LevelShare.cpp`, `"travelTogether"`)

Measured before the change (`qa/run_level.ps1 -Separate`): with the players in different worlds each
saw the other's body at the same coordinates of its own world, and a chapter started on the host
added 50 NPCs there (1056 to 1106) and none on the client.

- A hook on `oCGame::ChangeLevel` sends `LEVEL_CHANGE` (world, start point); the others go there too
  with `TriggerChangeLevel`, once they are out of dialog.
- The flags "this world already got its monsters for chapter n" (`ENTERNW_KAPITELn`, ...) and
  `CURRENTLEVEL` are not shared: each copy populates its own worlds.
- When `KAPITEL` rises on another copy, this copy calls `B_KAPITELWECHSEL` itself (chapter screen,
  monsters) instead of only copying the number.

After (`qa/run_level.ps1`): the friend followed the host to the Valley and the host followed the
friend back; no sample in different worlds; 1175 NPCs in Khorinis on both.

## 6k. Playing apart, falling, and people who sit

- The host keeps the bodies of far players in its world (with `spawnAroundPlayers`), so a player can
  fight alone far away; a kill beyond 45 m gives everybody the XP, and the body lies at the host's
  place when somebody arrives (`qa/run_party.ps1`).
- F4 next to a fallen player helps it up after `reviveSeconds`.
- F6 leads to the talker's real position, not to its body in our world, which stays behind beyond
  45 m (`qa/run_talk.ps1 -Far`).
- The mark "in a dialog" (`AIV_INVINCIBLE`; monsters ignore such a hero) is cleared on a world change.
- The host sends only animations, so on a client the scripts took someone who sits for standing and
  stood it up in its bench. The client now marks it as sitting (`SetBodyState` takes the number 11,
  not the script constant 65547) while it sees the player, and gives the seat back when the talk
  script has started. It must not be held before that: a seated NPC that does not see the player
  stands up first, and the talk never starts otherwise (`qa/run_talk.ps1 -SitOnly [-Behind]`).

## 6l. What dialogs do to people (`NpcShare.cpp`, `"npcShare"`)

Counted in GOTHIC.DAT: 368 dialog functions change an NPC's daily routine, 6 make the hero join a
guild, 171 call `B_Attack`, 31 insert NPCs, 9 change who may enter a room, 9 insert items. Before
this, all of it happened on the talker's copy only. The host drives the NPCs, so a guide the friend
had asked did not move, and once one player had joined a guild the shared story refused the other.

- Twice a second every human NPC's routine, flags, type and story marks (AI variables such as
  `AIV_PARTYMEMBER`) are compared with the last known state; changes go to everybody (`NPC_STATE`).
  The host sends all of it to a joining player and after a world was loaded.
- One guild for all. A joining player takes the host's guild, unless the host has none.
- The scripts of followers and guides mean the local hero (`HERO`). The host remembers whose talk
  started it and runs `ZS_FOLLOW_PLAYER` / `ZS_GUIDE_PLAYER` with that player's body as `HERO`.
- What makes a guide wait is its perception of the hero (8 m behind). It never perceives another
  player's body, so the host reports that body to it once a second. Guides and companions of another
  player are also not taken out of the world: the engine would put them back only at the end of the way.
- Who a guide or companion belongs to is kept by each player in `COOP.JSON` beside its own save (player
  ids are given anew each time). After a load, a level change or joining, the player tells the host
  again; until then the NPC waits where it is, unless the host's own hero comes to it.
- The engine's `InsertNpc` silently does nothing more than 45 m from the camera, so a player who joined
  or loaded far from the host had no body there. The host now inserts it as if the camera were there.
- A client in a dialog saves when the dialog is over. Saved during it, the copy kept a dead dialog
  camera at the origin of the map, and people 50 m from there vanished, also after a restart.
- When an NPC attacks a client's hero within 4 s of a dialog, the host's NPC attacks that player
  too. This has to go through the message queue with a target, as `AI_StartState` does it: started
  directly, `ZS_ATTACK` ends at once.
- NPCs inserted by a dialog are inserted everywhere, except those of a new chapter: every copy
  fills its world itself.

Protocol 70. `qa/run_npc.ps1` runs the game's own dialog functions; with `-Off` the feature is off:

| | off | on |
|---|---|---|
| Lares, sent as a guide by the friend, walks in the host's world | 0 m | 47 m in 17 s |
| guild after the friend joined the militia (host / friend) | none / militia | militia / militia |
| Rosi, asked by the friend, follows | stays | walks to the friend |
| Moe, provoked by the friend, on the host | stands there | attacks and knocks the friend out |
| wolves of Bartok's hunt (host / friend) | 3 / 0 | 3 / 3 |

Not tested: the same through real dialogs with the mouse, and a guild joined in chapter 2 or later.
Items inserted by dialogs are not shared.
