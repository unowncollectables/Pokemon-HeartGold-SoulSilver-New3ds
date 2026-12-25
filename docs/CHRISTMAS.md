# Christmas in Johto 2026 (work in progress)

Spec: the approved implementation brief (not in the repo). Branch `claude/project-thread-w50p9e`, based on main `299194b` (#657). **Nothing here is built or tested on a 3DS or in Azahar.** Status below is honest.

## Done (host-tested, 180 checks, `tools/xmas_test.c`)
`soulsilver3ds/platform/xmas.{h,c}`: the event state and its durable sidecar. Pure C, no 3DS calls, not yet linked into the Makefile (no caller yet, so nothing in the shipped build changes).
- Date window Dec 24 2026 to Jan 1 2027 inclusive; only a NEW claim is window-gated.
- Milestone math with integer thresholds (`4c>=n`, `2c>=n`, `4c>=3n`, `c==n`), checked for N=61 and N=4; percent never shows 100 before the last one; count is derived from the bitset (up to 128 ornaments).
- Gift transaction: journal first (choice, PID, TID/SID), grant in RAM, commit only when the game's own save finishes (hook point already exists: patch 0119 `P3DS_SaveDone`). A crash at any stage either keeps the one gift or allows a regrant of the SAME choice and PID, never a second gift. Unknown evidence fails closed (AMBIGUOUS).
- Milestone items (PP Max at 25%, Rare Candy x5 at 75%) are PAID only after the native save; a lost RAM grant is owed again once. Elf and snowman unlock straight from the bitset.
- File: `xmas_<save-hash>.bin`, explicit little-endian, CRC32, tmp + read-back verify + rename, only a valid file becomes `.bak`, corrupt file falls back to `.bak`, another save's file is never loaded.

## Not done (blocked or out of this pass)
1. **Gift Pokemon construction.** The cloud has no ROM, no staged pspoke/decomp tree and no devkitARM, so I could not verify the real party/PC add, PID/shiny, breeding and move APIs. The brief forbids guessing them. Needs a staged tree (his builder or a PC session).
2. Ornament manifest: needs real map header IDs and tiles from the decomp and ROM. The validator and bit storage are ready; N is unknown.
3. Goldenrod NPC, choice UI, field ornament objects, Pokegear tree page, summary background/badge, Santa/Elf/Snowman sprites (needs authorised ROM assets and a sprite pipeline).
4. Hook 0348 would call `Bag_AddItem` (proven in 0312) and the grant; next free patch is 0348.

## Legality notes for the next pass
Egg-move sets in the brief (Delibird Fake Out/Ice Punch/Ice Shard, Stantler Megahorn, Eevee Wish/Yawn) need a verified parent combination; a level-36 ready Pokemon cannot carry them without a legal breeding route. Shiny Eevee must come from a PID that is shiny for the real TID/SID, not a flag. Verify with PKHeX before claiming anything.
