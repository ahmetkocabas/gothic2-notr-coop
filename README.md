# Gothic II: Night of the Raven — co-op (GothicCoop, revived)

Play Gothic II: Night of the Raven together: players see each other, fight the same NPCs
and monsters, share hit points and dropped items, and (with story sync) share quest
progress, told dialog options and the quest log.

This is a maintained copy of **[GothicCoop](https://github.com/Gothic-Workshop/GothicCoop)**,
a [Union](https://steamcommunity.com/sharedfiles/filedetails/?id=2787458679) plugin written by
**Colder** and published by Gothic-Workshop. All credit for the mod itself goes to them.
This repo adds build and crash fixes, story sync, configurable NPC ranges and an automated
two-client test bot. License: **AGPL-3.0** (same as upstream).

> Türkçe açıklama aşağıda.

## Status

| | |
|---|---|
| Game version | Steam "Gothic II: Gold Classic", `Gothic2.exe` 2.6 (fix) |
| Union | 1.0m (Steam Workshop) |
| Tested by bots | Two game clients on one PC: 3 passes of 21 checks (connection, positions both ways, teleports, far-away NPC handling) plus a failing negative control; story sync both ways and on join; NPC range at 45, 200 and 400 m. See [docs/TESTING.md](docs/TESTING.md). |
| Tested by people | Two clients on one PC: positions within 2 m both ways, a shared fight in sync, client and host dialogs with Xardas, story sync both ways (a told option disappears for the other player). ; watching each other's dialogs with F6 both ways (subtitles, sound, options), the teleport menu. |
| Not tested yet | Two PCs over the internet or a VPN; changing worlds; long sessions. |

## What is shared

- Players: position, heading, animations, weapons and armor, hit points, talents, spells.
- NPCs and monsters: the host runs them, clients mirror them; hits from clients are applied
  on the host. NPCs near **any** player are shared, as far as the host's game has them loaded
  (see "NPC range").
- Time of day, reviving a downed friend (F4), items dropped and picked up (any player can pick
  up the same item).
- **Story** with `"storySync": true` (every player): script globals, told dialog options and the
  quest log, both ways; a joining player gets the host's story state. See
  [docs/SHARED-STORY.md](docs/SHARED-STORY.md).

**Rewards:** XP and items received during a dialog are given to every player (`"rewardMode"`,
see Settings).

**World:** chest contents, locks and doors are shared (`"worldSync"`).

**Saves:** the host saves and loads for everybody (`"sharedSaves"`).

## Install (every player)

1. Gothic II: Gold Classic on Steam (2.6 fix). No patch needed.
2. Back up your game folder (at least `System` and `Data`).
3. **Union:** subscribe to **Union - patch for Gothic 2** on the Steam Workshop, then copy the
   `Data` and `System` folders from `steamapps\workshop\content\39510\2787458679\` into
   `steamapps\common\Gothic II\`, and move `Data\SystemPack.vdf` out of the game folder (Union
   replaces it). This is the setup that was tested; whether subscribing alone is enough is not.
4. From the [latest release](../../releases) (the zip under *Assets*, not the green *Code*
   button), copy its `System` folder into the game folder: this adds
   `System\Autorun\GothicCoop.dll` and `System\GothicCoopConfig.json`.
5. Everyone needs the same DLL: compare `Get-FileHash` with the hash in the release notes.
6. In `GothicCoopConfig.json` set `nickname`, and `server` to the host's IP (for example the
   host's Radmin VPN address). Port `1234` UDP, the same for everyone.

## Play

1. Everyone starts a new game (or loads the same save), **finishes the opening talk with
   Xardas**, and saves. (A client that joins during that talk gets stuck in it.)
2. Host presses **F1** (server). Others press **F2** (join).
3. Save and load as the host: the others save into and load the same slot automatically.
4. F2 again pauses/resumes sync, F3 respawns friend characters, F4 next to a downed friend
   helps it up (stay close for 5 seconds; it gets half of its health),
   P shows the log, O shows stats.

## Settings (`GothicCoopConfig.json`)

| Key | Default | Meaning |
|---|---|---|
| `server`, `port`, `nickname` | | Host address, UDP port, your name |
| `upnp` | `true` | Router port mapping on the host; `false` over a VPN |
| `storySync` | `false` | Share story state (every player must turn it on) |
| `storySyncIgnore` | | More player-local globals not to share, e.g. `["MY_VAR", "PREFIX*"]` |
| `broadcastDistance` | `4500` | cm around each player in which the host shares NPCs |
| `spawnInsertRange`, `spawnRemoveRange` | `4500`, `5000` | cm around the local hero in which the engine keeps NPCs; the host can only share NPCs its game has loaded |
| `dialogJoin` | `"key"` | `"key"` (watch another player's dialog with `dialogJoinKey`, default F6: subtitles, options and sound on your screen, you are moved next to the talker) or `"auto"` (shown without moving to players within `dialogJoinRange`, default 4000 cm) |
| `spawnAroundPlayers` | `true` | Host: keep NPCs alive around every player, not only around the host; use the same value for everybody (players can split up; tested by bots: live NPCs at 75 to 250 m from the host, host 180-440 fps) |
| `syncNpcDeaths` | `true` | An NPC that died on the host to another NPC (or another player) dies on the clients too. Killed by a player: everybody gets the XP, however far away; killed by another NPC: nobody does |
| `reviveSeconds` | `5` | How long to stay next to a downed friend after F4 |
| `removeOrphanNpcs` | `true` | Client: monsters of a group that only the client has (it reached the area first) are removed once the host covers the area, so their deaths cannot get out of step |
| `worldSync` | `true` | Chests (contents, lock) and doors (open/closed, lock) are shared: what one player takes from a chest is gone for everybody |
| `timeShare` | `true` | When a player sleeps (or the time jumps in any other way), the day and time they end at become everybody's time |
| `travelTogether` | `true` | When a player goes to another region (Valley of Mines, Jharkendar, Irdorath, or back), everybody follows to the same place, after the dialog they are in |
| `npcShare` | `true` | What a dialog does to people is shared: an NPC that moves, guides or follows, joining a guild (everybody joins), a fight that breaks out, new NPCs, room access. Same value for everybody |
| `sharedSaves` | `true` | When the host saves, every player saves into the same slot; when the host loads a slot, everybody loads it (each keeps their own hero) |
| `rewardMode` | `"all"` | XP and items a player gets during a dialog (quest rewards): `"all"` every player gets the same, `"split"` items stay with the talker and the XP is divided between the players, `"off"` nothing is shared. Items bought in a trade are never shared |
| `devMenu` | `false` | Testing aid: `devMenuKey` (default F7) opens a menu, 1-9 teleport to places (city, harbour, farms, monastery, pass), 0 refills hit points and mana (and gets a fallen hero up), G makes a strong hero (2000 hit points, best armor and weapons, health, mana and speed potions, gold), S / K go to the nearest chest / door (again: the next one), U unlocks the nearest locked chest or door, Y / L save into / load the slot `devSaveSlot` (default 6), V travels between Khorinis and the Valley of Mines, C starts the next chapter; places can be set with `devLocations` |

### NPC range

The game only loads NPCs within 45 m of its own hero. Without `spawnAroundPlayers` a client far
from the host therefore sees the NPCs around it frozen. Measured on one PC (host at the tower, client 75 to 250 m away):

| Host settings | Around the far client | Host frame rate |
|---|---|---|
| `spawnAroundPlayers` (default) | live at every distance measured | 184-445 fps |
| `spawnAroundPlayers` off, 45 m | frozen | ~880 fps |
| `spawnInsertRange` 20000, `spawnRemoveRange` 22000 | live up to ~200 m | ~120 fps |
| `spawnInsertRange` 40000, `spawnRemoveRange` 44000 | live up to 250 m+ | ~34 fps |

Both copies were running on one PC, so the numbers are lower than on separate PCs. Set the
spawn ranges on the host; keep `broadcastDistance` at 4500.

## Changes in this repo

- Build with Visual Studio 2022 (toolset v143): missing `#include <chrono>`.
- Crash fix: `Game_Loop` erased NPCs from `SyncNpcs` inside a range-for (undefined behaviour,
  hit whenever an NPC is more than ~67 m away). Verified by a test that moves the client far
  away and back.
- Client dialogs: the focused NPC's message queue is no longer cleared every frame while a
  dialog is open.
- Story sync (`StorySync.cpp`), NPCs shared around every player, configurable ranges,
  dialog watching (`DialogShare.cpp`, F6), a developer teleport menu
  (`DevMenu.cpp`, off by default), `"upnp": false`.
- Test bot, **off unless the config has `"autotest"`**: drives two copies on one PC, loads a
  save, logs JSON state; see [docs/TESTING.md](docs/TESTING.md).

## Build

Visual Studio 2022 Build Tools with the C++ workload:

```
MSBuild GothicCoop.vcxproj "/p:Configuration=G2A MT Release" /p:Platform=Win32 /p:PlatformToolset=v143 /p:PreBuildEventUseInBuild=false /p:SolutionDir=<repo>\
```

Output: `Bin\GothicCoop.dll`. The prebuilt `beforebuild.exe` step from the Union SDK template
is skipped; the build does not need it.

## Known issues

- With `spawnAroundPlayers` off, stay within 45 m of the host (or raise the spawn ranges, see
  "NPC range").
- With `travelTogether` off, stay in the same world: the packets do not say which world a player is in.
- Items that a dialog puts into the world (9 dialogs) appear only on the talker's copy.

Code and documentation in this repo were written with the help of an AI assistant (Claude);
commits say so.

---

## Türkçe

Gothic II: Night of the Raven'ı arkadaşlarla birlikte oynamak için. Oyuncular birbirini görür,
aynı NPC ve canavarlarla dövüşür; can ve yere atılan eşyalar ortaktır. `"storySync": true` ile
görev ilerlemesi, konuşulmuş diyalog seçenekleri ve görev günlüğü de iki yönde paylaşılır.

Mod **Colder**'ın yazdığı [GothicCoop](https://github.com/Gothic-Workshop/GothicCoop)'tur; bu
repo düzeltmeler, hikâye senkronu, ayarlanabilir NPC menzili ve otomatik test botu ekler.

**Kurulum:** Steam'de Gothic II: Gold Classic (2.6 fix) → oyun klasörünü yedekle → Steam
Workshop'tan "Union - patch for Gothic 2" abone ol, `workshop\content\39510\2787458679\`
içindeki `Data` ve `System` klasörlerini oyun klasörüne kopyala, `Data\SystemPack.vdf`'yi
dışarı taşı → [son sürümdeki](../../releases) zip'in (*Assets* altında; yeşil *Code* düğmesi
değil) `System` klasörünü oyun klasörüne kopyala → `GothicCoopConfig.json`'da `nickname` ve
`server` (host'un IP'si, örn. Radmin VPN) yaz.

**Oynama:** Herkes Xardas'la konuşmayı bitirip kaydeder. Host **F1**, diğerleri **F2**.
F2 tekrar = senkronu duraklat/sürdür, F3 = arkadaş karakterlerini yenile, F4 = düşen arkadaşı
kaldır (yanında 5 saniye bekle, yarı canla kalkar).

**Bilinen sorunlar:** Host'tan 45 m'den fazla uzaklaşınca çevredeki NPC'ler donuk görünür
(host `spawnInsertRange`'i büyütürse uzaklık artar, FPS düşer); kayıtlar oyuncu başınadır;
diyalogdan gelen eşya ve XP konuşana kalır. Başka oyuncunun konuşmasını **F6** ile izleyebilirsin: konuşanın yanına ışınlanırsın, altyazılar, sesler ve seçenekler senin ekranında da görünür.