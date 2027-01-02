# Christmas in Johto 2026 (work in progress)

**Since 2026-12-29 the dates, gifts, texts, hunt and rewards live in `platform/event_defs.h` and the event engine is shared with other events: read [EVENTS.md](EVENTS.md) first.** This file is the record of how Christmas was built and tested. **Christmas 2026 is over: since patch 0372 it ends completely after Jan 1 2027; earned outfits stay, in the Goldenrod wardrobe (EVENTS.md).**

Spec: the approved implementation brief (not in the repo). Branch `claude/project-thread-w50p9e`, based on main `299194b` (#657).
**Nothing here has run on a 3DS. The Azahar results are in the "Status 2026-12-25 evening" section; the two older status tables below are superseded by it.**

## Release point, 2026-12-25 morning
In: gift, save safety, 68 ornaments, rewards, tree page, summary picture and badge, three outfits, CHRISTMAS switch (L+R+Y > PLAY, on by default).
Added after the merge of PR 658 (patch 0359): the Pokemon's picture in the gift preview (the stock scripts' own picture window, shiny for Eevee) and the Goldenrod decorations (hook 0353: a tree with presents on each side of the Department Store door, string lights above it, only Dec 24 to Jan 1; art `tools/xmas_art/make_deco.py`, 287 rectangles in all, drawn only near the store). Neither has been seen in the game yet.
Not in, for a follow-up: instant outfit change (it shows after the next map load).
Never run on a real 3DS. Removed before release: the map sweep test code (patch 0356), the `xmas_outfit` and `xs_x`/`xs_y`/`xb_x`/`xb_y` test settings.

### Test card (use a copy of the save)
1. Copy `soulsilver.sav` off the SD card. 3DS date between Dec 24 2026 and Jan 1 2027.
2. Goldenrod, Department Store plaza: the holiday girl stands right of the store door (367,370); talk to her, look at the three gifts (the picture shows above the text and goes away after Yes or No), say No once, then take one. A decorated tree stands on each side of the store door, with lights above it. Save in the game.
3. Party (or a box if the party is full): the gift, its held item, the Friend Ball in the Balls pocket. Summary: tree picture and badge for the gift only.
4. Close and start the game again: no second offer, the gift is there once.
5. Route 29: find the ornament, press A. JOHTO map, tree button: 1 / 68. Save, restart: still 1 / 68, ornament gone.
6. Tree page, OUTFITS: tap Santa, walk through a door: Santa outfit, also on the bike and surfing. Tap Santa again and change map: normal clothes.
7. L+R+Y > PLAY > CHRISTMAS off: no girl, no tree button, normal clothes. On again: everything is back.
8. If something breaks: `log.txt`, lines with `[XMAS]`.

## Status table (SUPERSEDED, kept for history)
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


## Status 2026-12-25 (after review of 6cd35c1) (SUPERSEDED)
Labels: HOST = compiled / checked on the build PC, NOT RUN = never executed in an emulator or on hardware.
| Item | State |
|---|---|
| Gift fixes: Met Level 0, Stantler Megahorn/Return/Earthquake/Sucker Punch L36, corrupt sidecar closes the gift | HOST build links, NOT RUN |
| Native 2D list menu for the choice, native Yes/No to confirm, 2-line reveal pages with ability | HOST build links, NOT RUN. No Pokemon sprite in the reveal yet |
| Attendant stays after the claim and shows ornament progress | HOST, NOT RUN |
| Settings row CHRISTMAS (key xmas, PLAY tab). Appended last; every MENU_N-k in render3ds.cpp moved up by one | HOST build links, NOT RUN |
| Ornament hook 0349: 68 active outdoor locations (72 fixed ids) (tools/xmas_manifest.py, from the real map headers + zone event data), pickup, sidecar bit, PP Max 25% / Rare Candy x5 75% | HOST, NOT RUN. Placeholder sprite (SPRITE_MONSTARBALL) |
| Review point 1 (previous map's ornament object credited to the new map): REAL, fixed by removing any 0xF2 object when the map id changes | HOST, NOT RUN |
| Review point 2 (save serializes map objects): REAL. `FieldSystem_SyncMapObjectsToSaveEx` copies every active object into the 64 save slots. Hook 0350 skips 0xF1/0xF2 | HOST, NOT RUN. Not yet checked against a real .sav |
| Review point 3 (3-line messages): REAL, split into pages | HOST |
| Review points 4, 5, 7 (sprite in the reveal, flood-fill reachability with height/surf, original ornament sprite) | NOT DONE |
| Review point 6 (manifest scope): current rule = every route and town whose map header is MAP_TYPE_ROUTE/CITY_TOWN, one canonical map per location, minus Battle Frontier, Safari, Pal Park, Sinjoh, Pokeathlon Dome, Bellchime, ports, secondary copies. Route 23 has no map header in this ROM (the road to the League is MAP_ROUTE_22/INDIGO_PLATEAU). N is FROZEN at 68 active ids (of 72 fixed ids) by the Azahar sweeps (table below); 4 maps without a walkable tile are retired | done |
| Azahar run, PKHeX on real test saves, Pokegear tree page, summary background/badge, Santa/Elf/Snowman sprites, Goldenrod decorations | NOT DONE |

Azahar: a portable copy is staged in `E:\tmp\xmas-az` (own `user` dir, ROM and a COPY of an old save; the owner's live files untouched). Computer-use approval to drive it timed out, so no gift was run.

## Pokegear tree page and ornament art (2026-12-25, cloud)
- `platform/ss3ds_xmas_ui.h`: a page of the MAP panel, like PROGRESS and the overview. A small tree chip sits left of the achievements folder, only once the save joined the event. The tab row is unchanged from main (a seventh tab would have lost its labels). Same green band, cards, card titles, bar and Sharp text as the rest of the panel. Count, percent, next or waiting reward, outfits; tree fills with 24 baubles by count, small lights at 25%, garland at 50%, presents at 75%, gold star only at 100%. No places are ever named. `P3DS_XmasViewGet` never waits for the SD card.
- Checked: `tools/xmas_ui_preview.cpp` (host) at 0, 1, 16, 17, 33, 34, 50, 51, 67, 68 (N=68; 17, 34, 51, 68 are the milestone steps); every string on the page is taken by the sharp text layer. Stand-in font unless the game font file is passed. **NOT compiled for ARM, NOT run in Azahar or on a 3DS.** Opening the page is by touch; not checked against the brief's button requirement.
- Tree picture: `tools/xmas_art/make_tree.py`. Field ornament: `tools/xmas_art/make_ornament.py` -> `xmas_ornament.inc` (32x32, 4bpp, 3 palettes). **Not wired into hook 0349 yet**: it still shows the item ball.

## Status 2026-12-25 evening (what was really run; supersedes the two older status tables above)
Labels: EMU = headless Azahar 2126.2 on a COPY of an old save (test VM clock set inside the Dec 24 - Jan 1 window), HOST = build PC only, PKHeX = `tools/xmas_pkhex` (PKHeX.Core 26.12.2) on the saved `.sav`. **Nothing has run on a handheld.**
| Item | State |
|---|---|
| Gift 1 Delibird + Master Ball: all dialog pages, native menu + Yes/No, grant, in-game save, relaunch shows the progress page (no second offer) | EMU passed. PKHeX: legal |
| Gift 2 Stantler (Sucker Punch) + Lucky Egg: claim + in-game save | EMU passed. PKHeX: legal. Relaunch after the claim NOT run |
| Gift 3 shiny Eevee + Everstone: claim + in-game save | EMU passed. PKHeX: legal. Relaunch after the claim NOT run |
| Kill before the save, relaunch | EMU passed: the same gift is offered again ("still waiting"), then one legal Delibird |
| Full party (6) | EMU passed: the gift goes to a box, PKHeX legal |
| Friend Ball | PKHeX: Friend Ball x1 in the Balls pocket after the gift, none before |
| First PKHeX pass found a real bug: IVs drawn from the PID's generator ("PID+ correlation", illegal). Fixed in hook 0348 (IVs from the other generator) | fixed, re-verified by the passes above |
| Saved object block (64 slots) has no ids 0xF1/0xF2 (hook 0350) | checked in the `.sav` of every run above (gifts 1-3, kill, full party) |
| Ornament hunt: Route 29 ornament visible, A picks it up ("You found a Christmas ornament! 1 / 68"), object gone; save; relaunch: 1 / 68 holds, ornament does not return | EMU passed |
| Cherrygrove ornament placed and drawn at its tile | EMU: placed/drawn only; pick-up not run there; Route 29 -> Cherrygrove walk NOT run |
| Tree page (MAP panel chip), closed again, achievements folder and "..." (Progress) chips | EMU: bottom-screen captures. Sharp-text check with the ROM font over every state NOT run |
| Reward milestones (PP Max 25%, Rare Candy x5 75%) | NOT run (needs 18 / 54 ornaments) |
| Reachability | The game picks the nearest tile reachable from the player by a flood fill over the engine's collision at spawn time (never an unreachable tile). A generation-time check with a final tile list is NOT done, so N = 72 is **not final** |
| Summary background/badge, Santa/Elf/Snowman, Goldenrod decorations, Pokemon sprite in the reveal | NOT done |

### Findings that cost time (for the next person)
- **`MapObject_SetVisible(obj, TRUE)` HIDES an object** (bit 9, the decomp has the name backwards: the game sets it when the player steps into a door). Up to patch 0357 the attendant was therefore invisible (A still worked) and the item ball under the ornament was drawn. Fixed in patch 0358.
- The ornament object only gives position, collision and the A press and is hidden; hook 0351 draws the original art from `tools/xmas_art/xmas_ornament.inc` in the field's 3D pass (the way visible wild Pokemon are), ground height from the engine's own lookup at the ornament's tile, palette = manifest index % 3.
- The port's textured-quad path (extra frame slot 8 in `g3soft.cpp`, `P3DS_XmasOrnLoad`) found its texture but drew nothing; the cause is unknown. The art is drawn as flat colour runs (`P3DS_XmasOrnPixel`) instead. `P3DS_XmasOrnLoad` is unused.
- The party follower can stand in front of an adjacent ornament and hide it.

## Summary screen facts (for the background art; from the port's wide layout table and an Azahar capture, 2026-12-25)
Source of the layout: `soulsilver3ds/platform/ss3ds_widelayouts.h` (`kWlSummaryA`) plus captures of the real screen. The screen itself is an overlay in the original ROM (not in the decomp as C), so the following are **not** read from game data: tile counts, palette slots and the exact VRAM layout are **unknown** (would need a VRAM dump while the screen is open).
- Engine A on the TOP screen. BG0 = the 3D Pokemon, BG1 = text, BG2 = page extras, BG3 = the panel art (the blue backdrop and the left page panel).
- DS screen 256x192; the wide screen shows DS columns -32..287. In the wide layout (`wide_menu_screens`) the left page panel (text, dotted lines) keeps the left; the name / portrait / item block and the Pokemon move 32 px right with it.
- Where things sit (DS pixels, estimated from a 400x240 wide capture: DS x = px/1.25 - 32, y = px/1.25): the Pokemon portrait box is at about x 190..256, y 48..148 and is a light panel with the 3D Pokemon in it; the name line with the ball icon, gender mark and level is above it at about y 30..60 (name at x ~ 200); the held item box is at the bottom right (y >= 160). The left page panel (TRAINER MEMO / skills / moves, dotted rows) spans about x 4..138, y 20..170.
- The background behind the Pokemon is BG3's panel art, drawn once, not per page. Whether the portrait box's backdrop is BG3 or BG2 is not verified.
- Port-only cosmetics must therefore be applied in the port (never in the PK4), looked up by the gift's recorded PID + trainer.

## Avatar sprites for the outfits (ids from the decomp; sizes and frame counts READ FROM THE ROM, 2026-12-25)
`PlayerAvatar_GetSpriteByStateAndGender(state, gender)` in `src/player_avatar.c` picks the sprite id (`include/constants/sprites.h`) from the avatar state; the field object then draws that id. Per-sprite data (`ObjectEventGraphicsInfo`: spriteId, mapModelId, flags) lives in the overlay-1 table `ov01_022074A8` inside the ROM, so frame counts, frame sizes and palettes are **not** in the repo and have **not** been extracted yet. Names and ids only:
| State | Ethan (male) | Lyra (female) |
|---|---|---|
| walking / running | HERO 0 | HEROINE 97 |
| cycling | CYCLEHERO 21 | CYCLEHEROINE 98 |
| surfing | SWIMHERO 178 | SWIMHEROINE 179 |
| using an HM | SPHERO 176 | SPHEROINE 177 |
| watering (Gracidea/Squirtbottle) | WATERHERO 180 | WATERHEROINE 181 |
| fishing | FISHINGHERO 188 | FISH_HEROINE 189 |
| Pokegear / Pokewalker-style call pose | POKEHERO 196 | POKEHEROINE 197 |
| saving | SAVEHERO 198 | SAVEHEROINE 199 |
| healing (banzai/PC pose) | BANZAIHERO 200 | BANZAIHEROINE 201 |
| ladder | LADDERHERO 248 | LADDERHEROINE 249 |
| Rocket disguise | RHERO 258 | RHEROINE 259 |
| Rocket heal | RBANZAIHERO 260 | (decomp names it RBANZAIINE, a typo) |
| Pokeathlon | PKTHHERO 407 | PKTHHEROINE |
| apricorn shaking | SHAKEHERO | SHAKEHEROINE |
| Rocket saving | SAVERHERO 297 | SAVERHEROINE 298 |
Also in `sprites.h`: HERO_2 238 / HEROINE_2 239 (a second walking sprite) and STATUEHERO 403 / STATUEHEROINE 404 (statue). Ids not printed above were not looked up (the grep showed names, not all numbers). The brief's rule (no palette-only recolours, no hats pasted onto the stock sprite) means every state needs new frames; the frame grid of each is the open fact to get from the ROM table.

### Avatar frame facts (read from the ROM's mmodel NARC, `a/0/8/1`; scratch decode only, nothing extracted is in git)
How it was checked: **host** python read of the mmodel members (`files/data/mmodel/mmodel/mmodel_<id>.NSBTX` from the build tree), the TEX0 block parsed, and the 32 walk frames of Ethan decoded into a contact sheet and looked at. Not checked on a handheld.

The player is **not** a 2D sprite sheet in this engine: each avatar state is a billboard model whose texture set is one **32x32, 4-bit (16 colours, colour 0 transparent), RGB555** texture per frame, one 16-colour palette per file, named `hero.1`, `hero.2` ... (numeric order = frame order; the dictionary lists them as text so `hero.10` sorts before `hero.2`). Frames can share texel blocks (the file stores fewer than 512-byte blocks than names).

| State | Ethan sprite id / mmodel | Lyra sprite id / mmodel | Frames (32x32 each) | Palettes | Animation table (`ov01_02207318` index) |
|---|---|---|---|---|---|
| walk / run | HERO 0 / 69 (13352 B) | HEROINE 97 / 70 (13352 B) | 32 | 1 x 16 colours | 7: eight ranges of 16 ticks (0-15 ... 112-127) |
| cycling | CYCLEHERO 21 / 71 (12104 B) | CYCLEHEROINE 98 / 72 (11080 B) | 24 | 1 x 16 | 6: 0-15,16-31,32-47,48-63,64-71,72-79, then four 4-tick looping ranges |
| surfing | SWIMHERO 178 / 73 | SWIMHEROINE 179 / 74 | 4 | 1 x 16 | 9: 0-2, 3-5, 6-9, 10-11 |
| HM pose | SPHERO 176 / 75 | SPHEROINE 177 / 76 | 4 | 1 x 16 | 8: 0-10 (one-shot) |
| watering | WATERHERO 180 / 77 | WATERHEROINE 181 / 78 | 7 | 1 x 16 | 10: 0-15, 16-28 |
| fishing | FISHINGHERO 188 / 79 | FISH_HEROINE 189 / 80 | 16 | 1 x 16 | 11: 0-15,16-31,32-47,48-64 |
| Pokegear pose | POKEHERO 196 / 85 | POKEHEROINE 197 / 86 | 12 | 1 x 16 | 15: 0-11,12-23,24-35,36-48 |
| saving | SAVEHERO 198 / 87 | SAVEHEROINE 199 / 88 | 2 | 1 x 16 | 16: 0-8 |
| healing pose | BANZAIHERO 200 / 89 | BANZAIHEROINE 201 / 90 | 12 | 1 x 16 | 13: 0-20, 21-41 |
| ladder | LADDERHERO 248 / 81 | LADDERHEROINE 249 / 82 | 6 | 1 x 16 | 12: 0-23, 24-47 (twice) |
| Rocket disguise | RHERO 258 / 95 | RHEROINE 259 / 96 | 32 | 1 x 16 | 7 |
| Pokeathlon | PKTHHERO 407 / 99 | PKTHHEROINE 408 / 100 | 32 | 1 x 16 | 7 |
| apricorn shake | SHAKEHERO 423 / 207 | SHAKEHEROINE 424 / 208 | 8 | 1 x 16 | 14: 0-23,24-47,48-71,72-95 |
| Rocket saving | SAVERHERO 297 / 248 | SAVERHEROINE 298 / 249 | 2 | 1 x 16 | 16 |
| second walking sprite | HERO_2 238 / 213 | HEROINE_2 239 / 214 | 32 | 1 x 16 | 7 |

The ranges in the last column are **tick ranges of the animation resource, not texture indices**, so they say how many animation groups the game plays, not which texture is in which. The mapping texture -> (direction, step) is read from the sheet only for walking:
- walk/run, frames in numeric order: 1-4 facing away, 5-8 facing the viewer, 9-12 facing one side, 13-16 the other side (the walk set); 17-32 repeat the same four groups for running. Within a group the order is idle, step, idle, step as seen in the sheet; which side is left or right and the exact step order were not confirmed against the engine's direction index.
- every other state: only count and size are known; the contact sheets for them were not looked at.

Everything is 32x32 / 16 colours / one palette, so an outfit = a new 16-colour palette plus new 32x32 index pictures for every frame name of that file (no palette-only recolours, no hats pasted onto the stock frame: the whole frame is redrawn).

Outfit states the event needs at minimum: walk/run, cycling, surfing, and the HM / fishing / Pokegear / save / heal / ladder / water poses, for Ethan and Lyra, for Elf and Snowman (Santa unlock too if kept): 15 states x 2 avatars x 3 outfits.

Where the port can swap the texture: `ReadMModelFromNarcInternal(manager, memberIdx, atHead)` in `src/field/overlay_01_021F8D80.c` reads the whole member into a heap buffer with `NARC_ReadWholeMember`. A hook right after that call can, when `memberIdx` is one of the avatar mmodel ids above and an outfit is worn, overwrite the texel bytes and the palette **in place** (same size, same TEX0 layout, so nothing else changes). Offsets inside the file, walk set: texel data starts at file offset 1032 (Ethan and Lyra walk, 12288 bytes) and the palette is the last 32 bytes (offset 13320); cycling Ethan texel data at 808, palette 12072; cycling Lyra texel data at 808, palette 11048. Per-frame texel offsets come from the TEX0 texture dictionary (offset field x 8). Not yet implemented; the outfit pictures are still to be drawn.

## Ornament count decided by the game (full sweep, EMU = headless Azahar on a save copy, 2026-12-25)
A test-only switch (`xmas_sweep`, removed again before release by patch 0356) made the game itself walk through every manifest map: it warps to a real entrance (the destination tile of a door, gate or cave warp elsewhere in the game; for Routes 17 and 27 hand-picked start tiles next to trainers), lets the runtime flood fill place the ornament, logs the result and goes on to the next map (up to 4 entrances per map). `xmas_sweep_a..d` limit a run to four ids. Ground that counts as walkable is plain ground (behaviour 0) and sand (33); never water, shallow water, ledges, slopes, warps or tiles with collision, so no ornament needs Surf. Result (**EMU**): 68 of the 72 candidate maps get a tile; 4 are RETIRED:

| retired | why (the game's own log: free tiles within 8 of each entrance by tile behaviour) |
|---|---|
| Route 41, Route 20, Route 21 | sea routes: water behaviours (21, 23) and sand strips that fail the 3-open-sides test; no walkable land without Surf |
| Route 17 | Cycling Road: only behaviour 113 (cycling road) near all four start tiles (both ends and the middle); no flat tile |

Cianwood (sand) and Route 27 were retired in the first pass and are back: Cianwood places at its seed 189,357; Route 27 places from the 805,400 start (831,391, seed moved to the hidden item at 858,394).

**Fixed ids (save safety).** An ornament's id is its slot in the ORIGINAL 72-entry list (`tools/xmas_ids_golden.txt`, the maps of the first test build) and never changes: the sidecar stores progress by id. A retired map keeps its id as an inactive entry; the total shown to the player is the number of ACTIVE ids (**68**: 33 Johto, 35 Kanto); counting, percentage, milestones and pickup only look at active ids (`Xmas_SetActive`, hook exports `SS3DS_XmasOrnSlots/Active`). `tools/xmas_manifest.py` asserts that the first 72 ids keep their maps, so it fails if anybody reorders. Checked: host test (201 checks, incl. an old 72-era sidecar and retired ids that never count) and **EMU**: a sidecar with ids 3, 20, 29 (retired) and 56 loads as "3 of 68". New maps may only be APPENDED.

Milestones for N = 68 (`Xmas_MilestoneCount`): 25% at 17, 50% at 34, 75% at 51, 100% at 68. Placements (first full sweep, 72 candidates; the second sweep above changed ids 20, 29, 50, 56 only):

| map id | entrance x,z | entrance kind | ornament tile | distance from entrance (|dx|+|dz|) | seed | entrances tried |
|---|---|---|---|---|---|---|
| 33 | - | Route 29: already collected in the test save, placement shown by the 25% run | 619,407 | - | 619,407 | - |
| 34 | 568,294 | door/gate | 560,303 | 17 | 555,319 | 1 |
| 35 | 518,269 | door/gate | 528,270 | 11 | 528,270 | 1 |
| 36 | 462,430 | door/gate | 461,432 | 3 | 460,432 | 2 |
| 37 | 467,461 | door/gate | 472,476 | 20 | 472,476 | 1 |
| 38 | 372,449 | door/gate | 378,419 | 36 | 381,417 | 1 |
| 39 | 358,316 | door/gate | 361,288 | 31 | 357,278 | 1 |
| 40 | 374,237 | door/gate | 391,248 | 28 | 391,243 | 1 |
| 41 | 401,204 | seed used | 402,204 | 1 | 401,204 | 1 |
| 42 | 351,166 | door/gate | 320,176 | 41 | 291,175 | 1 |
| 43 | 265,164 | door/gate | 259,176 | 18 | 259,176 | 1 |
| 44 | 422,175 | door/gate | 441,175 | 19 | 480,182 | 1 |
| 45 | 524,156 | door/gate | 531,142 | 21 | 530,106 | 1 |
| 46 | 633,169 | door/gate | 619,171 | 16 | 613,171 | 1 |
| 47 | 650,198 | door/gate | 649,210 | 13 | 649,289 | 1 |
| 48 | 626,380 | door/gate | 625,366 | 15 | 617,333 | 1 |
| 60 | 684,393 | door/gate | 693,393 | 9 | 703,386 | 1 |
| 67 | 564,391 | door/gate | 544,393 | 22 | 522,388 | 1 |
| 73 | 511,269 | door/gate | 481,241 | 58 | 481,241 | 1 |
| 74 | 392,462 | door/gate | 415,469 | 30 | 421,469 | 1 |
| 75 | - | - | NO TILE in the first pass (ids 20, 29, 50, 56: see the second sweep above) | - | - | 4 |
| 76 | 358,325 | door/gate | 371,335 | 23 | 371,335 | 1 |
| 77 | 269,238 | door/gate | 281,254 | 28 | 309,256 | 1 |
| 78 | 376,149 | door/gate | 406,163 | 44 | 406,163 | 1 |
| 87 | 524,165 | door/gate | 523,186 | 22 | 523,186 | 1 |
| 88 | 497,42 | door/gate | 499,46 | 6 | 547,79 | 1 |
| 89 | 697,144 | door/gate | 694,159 | 18 | 696,159 | 1 |
| 90 | 811,260 | door/gate | 813,261 | 3 | 827,263 | 1 |
| 94 | 237,266 | door/gate | 239,274 | 10 | 239,307 | 1 |
| 95 | - | - | NO TILE in the first pass (ids 20, 29, 50, 56: see the second sweep above) | - | - | 4 |
| 96 | 40,86 | door/gate | 48,65 | 29 | 1,19 | 1 |
| 113 | 430,261 | door/gate | 424,278 | 23 | 424,278 | 1 |
| 151 | 149,384 | door/gate | 129,389 | 25 | 112,395 | 1 |
| 152 | 101,345 | seed used | 102,345 | 1 | 101,345 | 1 |
| 9 | 1036,288 | door/gate | 1039,298 | 13 | 1039,309 | 1 |
| 10 | 1034,192 | door/gate | 1041,212 | 27 | 1041,212 | 1 |
| 11 | 1172,102 | door/gate | 1152,120 | 38 | 1100,116 | 1 |
| 12 | 1195,112 | door/gate | 1215,118 | 26 | 1251,123 | 1 |
| 13 | 1300,189 | door/gate | 1306,188 | 7 | 1306,188 | 1 |
| 14 | 1300,261 | door/gate | 1305,276 | 20 | 1304,276 | 1 |
| 15 | 1273,240 | door/gate | 1261,234 | 18 | 1263,228 | 1 |
| 16 | 1344,240 | door/gate | 1375,235 | 36 | 1380,235 | 1 |
| 17 | 1422,140 | seed used | 1423,140 | 1 | 1422,140 | 1 |
| 18 | 1419,163 | door/gate | 1419,168 | 5 | 1418,183 | 1 |
| 19 | 1401,305 | door/gate | 1378,304 | 24 | 1371,292 | 1 |
| 20 | 1408,305 | door/gate | 1415,304 | 8 | 1415,302 | 1 |
| 21 | 1386,377 | seed used | 1384,374 | 5 | 1386,377 | 1 |
| 22 | 1345,393 | seed used | 1346,393 | 1 | 1345,393 | 1 |
| 23 | 1248,422 | door/gate | 1274,436 | 40 | 1303,439 | 1 |
| 24 | 1151,276 | door/gate | 1150,278 | 3 | 1151,278 | 1 |
| 25 | - | - | NO TILE in the first pass (ids 20, 29, 50, 56: see the second sweep above) | - | - | 1 |
| 26 | 1155,426 | door/gate | 1154,428 | 3 | 1162,437 | 1 |
| 27 | 936,266 | door/gate | 944,268 | 10 | 944,272 | 1 |
| 28 | 1325,83 | seed used | 1326,83 | 1 | 1325,83 | 1 |
| 29 | 1407,38 | door/gate | 1376,46 | 39 | 1327,41 | 1 |
| 30 | 923,345 | door/gate | 922,320 | 26 | 923,316 | 1 |
| 31 | - | - | NO TILE in the first pass (ids 20, 29, 50, 56: see the second sweep above) | - | - | 3 |
| 32 | 887,266 | door/gate | 880,268 | 9 | 874,262 | 1 |
| 49 | 1033,363 | door/gate | 1031,373 | 12 | 1031,373 | 1 |
| 50 | 1045,239 | door/gate | 1053,247 | 16 | 1053,247 | 1 |
| 51 | 1048,78 | door/gate | 1073,95 | 42 | 1068,108 | 1 |
| 52 | 1305,116 | door/gate | 1300,111 | 10 | 1298,110 | 1 |
| 53 | 1418,234 | door/gate | 1433,249 | 30 | 1434,251 | 1 |
| 54 | 1292,294 | door/gate | 1308,319 | 41 | 1312,336 | 1 |
| 55 | 1201,237 | door/gate | 1230,255 | 47 | 1230,272 | 1 |
| 56 | 1241,422 | door/gate | 1232,413 | 18 | 1232,413 | 1 |
| 57 | 1039,502 | door/gate | 1041,506 | 6 | 1044,506 | 1 |
| 58 | 912,218 | door/gate | 910,209 | 11 | 910,209 | 1 |
| 59 | 1300,253 | door/gate | 1301,226 | 28 | 1301,226 | 1 |
| 91 | 1203,453 | door/gate | 1209,455 | 8 | 1210,456 | 1 |
| 92 | - | - | NO TILE in the first pass (ids 20, 29, 50, 56: see the second sweep above) | - | - | 2 |
| 93 | - | - | NO TILE in the first pass (ids 20, 29, 50, 56: see the second sweep above) | - | - | 1 |

Milestone runs: see below. Not run: handheld.

## Outfits, third pass (2026-12-25, replaces the art described below)
Nathan asked for better outfits and suggested a ready-made tool. The bodies, coats, trousers, hair and bike now come from **"Trainer battlers - Character Customization Resources (Gen 4)" by Poltergeist (Coffee Cup)**, https://eeveeexpo.com/resources/317/ ("You can freely edit, use and share the files", credit appreciated). `tools/xmas_art/make_outfits.py` recolours the clothes and adds our own hats, fur, belts, scarf, buttons, ears, pigtails and fishing rod. It needs the unpacked pack (not in git) and **no ROM**; no stock pixel is kept (no KEEP runs).
- States with an outfit: walk/run, bike, surf, fishing, save, heal, ladder, apricorn, for both trainers. The ROM's gear, hm and water avatar files hold the trainers of an older game, so they get no entry and stay stock.
- Known simplifications: ladder and heal poses reuse walking frames (no raised arms), the bike's tilt frames are level.
- `tools/xmas_outfit_check.py` was re-tuned for this art (the colour counts per frame; hole check unchanged). HOST: 0 of 48 fail. In-game check: see the release point.

## Older outfit art, no longer used (2026-12-25, second pass after review; HOST = PC scripts, EMU = headless Azahar on save copies, NOT RUN = not done)
- Generator `tools/xmas_art/make_outfits.py` (HOST): the ROM frames are only a template on the PC (silhouette, head line, feet line, step motion). Each output sprite now starts EMPTY and holds only our own pixels plus KEEP for the face, fringe, pigtails and hands. Below the chin the WHOLE body is drawn: outline, three shades lit from the upper left, sleeves with seams and cuffs, one belt line with a 2 px buckle (front), one hem line, 2 px boots, a coat one pixel wider than stock at the hem (two for Lyra, flared). Santa: low cap that leans, fur band with a fluffy edge, tip that flops over with a bobble swinging beside the head. Elf: tall narrow cone with a bent, flicking tip and a zigzag red brim, pointed ear pixels, green tunic with zigzag hem, red collar and cuffs, gold belt, pointed toes in the side views. Snowman: black top hat with a red band raised well above the eyes, round cream body with a shaded right edge, three buttons (one on the visible edge in side views), scarf whose tail hangs behind and swings, a knot in the back view. Not a recolour: the stock coat is not used. Contact sheets (1x and 6x, stock row above): F:\3ds\christmas\outfits_2026-12-25-v2.
- Swap in the game (hook 0352): after the avatar model is read the palette and texels are replaced when an outfit is worn (the one chosen on the tree page, saved in the sidecar only). Picker: tap an unlocked name on the OUTFITS card to wear it, tap it again for normal clothes. **The model is reloaded by the game at the next map load; I found no safe live reload, so the card says "shows next map".**
- EMU (headless Azahar, test save copies, final art of this pass): Santa walking four directions for Lyra and Ethan (a male copy of the save made with `tools/xmas_male_save.py`); Santa on the Bicycle (Y) for both, four directions; Santa surfing at the Cherrygrove shore for both; Santa fishing with the Old Rod (cast with the bite mark) for both; Elf on the bike for Lyra and Snowman on the bike for Ethan. The saves were given the Bicycle, Old Rod, all badges and Surf on the lead Pokemon with `tools/xmas_pkhex` (`field-kit`). NOT run in the game: running (it uses the walk file), Pokegear pose, water can, HM pose, save, heal, ladder, apricorn, Elf and Snowman surf and fishing (HOST sheets only), handheld.
- Palette plan (second fix after review; replaces the "keep every head pixel" version, which had spent the slots on stock colours): stock colours may stay as KEEP pixels only for the black outline, skin, hair and eyes (per avatar, `AV[...]['ess']`) plus the colours a prop state really has (Pokegear, can; at most 10 stock slots per file). Every other stock colour (jacket, trousers, cap and hat colours) is always repainted, on the head too: stock cap pixels in the face rows become hair (inside the head box) or cap (seen from behind). At least 5 slots per outfit are ours: Santa red, dark red, cream, gold, bright red (belt and boots are the black outline, boot highlight the dark hair); Elf green, dark green, red, gold, brown; Snowman white, blue shade, red, dark red, hat highlight (the hat is the black outline). Face detection now looks only at the centre columns (Lyra's hands and ears had made the face start two rows too high, which hid her eyes).
- Prop states: the bike redraws the rider's torso and keeps everything under it (frame, wheels, legs: stock pixels in the kept colours, other colours black); the fishing rod is found as strings of one-pixel-wide stock pixels and kept (colours that are not in the palette plan become black); the Pokegear and the watering can are the colours only that state has. Surf is a seated body and has no vehicle in the sprite (the Pokemon is a separate object), so it is drawn like walk.
- Checker (`tools/xmas_outfit_check.py`, written by the coordinator, not loosened): `make_outfits.py` runs it on what it generated and gives a state that fails NO entry, so it stays stock. After this pass 0 of 60 sprites fail. These short poses fail (the stock body is two to four rows, so the colour shares cannot be reached) and stay STOCK: Elf Lyra HM, Snowman Ethan HM, save and apricorn, Snowman Lyra HM and save. The generator prints the list each run.
- Not drawn, stay stock: Rocket disguise (95/96), Pokéathlon (99/100), HERO_2 (213/214), SAVER (248/249). Story clothes always win.
- Other OPEN items: Lyra's front face keeps little detail under the Santa cap; arms/sleeves in the front view are a flat band.
