/* Christmas in Johto 2026: the TREE tab of the JOHTO Pokegear panel. Included by ss3ds_pgextra.h after the other panes.
   Shows how many ornaments were found, the next reward and the outfits; the tree fills up with the count. It never says WHERE an
   ornament is. Read-only (P3DS_XmasViewGet copies the state), drawn only when the panel is redrawn: nothing here runs per frame
   except the cheap compare in xtFrame. Picture: ss3ds_xmas_art.h, made by tools/xmas_art/make_tree.py. */
#pragma once
#include "xmas.h"
#include "ss3ds_xmas_art.h"

static XmasView gXt;
static bool gXtOn;
static bool xtTabOn() { return gXtOn; }
static void xtFrame() {
  static bool logged; XmasView v; const bool on = P3DS_XmasViewGet(&v) != 0;
  if (on != gXtOn || (on && memcmp(&v, &gXt, sizeof v))) { gXtOn = on; gXt = v; BLINV; }
  if (on && !logged) { logged = true; PSPNativeMemLog("[XMAS] TREE tab on: %u of %u ornaments", v.count, v.total); } }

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

static void xtPane(uint32_t *b, const SUiText &T, int X0, int Y0, int X1, int Y1) {
  const XmasView &v = gXt; char t[40];
  const int top = Y0 + kPxSubH, colX = X1 - 88, ground = Y1 - 20;
  for (int y = top; y < Y1; y++) suiFill(b, X0, y, X1, y + 1, y < ground ? suiMix(SUI_RGB(22, 28, 74), SUI_RGB(74, 104, 164), y - top, ground - top) : suiMix(SUI_RGB(240, 247, 255), SUI_RGB(186, 208, 236), y - ground, Y1 - ground));
  for (int x = X0; x < X1; x++) { const int k = (x * 7 % 46), h = k < 23 ? k / 8 : (46 - k) / 8; suiFill(b, x, ground - h, x + 1, ground, SUI_RGB(240, 247, 255)); }
  for (int i = 0; i < 60; i++) { const unsigned h = (unsigned)(i + 1) * 2654435761u; const int x = X0 + 2 + (int)((h >> 20) % (unsigned)(X1 - X0 - 4)), y = top + 3 + (i * (ground - top - 12)) / 60 + (int)(h >> 9 & 7); suiPx(b, x, y, i % 3 ? SUI_RGB(176, 196, 232) : SUI_RGB(255, 255, 255)); if (i % 5 == 0) suiPx(b, x + 1, y, SUI_RGB(214, 226, 248)); }
  for (int y = Y0; y < Y0 + kPxSubH - 1; y++) suiFill(b, X0, y, X1, y + 1, suiMix(SUI_RGB(178, 40, 48), SUI_RGB(118, 20, 34), y - Y0, kPxSubH - 1));
  suiFill(b, X0, Y0 + kPxSubH - 1, X1, Y0 + kPxSubH, SUI_RGB(250, 210, 104));
  T.draw(b, X0 + 5, Y0 + 2, "Christmas 2026", SUI_RGB(255, 255, 255), SUI_RGB(84, 10, 24));
  /* the widened panel (side column slid away) keeps the tree centred in the space left of the cards */
  const int tx = X0 + (colX - X0 - kXtW) / 2, ty = Y1 - 8 - kXtH;
  for (int y = 0; y < 5; y++) suiFill(b, tx + 20 + y * 2 - 8, ty + kXtH - 1 + y, tx + kXtW - 12 - y * 2, ty + kXtH + y, SUI_RGB(168, 192, 226));
  xtTree(b, tx, ty, v);

  const int L = colX, R = X1 - 4, ink = 5; const uint32_t red = SUI_RGB(168, 32, 42), green = SUI_RGB(24, 140, 74);
  int y = top + 5;
  pgCard(b, L, y, R, y + 42);
  suiSDraw(T, b, L + ink, y + 3, "Ornaments", kPgDim, kPgPaper);
  snprintf(t, sizeof t, "%u / %u", v.count, v.total); T.draw(b, L + ink, y + 14, t, kPgInk, kPgPaper);
  snprintf(t, sizeof t, "%d%%", v.percent); suiSDraw(T, b, R - ink - suiSWidth(T, t), y + 15, t, red, kPgPaper);
  { const int bx0 = L + ink, bx1 = R - ink, by = y + 30, w = bx1 - bx0 - 2, f = v.total ? (int)(w * v.count / v.total) : 0;
    mmFrame(b, bx0, by, bx1, by + 7, kBlNavy);
    for (int k = 0; k < w; k++) for (int r = 0; r < 5; r++) suiPx(b, bx0 + 1 + k, by + 1 + r, k < f ? (((k + r) / 4) & 1 ? SUI_RGB(250, 246, 238) : SUI_RGB(214, 52, 56)) : SUI_RGB(206, 220, 222));
    for (int q = 1; q < 4; q++) for (int r = 1; r < 6; r++) if ((int)(w * q / 4) >= f) suiPx(b, bx0 + 1 + w * q / 4, by + r, SUI_RGB(120, 140, 150)); }
  y += 46;
  /* next reward, or one that waits because the Bag was full */
  static const char *const rw[4] = { "PP Max", "Elf outfit", "5 Rare Candies", "Snowman outfit" }; static const int num[4] = { 1, 2, 3, 4 };
  int wait = -1, next = -1; for (int i = 0; i < 4 && wait < 0; i += 2) if ((v.earned & 1u << i) && !(v.paid & 1u << i)) wait = i;
  for (int i = 0; i < 4 && next < 0; i++) if (!(v.earned & 1u << i)) next = i;
  pgCard(b, L, y, R, y + 39);
  if (wait >= 0) { suiSDraw(T, b, L + ink, y + 3, "Waiting for you", red, kPgPaper); suiSDraw(T, b, L + ink, y + 14, rw[wait], kPgInk, kPgPaper); suiSDraw(T, b, L + ink, y + 25, "Clear Bag space", kPgDim, kPgPaper); }
  else if (next >= 0) { const unsigned need = (v.total * num[next] + 3) / 4;
    suiSDraw(T, b, L + ink, y + 3, "Next reward", kPgDim, kPgPaper); suiSDraw(T, b, L + ink, y + 14, rw[next], kPgInk, kPgPaper); snprintf(t, sizeof t, "%u more to find", need > v.count ? need - v.count : 0); suiSDraw(T, b, L + ink, y + 25, t, green, kPgPaper); }
  else { suiSDraw(T, b, L + ink, y + 3, "Tree complete!", green, kPgPaper); suiSDraw(T, b, L + ink, y + 14, "You found every", kPgInk, kPgPaper); suiSDraw(T, b, L + ink, y + 25, "ornament.", kPgInk, kPgPaper); }
  y += 43;
  static const char *const of[3] = { "Santa", "Elf", "Snowman" };
  pgCard(b, L, y, R, y + 50); suiSDraw(T, b, L + ink, y + 3, "Outfits", kPgDim, kPgPaper);
  for (int i = 0; i < 3; i++) { const bool have = v.outfits >> (i + 1) & 1; const int ry = y + 14 + i * 11; xtMark(b, L + ink, ry + 2, have); suiSDraw(T, b, L + ink + 11, ry, of[i], have ? kPgInk : kPgDim, kPgPaper); } }
