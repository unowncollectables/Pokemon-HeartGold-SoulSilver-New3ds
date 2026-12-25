# Christmas in Johto 2026 (work in progress)

Spec: the approved implementation brief (not in the repo). Branch `claude/project-thread-w50p9e`, based on main `299194b` (#657).
**Nothing here has run on a 3DS. Host checks only until the Azahar/hardware lines below say otherwise.**

## Status table (honest)
| Piece | State | Evidence |
|---|---|---|
| Event state, journal, sidecar (`xmas.{h,c}`) | written, **host-tested** | `tools/xmas_test.c`, 180 checks |
| Port bridge (`xmas_bridge.c`, linked in `full/Makefile`) | **compiled and linked** (devkitARM 16.1, local WSL build, 2026-12-24) | `.3dsx` links; not run |
| Save-done commit (main3ds.c, debounced 2 s like the backup) | **compiled and linked**, not run | - |
| Game hook 0348 = patch `0348-...patch` (Goldenrod NPC, choice, gift build, grant, reconcile) | **compiled into the staged decomp and linked** by a full local build (`scripts/ss3ds_build.sh` then `make` in `soulsilver3ds/full`); **never run in Azahar or on a 3DS** | build log only |
| Gift movesets vs the ROM | **checked** by `tools/xmas_legal.py` (host, reads the ROM) | below |
| PKHeX legality run | **not run** (no PKHeX/dotnet on the build PC) | - |
| Ornament hunt, Pokegear tree page, summary background/badge, outfits | **not started** | - |

## Preflight facts (verified in the staged decomp, `pokeheartgold` 0985e87)
- Party add: `Party_AddMon(Party*, const Pokemon*)` (FALSE when full); PC: `PCStorage_PlaceMonInFirstEmptySlotInAnyBox(PCStorage*, BoxPokemon*)`; `SaveArray_Party_Get`, `SaveArray_PCStorage_Get`.
- Bag: `Bag_AddItem(bag, item, qty, heap)`, `Bag_HasSpaceForItem` (hook 0312 already uses `Save_Bag_Get`).
- Identity: `PlayerProfile_GetTrainerID(profile)` returns the full 32-bit OT id (TID | SID<<16); `BoxMon_SetOriginalTrainerData` (via `MonSetTrainerMemo`) writes true OT name/id/gender.
- Stock egg path (`get_egg.c`): `SetBreedEggStats` (Poke Ball, met level 0, friendship = egg cycles), `InheritMoves` (egg moves the father knows, then TMs, then shared level-up moves), `GiveEggToPlayer` (`MonSetTrainerMemo` strat 3, egg location Day-Care), hatch (`hatch_egg_task.c`: IS_EGG off, strat 6 with the map section, species name reset). Egg PIDs are plain `MTRandom()` values, so ANY PID is a natural egg PID; Gen IV shininess is `TID^SID^PID_hi^PID_lo < 8`, nature = `PID % 25`, ability slot = `PID & 1`.
- `GetMonExpBySpeciesAndLevel`, `CalcMonLevelAndStats`, `MonSetMoveInSlot_ResetPpUp`, `CalcShininessByOtIdAndPersonality`, `GetNatureFromPersonality`, `UpdatePokedexWithReceivedSpecies` all exist.
- Field: per-frame hook point `SS3DS_MobilePcStep` (field_system.c, hook 0293) is reused; A-press intercept at the top of `FieldInput_Update`; temporary NPC via `MapObject_CreateFromObjectEventWithId` (same call hook 0247 uses for the Goldenrod clerk, id 0xF0; ours is 0xF1); native text via `DialogBox_*` tasks (pattern of hook 0293).
- Next free patch number: 0348. Zone event data (warps, objects, hidden items) is in `files/fielddata/eventdata/zone_event/*.json`: Goldenrod is `073_T25.json`, its Department Store warp is at (365,368).
- Staged-ROM numbering note: SoulSilver's NARC list is shifted by 2 versus the decomp enum from the egg list on (egg move list = a/2/2/9 in this ROM); `tools/xmas_legal.py` finds it by content.

## Gift legality (from `tools/xmas_legal.py`, ROM data, run 2026-12-25)
| Gift | Moves and Gen IV source | Result |
|---|---|---|
| Delibird (Jolly, Vital Spirit) | Fake Out, Ice Punch, Ice Shard = egg moves (father with all three, e.g. a Smeargle); Aerial Ace = TM40 | all sourced |
| Stantler (Adamant, Intimidate) | Megahorn = egg move; Return, Earthquake = TMs; **Sucker Punch: no Gen IV source found** | **substituted: Zen Headbutt (level 38)**, so Stantler is level 38 |
| shiny Eevee (Timid, Adaptability) | Wish, Yawn = egg moves; Baton Pass = level 36; Return = TM | all sourced |
Delibird/Eevee are level 36, Stantler 38, all hatched at level 1 in Goldenrod (Met Level 1), Poke Ball, true OT, friendship 220. Held item is set directly. A Gen IV PID is searched so nature, ability slot and (Eevee) shininess come out of the player's real TID/SID. **Not yet checked:** a real PKHeX pass, and that a father with the three Delibird egg moves exists in one legal moveset (4 move slots: yes, 3 + 1 spare).

### Correction, 2026-12-25 (PKHeX.Core 26.12.2, `tools/xmas_pkhex`)
- **Sucker Punch is legal on Stantler**: it is an HGSS move tutor move. `xmas_legal.py` never read the tutor table, so "no source found" was wrong. The brief's set (Megahorn, Return, Earthquake, Sucker Punch, level 36) passes PKHeX. The hook must go back to it.
- **Met Level must be 0** for a Gen IV hatched egg. Hook 0348 v2 writes 1 and PKHeX rejects that, so its gifts are NOT legal yet.
- With Met Level 0, model records of all three gifts (shiny Eevee included) are legal, encounter type egg. These are model records with the hook's field values, not records made by the game: still run `dotnet run -- <test save>` on a real one.
- A corrupt sidecar with no backup used to look like a fresh save (a second gift was possible). It now closes the gift instead.

## Honest design change from the brief
The brief asks for a Goldenrod holiday attendant NPC with the full choice dialog. Hook 0348 spawns a temporary native NPC (no ROM script is edited) and runs a DialogBox task: Left/Right looks at the gifts, a reveal, A to take or B to choose again. Nothing is journaled before the final A. The Santa outfit unlock is recorded in the sidecar at commit but **no outfit art exists yet**, so the dialog does not promise it.

## Next (not done)
1. Run the three gifts in Azahar on COPIES of a save; inspect the PK4 with PKHeX when available.
2. Settings toggle row (L+R+Y, PLAY tab, key `xmas`, default ON): the `xmas` config key is read now (`P3DS_XmasCfg`) but has no menu row yet. The settings rows are indexed from the end of `mItems`; reuse a retired row as other features did.
3. Ornament manifest from `zone_event/*.json` + map headers; field objects; Pokegear tree page; milestone rewards (the bookkeeping already exists in `xmas.c`).
4. Summary background and tree badge; Santa/Elf/Snowman sprites for Ethan and Lyra (needs a sprite pipeline).

## How to test hook 0348 (needs a person: no headless emulator on the build PC)
Use a COPY of a save that has at least one Pokemon and has been to Goldenrod; never the live `soulsilver.sav`. Dec 24 2026 to Jan 1 2027 local date only (a new claim is window-gated). Walk to the Department Store plaza in Goldenrod, find the girl NPC, A on her; Left/Right to browse, A to pick, A again to confirm. Check: party/box Pokemon, held item, Friend Ball in the Balls pocket; `log.txt` lines `[XMAS] journal`, `granted in RAM`, then (after you save in-game) `native save done: txn=2`; `xmas_<hash>.bin` next to `config.txt`. Kill power before saving and reboot: the NPC should offer the SAME gift again with the same PID. The NPC placement tiles (`kXmasSpot` in the hook) were picked from the zone event data, not seen on screen; if she stands in a wall or a doorway the list needs adjusting.


## Status 2026-12-25 (after review of 6cd35c1)
Labels: HOST = compiled / checked on the build PC, NOT RUN = never executed in an emulator or on hardware.
| Item | State |
|---|---|
| Gift fixes: Met Level 0, Stantler Megahorn/Return/Earthquake/Sucker Punch L36, corrupt sidecar closes the gift | HOST build links, NOT RUN |
| Native 2D list menu for the choice, native Yes/No to confirm, 2-line reveal pages with ability | HOST build links, NOT RUN. No Pokemon sprite in the reveal yet |
| Attendant stays after the claim and shows ornament progress | HOST, NOT RUN |
| Settings row CHRISTMAS (key xmas, PLAY tab). Appended last; every MENU_N-k in render3ds.cpp moved up by one | HOST build links, NOT RUN |
| Ornament hook 0349: 72 outdoor locations (tools/xmas_manifest.py, from the real map headers + zone event data), pickup, sidecar bit, PP Max 25% / Rare Candy x5 75% | HOST, NOT RUN. Placeholder sprite (SPRITE_MONSTARBALL) |
| Review point 1 (previous map's ornament object credited to the new map): REAL, fixed by removing any 0xF2 object when the map id changes | HOST, NOT RUN |
| Review point 2 (save serializes map objects): REAL. `FieldSystem_SyncMapObjectsToSaveEx` copies every active object into the 64 save slots. Hook 0350 skips 0xF1/0xF2 | HOST, NOT RUN. Not yet checked against a real .sav |
| Review point 3 (3-line messages): REAL, split into pages | HOST |
| Review points 4, 5, 7 (sprite in the reveal, flood-fill reachability with height/surf, original ornament sprite) | NOT DONE |
| Review point 6 (manifest scope): current rule = every route and town whose map header is MAP_TYPE_ROUTE/CITY_TOWN, one canonical map per location, minus Battle Frontier, Safari, Pal Park, Sinjoh, Pokeathlon Dome, Bellchime, ports, secondary copies. Route 23 has no map header in this ROM (the road to the League is MAP_ROUTE_22/INDIGO_PLATEAU). N=72 is NOT final | open |
| Azahar run, PKHeX on real test saves, Pokegear tree page, summary background/badge, Santa/Elf/Snowman sprites, Goldenrod decorations | NOT DONE |

Azahar: a portable copy is staged in `E:\tmp\xmas-az` (own `user` dir, ROM and a COPY of an old save; the owner's live files untouched). Computer-use approval to drive it timed out, so no gift was run.

## Pokegear tree page and ornament art (2026-12-25, cloud)
- `platform/ss3ds_xmas_ui.h`: a page of the MAP panel, like PROGRESS and the overview. A small tree chip sits left of the achievements folder, only once the save joined the event. The tab row is unchanged from main (a seventh tab would have lost its labels). Same green band, cards, card titles, bar and Sharp text as the rest of the panel. Count, percent, next or waiting reward, outfits; tree fills with 24 baubles by count, small lights at 25%, garland at 50%, presents at 75%, gold star only at 100%. No places are ever named. `P3DS_XmasViewGet` never waits for the SD card.
- Checked: `tools/xmas_ui_preview.cpp` (host) at 0, 1, 17, 18, 36, 54, 71, 72; every string on the page is taken by the sharp text layer. Stand-in font unless the game font file is passed. **NOT compiled for ARM, NOT run in Azahar or on a 3DS.** Opening the page is by touch; not checked against the brief's button requirement.
- Tree picture: `tools/xmas_art/make_tree.py`. Field ornament: `tools/xmas_art/make_ornament.py` -> `xmas_ornament.inc` (32x32, 4bpp, 3 palettes). **Not wired into hook 0349 yet**: it still shows the item ball.
