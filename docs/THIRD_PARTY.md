# Third-party code and credits

Per-file credits are in the file headers; this is the overview.

- pspoke (IbrahimIrfan/pspoke, GPL-3.0): the PSP port this 3DS port is built on (pinned in `upstream.lock`, our changes in `pspoke-patches/`).
- pret/pokeheartgold (decompilation) via pspoke.
- The Platinum 3DS port (`platform/` copied from it), and melonDS-derived 2D/3D cores (GPL-3.0) inside it.
- GabeSud0/pokeplatinum-3ds (GPL-3.0): `tools/home_menu_art.py` (HOME Menu icon from the ROM). The `bottom_layout=1` (JOHTO) screen in `platform/ss3ds_minimap.h` follows the arrangement of its lower menu (`3ds_port/nitro/src/port_lowermenu.c`: map panel left, eight buttons, item square); no art from it is used there, the icons are drawn in the file. Since run 18 `platform/ss3ds_blnative.h` (bottom_hd=1) uses its lower-menu frame drawing (palette, geometry, box/outlined text), its 9-row glyphs (F J L U W Y - added) and its MAP icon (his own pixel art). The start-menu icons are SoulSilver's, read from the user's ROM at runtime. Run 120 `panel_party` follows the same *design* as his lower-menu party-in-panel (real `party_menu` in the left panel, field held on the top screen): HGSS-native code in `render3ds.cpp` / hook 0201; run 121 keeps live bottom_hd chrome (no legacy DEX/PKMN path) + hook 0202; no patches or sources copied from pokeplatinum-3ds.
- ZallaxDev/pokeemerald-3Ds-dualscreen: idea for the touch-screen Start menu (`bottom_menu`); no code used.
- Claude (Anthropic): AI pair-programmer that wrote much of this port's platform code and patches; credited on the boot splash.

## Event outfit art
The Santa, Elf and Snowman avatar frames (`soulsilver3ds/platform/ss3ds_xmas_outfits.h`) are made by `tools/xmas_art/make_outfits.py` from "Trainer battlers - Character Customization Resources (Gen 4)" by Poltergeist (Coffee Cup), https://eeveeexpo.com/resources/317/. The Valentine's, Easter and Halloween frames (`ss3ds_val_outfits.h`, `ss3ds_eas_outfits.h`, `ss3ds_hal_outfits.h`) are put together from the same pack by `tools/xmas_art/make_event_outfits.py`. The author allows free editing, use and sharing. Hats, trims, scarf, ears, pigtails, fishing rod, and Cupid's wings, halo and heart were added by this project. The pack itself is not in this repository.
