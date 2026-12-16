# Handoff (current state)

Short on purpose. The old running notes (920 lines of per-run test results, 2026-10 to 2026-11-18) are kept in [docs/archive/HANDOFF-2026-11-18.md](docs/archive/HANDOFF-2026-11-18.md). Rules and file map: [AGENTS.md](AGENTS.md). What changed: [docs/CHANGELOG.md](docs/CHANGELOG.md).



## Platinum bug sweep carried over (2026-12-16)

The fixes from Platinum's 2026-12-15 sweep that also apply here, platform only plus hook 0330. No new settings, no save change. Full list: docs/PLATINUM_SYNC.md. To check in the next log: build output shows `0330_dmgclass: battle_controller_player.c hooked`; the damage check page shows physical moves like Shadow Ball as special now; `[WIRELESS] bad welcome aid` / `uds: connect abandoned` only on bad packets or a cancelled connect; `[GHTTP] reply cut short` only on a short online reply; DexNav chain survives stopping and restarting the same species.
## Battle menu on the GPU (2026-12-15)

Run 1092 (fps60_battle=1) showed battles near 30 fps. Cause: every battle menu sets a sub-screen alpha blend (BG1 over BG0-3, EVA 8 / EVB 12, backdrop not a second target) and pulses a BG1 palette colour each frame. The GPU compositor rejected active alpha on engine B, so the bottom screen went to the CPU scanline renderer every tick ([BPERF] 30 draws/s, 12-16 ms each, worker wait 10-14 ms in [PERF4]), ticks went over 33 ms and the 60 fps step-down held battles at 30.

New L+R+Y > BATTLE > Battle menu on GPU (`gpu_b_alpha`, default ON, row 77 reused) composes those frames on the GPU without using the GPU's blend unit (its 8-bit factor maths can land a channel one level off). The GPU only copies pixels into two pictures: picture 1 = the layers below the blended layer over the backdrop (alpha 255 = layer, 0 = backdrop, own target `rtX` + readback `rbX`), picture 2 = the whole screen with the blended layer's pixels tagged alpha 128. `gcOutExact` then blends each tagged pixel with picture 1 using melonDS ColorBlend4 on 6-bit channels and applies master brightness, so the output equals the CPU path bit for bit (checked on a PC for every EVA/EVB/brightness and colour pair). Blended OBJs and the wide title screen stay on the CPU. Platform only, no pspoke patch. Not built or device-tested yet. Next log should show `[GCBALPHA] blend on the GPU: BLDCNT=0f42`, `[BPERF] ... CPU Engine B scanlines 0 draws` in battle, fewer `[GCB]` fade rejects, and a higher in-between share in battle `[FPS60]` lines. Also: `fps60_battle` and `gpu_b_alpha` are now in the `[CFG]` known-key list (no more UNLISTED).

## Field event notifications (2026-12-13)

The Moon Viewing Night announcement used to stop after 23 characters. The shared notification buffer now holds 95 characters, and both fonts wrap to fit. Field notices start below the location banner. Messages longer than 23 characters stay up for three seconds. Short notices keep their 1.5-second duration. DexNav no longer trims at 23.

Isolated Azahar with a copied save showed the Moon Viewing Night message in Mahogany. A test-only substitution triggered the full shooting-star text in the same spot to check both the game font in stereo and the fallback font in mono. No event trigger changes in the patch. A host harness with sanitizers checked rendering bounds and dismissal for 16 samples per font. Hardware retest pending.

## Town shower timing (2026-12-13)

Patch 0317 updates the 0110 wildvis hook. L+R+Y > LOOK > Town showers defaults to LONG. With Ambient weather off and Alive wild set to ON + TOWNS, a shower lasts 2-3 minutes and the dry break lasts 5-11 minutes of active field play. SHORT restores the previous timing. The first wait, map resets and seasonal weather stay unchanged. The timer reads the setting at each new interval. Logs show the scheduled tick counts.

An isolated ARM build with a copied save in Azahar started a 4,680-tick shower in Mahogany and saved SHORT and LONG. A host harness ran the generated timer across all 23 profiles with both settings and both jitter endpoints, including a second storm and weather overrides. Hardware retest pending.

## Wide weather after a town shower (2026-12-13)

Mahogany left 82 hidden weather objects at y=192 with their original X and graphics. The native border wrapped them to screen y=152 even after the town shower cleared. Both weather passes now check whether a sprite intersects the DS picture before counting it as a particle or copying it. Partly visible drops still wrap across the edges. Town shower timing is unchanged.

The host checks in tools/test_native_wide.py cover hidden and partially clipped objects, dry frames and the next shower. The weather checks also passed with address and undefined behavior sanitizers. In isolated Azahar with a copied Mahogany save, both 72x16 edge bands matched the pre-shower image pixel for pixel seven seconds after the clear event. The storm showed rain on both sides. Hardware retest pending.

## Independent touch screen size (2026-12-13)

L+R+Y > LOOK > Bottom size now controls the DS touch screen independently of Native wide. FULL (bottom_1x=0, default even for existing ALL users) restores 320x240 sharp scaling, including the sharp battle hints when enabled. Choose 1:1 (bottom_1x=1) for the centered 256x192 picture. JOHTO panels, settings and the catch overlay keep their full-size controls. Press B to save.

The host test covers both choices with all top settings and every touch pixel. In isolated Azahar with a copied save, switched FULL to 1:1 and back during battle with Native wide ALL, checked the saved config, tapped Fight, Cancel and Run and returned to the 400x240 field. Also saved OFF with 1:1. Hardware retest pending.

## Native wide battle borders and field square (2026-12-13)

On Route 42 the weather pass wrapped unused OAM entries (three 0x00c0 attributes) into an 8x8 tile at screen (8,152). Ignore those entries for both drawing and particle counts. The original tile could be black or colored depending on sprite memory.

Native wide ALL keeps the battle top screen at 1:1. The outer HP panel margins take their color from the clean ends of the strips. At Bottom size 1:1, command and move panels use the background rails and finish the Run and Cancel outlines below the last DS row. The extra four pixels are decorative. Touch mapping is unchanged.

Verified with tools/test_native_wide.py and isolated Azahar using a copied save. Walked west from Mahogany to the Route 42 cave, checked the former square in 2D and stereo, entered a wild battle, tapped Fight, Cancel and Run and returned to the field. Hardware retest pending.

## Walking stutter in Mahogany Gym (2026-12-13)

The hardware log on 7722d4c shows repeated 286–315 ms frames on map 396, spaced four frames running and eight walking, before festival 7 appeared in town. Both device logs had an active walking goal. Hook 0312 calls P3DS_TaskStep on each step. The old game thread rewrote tasks.txt for each progress change.

Keep Daily tasks ON (1). The existing log writer now saves walking and cycling progress about three seconds after the first change. The task lock is released before SD I/O. Completion, payout, other goals, calendar changes, HOME, sleep and exit flush immediately. A sudden power loss can lose recent unflushed steps. SYNC (3) restores per-change writes for comparison. Look for [TASK] write lines, timings and [HITCH]. No .sav format or rendering changes.

Azahar with copied save and tasks.txt, same 36 steps in room 2, counted 36 file replacements before and four after. Progress went from 138 to 174 with byte-identical final task files. A host test with a simulated 270 ms write delay stalled 28/28 calls before and 0/28 after. Run cc -std=c11 -pthread tools/task_write_test.c -o /tmp/tasks && /tmp/tasks for concurrency, retry and reward checks. Still verify on New 3DS.

## Native wide on the top screen (2026-12-12, experimental)

L+R+Y > LOOK > Native wide has OFF (0, default), FIELD (1, existing users) and ALL (2). Keep wideview=1. ALL uses the fixed DS picture at (72,24) on top, with the existing 32px layout strips on each side where available. The remaining space uses edge colours or a black clear when the GPU has no accessible background. Only the field expands the 3D camera. JOHTO panels, settings and catch/hunt overlays keep their own full-size layout. Touch follows the displayed bottom picture. Battle hints use pixel badges at Bottom size 1:1.

Run 1088 on the original FIELD build repeatedly spent about 290–310 ms per frame, mostly before composition with zero ROM misses. Some separate transition spikes include ROM reads. Native top frames now skip the 2x intermediate. A long hitch counts as 40 ms towards the native field cadence decision and still counts as a busy frame. Raw times remain in the logs. Check [HITCH] for the longest gap between main-thread events. The gap names bracket a delay and do not identify the cause by themselves.

Run python3 tools/test_native_wide.py. The host checks cover both touch layouts, margin colours, tiled copies, masks and cadence. Isolated Azahar testing with a copied save included Mahogany Town, party and bag panels, Route 42, battle entry, Fight, Y overlay and return, simulated stereo, CPU readback and all three setting values. The emulator lacked DSP firmware. Retest on hardware, especially frame pacing, physical stereo, Mobile PC, title and movie margins, touch minigames and menu transitions.

## Original field experiment (2026-12-12, Azahar tested)

L+R+Y > LOOK > Native wide (native_wide=1, default off). The live field uses a 400x256 target with eight hidden rows at each end. The 256x192 centre goes through DS composition at (72,24). Surrounding scenery comes from the matching 3D eye and frame. Patch 0316 expands both game box tests, so run bootstrap and the game step before linking. Allocation failure falls back to standard wide. The party and bag panels hold the previous left eye with the DS snapshot. Window masks, black wipes, fades, haze and grouped weather sprites extend outside the centre. OBJ windows and arbitrary DS overlays are not expanded.

Checked the full game build and build guard. Azahar 2127.1 with a copied save reached Mahogany Town in mono, simulated stereo (stereo_fake=75) and CPU readback (gpu_direct3d=0). The final panel fix was retested in mono with party, bag, return, settings off/on and Route 42. The console DSP firmware was absent. Run python3 tools/test_native_wide.py for host coverage. Look for [NATIVE] and [3DRES] in log.txt. RGB565 is a valid fallback when RGBA8 does not fit.

Still check on a New 3DS with the physical slider. Test battle entry/exit, interiors, edge scenery, cave lighting, rain, special wipes and performance. Keep the setting optional until tested.

## DexNav search (2026-12-08, hook 0313 + 0110 block v31, unbuilt)
Finder card DEXNAV button (`ss3ds_pgmap.h` hit 10) toggles `gPg.dnOpen`; the slide-over panel is `pgDexNavPanel` (slide tick next to blGrabFrame in render3ds.cpp, taps via `pgDexNavHit`, data from `P3DS_DexNavInfo`), its START/STOP calls `P3DS_DexNavTap` in `platform/ss3ds_dexnav.h` (chain, best chains, `dexnav.txt` sidecar). Field side in the 0110 block: the spawn loop puts the searched species in the next visible spawn (`SS3DS_DexNavPick` in encounter_check.c checks the live land/surf table and picks the level), run/bike within 3 tiles = flee + chain lost, battle end 1/4 = chain +1, 5/6 = gone + chain lost (`P3DS_DexNavBattleEnd`), any other removal only frees the slot (`P3DS_DexNavGone` in `SS3DS_WildKill`). Details (IVs, egg move, held item slot) are decided at spawn in `P3DS_DexNavSpawned` and revealed within 4 tiles (`P3DS_DexNavNear`); hook 0313 calls `SS3DS_DexNavBoost` after the forced battle's wild Pokemon is made and applies exactly those. Per-species search level in dexnav.txt. Toasts must stay at most 23 characters (toastText[24]). Toggle Settings > BATTLE > DexNav search (`dexnav`, default ON, row 82 reused). Logs `[DEXNAV]`. Layout check: tools/dexnav_preview.cpp. If it breaks: set the row OFF; the 0313 hook is optional and logs "skipped".

## Collapsible bottom panels (2026-11-25, platform only, unbuilt)
- Thin handle strip between the map panel and the button column (native pills from `bnGrabPills`, ss3ds_blnative.h). Middle pill: the column slides off to the right (0.18 s) and the panel widens by 56 DS px (`kBlPanX1` is now a macro on `gBlSideHid`). Top pill: the tab row rolls up and the panel moves up (`blTopCut`). Layout snaps once (one overlay repaint); only the native rects move during the slide, so no per-frame cost.
- State in config.txt `bl_side_hide` / `bl_top_hide`, written on the next battle/door, never on the tap frame. Forced open while the panel hosts a fixed-size game screen (PARTY/BAG panes, native Phone/Radio, panel party). X tile cursor is off while the column is away (X opens the game's menu).
- Settings > (Bottom menu tab) > Panel handles, default ON (`panel_handles`). OFF = classic layout. Logs `[PANEL] handle: ...`.
- Host check: `tools/panel_handles_preview.cpp` (states + hit targets). If the bottom screen looks wrong, turn Panel handles OFF.
- 2026-11-26: nothing forces the old layout any more (Bag/Party/Phone/Radio panes and the game pictures adapt to the collapsed panel; picture width capped at 204 DS px = 256 px final buffer). blGrabFrame(false,...). Unbuilt, untested.

## Slot 2 visual prototype (2026-11-22, hook 0294, unmerged)

- Branch `cursor/slot2-visual-proto` off main `4d4d2cb`. Visual only: no CTRDG, no migrate logic, no `.sav` writes, no CIA, no PR, no merge.
- Settings > SYSTEM "GBA SLOT" (`slot2`, default OFF). With it off the continue menu is unchanged (no button, no top view).
- With it on: a 28x28 "GBA" pad sits in the official right-hand arrow column of the bottom-screen continue menu (between the up and down arrows, same 28x28 size, DS 222,40). `P3DS_GameBoxDraw` is too thick for that pad, so the button is a compact beveled square with the game font. Tapping it opens a bottom-screen list of Empty plus every `*.gba` in `sdmc:/3ds/soulsilver3ds/slot2/`. Names come from the 0xC0-byte header game code (BPEE = EMERALD, etc.). A selects; B closes. The official MIGRATE FROM ... row is not wired in this prototype.
- The top screen shows a GBA SLOT card drawn with the game's own message-box frame and font (`P3DS_GameBoxDraw` / `P3DS_GameFontDraw`): EMPTY / NO GAME PAK, or the inserted pak's name, code, and INSERTED. Inserted state is RAM-only (no sidecar yet).
- The list fills the official continue backdrop and a cream message-box interior (GameBox tiles skip palette 0, so without a fill the official menu showed through). Sharp game text on the bottom is hidden while the list is open. The tap that opens the list, and the tap that inserts a pak, are ignored until release so they cannot confirm Continue or auto-pick Empty.
- Wide View, GTS, Mystery Gift, the scroll arrows and Pokéwalker are not touched. No auto-reset.
- Platform: `soulsilver3ds/platform/ss3ds_slot2.c` / `ss3ds_slot2.h`. Hook: `pspoke-patches/0294-ss3ds-hook-0294-visual-slot2-continue-menu.patch` (applied to `main_menu.c`, then `main_menu_native.o` must be rebuilt — that is the object the 3dsx actually links). Log: `[SLOT2]`.
- Azahar screenshots (throwaway trainer name redacted to RED) are under `/workspace/build-slot2-proto/`, not in the repo:
  - `01_toggle_off_{top,bottom,full}.png` — official continue menu, no GBA button, blank top.
  - `02_button_visible_{top,bottom,full}.png` — GBA pad in the arrow column; top shows EMPTY.
  - `03_list_open_{top,bottom,full}.png` — Empty + EMERALD (from a 0xC0-byte fake BPEE header on the emu SD only).
  - `04_cart_inserted_{top,bottom,full}.png` — top card reads GBA SLOT / EMERALD / BPEE / INSERTED; official continue list and arrows unchanged.
- Extra throwaway-only check (2026-11-23): a *copy* of the emu throwaway save was given the National Dex flag (`Pokedex.nationalDex` at the 0xBEEFCAFE block +0x337, chunk CRC fixed). The original throwaway.sav and `/workspace/private-rom/gba` were not written. With National Dex on, the official MIGRATE FROM ... row still does not appear — DetectInsertedGBACart still sees no cartridge because virtual CTRDG is not in this prototype. The GBA SLOT button, list, and top card are unchanged and correctly placed. Shots: `/workspace/build-slot2-proto/05_natdex_button_{top,bottom,full}.png` and `05_natdex_inserted_*.png` (name redacted to RED). The emu SD save hash matched the natdex copy after the run (no SS save write).
- Still a little off: "WHICH GAME PAK?" uses the smaller font and looks thinner than the title; the GBA pad is typographic rather than a cart icon (the 28x28 hole is too small for a GameBox). Neither is ugly enough to block a look.
- Part 2 (real migrate) would need: virtual CTRDG (header + 128KB flash from a working COPY of the GBA `.sav`, never the original), official IdentifyPmAgbCartridge / MIGRATE FROM ... row, write-back only to the copy, last-pick sidecar, official 24h / National Dex / language gates, and hook 0197 must not grey Migrate when virtual Slot 2 is active. Real CTRDG flash/ROM-space access must not hit invalid 3DS addresses.

## Slot 2 virtual CTRDG / official migrate (2026-11-23, hooks 0294+0295, unmerged)

- Same branch `cursor/slot2-visual-proto`. Settings toggle still default OFF. SS save format unchanged (the official MigratedPokemon block is written only by the game's own migrate save). The user's source GBA `.sav` and `/workspace/private-rom/gba` are never written.
- Polish: "WHICH GAME PAK?" now uses the same game font as "GBA SLOT"; the 28x28 pad is a lighter official-style bevel (a GameBox still cannot fit in that hole).
- Virtual CTRDG (`soulsilver3ds/platform/ss3ds_ctrdg.c`): wraps the official CTRDG APIs the migrator already calls (IsExisting, IsAgbCartridge, GetAgbGameCode/Maker, IsPulledOut, Read32, CpuCopy8/16/32, IdentifyAgbBackup, ReadAgbFlash, WriteAndVerifyAgbFlash[Async], Enable, TerminateForPulledOut). Do **not** wrap `CTRDG_Init` here: `nitromain-perf/ctrdg_absent.c`'s `__wrap_CTRDG_Init` must keep publishing moduleID=0xffff / HW_IS_CTRDG_EXIST=0 so leftover official CTRDG paths never start an ARM7/PXI wait. Identify reports Flash-1M (128KB, 32×4KB). Async writes invoke the callback or migrate would hang. ROM reads come from the `.gba` (needed for the Nintendo logo, FRLG revision table at 0x08000100, and the official signature check at 0x08100000 / 0x08020000).
- Work copy: on insert, if `sdmc:/3ds/soulsilver3ds/slot2-work/<basename>.sav` is missing, the matching `slot2/<basename>.sav` is copied there and padded to 128KB with 0xFF (the user's Emerald and FireRed dumps are 64KB). Flash writes persist only the work copy. Last pick is `sdmc:/3ds/soulsilver3ds/slot2-last.txt` (not in the SS save). Empty / toggle off ejects the virtual cart and keeps the previous absent-CTRDG behaviour. `P3DS_Slot2PrepareCart` returns immediately once it has prepared, so it does not re-scan or log every Main frame.
- Hook 0295 (append-only; hook 0197 is not edited): `MainMenu_IsUnsupportedOn3DS` does not grey `APPOPTION_MIGRATE_AGB` when a virtual cart is present; `P3DS_Slot2PrepareCart` runs at the start of `MainMenuApp_Main` so last-pick is ready before `DetectInsertedGBACart`; a mid-menu insert unlinks the AGB spec, re-Detects, and sets `data->unk48` so the official rows rebuild. After hook source changes, `main_menu_native.o` must be rebuilt (that is what the 3dsx links). The nitromain-perf `menu_native.c` stubs that `abort()` if a cart is present are `--wrap`ped: `PmAgbCartridgeGetOffsets` / `ov74_02235230` go to the real `native_*` path only while a virtual pak is inserted; `ov74_02236034` (cart IRQ) is a no-op.
- Continue-menu freeze (fixed): Azahar was dying with an Undefined Instruction right after overlay 74, so `PrepareCart` / `continue menu up` never stayed up. Cause: `slot2Dirs()` called itself (infinite recursion) the first time PrepareCart scanned or made a work directory, overflowing the stack. Fix: create `sdmc:/3ds`, `.../soulsilver3ds`, `slot2/`, and `slot2-work/` with `mkdir` instead. The CTRDG migrate wraps from e531b84 stay in the Makefile. 3dsx rebuilt and Azahar-checked: title → overlay 74 → `PrepareCart` → `continue menu up` (GBA SLOT button on). That hang is gone.
- Official migrate is **not** done yet. A first Azahar pass with last-pick Emerald and a throwaway National Dex SS save showed the top card as GBA SLOT / EMERALD / BPEE / INSERTED, created the work copy (source `.sav` left untouched), then `GetOffsets native -> 4` (not 0). The official MIGRATE FROM EMERALD row did **not** appear (scrolled the list to the end). Mystery Gift and Pokéwalker rows were still visible; those code paths were not changed. The 6-mon erase, Pal Park count/OT check, catch-one, 24h refusal, FireRed migrate, and toggle-off re-check were not completed (no further emu runs this round). Next debug target: why `PmAgbCartridgeGetOffsets` returns 4 when a virtual pak is present.
- The user's real GBA files (read-only; SHA1s unchanged this round): Emerald (`BPEE`, revision 0) is a valid 64KB save with 3 party Pokémon and **0 boxed**; FireRed (`BPRE`, revision 0, i.e. 1.0) `.sav` is 64KB of 0xFF (no save). Official Pal Park needs 6 boxed Pokémon. Throwaway-only test saves (never commit, never write originals) live under `/workspace` only:
  - `/workspace/tools/pkhex-cli` — small PKHeX.Core 26.10.18 CLI (`DOTNET_ROOT=/workspace/tools/dotnet`, wrapper `pkhex-cli.sh`). Jules's HGSS inspector is `/workspace/tools/estyseesghosts/SAV4HGSS-cli`.
  - `/workspace/build-slot2-proto/gba-test/emerald.sav` — 128KB Emerald throwaway with 6 boxed mons, PKHeX checksums valid. Built from a copy of the user's Emerald, not the original.
  - `/workspace/build-slot2-proto/throwaway-natdex-on.sav` — throwaway SS, National Dex on (PKHeX `NationalDex=True`), Pal Park empty, checksums valid.
  - `/workspace/build-slot2-proto/gba-test/firered.sav` — attempt to fill FireRed; PKHeX identified it as RS, so it is **not** a usable FRLG test save yet. A real blank FRLG structure still needs to be built.
  - `/workspace/build-slot2-proto/gba-src/` — chmod a-w copies of the originals (do not write). `/workspace/private-rom/gba` is the real originals (do not write).
- Screenshots (trainer name redacted to RED) for the continue-menu fix: `/workspace/build-slot2-proto/v2/01_continue_empty_{top,bottom,full}.png` (empty pak, GBA SLOT on, Pokéwalker visible). Visual-proto shots remain under `/workspace/build-slot2-proto/`. Do not commit shots, saves, or tool output.
- Draft PR https://github.com/unowncollectables/Pokemon-HeartGold-SoulSilver-New3ds/pull/583 (no merge).
- Hardware (user Builder CIA, no merge): copy each GBA game's `.gba` and `.sav` into `sdmc:/3ds/soulsilver3ds/slot2/` (keep a separate backup of the originals; the port only writes `slot2-work/`). Turn GBA SLOT ON. On the continue menu pick the pak (last pick is remembered). The continue menu itself should no longer freeze after the title. With National Dex on and an English cart, the official MIGRATE FROM row is the next thing to confirm on hardware — it did not show in Azahar because GetOffsets returned 4. After a successful migrate, only the work copy should have the 6 boxed mons erased (section checksums valid); `slot2/*.sav` should be unchanged. Retry should show the official 24-hour refusal. Confirm Mystery Gift and Pokéwalker still appear and open. If Detect still fails, send `log.txt` (`[SLOT2] GetOffsets` / `native ->` lines after `native load id=74`).

## Slot 2 round 3 (2026-11-24, hook 0296, PR #583)

- Main (#594) merged into the branch; Makefile conflict resolved (keeps `heapwait3ds.o` and the two Slot 2 objects).
- `GetOffsets -> 4` means IdentifyPmAgbCartridge rejected the ROM header (Nintendo logo or header checksum). The Azahar SD most likely still had the 0xC0-byte fake BPEE header from the visual round. To stop guessing, `__wrap_PmAgbCartridgeGetOffsets` is now a C port of the original (asm 0x02233938 / 0x022339D4) using the game's own tables (`sPmAgbRomCodeMappings`, `sAgbCartNintendoLogo`, `sPmAgbRomHeader`, `ov74_0223D33C`). It no longer goes through the translated copy, and each failure is logged: `[SLOT2] identify: ... -> 2/3/4` or `[SLOT2] identify BPEE ok -> 0 (kind/version/language)`.
- The list checks each `.gba` when it scans: `BAD DUMP` (logo/checksum wrong), `NO .SAV` (no matching save), `NO MIGRATE` (not R/S/E/FR/LG; can still be inserted). BAD DUMP and NO .SAV cannot be inserted; the list stays open with the note in red.
- Hook 0296 (display only) reports DetectInsertedGBACart's result. The top card's last line says `MIGRATE READY`, or why the official row is missing: `BAD DUMP`, `NEED NATIONAL DEX`, `OTHER LANGUAGE`, `NO FLASH SAVE`. Log: `[SLOT2] detect offsets=.. natdex=.. lang_ok=..`.
- Flash writes now go to the work copy one sector at a time (`r+b` + seek) instead of rewriting all 128KB per sector. Eject logs how many sectors were written.
- Gen 3 saves are 128KB. A 64KB `.sav` is half a dump: the work copy is padded to 128KB, and after a migrate the game may have written the second half, so put the whole 128KB work copy back on a cart, never a 64KB cut.
- FOUND 2026-11-24 (headless Azahar in WSL): the first test 3dsx had NO GBA pad. Hooks 0294-0296 rebuilt only the overlay 74 object; the 3dsx links `nitromain-perf/main_menu_native.o` (build_main_menu.py, as 0269/0270 do), so the Slot 2 calls were in the source but not in the build. New hook 0297 runs `build_main_menu.py` after them. (Earlier Azahar "pad visible" shots were from a hand-rebuilt object.)
- 2026-11-24 headless Azahar (WSL, run 1019+): full official migrate WORKS with a PKHeX-made Emerald (128KB, 75 boxed): list -> insert -> MIGRATE READY -> MIGRATE FROM EMERALD -> pick six -> "Six Pokemon safely migrated". Source .sav unchanged; work copy lost exactly 6 (valid checksums); SS save valid; retry gives the official "Please participate in a Catching Show at Pal Park". Bugs found and fixed: 0297 (native menu object), PmAgbCartridge_GetVersionInternal/GetLanguage Missing() traps (wrapped), cart IRQ arm no-op, menu freeze after the list (sIgnoreHeld), and cpuCopy treating a heap destination at 0x08xxxxxx as a cart write (blank trainer name, "not six Pokemon"). Cart IRQ/IsPulledOut: with the pak ejected, the stale MIGRATE row now gives the official "cartridge removed" error. Cosmetic, open: the game text says "HeartGold Game Card" on SoulSilver; FireRed shows MIGRATE READY even with a blank save.
- Still not done on hardware: the migrate itself (6 boxed mons erased in the work copy only, 24h refusal), FireRed, toggle-off re-check.

## State (2026-11-19)

- Core game, battles, saves, 3D, Wide view, touch-screen Pokégear panel, GTS, Mystery Gift, Union Room trades and the Pokéwalker work on a New 3DS.
- 60 fps push finished (#517-#540). Mono is about 60 fps. Stereo is near the ceiling because the GPU is busy the whole frame. Always on: GPU right eye, hidden-rows skip, 3D state cache, screen hand-off. Features that tested worse were removed.
- Settings menu (L+R+Y) is trimmed for release: Debug and Render tabs are gone and the tuned 60 fps setup is the default (PR #541). New setups use the tuned defaults; existing config values still override them.
- GTS network debug logging is off by default (build with `-DSS3DS_NET_LOG` to bring it back).
- HeartGold is the same port built as a second game (see AGENTS.md section 12).
- Sharp bottom text (2026-11-18; built and checked in LOTUS/CITnLO on 2026-11-19, broader hardware checks open): Bottom menu panel and settings text drawn at 320x240 instead of stretched. Settings > Display "Sharp text" (default ON).
- Sharp game text (2026-11-19, patch 0289, unbuilt on hardware; cloud build + Azahar checked: dialogue, Yes/No, title menu, battle messages and buttons, party, summary with wide layout, bag): all game text windows on both screens drawn at the 3DS resolution (`ss3ds_gametext.c`, `gpuscale.c` gtDraw). Settings > Display "Sharp game text" (default ON, applies at once). If text goes missing or looks doubled: turn it OFF (the old text comes back at once) and send the log ([GTEXT] lines). Text in sprites (battle move names/PP, HP box names) is sharp too. Still DS-size: the HP box Lv/HP digits (box artwork, not the font). 2026-11-22: the native layer is presented with the same screen flags `P3DS_GtSync` already applied this frame, so a bottom-screen tab or menu change cannot flash missing or doubled text; the BG map check (box app: leave glyphs in the picture when the map does not show the window) stays on until the map clearly drops, so it does not flap around 50% during a tab change.

## Soft-reset stalls (2026-11-23)

- Run 1002 on New 3DS recorded three 4–6 second stalls on boot 2 with working ROM prefetch and audio. The resource-limit thread tally rose from 7/32 to 10/32 across the first SELECT reset. The logs establish the early stalls and thread-count rise. The cause of the later sound loss on this build remains unverified.
- Prefetch and background save workers are joined on exit. Shutdown checks for a zero join result, since a 3DS timeout is a positive result, and keeps shared resources alive if dependent workers are still running. Sharp game text stops scanning as soon as the existing tile-map threshold is decided. Logs now record individual frame-stage timings for stalls of one second or longer and retain the log across resets as `log_crash.txt`. Hardware confirmation is pending.
- 2026-11-24: #586 (round 2: big-lock drop at exit, shared join budget, alive list via svcGetThreadList/svcOpenThread, reset-health.txt) was REVERTED. From run 1004 on, the run closed by a soft reset never finished closing (its 39 MiB code+data image stayed taken for 30 s+), so the next boot got half its memory and crashed. Runs up to 1003 (a899132) reset with full memory. Kept on top of 1003: heapwait3ds.c (waits for the old run's memory before carving the heaps; logs "[3DS] memory at start") and a clear "Not enough memory after the reset" screen instead of the crash. Do not bring #586 back as a whole; if the thread-slot climb needs work again, add one piece at a time and check "memory at start" after a reset each time.

## Mobile PC (2026-11-22, hook 0293)

- Settings > SYSTEM "Mobile PC" (config `mobile_pc`, default OFF) adds a BOXES button on the party screen footer, left of CANCEL (SwSh/BDSP "To Boxes" style), drawn like the official CANCEL button (rounded, same height and outlined white font) with a purple fill and a small box icon so it matches the party UI rather than the JOHTO silver chips. The JOHTO tab bar stays the original 5/6 labeled chips; there is no 7th tab. After the Hall of Fame (`FLAG_GAME_CLEAR`, read-only) the chip opens the game's own box app (`PCBox_LaunchApp` mode 2, Move Pokémon, overlay 14). If the official party menu is open, it is closed first (safe-idle gating still applies). Blocked in battle, menus, scripts, Safari, Bug Contest, Pal Park, and Wi-Fi Plaza / Union / Mystery Gift / GTS rooms. Standing at a Center GTS desk is still overworld and is allowed. No auto-save (box edits stay in RAM until a normal save) and no auto-reset/relaunch. A short 10-frame zoom from the chip plays, then the official fade into the box app; closing boxes restores the field.
- First idle overworld after Continue on a cleared save plays SEQ_ME_ITEM and a field DialogBox ("The Pokémon Storage System can now be used from the Touch Screen."). The BOXES chip pop-in / NEW tag / glow plays the first time the party screen is opened after that. "Already shown" is `sdmc:/3ds/soulsilver3ds/mobile_pc.txt` (`shown_tid=<trainer id>`), never the `.sav`.
- Settings > DEBUG (SELECT to show): "Skip HoF gate" (`mobile_pc_dev`, default OFF) skips the Hall of Fame check at runtime only and never sets flags. "Preview unlock" plays the ceremony without writing the sidecar (repeatable; a real clear still fires later).
- With both toggles off, gameplay is unchanged (no chip, original tab bar). Wide View, GTS and Mystery Gift are untouched. Field message + box launch follow pret/pokeheartgold (GPL-3.0) `Task_PrintRegisteredKeyItemUseMessage` and `ScrCmd_158` / `PCBox_LaunchApp`. Platform: `ss3ds_mobilepc.h`, `psp_ctru.c`. Log: `[MPC]`. Sharp game text (`ss3ds_gametext.c`) leaves glyphs in the DS picture when the BG tile map does not show that window (otherwise the box app — Mobile PC and the Center PC — lost its box name and button labels).

## Finder text layout (2026-11-19)

- Finder header count and time buttons now have enough vertical room for the full native font. LIST rows and the paging footer have taller spacing; separators no longer cut through glyphs. Map controls and native map markers are hidden in LIST view, with their old touch rectangles cleared.
- Checked in LOTUS/CITnLO with a corrected current-main game build: populated encounter chances, readable count/filter labels and list rows, page navigation and time filtering. `make check` and the platform link pass. A New 3DS check remains open.

## Hunt stats screen, ZR (2026-11-19, platform only, unbuilt)

- ZR in the field opens the HUNT STATS screen as an overlay like the battle Y screen (ss3ds_huntui.h, hsOpen/hsFrame/hsInput in render3ds.cpp, cy.field = true). The old modal loop that froze the game is gone.
- Pages HUNT (one species: since last shiny, odds, chance bar with 50%/90% marks, encounters to go, pace per hour; Up/Down or vertical swipe = other species), TOTALS, TOP, RECENT, SHINY. Off switch: Settings "HUNT STATS (ZR)".
- Pick and reset (same day): HUNT page buttons X: SET HUNT / UNPIN (pins that species as the hunt in hunt.txt `pinned=`; soft resets and time go to it whatever else is met), Y: ALL (Up/Down walks every species, to pin one not met yet), RESET (tap twice within 3 s, clears that species' counters). Host test tools/hunt_test.c covers the pin.
- The game gets no buttons or touches while it is up (P3DS_CatchMask; panel touch, corner touch and menu button skip it too). It closes itself when the field ends or a menu takes the bottom screen.
- Logs: `[HSTAT] stats screen opened`, `drew <page> page in N us`, `page`, `species`, `closed (...) after N ms, N field frames ran underneath`. Stuck keys after close or a stale bottom picture: look at cyTick / cyClose.
- Preview: tools/catch_ui_preview.cpp writes `<prefix>_hstat_*.ppm`.

## Upstream pspoke backports, part 1 (2026-11-19, patch 0290 + platform wrap, unbuilt)

Fixes from upstream pspoke 7477648..95a99b0 that the 3DS stack was missing. Battle Frontier: Factory first battle jumped to 0 (e03aace), Battle Hall crashed every battle (7da56e7), between-battle rooms drew black because bank G ext palettes landed in bank H (41005bc; fixed here as a `GX_*LoadBGExtPltt` link wrap in `psp_ctru.c`, logs `[GX] BG ext palette bank G` up to 4 times). Battles: freeze when the last Pokemon faints with the foe (Self-Destruct/Explosion, e1e825a), frozen move animations from the SPL create-emitter arity (7d56c81; delete half was 0262). Already covered before: Transform MOSAIC byte write (0162/0163), Frontier seeds (0273, a superset of upstream's). Still to review: translator ABI (aa8be86, 331cc8a, 66da681 64-bit returns), wider ioreg lanes (b1b2a66), 174e199 field/menu paths, then pret.

## Upstream pspoke backports, part 2 (2026-11-19, patch 0291 + Heap_Destroy wrap, unbuilt)

- Translator calls with 64-bit or float values now use the real ARM layout (upstream 66da681, aa8be86, 331cc8a): Pal Pad friend code entry (String_atoi), digit boxes (ManagedSprite_SetAffineScale), sub_0203088C (14 call sites), GF_RTC_DateTimeToSec, OS_SetTick, String16_FormatUnsignedLongLong, ov01_02203F2C. The translator log (ss-maploader) prints one `maploader ABI` line listing them. Externals in arg-overrides.json keep their old binding; where upstream would stop the build, the old binding is kept and named instead.
- Pal Pad > Register Friend Code crash on OK: `__wrap_Heap_Destroy` in psp_ctru.c clears the friend-code VBlank callback when heap 0x6C goes away (logs `[HEAP] heap 0x6C`).
- PC Ball Capsule exited the game: overlay 57 is supported now (logs `[SS-OVERLAY] ov57 sinit`).
- Checked, nothing missing: every seed upstream added (ice, mail, Dowsing MCHN, Move Reminder, Frontier...) is already reached by the 3DS translator closure; overlay_67.s was already seeded by 0263.
- Left out on purpose: upstream hides Pokewalker, Mystery Gift, WFC and Wii options on the title menu (PSP has no wireless; the 3DS has them working). Wider register lanes (b1b2a66): Transform is already fixed by 0162/0163 and the rest would turn loud aborts on side-effect registers into silent writes. Vertex-chunk flush (95a99b0): the 3DS buffer is already 4x larger and the fix needs a header change in a compile-once object; revisit only if `[NATIVE-RENDER] vertex overflow` is ever seen.

## pret/pokeheartgold review (2026-11-19, no code change)

- Sources: slop 808283ee supplies all compiled C and the asm the translator reads; pret 0985e87 is only the asset member-order audit. pret head 4e95633 (580 commits on) is not used by the build.
- The risky code is slop's 73 hand-written `#ifdef NONMATCHING` functions (crossprobe.py compiles with -DNONMATCHING); two of them were the Factory and Hall crashes fixed in 0290.
- pret head has verified C for only 4 of the 73 (BattleHpBar_LoadResources, ov12_02264F44, ov12_02265054, Pokegear phone ov02_02251FDC): all behave the same as slop's. pret's new overlay 35 and 57 decompilations add nothing (slop's ov35 C is equivalent; ov57 is translated from asm, which is exact).
- No pret migration or pin bump is needed. If a Frontier screen still misbehaves, the next suspects are the remaining overlay 80 NONMATCHING functions (ov80_0222A*, FrtCmd_179, ov80_02236BE4/C2C/C9C/E90, ov80_022371B0, ov80_02237334/7448); compare each with its asm.

## Project wiki (2026-11-19)

- `scripts/build_wiki.py` exports every tracked Markdown document, the full settings reference and license into an existing wiki clone or an external output folder, plus curated player guides, sidebar, footer and library index. It rewrites relative links and images to wiki pages or pinned source URLs, labels historical archives, and validates local page links. No ROM, save or game build is involved.
- Player summaries follow current README/FAQ/release notes, including the single `.bak1`, current menu tabs, Ambient Weather OFF, and separate HeartGold testing limits. Review those summaries when refreshing from a newer main. Publication is a separate wiki Git push; see `docs/WIKI.md`.

## Known open items

- Poké Ball opening in battle can show a double image with the 3D slider up (issue #484 covers battle 3D depth).
- Wide view, screens without a wide layout (2026-12-01 audit, cloud emulator only): the mirrored, blurred edge (wideFill) is gone. Each side continues the picture's own edge colour when that edge is plain, else stays black (log `[WIDE] plain sides: <screen> <side> ...`). Clean now: mailbox, Union Room, record mixing, GTS connect, Vs. Recorder, Pal Pad, Wi-Fi screens, Alph puzzle, move relearner. Black sides (pattern and panels share one layer, no clean way to widen): Pokéathlon event record and totals, starter choice, intro movie. Not opened in the cloud (generic rule applies): Hall of Fame, evolution, egg hatch, Battle Frontier, trades, Bug Contest swap, credits. Unown report right edge fixed (was grey).
- Battle Frontier, Safari editors and Plaza screens were seeded but not opened on a console. The Wi-Fi Plaza shows a closed message. Wi-Fi Club minigames still stop.
- Union Room battles need two consoles to test.
- Normal play: leave "3D profile" and "GPU pass timing" OFF, log detail SHORT.

## Soft-reset teardown (run 934)

Select / L+R+START+SELECT soft reset in the field crashed (`pc` past `.text`, crumbs: engine-B `w-job` still running after main stopped). Root cause: platform workers (engine B / c1, g3thr, par) were never joined before heap/GPU teardown; SoftReset could also be re-entered via `sceKernelLoadExec` after `OS_ResetSystem`. Fix: SoftReset once-guard; `hardExit` joins render → g3thr → par before `ShutdownThreads` / `gfxExit`. Save sync/backup order unchanged. Device retest pending.

## Starter soft-reset (run 996, Elm's lab)

Hardware on `ec3fbe9` (#576): after ~10–15 Select soft resets on the starter screen, audio died until a console reboot; the hunt counter ignored starters; Select reset did nothing on ChooseStarter. Fixes (unbuilt on hardware): `P3DS_AudioShutdown` frees linear wave buffers, waits for the audio thread, `ndspExit` once (not also from `ShutdownThreads`), and reclaim+retry on first `ndspInit` failure; hook 0292 publishes each rolled starter via `P3DS_HuntGift` / CatchInfo (focus refresh in ChooseStarter_Main); `select_reset` also arms while `P3DS_WideScreenName` is `"starter"`. Log: `[AUDIO] shutdown`, `[HUNT] gift`, `[BOOT] select_reset: ... starter screen`.

Azahar on #577 head `6087c50`: 18 Select resets counted Chikorita/Cyndaquil once each but Totodile twice (158 enc 36). Cause: `huntTick` treated gift CatchInfo as a wild battle when leaving the field, re-counting the last `HuntGift` (Totodile). Fix: `huntTick` requires `P3DS_InBattle` (gifts stay on `P3DS_HuntGift` only).

## If X breaks, do Y (stability notes, 2026-11-18)

Start with the device `log.txt` on the SD card (`sdmc:/3ds/soulsilver3ds/`); the owner pastes it. The run number at the top shows which build it came from. Never ask the owner to edit `config.txt`.

- **Red "not in the 3DS port yet" screen (name in brackets), or `[SS-MISSING] name` in log.txt.** A game screen that is only reached through a pointer table was never translated. Fix it like 0141/0142/0271-0273: add the overlay's `.s` files to `seed-files.json` and drop its `Missing()` stubs (recipe: `docs/archive/MISSING_AUDIT.md` and the missing-screens notes), or, if the screen is not worth porting, close its entrance with a hook like `0274_wifi_closed` (toast + `[WIFI]` log line, command returns its "not started" result). Known closed (toast + `[WIFI]` log, no abort): the Goldenrod Global Terminal data counters, ScrCmd_662 (0274, still says "Wi-Fi Plaza"; the owner is working on making these work, so lift it when they do; the GTS desk is a different path and keeps working), and the Wi-Fi Plaza entrance, ScrCmd_663 (0285; overlays 45, 49, 91-93 are not ported). Both hooks are included in the current capture build; their entrances still need device coverage. The save is not touched by the trap: the game only writes on its own save command.
- **Red "GAME CRASHED" screen.** Read the `[CRASH]` and `[CRUMB]` lines. `far=04xxxxxx` inside a libntr C function is a raw DS register passed as a pointer: wrap the callee (see `GXx_SetMasterBrightness_` in `ss3ds_glue.c`). `pc` far outside `.text` right after a reset or exit is a worker thread outliving teardown (run 934; `hardExit` joins render, g3thr, par first). Decode `pc` with `arm-none-eabi-addr2line -e soulsilver3ds.elf` from the same build (build number must match).
- **"game stalled: no frame for 10 s" (red box from the watchdog).** The `[WATCHDOG]` lines name the lock holder and the last crumbs. Long waits that are on purpose (settings menu, followers.bin build, GTS login) already pause it; a new long blocking job must set a `P3DS_*` busy flag like `P3DS_NetBusy`.
- **Game crashes only on a visible-wild battle or encounter.** Turn "Alive wild Pokemon" off in L+R+Y (Play tab) to confirm, then read the last `[WILD]` lines. Run 939 was a forced surf battle from the shore (fixed in 0284). The wild code lives in `scripts/ss3ds_hooks.d/0110_wildvis.py` (block `SS3DS-WILD-BEGIN`).
- **Save problems.** Look for `[SAVE] backup ... ok` after each in-game save and at exit. `FAILED` means the SD card is full, locked or flaky; since 2026-11-18 a failed backup write leaves the existing `soulsilver.sav.bak1` untouched (only one backup is kept now; older bak2-8 are deleted after the next good backup) and shows one toast "SAVE BACKUP FAILED". Restore by copying a `.bak` over `soulsilver.sav` on the card (validate with `tools/ss_savecheck.py`). `soulsilver.sav` stays the raw 512 KiB image, byte-compatible with a DS cart or R4.
- **Bottom-screen text missing, doubled or in the wrong place.** Turn Display > "Sharp text" OFF in L+R+Y to confirm (old stretched text comes back), then read the `[TEXT]` lines: "left in the DS picture" counts strings that something was drawn over, "texture FAILED" / "no memory" means the layer could not start and the text stayed in the DS picture.
- **Build fails.** The owner's patch-builder pulls latest `main`. A leftover half-applied patch is handled by `scripts/bootstrap.sh`. A hook that logs "NOT applied" / "anchor not found" stops the build on purpose (patch 0159). Fix with a NEW numbered patch, never edit an applied one; check `ls pspoke-patches | tail` right before numbering.

## README capture pass (2026-11-19)

- Final screenshots use main `5e39a63` with the finder fix: 13 PNGs and a six-frame gallery GIF. Build, `make check`, link, screenshots, local documentation links and UTF-8 checks passed. Capture details and Jules's tool links are in [assets/screens/README.md](assets/screens/README.md).
- Used copied saves for warps and a staged Groudon scene, with Feraligatr and Geodude in the scenic set. The live SD-card save and config still match their initial backup hashes.
- A reused staging tree had absolute compiler/helper paths pointing to another checkout. Rebound those generated paths, rebuilt all hook objects, and verified populated finder chances and sub-area data. Keep generated caches with the checkout that created them.

## Where the real information is

- Device `log.txt` `[SS-MISSING]` lines show which game screens still trap. `docs/archive/MISSING_AUDIT.md` is archaeology only.
- Next free patch number: check `ls pspoke-patches | tail` before numbering (0297 is used for the Slot 2 native menu rebuild; 0298 is next at this writing).
- Builds are made by the owner with the patch-builder tool, which pulls the latest `main`.
