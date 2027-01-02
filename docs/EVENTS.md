# Seasonal events

Christmas in Johto was built first; its machinery now plays any event from a table. Names in the code still say `xmas` for that reason: it is the event engine, not only Christmas.

## What every event has
| Part | Where it comes from |
|---|---|
| Dates (may run over New Year; may move with Easter Sunday; one fixed year, or every year from a first year on) | table |
| A gift giver at the Goldenrod Department Store: three Pokemon to choose from, one per save (yearly events: one per year), plus a Ball | table (Pokemon, moves, items, every line she says) |
| A hunt: something hidden at a set of the 68 outdoor places, one per place | table (all places, or a list of ids) + 32x32 art |
| Rewards at 25, 50, 75 and 100% (an item each, or an outfit) | table |
| Decorations at the store door | art |
| Up to three outfits for Ethan and Lyra, worn from the page or from the wardrobe, kept for good | table (names, what unlocks them) + frames |
| The page on the JOHTO map panel, opened by a small chip | table (titles, names) + art |
| The picture behind the gift Pokemon on the summary screen, and its badge | art |

**Every event ends completely on its last day**: no gift giver, hunt, page or decorations once the game is started after it. What a player earned stays: the gift Pokemon and its picture, the items, and the outfits.

## The wardrobe (2027-01-02, patch 0372)
An open wardrobe stands against the front of the Goldenrod Department Store, one tile right of the gift giver's place, **on every day of the year**. A on it opens a dressing room on the touch panel: the player's own trainer walks on the spot in the chosen clothes, with the ones before and after beside them, and the curtains and wallpaper follow the event. Left and Right (or the arrows, or a stroke) go through "Normal clothes" and every earned outfit of every event, A puts one on (a twirl and sparkles), B closes. The screen then fades, the map loads again and the player stands there in the new clothes, because the game only reads the avatar's picture when a map loads.
- Earned outfits and the one worn are in `sdmc:/3ds/soulsilver3ds/outfits_<hash>.bin` (+ `.bak`), one file per save, never in the `.sav`. It is filled from the events' own progress files at every start, so outfits from before this file are there too, and one that was on stays on. An outfit stays earned even if an event's own file is lost.
- Events that share an outfit table share the clothes (`setOf` in `xmas_bridge.c`): Santa earned in 2026 is the Santa of every Christmas. So **never change what an outfit number of a table looks like once players have it**; draw a new table instead.
- Place: `kWardSpot` in hook 0348, the first tile that the map blocks and that has free ground in front of it (368,368 first). No map object, no collision change, nothing in the save. Log: `[XMAS] wardrobe stands at`. The plain list's lines: `wardBuild` in `xmas_bridge.c`. Drawing: hook 0353, art `tools/xmas_art/make_wardrobe.py`. The list has room for six sets of clothes; there are four.
- The screen: `ss3ds_wardrobe_ui.h` only draws and passes taps on; what is there, what is worn and the buttons are `P3DS_WardrobeUi*` in `xmas_bridge.c`, fed with every frame's buttons by hook 0348. Outfits are drawn from the outfit tables, so a new event's clothes show up by themselves (give them colours in `xwLook`). "Normal clothes" is the picture the game read from the ROM when it loaded the walking trainer, kept in RAM only; until then a shirt on a hanger.
- **The plain list is still there:** when the page is not drawn within 24 game frames (touch panel off, settings open, another screen over it), or goes away for 90, hook 0348 shows the list menu instead: the event first when there is more than one, then its outfits. Log: `plain list instead`.
- Picture and button checks on a PC: `tools/wardrobe_preview.sh <folder>` (also part of `tools/event_check.sh`). A plain blue figure stands in for the normal clothes there, which need the ROM.
- Seasonal events OFF hides the wardrobe too and shows normal clothes; ON brings both back.

One switch for all of them: L+R+Y > PLAY > Seasonal events (config key `xmas`, from the first event; default ON).

## The events
| Event | Dates | Gifts | Ball | Hunt | Rewards |
|---|---|---|---|---|---|
| Christmas 2026 | Dec 24 2026 to Jan 1 2027; ends completely (since patch 0372; before it, hunt and page stayed) | Delibird, Stantler, shiny Eevee | Friend | 68 ornaments | PP Max, Elf outfit, 5 Rare Candy, Snowman outfit |
| Valentine's | Feb 8 to 16, every year from 2027; ends completely | Luvdisc (Destiny Knot), Togepi (Shiny Stone), shiny Ralts (Soothe Bell) | Love | 14 hearts: the ten Johto towns and cities, Routes 34 and 35, National Park, Lake of Rage | Sweetheart outfit with the gift, 5 Heart Scale, Royal outfit, PP Max, Cupid outfit |
| Easter | The Sunday before Easter to Easter Monday (2027: Mar 21 to 29), every year from 2027; ends completely | Buneary (Silk Scarf), Exeggcute (Miracle Seed), shiny Torchic (Charcoal) | Fast | 18 eggs: Routes 29 to 32 and 34 to 39, New Bark, Cherrygrove, Violet, Azalea, Goldenrod, Ecruteak, National Park, Ruins of Alph | Bonnet outfit with the gift, 3 Rare Candy, Garden outfit, Lucky Egg, Flower outfit |
| Halloween | Oct 24 to Nov 1, every year from 2027; ends completely | shiny Spiritomb (Odd Keystone), shiny Gengar (Spell Tag), shiny Froslass (BrightPowder) | Moon | 13 jack-o'-lanterns: Routes 31 to 33, 36 to 38 and 43, Violet, Azalea, Goldenrod, Ecruteak, Mahogany, Ruins of Alph | Black cat outfit with the gift, 5 Rare Candy, Devil outfit, PP Max, Vampire outfit |
| Christmas, yearly | Dec 24 to Jan 1, every year from 2027; ends completely | Swinub (NeverMeltIce), Smoochum (Expert Belt), shiny Snorunt (Focus Sash) | Friend | 68 ornaments | Santa outfit with the gift, PP Max, Elf outfit, 5 Rare Candy, Snowman outfit |

The yearly Christmas (`EV_NOEL`) is its own entry with its own progress file and reuses the first one's art and outfits. Do **not** turn the `xmas` default to 0: that switch turns every event off, and the outfits with them.

## Adding an event
No game hook, no pspoke patch, no settings row. Platform code only.
1. `soulsilver3ds/platform/xmas.h`: add `EV_NAME` before `EV_COUNT` (append only).
2. `soulsilver3ds/platform/event_defs.h`: copy an entry and fill it in. Dates must not overlap another event. Place ids: `tools/xmas_ids_golden.txt`.
3. Art: add an entry to `EV` in `tools/xmas_art/make_seasons.py` (Easter and Halloween are the examples) and draw its pieces. It writes the files under the event's three letter prefix; its preview argument writes one sheet of everything. The panel page is data too: six layers and the places to fill (`XtPic`).
4. Add the art to one row in each of these: `kDeco` (xmas_bridge.c), `kEvOrn` (g3soft.cpp), `kEvSum` (render3ds.cpp), `kXtLook` and the chip picture in `xtChip` (ss3ds_xmas_ui.h), and include the art header in ss3ds_xmas_ui.h and render3ds.cpp the way `eas` is. Until an event has its own, point the row at an existing event's art.
5. Outfits (optional): add an entry to `EVENTS` in `tools/xmas_art/make_event_outfits.py`, run it, include the new header in `xmas_bridge.c` and add it to `kEvOutfits`; names in `.outfit` (the wardrobe lists them by themselves), what unlocks them in `.giftOutfit` and `.reward`. An event without outfits shows its reward list on that card.
6. `tools/event_check.sh`: dates, overlap, text lengths and characters, the once-only rules, which event runs when, and (with a dotnet 10 SDK, `DOTNET=/path/to/dotnet`) every gift through PKHeX with names printed. PKHeX decides: the first Togepi set (Nasty Plot with Extrasensory) was refused there, because no one father can pass on both.
7. `tools/xmas_ui_preview.cpp` draws the page without a console; add the new event's counts next to Valentine's.

## Free art for events (searched 2026-12-29)
No finished holiday outfits for Ethan and Lyra with bike, surf and fishing frames were found. What can be used:

| Source | What it has | Terms, as its page states them |
|---|---|---|
| [Character Customization Resources (Gen 4)](https://eeveeexpo.com/resources/317/) by Poltergeist (Coffee Cup). **Used here** | Walk, run and bike frames at the game's size: clothes, hair, devil horns, cat ears, bonnet, crown, ribbon, straw hat, capes | "You can freely edit, use and share the files." Credit appreciated |
| [Project Octagram](https://www.pokecommunity.com/threads/529889/) by Mahian23 and others | 12 Gen 4 style characters with bike and surf; no holiday clothes. Good as an event character | "Feel free to use and modify any of the sprites as you like"; credit appreciated |
| [Easter Bunny](https://opengameart.org/content/easter-bunny) on OpenGameArt | Walking bunny, 24x32, four directions; another art style | CC BY or OGA BY 3.0 or later: credit required |
| [Halloween graphics](https://finalbossblues.itch.io/halloween-graphics) by finalbossblues. **Do not use** | Witch, ghost, reaper, pumpkinhead, vampires; another art style | May be used in projects, but "You cannot share the assets directly": does not fit a public repository |
| [SCAReStaff October 2021](https://rmw-restaff.itch.io/scarestaff-october-2021). **Do not use** | Halloween tiles and characters | RPG Maker only |
| [All Official Gen 4 Overworld Sprites](https://www.eeveeexpo.com/resources/404). **Do not use** | The games' own sprites | No redistribution, and it is Nintendo's art |

## Rules that keep saves safe
- Never reorder events, reuse a key, or change the hunt ids or gifts of an event while it runs. Progress is stored by those numbers in `sdmc:/3ds/soulsilver3ds/<key>_<hash>.bin` (yearly: `<key><year>_<hash>.bin`), never in the `.sav`. Christmas keeps the file it had (`xmas_<hash>.bin`).
- A gift may be an evolved Pokemon if its baby can hatch and it can have evolved by its level. Froslass, Gallade, Wormadam, Mothim and Vespiquen need a PID of the right gender: `Ev_PidOk` in `xmas.c` (hook 0348 v12, patch 0371) takes care of it.
- A yearly event may change between two years (gifts, places, rewards, outfits, texts): every year has its own progress file. Change it only after its last day and before the next first day, never while it runs, and keep its key. Someone who chose a gift and never saved gets the new one from the same slot.
- Which event runs is decided once, when a save is loaded: the one whose dates include today; else one that ended but still owes something: a gift (chosen, but the game was closed before saving; the giver waits with that one gift) or an item from the hunt (earned, but not in a finished save; it is handed over by itself, hook 0349 v21). Nothing else of an ended event shows. A 3DS left running or asleep over the last day keeps the event until the game is started again.
- Gift giver, store decorations and their tiles are fixed in hooks 0348 and 0353 (Goldenrod). Another place or another giver does need a hook change.

## State (2026-12-29)
Checked on a PC: the rules (the 201 Christmas checks from before this change pass unchanged), event choice across boots, PKHeX for all fifteen gifts, every outfit frame (192 avatar files, applied to a stand-in avatar file and read back), both pages (the 15 Christmas preview pictures are pixel-identical to the ones before), the hooks' upgrade of an already built tree and a type check of their C against stand-in headers. `xmas.c` and `xmas_bridge.c` compile with devkitARM; 2026-12-30: the whole game compiles and links in the cloud (without a ROM). **It has not run in an emulator or on a 3DS.** The outfit tables of an event are 200 to 300 KiB of code data, which pushes the game's buffers toward the DS system RAM window: if the link stops with "BSS overlaps DS system RAM", see the notes in `soulsilver3ds/full/mkld_ss.py`.

### Test card for the end of an event and the wardrobe (use a copy of the save)
1. Date after Jan 1 2027, a save that took a Christmas gift. Goldenrod: no girl, no trees, no lights; JOHTO map: no tree chip; Route 29: no ornament. The gift's summary picture is still there, and so is the outfit that was on.
2. Wardrobe right of the Department Store door, not over a sign or a door. Stand in front of it, press A: the dressing room opens on the touch screen with your trainer in it. Left, Right, and the pen on the arrows. A on an outfit: a twirl, fade, same place, new clothes. Open it again: it starts at what is on. Then "Normal clothes" (your own trainer's picture, not a shirt on a hanger). B closes it and the map is back on the panel. With the touch panel switched off the same A gives a plain list.
3. Walk past it with a partner Pokemon and on the bike; save, start again: the outfit is still on after the next door.
4. Date to Feb 14: heart bushes, girl and wardrobe side by side; the girl, the wardrobe and the door can all be reached.
5. If it is missing or in a bad place: `log.txt`, `[XMAS] wardrobe`.

### Test card for Easter, Halloween and the yearly Christmas (use a copy of the save)
As Valentine's below, with these dates: Mar 28 2027, Oct 31 2027, Dec 25 2027. First places: an egg on Route 34 or 35, a lantern in Goldenrod or on Route 36.

### Test card for Valentine's (use a copy of the save)
1. Set the 3DS date to Feb 14 2027. Goldenrod, Department Store: two heart-shaped rose bushes, a string of hearts, the girl right of the door. Take a gift, save.
2. Summary of that Pokemon: rose room picture and heart badge. A Christmas gift still has its tree picture.
3. JOHTO map: heart chip, `0 / 14`. Goldenrod or Route 34 or 35: find a heart, press A: `1 / 14`.
   Tap Sweetheart on that page and walk into a building: Ethan or Lyra wears it. Try the bike, Surf and the rod too.
4. Date to Feb 20, start again: no girl, no bushes, no event page, and the Valentine's outfit is still on. The wardrobe right of the store door lists it.
5. If something breaks: `log.txt`, lines with `[XMAS]`; `bound: event val 2027` says which event ran.
