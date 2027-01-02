/* The wardrobe screen: a little dressing room on the JOHTO map panel. Opened by A on the wardrobe in Goldenrod (hook 0348), closed by the game side; the
   trainer walks on the spot in the chosen clothes, turns round when another outfit comes up and twirls when it is put on. State, buttons and the trainer's
   pictures come from xmas_bridge.c (P3DS_WardrobeUi*, P3DS_WardrobeSprite); nothing is decided or saved here. Included by ss3ds_pgmap.h. */
#pragma once
#include "xmas.h"
static XwView gXw; static bool gXwOn, gXwDrawn; static unsigned gXwT, gXwTurn; /* gXwTurn: frames left of the turn after a change */
static int gXwBtn[4][4]; /* left, right, wear, close: filled when the page is drawn */
static const unsigned kXwBtnKey[4] = { XW_KEY_LEFT, XW_KEY_RIGHT, XW_KEY_A, XW_KEY_B };
enum { kXwStep = 8, kXwTurnN = 20 }; /* frames per step on the spot; length of a turn */

/* every frame while the panel shows. clear = the page is what the panel shows (no other pane over it) */
static void xwFrame(bool clear) {
  static unsigned seen, idle; XwView v; bool on = P3DS_WardrobeUiGet(&v) != 0;
  if (v.tick != seen) { seen = v.tick; idle = 0; } else if (idle < 1000) idle++;
  if (idle > 90) on = false; /* the game left without closing it */
  if (on != gXwOn) { gXwOn = on; gXwDrawn = false; gXwT = gXwTurn = 0; gXw = v; BLINV; PSPNativeMemLog("[XMAS] wardrobe screen %s", on ? "open" : "closed"); return; }
  if (!on) return;
  if (gXwDrawn && clear) P3DS_WardrobeUiBeat();
  gXwT++;
  if (v.cur != gXw.cur) gXwTurn = kXwTurnN; else if (gXwTurn) gXwTurn--;
  const bool change = v.cur != gXw.cur || v.worn != gXw.worn || v.mood != gXw.mood;
  const int every = gXwTurn || v.mood ? 4 : kXwStep; /* a repaint costs about 10 ms: only as often as something moves */
  if (v.mood != gXw.mood) gXwT = 0;
  gXw = v;
  if (change || gXwT % every == 0) BLINV; }

static void xwTap(int x0, int y0, int x1) { /* pen up: a button, or a stroke to the side */
  if (x1 - x0 > 24 || x0 - x1 > 24) { P3DS_WardrobeUiTap(x1 > x0 ? XW_KEY_LEFT : XW_KEY_RIGHT); return; }
  for (int i = 0; i < 4; i++) if (pgIn(x0, y0, gXwBtn[i][0], gXwBtn[i][1], gXwBtn[i][2], gXwBtn[i][3], 2, 2)) { P3DS_WardrobeUiTap(kXwBtnKey[i]); return; } }

/* the room's colours and its little wallpaper picture follow the event the clothes come from */
struct XwLook { uint32_t wall0, wall1, cur[3], gold, mark[3]; const char *const *m; };
static const char *const kXwHeart[9] = { ".........", ".rr...rr.", "rwrr.rrrr", "rwrrrrrrR", "rrrrrrrrR", ".rrrrrrR.", "..rrrrR..", "...rrR...", "....R...." };
static const char *const kXwStar[9] = { "....r....", "....r....", "...rrr...", "rrrrwrrrR", ".rrwrrrR.", "..rrrrR..", "..rrRrR..", ".rrR..rR.", ".R.....R." };
static const char *const kXwFlake[9] = { "....r....", ".r..r..r.", "..r.r.r..", "...rrr...", "rrrrwrrrr", "...rrr...", "..r.r.r..", ".r..r..r.", "....r...." };
static const char *const kXwEgg[9] = { "...rr....", "..rwrr...", ".rwrrrr..", ".RwRwRw..", "rrrrrrrr.", "rRwRwRwR.", ".rrrrrR..", "..rrrR...", "........." };
static const char *const kXwBat[9] = { ".........", "r.......r", "rr.r.r.rr", "rrrrrrrrr", "rrrwrwrrr", "r.rrrrr.r", "...rrr...", "....r....", "........." };
static const XwLook &xwLook(int set, int out) {
#define C3(a, b, c) SUI_RGB(a, b, c)
  static const XwLook own = { C3(226, 244, 244), C3(206, 232, 236), { C3(112, 196, 196), C3(66, 156, 164), C3(38, 112, 128) }, C3(255, 222, 128), { C3(186, 222, 228), C3(168, 210, 218), C3(240, 252, 252) }, kXwStar };
  static const XwLook xm = { C3(252, 240, 226), C3(246, 226, 208), { C3(232, 84, 84), C3(196, 46, 58), C3(138, 24, 46) }, C3(255, 220, 110), { C3(232, 200, 182), C3(222, 186, 168), C3(255, 250, 242) }, kXwFlake };
  static const XwLook va = { C3(255, 236, 242), C3(255, 220, 232), { C3(255, 160, 190), C3(238, 112, 156), C3(186, 62, 112) }, C3(255, 226, 150), { C3(255, 192, 212), C3(246, 170, 196), C3(255, 246, 250) }, kXwHeart };
  static const XwLook ea = { C3(240, 246, 220), C3(226, 238, 200), { C3(196, 166, 236), C3(158, 124, 212), C3(112, 82, 168) }, C3(255, 232, 130), { C3(206, 224, 172), C3(190, 212, 154), C3(252, 255, 240) }, kXwEgg };
  static const XwLook ha = { C3(244, 222, 196), C3(238, 206, 172), { C3(146, 96, 176), C3(104, 62, 140), C3(66, 36, 98) }, C3(255, 170, 60), { C3(222, 180, 140), C3(214, 168, 126), C3(255, 236, 208) }, kXwBat };
#undef C3
  return !out ? own : set == EV_VALENTINE ? va : set == EV_EASTER ? ea : set == EV_HALLOWEEN ? ha : xm; }

static void xwGlyph(uint32_t *b, int x0, int y0, const char *const *g, uint32_t c, uint32_t d, uint32_t w) {
  for (int y = 0; y < 9; y++) for (int x = 0; x < 9; x++) if (g[y][x] != '.') suiPx(b, x0 + x, y0 + y, g[y][x] == 'r' ? c : g[y][x] == 'R' ? d : w); }
static void xwOval(uint32_t *b, int cx, int cy, int rx, int ry, uint32_t c) {
  for (int y = -ry; y <= ry; y++) { int w = 0; while ((w + 1) * (w + 1) * ry * ry + y * y * rx * rx <= rx * rx * ry * ry) w++; suiFill(b, cx - w, cy + y, cx + w + 1, cy + y + 1, c); } }
/* no picture of the player's own clothes yet (they are kept when the game loads the walking trainer): a shirt on a hanger */
static void xwHanger(uint32_t *b, int cx, int y0, int s, uint32_t c, uint32_t d) {
  static const char *const g[16] = { ".......##.......", "......#..#......", ".........#......", "........#.......", ".......##.......", ".....##..##.....", "..###rrrrrr###..", ".#rrrrr..rrrrr#.", "#rrrrrrrrrrrrrr#", "#rrR#rrrrrr#Rrr#", ".###.#rrrr#.###.", ".....#rrrr#.....", ".....#rrrr#.....", ".....#rrrr#.....", ".....#RRRR#.....", ".....######....." };
  for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) if (g[y][x] != '.') suiFill(b, cx + (x - 8) * s, y0 + y * s, cx + (x - 7) * s, y0 + (y + 1) * s, g[y][x] == '#' ? SUI_RGB(64, 52, 72) : g[y][x] == 'r' ? c : d); }
/* the trainer, feet on y1, s times the size; fade of 8 parts toward the curtain colour */
static void xwTrainer(uint32_t *b, int i, int frame, int cx, int y1, int s, int fade, uint32_t back, int L, int R) {
  static unsigned short px[1024]; const int set = gXw.it[i].set, out = gXw.it[i].out;
  if (!P3DS_WardrobeSprite(set, out, P3DS_PgGender == 1, frame, px)) { xwHanger(b, cx, y1 - 20 * s, s, suiMix(SUI_RGB(120, 190, 236), back, fade, 8), suiMix(SUI_RGB(70, 130, 190), back, fade, 8)); return; }
  for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) { const unsigned c = px[y * 32 + x]; if (!c) continue;
    const int r = c & 31, g = c >> 5 & 31, l = c >> 10 & 31; uint32_t q = SUI_RGB(r << 3 | r >> 2, g << 3 | g >> 2, l << 3 | l >> 2); if (fade) q = suiMix(q, back, fade, 8);
    const int X = cx + (x - 16) * s, Y = y1 - (32 - y) * s; suiFill(b, X < L ? L : X, Y, X + s > R ? R : X + s, Y + s, q); } }

static void xwButton(uint32_t *b, const SUiText &T, int n, int x0, int y0, int x1, int y1, const char *key, const char *s, bool on) {
  int *r = gXwBtn[n]; r[0] = x0; r[1] = y0; r[2] = x1; r[3] = y1; pgChip(b, x0, y0, x1, y1, on);
  const uint32_t ink = on ? SUI_RGB(255, 255, 255) : kPgText; const int w = suiSWidth(T, s) + (key ? 13 : 0); int x = (x0 + x1 - w) / 2; const int ty = (y0 + y1) / 2 - 6;
  if (key) { const uint32_t c = key[0] == 'A' ? SUI_RGB(214, 62, 74) : SUI_RGB(222, 168, 34); xwOval(b, x + 4, (y0 + y1) / 2 - 1, 5, 5, c); suiSDraw(T, b, x + 5 - suiSWidth(T, key) / 2, ty, key, SUI_RGB(255, 255, 255), c); x += 13; }
  suiSDraw(T, b, x, ty, s, ink, on ? kBlBlue : kPgPaper); }
static void xwArrow(uint32_t *b, int n, int x0, int y0, bool left) { /* a round button with a chevron */
  int *r = gXwBtn[n]; r[0] = x0; r[1] = y0; r[2] = x0 + 17; r[3] = y0 + 17; const int cx = x0 + 8, cy = y0 + 8, k = left ? 1 : -1;
  xwOval(b, cx, cy + 1, 8, 8, SUI_RGB(110, 84, 108)); xwOval(b, cx, cy, 8, 8, SUI_RGB(255, 255, 255)); xwOval(b, cx, cy, 7, 7, SUI_RGB(246, 120, 150)); xwOval(b, cx, cy - 2, 5, 3, SUI_RGB(252, 160, 180)); xwOval(b, cx, cy + 1, 5, 4, SUI_RGB(246, 120, 150));
  for (int i = -4; i <= 4; i++) { const int a = i < 0 ? -i : i; suiFill(b, cx + k * (a - 2) - (left ? 0 : 1), cy + i, cx + k * (a - 2) + (left ? 2 : 1), cy + i + 1, SUI_RGB(255, 255, 255)); } }

static void xwPage(uint32_t *b, const SUiText &T, int X0, int Y0, int X1, int Y1) {
  const int n = gXw.n > 0 ? gXw.n : 1, cur = gXw.cur % n, set = gXw.it[cur].set, out = gXw.it[cur].out, W = X1 - X0, cx = (X0 + X1) / 2; const XwLook &k = xwLook(set, out); char t[40]; const uint32_t white = SUI_RGB(255, 255, 255);
  const int top = Y0 + kPgOvBand + 1, cardY = Y1 - 45, floorY = cardY - 17, feet = cardY - 3; gXwDrawn = true;
  /* wall: soft stripes and a small picture here and there; then the floor */
  for (int x = X0; x < X1; x++) suiFill(b, x, top, x + 1, floorY, ((x - X0) / 9) & 1 ? k.wall0 : k.wall1);
  for (int j = 0; top + 20 + j * 21 < floorY - 9; j++) for (int i = 0; i < 12; i++) { const int x = cx - 4 + (i - 6) * 36 + (j & 1 ? 18 : 0); if (x > X0 + 2 && x < X1 - 11) xwGlyph(b, x, top + 20 + j * 21, k.m, k.mark[0], k.mark[1], k.mark[2]); }
  suiFill(b, X0, floorY, X1, floorY + 1, SUI_RGB(150, 104, 78)); suiFill(b, X0, floorY + 1, X1, floorY + 3, SUI_RGB(246, 224, 196));
  for (int y = floorY + 3; y < Y1; y++) suiFill(b, X0, y, X1, y + 1, suiMix(SUI_RGB(232, 186, 138), SUI_RGB(206, 150, 104), y - floorY, Y1 - floorY));
  for (int y = floorY + 9; y < cardY; y += 7) suiFill(b, X0, y, X1, y + 1, SUI_RGB(196, 140, 98));
  /* curtains on both sides, gathered by a gold band, and the scalloped top with its lights */
  for (int s = 0; s < 2; s++) for (int y = top; y < floorY + 2; y++) { const int band = top + (floorY - top) * 3 / 5, q = y < band ? band - y : (y - band) * 2, w = 13 + (q > 18 ? 9 : q / 2);
    for (int x = 0; x < w; x++) { const int f = x * 9 / w % 3; suiPx(b, s ? X1 - 1 - x : X0 + x, y, y >= band - 1 && y <= band + 1 ? (y == band + 1 ? SUI_RGB(190, 130, 40) : k.gold) : x == w - 1 ? k.cur[2] : k.cur[f]); } }
  { const int c = W / 18, w = W / c; for (int x = 0; x < W; x++) { const int i = x / w, u = x % w - w / 2, h = 7 + (int)(5 * (1 - (float)(u * u) / (float)(w * w / 4 + 1))); for (int y = 0; y < h; y++) suiPx(b, X0 + x, top + y, y == h - 1 ? k.cur[2] : y == h - 2 ? k.gold : k.cur[u < -w / 4 ? 0 : u > w / 4 ? 2 : 1]);
      if (u == 0) { const bool lit = ((i + gXwT / kXwStep) & 1) != 0; const int by = top + h; suiFill(b, X0 + x - 1, by, X0 + x + 2, by + 3, lit ? SUI_RGB(255, 246, 180) : k.gold); suiPx(b, X0 + x, by + 1, white); } } }
  /* the title goes first: a tall hat may stick out over it */
  pgBand(b, X0, Y0, X1, Y0 + kPgOvBand); xwGlyph(b, X0 + 5, Y0 + 4, kXwHeart, SUI_RGB(255, 142, 172), SUI_RGB(226, 92, 134), white); T.draw(b, X0 + 18, Y0 + 1, "WARDROBE", white, kBlSelO);
  snprintf(t, sizeof t, "%d / %d", cur + 1, n); suiSDraw(T, b, X1 - 6 - suiSWidth(T, t), Y0 + 2, t, white, kBlSelO);
  /* the rug, then the clothes before and after this one (smaller, further back), then the trainer */
  xwOval(b, cx, feet - 1, 50, 9, k.cur[2]); xwOval(b, cx, feet - 2, 48, 8, k.cur[1]); xwOval(b, cx, feet - 2, 42, 6, k.gold); xwOval(b, cx, feet - 2, 40, 5, k.cur[0]);
  const int step = (int)(gXwT / kXwStep), side = W / 2 - 34;
  if (n > 1) { static const int still = 5; const int a = (cur + n - 1) % n, c = (cur + 1) % n;
    for (int s = 0; s < 2; s++) { if (s && a == c) break; /* two things only: the other one stands on one side */
      const int px = s ? cx + side : cx - side; xwOval(b, px, floorY + 5, 11, 3, SUI_RGB(178, 126, 88)); xwTrainer(b, s ? c : a, still, px, floorY + 7, 2, 2, k.wall1, X0, X1); } }
  static const int turn[4] = { 9, 1, 13, 5 }; int frame = 5 + step % 4, hop = 0;
  if (gXw.mood == 1) { frame = turn[gXwT / 4 % 4]; hop = gXwT < 16 ? (int)(gXwT < 8 ? gXwT : 16 - gXwT) : 0; }
  else if (gXw.mood == 2) hop = gXwT % 10 < 5 ? (int)(gXwT % 10) : 10 - (int)(gXwT % 10);
  else if (gXwTurn) { const int i = (kXwTurnN - (int)gXwTurn) / 5; frame = turn[i > 3 ? 3 : i]; }
  xwOval(b, cx, feet - 2, hop > 4 ? 15 : 18, 3, k.cur[2]); xwTrainer(b, cur, frame, cx, feet + 1 - hop, 3, 0, 0, X0, X1);
  if (gXw.mood == 1 || gXw.cur == gXw.worn) for (int i = 0; i < (gXw.mood == 1 ? 12 : 5); i++) { /* sparkles: a few round the clothes that are on, many when they just went on */
    const unsigned h = (unsigned)(i + 1 + step / 3 * 13) * 2654435761u; const int x = cx - 40 + (int)(h >> 22) % 80, y = top + 24 + (int)(h >> 11 & 1023) % (feet - top - 34), z = (i + step) % 3; if (x > cx - 20 && x < cx + 20 && gXw.mood != 1) continue;
    for (int d = 0; d <= z + 1; d++) { const uint32_t q = d ? k.gold : white; suiPx(b, x + d, y, q); suiPx(b, x - d, y, q); suiPx(b, x, y + d, q); suiPx(b, x, y - d, q); } }
  /* name card, the row of dots, the two buttons */
  const int L = X0 + 3, R = X1 - 3; pgCard(b, L, cardY, R, Y1 - 2);
  snprintf(t, sizeof t, "%s", out ? Ev_Get(set)->outfit[out - 1] : "Normal clothes");
  { const int w = T.width(t), x = (L + R - w) / 2; T.draw(b, x, cardY + 2, t, kPgText, kPgPaper); xwGlyph(b, x - 14, cardY + 5, k.m, k.cur[0], k.cur[1], white); xwGlyph(b, x + w + 5, cardY + 5, k.m, k.cur[0], k.cur[1], white); }
  if (n > 1) { xwArrow(b, 0, L + 5, cardY + 4, true); xwArrow(b, 1, R - 22, cardY + 4, false); } else for (int i = 0; i < 2; i++) for (int &v : gXwBtn[i]) v = -99;
  const bool on = gXw.cur == gXw.worn; { const int w = n * 7 - 3; for (int i = 0; i < n; i++) { const int x = (L + R - w) / 2 + i * 7, y = cardY + 18; if (i == cur) { suiFill(b, x - 1, y, x + 5, y + 4, k.cur[1]); suiFill(b, x, y - 1, x + 4, y + 5, k.cur[1]); } else suiFill(b, x, y, x + 4, y + 4, i == gXw.worn ? kPgDone : SUI_RGB(190, 206, 204)); } }
  const int by = cardY + 26, bm = L + (R - L) * 3 / 5; xwButton(b, T, 2, L + 5, by, bm - 2, by + 14, on ? 0 : "A", on ? "Wearing it" : "Wear it", on); xwButton(b, T, 3, bm + 2, by, R - 5, by + 14, "B", "Close", false); }
