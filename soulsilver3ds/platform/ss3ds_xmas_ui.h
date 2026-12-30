/* Seasonal events: the event page of the JOHTO map panel (Christmas: the tree), opened by a small chip next to the achievements folder (no new tab:
   seven tabs would lose their labels). Included by ss3ds_pgmap.h.
   Shows how many ornaments were found, the next reward and the outfits; the tree fills up with the count. It never says WHERE an
   ornament is. Read-only (P3DS_XmasViewGet copies the state), drawn only when the panel is redrawn: nothing here runs per frame
   except the cheap compare in xtFrame. Title, card names and rewards come from the event table (event_defs.h); the picture, the sky and the
   chip are per event: kXtLook. Pictures: ss3ds_xmas_art.h (make_tree.py), ss3ds_val_art.h (make_valentine.py), ss3ds_eas_art.h and ss3ds_hal_art.h (make_seasons.py). */
#pragma once
#include "xmas.h"
#include "ss3ds_xmas_art.h"
#define SS3DS_VAL_PAGE
#include "ss3ds_val_art.h"
#undef SS3DS_VAL_PAGE
/* a page picture that is only data (tools/xmas_art/make_seasons.py): six layers of w x h in one palette, 0 = clear. Layer 0 = behind everything and 5 = in front
   of everything once all are found, 1 = the picture, 2, 3, 4 = from a quarter, a half and three quarters on. Found things (glyph, three palettes) fill the
   slots between 3 and 4, in slot order. */
struct XtPic { int w, h; const uint32_t *pal; const uint8_t *lay[6]; const uint8_t (*slot)[3]; int slots; const char *const *glyph; int gh; const uint32_t (*gpal)[5]; };
#define SS3DS_EAS_PAGE
#include "ss3ds_eas_art.h"
#undef SS3DS_EAS_PAGE
#define SS3DS_HAL_PAGE
#include "ss3ds_hal_art.h"
#undef SS3DS_HAL_PAGE

static XmasView gXt;
static bool gXtTap; /* an outfit was tapped since the page opened: the title says when it shows (the avatar model is only read on a map load) */
static int gXtRow[3][4]; /* tap rectangles of the OUTFITS rows, filled when the page is drawn */
extern "C" int P3DS_XmasToggleOutfit(int out);
static bool gXtOn;
static void xtFrame(SPg &p) {
  static bool logged; XmasView v; const bool on = P3DS_XmasViewGet(&v) != 0;
  if (on != gXtOn || (on && memcmp(&v, &gXt, sizeof v))) { gXtOn = on; gXt = v; if (!on) p.xtOpen = false; BLINV; }
  if (on && !logged) { logged = true; PSPNativeMemLog("[XMAS] event chip on: %u of %u found", v.count, v.total); } }

/* the chip beside the achievements folder: same 16x12 button, a small picture on it. Call after pgDots (it sets the folder's place). */
static void xtChip(uint32_t *b, SPg &p) {
  static const char *const heart[9] = { ".........", ".rr...rr.", "rwrr.rrrr", "rwrrrrrrR", "rrrrrrrrR", ".rrrrrrR.", "..rrrrR..", "...rrR...", "....R...." };
  static const char *const egg[9] = { "...pp....", "..pwpp...", ".pwpppp..", ".yyyyyy..", "ppypypyp.", "pppppppP.", ".yyyyyP..", "..pppP...", "........." };
  static const char *const lantern[9] = { "....g....", "..oogoo..", ".ooooooo.", "ooyoooyoO", "oyyyoyyyO", "ooooooooO", ".yoyoyoO.", "..yyyyO..", "........." };
  static const char *const tree[9] = { "....y....", "...ggg...", "..gwggg..", "...ggG...", "..gggrG..", ".gwggggG.", "..ggwgG..", ".rggggGG.", "....t...." };
  p.xtX1 = p.achX0 - 4; p.xtX0 = p.xtX1 - 16; p.xtY0 = p.achY0; p.xtY1 = p.achY1;
  pgChip(b, p.xtX0, p.xtY0, p.xtX1, p.xtY1, p.xtOpen); const char *const *g = gXt.ev == EV_VALENTINE ? heart : gXt.ev == EV_EASTER ? egg : gXt.ev == EV_HALLOWEEN ? lantern : tree;
  for (int y = 0; y < 9; y++) for (int x = 0; x < 9; x++) { const char c = g[y][x]; if (c != '.')
    suiPx(b, p.xtX0 + 3 + x, p.xtY0 + 1 + y, c == 'g' ? (p.xtOpen ? SUI_RGB(214, 255, 226) : SUI_RGB(28, 128, 68)) : c == 'G' ? (p.xtOpen ? SUI_RGB(150, 226, 178) : SUI_RGB(14, 84, 52)) : c == 'w' ? SUI_RGB(255, 236, 140) : c == 'r' ? SUI_RGB(226, 48, 40) : c == 'R' ? SUI_RGB(160, 24, 52) : c == 'y' ? SUI_RGB(240, 180, 30) : c == 'p' ? SUI_RGB(244, 128, 176) : c == 'P' ? SUI_RGB(196, 72, 128) : c == 'o' ? SUI_RGB(236, 122, 32) : c == 'O' ? SUI_RGB(184, 74, 20) : SUI_RGB(120, 74, 40)); } }

/* baubles on the tree for c of n: at least one for the first ornament, the last slot only for the whole set */
static int xtSlots(unsigned c, unsigned n) {
  if (!n || !c) return 0;
  if (c >= n) return kXtSlots;
  const int k = (int)(c * kXtSlots / n); return k < 1 ? 1 : k > kXtSlots - 1 ? kXtSlots - 1 : k; }

static void xtBauble(uint32_t *b, int cx, int cy, int col) {
  static const uint32_t pal[5][4] = { /* rim, dark, body, light */
    { SUI_RGB(84, 14, 28), SUI_RGB(162, 28, 40), SUI_RGB(222, 58, 54), SUI_RGB(255, 170, 150) }, { SUI_RGB(92, 54, 12), SUI_RGB(186, 122, 28), SUI_RGB(240, 186, 58), SUI_RGB(255, 244, 178) },
    { SUI_RGB(16, 40, 92), SUI_RGB(36, 88, 168), SUI_RGB(78, 146, 226), SUI_RGB(204, 234, 255) }, { SUI_RGB(92, 78, 82), SUI_RGB(196, 184, 180), SUI_RGB(248, 242, 230), SUI_RGB(255, 255, 255) },
    { SUI_RGB(64, 20, 84), SUI_RGB(122, 50, 146), SUI_RGB(180, 98, 200), SUI_RGB(240, 198, 250) } };
  static const char *const g[8] = { "...g...", "..000..", ".02210.", "0232210", "0222110", "0221110", ".01110.", "..000.." };
  for (int y = 0; y < 8; y++) for (int x = 0; x < 7; x++) { const char ch = g[y][x]; if (ch == '.') continue;
    suiPx(b, cx - 3 + x, cy - 4 + y, ch == 'g' ? SUI_RGB(255, 224, 120) : pal[col][ch - '0']); } }

static void xtStar(uint32_t *b, int cx, int cy, bool lit) { /* five points; plain until the set is complete */
  static const char *const g[13] = { "......#......", ".....#o#.....", ".....#o#.....", "....#oo+#....", "#####oo+#####", "#oooooo++++-#", ".#ooooo+++-#.", "..#oooo++-#..", "..#ooo+++-#..", ".#ooo+#+++-#.", ".#oo##.##--#.", "#o##.....##-#", "##.........##" };
  const uint32_t e = lit ? SUI_RGB(110, 58, 10) : SUI_RGB(44, 58, 92), o = lit ? SUI_RGB(255, 246, 176) : SUI_RGB(150, 168, 198), a = lit ? SUI_RGB(255, 206, 66) : SUI_RGB(112, 130, 166), d = lit ? SUI_RGB(222, 146, 32) : SUI_RGB(84, 100, 138);
  for (int y = 0; y < 13; y++) for (int x = 0; x < 13; x++) { const char ch = g[y][x]; if (ch != '.') suiPx(b, cx - 6 + x, cy - 7 + y, ch == '#' ? e : ch == 'o' ? o : ch == '+' ? a : d); } }

static void xtPresent(uint32_t *b, int x0, int y1, int w, int h, uint32_t hi, uint32_t lo, uint32_t rib) {
  const uint32_t e = SUI_RGB(40, 26, 44); const int y0 = y1 - h, m = x0 + w / 2;
  for (int y = y0; y < y1; y++) for (int x = x0; x < x0 + w; x++) suiPx(b, x, y, x == x0 || x == x0 + w - 1 || y == y0 || y == y1 - 1 ? e : (x == m || x == m - 1) ? rib : (y < y0 + 4 || x < m - 1) && y != y0 + 4 ? hi : lo);
  for (int k = 0; k < 2; k++) { const int s = k ? 1 : -1, c = k ? m : m - 1; suiPx(b, c + s, y0 - 1, rib); suiPx(b, c + s * 2, y0 - 2, rib); suiPx(b, c + s * 3, y0 - 2, rib); suiPx(b, c + s * 3, y0 - 1, rib); suiPx(b, c + s * 2, y0 - 3, e); suiPx(b, c + s * 3, y0 - 3, e); suiPx(b, c + s * 4, y0 - 2, e); suiPx(b, c + s * 4, y0 - 1, e); } }

static void xtTree(uint32_t *b, int ox, int oy, const XmasView &v) {
  const uint8_t *r = kXtRle; const bool full = v.total && v.count >= v.total;
  for (int y = 0; y < kXtH; y++) { int x = 0; while (*r) { const int n = r[0], c = r[1]; r += 2; if (c) for (int k = 0; k < n; k++) suiPx(b, ox + x + k, oy + y, kXtPal[c]); x += n; } r++; }
  if (v.earned & 2) for (const auto &g : kXtGar) suiPx(b, ox + g[0], oy + g[1], kXtPal[g[2]]); /* half way: the gold garland */
  if (v.earned & 1) for (int i = 0; i < 26; i++) { /* a quarter: small lights between the baubles */
    static const uint32_t lc[4] = { SUI_RGB(255, 236, 150), SUI_RGB(255, 150, 120), SUI_RGB(160, 226, 255), SUI_RGB(190, 255, 170) };
    const auto &s = kXtSlot[i % kXtSlots]; const int lx = ox + s[0] + (i & 1 ? 6 : -6), ly = oy + s[1] - 3 + (i * 5) % 7;
    if (abs(lx - ox - kXtStarX) * 100 > (s[1] - kXtStarY) * 36) continue; /* stay on the branches */
    suiPx(b, lx, ly, SUI_RGB(255, 255, 255)); suiPx(b, lx + 1, ly, lc[i & 3]); suiPx(b, lx, ly + 1, lc[i & 3]); suiPx(b, lx + 1, ly + 1, lc[i & 3]); }
  const int n = xtSlots(v.count, v.total); for (int i = 0; i < n; i++) xtBauble(b, ox + kXtSlot[i][0], oy + kXtSlot[i][1], kXtSlot[i][2]);
  xtStar(b, ox + kXtStarX, oy + kXtStarY, full);
  if (v.earned & 4) { xtPresent(b, ox + 6, oy + kXtH, 18, 14, SUI_RGB(92, 160, 222), SUI_RGB(52, 104, 176), SUI_RGB(255, 246, 226)); xtPresent(b, ox + 64, oy + kXtH, 20, 11, SUI_RGB(236, 226, 206), SUI_RGB(200, 182, 160), SUI_RGB(206, 44, 52)); } }

/* Valentine's: the rose wreath. A found heart fills its place; lights at a quarter, the ribbon at half, a box of chocolates at three quarters, the big heart in the middle for all */
static void xvHeart(uint32_t *b, int cx, int cy, int col) {
  static const uint32_t pal[3][4] = { { SUI_RGB(88, 8, 32), SUI_RGB(168, 24, 48), SUI_RGB(236, 56, 80), SUI_RGB(255, 200, 204) }, { SUI_RGB(112, 28, 72), SUI_RGB(216, 88, 144), SUI_RGB(255, 148, 192), SUI_RGB(255, 236, 244) }, { SUI_RGB(92, 54, 12), SUI_RGB(200, 136, 32), SUI_RGB(248, 200, 72), SUI_RGB(255, 248, 196) } };
  static const char *const g[8] = { ".00...00.", "0220.0220", "023222210", "022222210", ".0222210.", "..02210..", "...010...", "....0...." };
  for (int y = 0; y < 8; y++) for (int x = 0; x < 9; x++) if (g[y][x] != '.') suiPx(b, cx - 4 + x, cy - 4 + y, pal[col][g[y][x] - '0']); }
static void xvBig(uint32_t *b, int cx, int cy, int r) { /* the finished wreath: one large heart with a bright edge */
  for (int y = -r; y <= r; y++) for (int x = -r; x <= r; x++) {
    auto in = [&](int X, int Y) { const float u = X * 1.16f / r, v = -Y * 1.16f / r, q = u * u + v * v - 1; return q * q * q - u * u * v * v * v < 0; };
    if (!in(x, y)) continue; const bool e = !in(x - 1, y) || !in(x + 1, y) || !in(x, y - 1) || !in(x, y + 1); const int k = x + y;
    suiPx(b, cx + x, cy + y, e ? SUI_RGB(255, 236, 160) : k < -r * 3 / 4 ? SUI_RGB(255, 168, 180) : k < r / 3 ? SUI_RGB(236, 64, 92) : SUI_RGB(184, 32, 64)); } }
static void xvWreath(uint32_t *b, int ox, int oy, const XmasView &v) {
  const uint8_t *r = kVtRle; const bool full = v.total && v.count >= v.total;
  if (full) xvBig(b, ox + 43, oy + 52, 17);
  for (int y = 0; y < kVtH; y++) { int x = 0; while (*r) { const int n = r[0], c = r[1]; r += 2; if (c) for (int k = 0; k < n; k++) suiPx(b, ox + x + k, oy + y, kVtPal[c]); x += n; } r++; }
  if (v.earned & 1) for (int i = 0; i < kVtSlots; i++) { const auto &s = kVtSlot[i], &t = kVtSlot[(i + 1) % kVtSlots]; const int x = ox + s[0] + (t[0] - s[0]) / 4 + (i & 1 ? 1 : -1), y = oy + s[1] + (t[1] - s[1]) / 4 - 2;
    suiPx(b, x, y, SUI_RGB(255, 255, 255)); suiPx(b, x + 1, y, SUI_RGB(255, 232, 150)); suiPx(b, x, y + 1, SUI_RGB(255, 232, 150)); suiPx(b, x + 1, y + 1, SUI_RGB(240, 186, 58)); }
  if (v.earned & 2) for (const auto &g : kVtGar) suiPx(b, ox + g[0], oy + g[1], kVtPal[g[2]]);
  /* a hunt of exactly kVtSlots hearts fills one place each */
  const int n = v.total == kVtSlots ? (int)v.count : v.total ? (int)(v.count * kVtSlots / v.total) : 0;
  for (int i = 0; i < n && i < kVtSlots; i++) xvHeart(b, ox + kVtSlot[i][0], oy + kVtSlot[i][1], kVtSlot[i][2]);
  if (v.earned & 4) { xtPresent(b, ox + 6, oy + kVtH, 20, 12, SUI_RGB(236, 88, 116), SUI_RGB(188, 44, 80), SUI_RGB(255, 236, 170)); xtPresent(b, ox + 64, oy + kVtH, 18, 14, SUI_RGB(255, 226, 232), SUI_RGB(232, 176, 196), SUI_RGB(206, 44, 72)); } }

/* Easter and Halloween, and what a new event should use: everything comes from the event's XtPic */
static void xpLayer(uint32_t *b, int ox, int oy, const XtPic &p, int i) {
  const uint8_t *r = p.lay[i]; if (!r) return;
  for (int y = 0; y < p.h; y++) { int x = 0; while (*r) { const int n = r[0], c = r[1]; r += 2; if (c) for (int k = 0; k < n; k++) suiPx(b, ox + x + k, oy + y, p.pal[c]); x += n; } r++; } }
static void xpDraw(uint32_t *b, int ox, int oy, const XtPic &p, const XmasView &v) {
  const bool full = v.total && v.count >= v.total;
  if (full) xpLayer(b, ox, oy, p, 0);
  xpLayer(b, ox, oy, p, 1); if (v.earned & 1) xpLayer(b, ox, oy, p, 2); if (v.earned & 2) xpLayer(b, ox, oy, p, 3);
  const int n = !v.total ? 0 : full ? p.slots : (int)(v.count * p.slots / v.total);
  for (int i = 0; i < n; i++) for (int y = 0; y < p.gh; y++) for (int x = 0; p.glyph[y][x]; x++) { const char c = p.glyph[y][x]; if (c == '.') continue; /* h = highlight (egg band, face), s = stalk */
    suiPx(b, ox + p.slot[i][0] - 3 + x, oy + p.slot[i][1] - p.gh / 2 + y, c == 's' ? SUI_RGB(92, 130, 60) : p.gpal[p.slot[i][2]][c == 'h' ? 4 : c - '0']); }
  if (v.earned & 4) xpLayer(b, ox, oy, p, 4);
  if (full) xpLayer(b, ox, oy, p, 5); }
static void xpEaster(uint32_t *b, int ox, int oy, const XmasView &v) { xpDraw(b, ox, oy, kEasPic, v); }
static void xpHalloween(uint32_t *b, int ox, int oy, const XmasView &v) { xpDraw(b, ox, oy, kHalPic, v); }

/* what changes on the page from event to event, besides the table's texts */
struct XtLook { uint32_t sky0, sky1, gr0, gr1, fleck0, fleck1, shadow; int w, h; void (*pic)(uint32_t *, int, int, const XmasView &); };
static const XtLook kXtLook[EV_COUNT] = {
  { SUI_RGB(24, 34, 78), SUI_RGB(78, 112, 164), SUI_RGB(240, 247, 255), SUI_RGB(190, 212, 236), SUI_RGB(176, 196, 232), SUI_RGB(255, 255, 255), SUI_RGB(168, 192, 226), kXtW, kXtH, xtTree },
  { SUI_RGB(92, 44, 104), SUI_RGB(240, 150, 160), SUI_RGB(255, 226, 226), SUI_RGB(240, 184, 196), SUI_RGB(244, 172, 196), SUI_RGB(255, 226, 234), SUI_RGB(224, 158, 176), kVtW, kVtH, xvWreath },
  { SUI_RGB(120, 184, 238), SUI_RGB(214, 240, 255), SUI_RGB(150, 208, 112), SUI_RGB(98, 172, 84), SUI_RGB(255, 214, 230), SUI_RGB(255, 255, 255), SUI_RGB(78, 146, 72), 88, 124, xpEaster },
  { SUI_RGB(30, 18, 62), SUI_RGB(112, 56, 116), SUI_RGB(66, 62, 74), SUI_RGB(40, 38, 54), SUI_RGB(150, 130, 190), SUI_RGB(255, 236, 170), SUI_RGB(32, 28, 44), 88, 124, xpHalloween },
  { SUI_RGB(24, 34, 78), SUI_RGB(78, 112, 164), SUI_RGB(240, 247, 255), SUI_RGB(190, 212, 236), SUI_RGB(176, 196, 232), SUI_RGB(255, 255, 255), SUI_RGB(168, 192, 226), kXtW, kXtH, xtTree } };

/* a tick or an empty ring, so a reward's state does not depend on colour */
static void xtMark(uint32_t *b, int x, int y, bool on) {
  static const char *const t[2][7] = { { "..###..", ".#...#.", "#.....#", "#.....#", "#.....#", ".#...#.", "..###.." }, { "......#", ".....##", "....##.", "#..##..", "##.#...", ".###...", "..#...." } };
  for (int r = 0; r < 7; r++) for (int c = 0; c < 7; c++) if (t[on][r][c] == '#') suiPx(b, x + c, y + r, on ? SUI_RGB(24, 140, 74) : SUI_RGB(130, 146, 150)); }

/* the page: the same green title band, paper cards and card titles as PROGRESS and the map cards */
static void xtPage(uint32_t *b, const SUiText &T, int X0, int Y0, int X1, int Y1) {
  const XmasView &v = gXt; const EvDef &ev = *Ev_Get(v.ev); const XtLook &k = kXtLook[v.ev]; char t[40]; const uint32_t white = SUI_RGB(255, 255, 255);
  const int top = Y0 + kPgOvBand + 1, colX = X1 - 84, ground = Y1 - 17;
  for (int y = top; y < Y1; y++) suiFill(b, X0, y, X1, y + 1, y < ground ? suiMix(k.sky0, k.sky1, y - top, ground - top) : suiMix(k.gr0, k.gr1, y - ground, Y1 - ground));
  for (int x = X0; x < X1; x++) { const int q = (x * 7 % 46), h = q < 23 ? q / 8 : (46 - q) / 8; suiFill(b, x, ground - h, x + 1, ground, k.gr0); }
  for (int i = 0; i < 60; i++) { const unsigned h = (unsigned)(i + 1) * 2654435761u; const int x = X0 + 2 + (int)((h >> 20) % (unsigned)(X1 - X0 - 4)), y = top + 3 + (i * (ground - top - 12)) / 60 + (int)(h >> 9 & 7); suiPx(b, x, y, i % 3 ? k.fleck0 : k.fleck1); if (i % 5 == 0) suiPx(b, x + 1, y, v.ev == EV_XMAS || v.ev == EV_NOEL ? SUI_RGB(214, 226, 248) : k.fleck1); }
  pgBand(b, X0, Y0, X1, Y0 + kPgOvBand);
  T.draw(b, X0 + 4, Y0 + 1, ev.title, white, kBlSelO);
  /* the widened panel (side column slid away) keeps the tree centred in the space left of the cards */
  const int tx = X0 + (colX - X0 - k.w) / 2, ty = Y1 - 6 - k.h;
  for (int y = 0; y < 5; y++) suiFill(b, tx + 12 + y * 2, ty + k.h - 1 + y, tx + k.w - 12 - y * 2, ty + k.h + y, k.shadow);
  k.pic(b, tx, ty, v);

  const int L = colX, R = X1 - 3; int y = top + 3;
  auto fitS = [&](int x, int yy, const char *s, uint32_t c) { char f[40]; snprintf(f, sizeof f, "%s", s); int n = (int)strlen(f); while (n > 1 && suiSWidth(T, f) > R - 4 - x) f[--n] = 0; suiSDraw(T, b, x, yy, f, c, kPgPaper); };
  pgCard(b, L, y, R, y + 38);
  snprintf(t, sizeof t, "%d%%", v.percent); pgCardTitle(b, T, L, y, R, ev.things, t, kPgDim);
  pgBar(b, L + 5, y + 31, R - 5, (int)v.count, (int)v.total);
  snprintf(t, sizeof t, "%u / %u", v.count, v.total); T.draw(b, L + 5, y + 15, t, v.count >= v.total ? kPgDone : kPgText, kPgPaper);
  y += 41;
  /* next reward, or one that waits because the Bag was full */
  int wait = -1, next = -1; for (int i = 0; i < 4 && wait < 0; i++) if (ev.reward[i].item && (v.earned & 1u << i) && !(v.paid & 1u << i)) wait = i;
  for (int i = 0; i < 4 && next < 0; i++) if (!(v.earned & 1u << i)) next = i;
  pgCard(b, L, y, R, y + 39);
  pgCardTitle(b, T, L, y, R, wait >= 0 ? "WAITING" : next >= 0 ? "NEXT" : "ALL FOUND", 0, 0);
  if (wait >= 0) { fitS(L + 5, y + 15, ev.reward[wait].label, kPgText); fitS(L + 5, y + 26, "Bag is full", SUI_RGB(176, 40, 24)); }
  else if (next >= 0) { const unsigned need = (v.total * (next + 1) + 3) / 4; fitS(L + 5, y + 15, ev.reward[next].label, kPgText); snprintf(t, sizeof t, "%u to go", need > v.count ? need - v.count : 0); fitS(L + 5, y + 26, t, kPgDone); }
  else { fitS(L + 5, y + 15, ev.complete, kPgText); fitS(L + 5, y + 26, "complete!", kPgDone); }
  y += 42;
  if (!ev.outfit[0]) { /* no clothes in this event: the list of rewards instead */
    memset(gXtRow, 0xFF, sizeof gXtRow); /* -1: nothing to tap */
    pgCard(b, L, y, R, y + 48); /* four rows fill it: no title */
    for (int i = 0; i < 4; i++) { const bool have = v.paid >> i & 1; xtMark(b, L + 5, y + 4 + i * 11, have); fitS(L + 16, y + 2 + i * 11, ev.reward[i].label, have ? kPgText : kPgDim); }
    return; }
  pgCard(b, L, y, R, y + 48); pgCardTitle(b, T, L, y, R, gXtTap ? "ON NEXT MAP" : "OUTFITS", 0, 0);
  for (int i = 0; i < 3; i++) { const bool have = v.outfits >> (i + 1) & 1; const int ry = y + 14 + i * 11; xtMark(b, L + 5, ry + 2, have); fitS(L + 16, ry, ev.outfit[i], v.outfitActive == (unsigned)i + 1 ? kPgDone : have ? kPgText : kPgDim);
    gXtRow[i][0] = L; gXtRow[i][1] = ry - 1; gXtRow[i][2] = R; gXtRow[i][3] = ry + 10;
    if (v.outfitActive == (unsigned)i + 1) { suiFill(b, R - 14, ry + 1, R - 5, ry + 10, kPgDone); for (int k = 0; k < 7; k++) { const int cy = k < 3 ? 5 + k : 9 - k; suiFill(b, R - 13 + k, ry - 1 + cy, R - 12 + k, ry + 1 + cy, SUI_RGB(255, 255, 255)); } } } } /* worn: a filled green box with a white tick, beside even the longest name */
