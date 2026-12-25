/* Christmas in Johto 2026: the tree page of the JOHTO map panel, opened by a small tree chip next to the achievements folder (no new tab:
   seven tabs would lose their labels). Included by ss3ds_pgmap.h.
   Shows how many ornaments were found, the next reward and the outfits; the tree fills up with the count. It never says WHERE an
   ornament is. Read-only (P3DS_XmasViewGet copies the state), drawn only when the panel is redrawn: nothing here runs per frame
   except the cheap compare in xtFrame. Picture: ss3ds_xmas_art.h, made by tools/xmas_art/make_tree.py. */
#pragma once
#include "xmas.h"
#include "ss3ds_xmas_art.h"

static XmasView gXt;
static bool gXtTap; /* an outfit was tapped since the page opened: the title says when it shows (the avatar model is only read on a map load) */
static int gXtRow[3][4]; /* tap rectangles of the OUTFITS rows, filled when the page is drawn */
extern "C" int P3DS_XmasToggleOutfit(int out);
static bool gXtOn;
static void xtFrame(SPg &p) {
  static bool logged; XmasView v; const bool on = P3DS_XmasViewGet(&v) != 0;
  if (on != gXtOn || (on && memcmp(&v, &gXt, sizeof v))) { gXtOn = on; gXt = v; if (!on) p.xtOpen = false; BLINV; }
  if (on && !logged) { logged = true; PSPNativeMemLog("[XMAS] tree chip on: %u of %u ornaments", v.count, v.total); } }

/* the chip beside the achievements folder: same 16x12 button, a small tree on it. Call after pgDots (it sets the folder's place). */
static void xtChip(uint32_t *b, SPg &p) {
  static const char *const g[9] = { "....y....", "...ggg...", "..gwggg..", "...ggG...", "..gggrG..", ".gwggggG.", "..ggwgG..", ".rggggGG.", "....t...." };
  p.xtX1 = p.achX0 - 4; p.xtX0 = p.xtX1 - 16; p.xtY0 = p.achY0; p.xtY1 = p.achY1;
  pgChip(b, p.xtX0, p.xtY0, p.xtX1, p.xtY1, p.xtOpen);
  for (int y = 0; y < 9; y++) for (int x = 0; x < 9; x++) { const char c = g[y][x]; if (c != '.')
    suiPx(b, p.xtX0 + 3 + x, p.xtY0 + 1 + y, c == 'g' ? (p.xtOpen ? SUI_RGB(214, 255, 226) : SUI_RGB(28, 128, 68)) : c == 'G' ? (p.xtOpen ? SUI_RGB(150, 226, 178) : SUI_RGB(14, 84, 52)) : c == 'w' ? SUI_RGB(255, 236, 140) : c == 'r' ? SUI_RGB(226, 48, 40) : c == 'y' ? SUI_RGB(240, 180, 30) : SUI_RGB(120, 74, 40)); } }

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

/* a tick or an empty ring, so a reward's state does not depend on colour */
static void xtMark(uint32_t *b, int x, int y, bool on) {
  static const char *const t[2][7] = { { "..###..", ".#...#.", "#.....#", "#.....#", "#.....#", ".#...#.", "..###.." }, { "......#", ".....##", "....##.", "#..##..", "##.#...", ".###...", "..#...." } };
  for (int r = 0; r < 7; r++) for (int c = 0; c < 7; c++) if (t[on][r][c] == '#') suiPx(b, x + c, y + r, on ? SUI_RGB(24, 140, 74) : SUI_RGB(130, 146, 150)); }

/* the page: the same green title band, paper cards and card titles as PROGRESS and the map cards */
static void xtPage(uint32_t *b, const SUiText &T, int X0, int Y0, int X1, int Y1) {
  const XmasView &v = gXt; char t[40]; const uint32_t white = SUI_RGB(255, 255, 255);
  const int top = Y0 + kPgOvBand + 1, colX = X1 - 84, ground = Y1 - 17;
  for (int y = top; y < Y1; y++) suiFill(b, X0, y, X1, y + 1, y < ground ? suiMix(SUI_RGB(24, 34, 78), SUI_RGB(78, 112, 164), y - top, ground - top) : suiMix(SUI_RGB(240, 247, 255), SUI_RGB(190, 212, 236), y - ground, Y1 - ground));
  for (int x = X0; x < X1; x++) { const int k = (x * 7 % 46), h = k < 23 ? k / 8 : (46 - k) / 8; suiFill(b, x, ground - h, x + 1, ground, SUI_RGB(240, 247, 255)); }
  for (int i = 0; i < 60; i++) { const unsigned h = (unsigned)(i + 1) * 2654435761u; const int x = X0 + 2 + (int)((h >> 20) % (unsigned)(X1 - X0 - 4)), y = top + 3 + (i * (ground - top - 12)) / 60 + (int)(h >> 9 & 7); suiPx(b, x, y, i % 3 ? SUI_RGB(176, 196, 232) : white); if (i % 5 == 0) suiPx(b, x + 1, y, SUI_RGB(214, 226, 248)); }
  pgBand(b, X0, Y0, X1, Y0 + kPgOvBand);
  T.draw(b, X0 + 4, Y0 + 1, "CHRISTMAS", white, kBlSelO);
  /* the widened panel (side column slid away) keeps the tree centred in the space left of the cards */
  const int tx = X0 + (colX - X0 - kXtW) / 2, ty = Y1 - 6 - kXtH;
  for (int y = 0; y < 5; y++) suiFill(b, tx + 12 + y * 2, ty + kXtH - 1 + y, tx + kXtW - 12 - y * 2, ty + kXtH + y, SUI_RGB(168, 192, 226));
  xtTree(b, tx, ty, v);

  const int L = colX, R = X1 - 3; int y = top + 3;
  auto fitS = [&](int x, int yy, const char *s, uint32_t c) { char f[40]; snprintf(f, sizeof f, "%s", s); int n = (int)strlen(f); while (n > 1 && suiSWidth(T, f) > R - 4 - x) f[--n] = 0; suiSDraw(T, b, x, yy, f, c, kPgPaper); };
  pgCard(b, L, y, R, y + 38);
  snprintf(t, sizeof t, "%d%%", v.percent); pgCardTitle(b, T, L, y, R, "ORNAMENTS", t, kPgDim);
  pgBar(b, L + 5, y + 31, R - 5, (int)v.count, (int)v.total);
  snprintf(t, sizeof t, "%u / %u", v.count, v.total); T.draw(b, L + 5, y + 15, t, v.count >= v.total ? kPgDone : kPgText, kPgPaper);
  y += 41;
  /* next reward, or one that waits because the Bag was full */
  static const char *const rw[4] = { "PP Max", "Elf outfit", "5 Rare Candy", "Snowman outfit" };
  int wait = -1, next = -1; for (int i = 0; i < 4 && wait < 0; i += 2) if ((v.earned & 1u << i) && !(v.paid & 1u << i)) wait = i;
  for (int i = 0; i < 4 && next < 0; i++) if (!(v.earned & 1u << i)) next = i;
  pgCard(b, L, y, R, y + 39);
  pgCardTitle(b, T, L, y, R, wait >= 0 ? "WAITING" : next >= 0 ? "NEXT" : "ALL FOUND", 0, 0);
  if (wait >= 0) { fitS(L + 5, y + 15, rw[wait], kPgText); fitS(L + 5, y + 26, "Bag is full", SUI_RGB(176, 40, 24)); }
  else if (next >= 0) { const unsigned need = (v.total * (next + 1) + 3) / 4; fitS(L + 5, y + 15, rw[next], kPgText); snprintf(t, sizeof t, "%u to go", need > v.count ? need - v.count : 0); fitS(L + 5, y + 26, t, kPgDone); }
  else { fitS(L + 5, y + 15, "Your tree is", kPgText); fitS(L + 5, y + 26, "complete!", kPgDone); }
  y += 42;
  static const char *const of[3] = { "Santa", "Elf", "Snowman" };
  pgCard(b, L, y, R, y + 48); pgCardTitle(b, T, L, y, R, gXtTap ? "ON NEXT MAP" : "OUTFITS", 0, 0);
  for (int i = 0; i < 3; i++) { const bool have = v.outfits >> (i + 1) & 1; const int ry = y + 14 + i * 11; xtMark(b, L + 5, ry + 2, have); fitS(L + 16, ry, of[i], v.outfitActive == (unsigned)i + 1 ? kPgDone : have ? kPgText : kPgDim);
    gXtRow[i][0] = L; gXtRow[i][1] = ry - 1; gXtRow[i][2] = R; gXtRow[i][3] = ry + 10;
    if (v.outfitActive == (unsigned)i + 1) { suiFill(b, R - 14, ry + 1, R - 5, ry + 10, kPgDone); for (int k = 0; k < 7; k++) { const int cy = k < 3 ? 5 + k : 9 - k; suiFill(b, R - 13 + k, ry - 1 + cy, R - 12 + k, ry + 1 + cy, SUI_RGB(255, 255, 255)); } } } } /* worn: a filled green box with a white tick, beside even the longest name */
