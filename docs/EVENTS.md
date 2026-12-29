# Seasonal events

Christmas in Johto was built first; its machinery now plays any event from a table. Names in the code still say `xmas` for that reason: it is the event engine, not only Christmas.

## What every event has
| Part | Where it comes from |
|---|---|
| Dates (may run over New Year; one fixed year, or every year from a first year on) | table |
| A gift giver at the Goldenrod Department Store: three Pokemon to choose from, one per save (yearly events: one per year), plus a Ball | table (Pokemon, moves, items, every line she says) |
| A hunt: something hidden at a set of the 68 outdoor places, one per place | table (all places, or a list of ids) + 32x32 art |
| Rewards at 25, 50, 75 and 100% (an item each, or an outfit) | table |
| Decorations at the store door | art |
| The page on the JOHTO map panel, opened by a small chip | table (titles, names) + art |
| The picture behind the gift Pokemon on the summary screen, and its badge | art |

One switch for all of them: L+R+Y > PLAY > Seasonal events (config key `xmas`, from the first event; default ON).

## The events
| Event | Dates | Gifts | Ball | Hunt | Rewards |
|---|---|---|---|---|---|
| Christmas 2026 | Dec 24 2026 to Jan 1 2027; hunt, page and outfits stay afterwards (`.stays = 1`) | Delibird, Stantler, shiny Eevee | Friend | 68 ornaments | PP Max, Elf outfit, 5 Rare Candy, Snowman outfit |
| Valentine's | Feb 8 to 16, every year from 2027; ends completely | Luvdisc (Destiny Knot), Togepi (Shiny Stone), shiny Ralts (Soothe Bell) | Love | 14 hearts: the ten Johto towns and cities, Routes 34 and 35, National Park, Lake of Rage | 5 Heart Scale, 3 PP Up, 3 Rare Candy, PP Max |

To end Christmas completely after its last day, set its `.stays` to 0. Do **not** turn the `xmas` default to 0: that switch now turns every event off.

## Adding an event
No game hook, no pspoke patch, no settings row. Platform code only.
1. `soulsilver3ds/platform/xmas.h`: add `EV_NAME` before `EV_COUNT` (append only).
2. `soulsilver3ds/platform/event_defs.h`: copy an entry and fill it in. Dates must not overlap another event. Place ids: `tools/xmas_ids_golden.txt`.
3. Art: copy `tools/xmas_art/make_valentine.py`, rename its outputs (`val_*` files, `kVal*`, `kVt*`, `kVs*`), draw. Its preview argument writes one sheet of everything.
4. Add the art to one row in each of these: `kDeco` (xmas_bridge.c), `kEvOrn` (g3soft.cpp), `kEvSum` (render3ds.cpp), `kXtLook` and the chip picture in `xtChip` (ss3ds_xmas_ui.h). Until an event has its own, point the row at an existing event's art.
5. `tools/event_check.sh`: dates, overlap, text lengths and characters, the once-only rules, which event runs when, and (with a dotnet 10 SDK, `DOTNET=/path/to/dotnet`) every gift through PKHeX with names printed. PKHeX decides: the first Togepi set (Nasty Plot with Extrasensory) was refused there, because no one father can pass on both.
6. `tools/xmas_ui_preview.cpp` draws the page without a console; add the new event's counts next to Valentine's.

## Rules that keep saves safe
- Never reorder events, reuse a key, or change the hunt ids or gifts of an event that has run. Progress is stored by those numbers in `sdmc:/3ds/soulsilver3ds/<key>_<hash>.bin` (yearly: `<key><year>_<hash>.bin`), never in the `.sav`. Christmas keeps the file it had (`xmas_<hash>.bin`).
- Which event runs is decided once, when a save is loaded: the one whose dates include today; else one that still owes a gift (chosen, but the game was closed before saving); else one that `.stays`. During Valentine's week the Christmas tree page and outfits step aside and come back afterwards.
- Gift giver, store decorations and their tiles are fixed in hooks 0348 and 0353 (Goldenrod). Another place or another giver does need a hook change.

## State (2026-12-29)
Checked on a PC: the rules (the 201 Christmas checks from before this change pass unchanged), event choice across boots, PKHeX for all six gifts, both pages (the 15 Christmas preview pictures are pixel-identical to the ones before), the hooks' upgrade of an already built tree and a type check of their C against stand-in headers. **Not built with devkitARM and not run in an emulator or on a 3DS.**

### Test card for Valentine's (use a copy of the save)
1. Set the 3DS date to Feb 14 2027. Goldenrod, Department Store: two heart-shaped rose bushes, a string of hearts, the girl right of the door. Take a gift, save.
2. Summary of that Pokemon: rose room picture and heart badge. A Christmas gift still has its tree picture.
3. JOHTO map: heart chip, `0 / 14`. Goldenrod or Route 34 or 35: find a heart, press A: `1 / 14`.
4. Date to Feb 20, start again: no girl, no bushes, the Christmas tree page is back with its old count.
5. If something breaks: `log.txt`, lines with `[XMAS]`; `bound: event val 2027` says which event ran.
