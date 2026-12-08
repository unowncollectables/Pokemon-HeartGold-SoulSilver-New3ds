/* Layout check for the DexNav panel (hook 0313, 2026-12-08): the JOHTO map with the Pokedex finder open, the DexNav panel
   half slid in, fully open in each state, composed like the 3DS does it (DS picture stretched x5/4, then the native atlas
   pieces on top). Stand-in font (Carlito, tools/dexnav_preview_font.h), no ROM (no map art, no Pokemon icon). Not a runtime screenshot.
   gcc -c -O1 -DACH_HOST_TEST -DACH_DIR=\"/tmp/ss3ds-ui-polish/\" -I soulsilver3ds/platform soulsilver3ds/platform/achievements.c -o /tmp/ach_host.o
   g++ -O1 -I soulsilver3ds/platform tools/dexnav_preview.cpp /tmp/ach_host.o -o /tmp/dexnav_preview
   /tmp/dexnav_preview /tmp/dexnav   (writes /tmp/dexnav_<state>.ppm)
*/
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctime>
#include <sys/stat.h>
#define BLINV do {} while (0)
extern "C" {
void PSPNativeMemLog(const char *, ...);
int P3DS_CfgInt(const char *, int);
void P3DS_CfgWrite(const char *, int);
void P3DS_HuntChime(void);
int P3DS_FpsTweaks(void);
void P3DS_Toast(const char *);
}
static bool pxOn() { return true; }
static bool pxNativeGear(int) { return false; }
static bool brCfg() { return false; }
static bool panelPartyCfg() { return false; }
static bool panelLiveCfg() { return false; }
static bool pgFindCfg() { return true; }
static bool pgFlyCfg() { return false; }
static int pgMapZoom() { return 1; }
static bool pgRoamSpr() { return false; }
extern "C" {
volatile int P3DS_PanelPartyWant;
volatile int P3DS_PanelPartyOn;
}
extern "C" {
int P3DS_MobilePcChipOn(void) { return 0; }
void P3DS_MobilePcOnChipTap(void) {}
void P3DS_MobilePcNotePartyVisible(void) {}
int P3DS_MobilePcAnimFrame(void) { return -1; }
}
#include <stdint.h>
static inline uint64_t svcGetSystemTick(void) { return 12345; }
extern "C" { int P3DS_HuntRateOdds(void) { return 8192; } int P3DS_RomNarcMember(const char *, int, unsigned char *, unsigned) { return -1; } }
#include "ss3ds_minimap.h"
#include "p3ds_movenames.h"
#include "ss3ds_dexnav.h"
#include "ss3ds_pgmap.h"
#include "ss3ds_pgextra.h"
#include "ss3ds_blnative.h"
extern "C" const SS3DS_PgSpec sLocationSpecs[100] = { { 1, 1, 1, 0x11 }, { 2, 4, 1, 0x11 } };
extern "C" {
void PSPNativeMemLog(const char *, ...) {}
int P3DS_CfgInt(const char *, int d) { return d; }
void P3DS_CfgWrite(const char *, int) {}
void P3DS_HuntChime(void) {}
int P3DS_FpsTweaks(void) { return 0; }
void P3DS_Toast(const char *) {}
}
static SPg gPg;
extern "C" { /* link stubs for pieces this check does not draw */
uint32_t GetMonIconNaixEx(uint32_t, int, uint32_t) { return 0; } uint8_t GetMonIconPaletteEx(uint32_t, uint32_t, uint32_t) { return 0; }
int P3DS_AmbientWeatherCfg(void) { return 0; } int P3DS_ContestOn(void) { return 0; } P3DS_ContestInfo P3DS_Ct;
int P3DS_TaskCount(int) { return 0; } int P3DS_TaskGet(int, int, P3DS_TaskView *) { return 0; } void P3DS_TaskResets(int, char *o, int n) { if (n) o[0] = 0; } int P3DS_TasksOn(void) { return 0; }
P3DS_TrkDaycare P3DS_TrkDc; int P3DS_TrkOn(void) { return 0; } volatile int P3DS_TrkReady; P3DS_TrkRoamer P3DS_TrkRoam[4]; }
static bool blPgDraw(uint32_t *b, const SUiText &T, int X0, int Y0, int X1, int Y1, bool blink) {
  suiPanel(b, X0, Y0, X1, Y1, kSuiCell, kSuiCellLo, kSuiEdge, false); pgDraw(b, T, gPg, X0 + 2, Y0 + 2, X1 - 2, Y1 - 2, blink); return true; }
static int fails;
static void expect(int cond, const char *msg) { if (!cond) { printf("FAIL %s\n", msg); fails++; } else printf("ok   %s\n", msg); }
/* readable stand-in font (Carlito Bold, tools/dexnav_preview_font.h); widths are close to the game font, not exact */
#include "dexnav_preview_font.h"
template <int H> static int fdraw(const unsigned char *fw, const unsigned short (*fb)[H], uint32_t *b, int x, int y, const char *t, uint32_t fg, uint32_t sh) {
  int cx = x; for (; *t; t++) { const int c = (unsigned char)*t - 32; if (c < 0 || c >= 95) { cx += 4; continue; }
    for (int pass = 0; pass < 2; pass++) for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < 16; xx++) if (fb[c][yy] >> xx & 1) suiPx(b, cx + xx + (pass ? 0 : 1), y + yy + (pass ? 0 : 1), pass ? fg : sh);
    cx += fw[c]; } return cx - x; }
template <int H> static int fwidth(const unsigned char *fw, const char *t) { int n = 0; for (; *t; t++) { const int c = (unsigned char)*t - 32; n += (c < 0 || c >= 95) ? 4 : fw[c]; } return n; }
static int dr(uint32_t *b, int x, int y, const char *t, uint32_t fg, uint32_t sh) { return fdraw<13>(fL_w, fL_b, b, x, y, t, fg, sh); }
static int wd(const char *t) { return fwidth<13>(fL_w, t); }
static int drS(uint32_t *b, int x, int y, const char *t, uint32_t fg, uint32_t sh) { return fdraw<10>(fS_w, fS_b, b, x, y + 1, t, fg, sh); }
static int wdS(const char *t) { return fwidth<10>(fS_w, t); }
static uint32_t atlas[512 * 256], ds[256 * 192], nat[320 * 240];
static void blit(int dx, int dy, int w, int h, int sx, int sy) { /* the RC clip of render3ds.cpp, then the GPU's alpha blend */
  if (dx < 0) { sx -= dx; w += dx; dx = 0; } if (dy < 0) { sy -= dy; h += dy; dy = 0; } if (dx + w > 320) w = 320 - dx; if (dy + h > 240) h = 240 - dy;
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { const uint32_t c = atlas[(sy + y) * 512 + sx + x]; if (c & 255) nat[(dy + y) * 320 + dx + x] = (c >> 24) | ((c >> 16) & 255) << 8 | ((c >> 8) & 255) << 16; } }
static void compose(const char *path, const SUiText &T, SMm &m, int side, int top, int sideN, int topN) {
  gBlGrabOn = 1; gBlSideHid = side; gBlTopHid = top; gBlSideN = sideN; gBlTopN = topN;
  const char *lb[kBlButtonCount] = { "POKEDEX", "POKEMON", "BAG", "POKEGEAR", "TRAINER", "SAVE", "OPTIONS", "MAP", "1", "RUN", "2" };
  bool on[kBlButtonCount]; for (bool &o : on) o = true;
  blDraw(ds, T, m, -1, false, lb, lb, on, -1);
  for (int y = 0; y < 240; y++) for (int x = 0; x < 320; x++) nat[y * 320 + x] = ds[(y * 4 / 5) * 256 + x * 4 / 5];
  memset(atlas, 0, sizeof atlas); int bx[kBlButtonCount], by[kBlButtonCount];
  bnFrame(atlas, lb, lb, on, -1, 0, bx, by); bnGrabPills(atlas);
  int cx0[kPxMaxTab], cx1[kPxMaxTab], cy0, cy1; pxChips(T, kBlPanX1, kBlPanY0, cx0, cx1, &cy0, &cy1);
  SBnTabDst d[kPxMaxTab]; const int nd = bnTabStrip(atlas, pxPane(), pxNTab(), cx0, cx1, cy0, cy1, kPxTabIcon, kPxTabs, kPxTabShort, d, kPxMaxTab);
  const int so = gBlSideN;
  if (so > 0) { blit(235, 0, so, 4, 100, 160); blit(235, 236, so, 4, 100, 164); }
  blit(235 + so, 0, 85, 240, 256, 0); blit(0, 0, 235, 4, 0, 160); blit(0, 236, 235, 4, 0, 164); blit(0, 4, 4, 232, 344, 0);
  blit(237 + so, 4, kBnGrabW, kBnGrabH, kBnGrabAX + (gBlTopHid ? 36 : 24), kBnGrabAY); blit(237 + so, 110, kBnGrabW, kBnGrabH, kBnGrabAX + (gBlSideHid ? 12 : 0), kBnGrabAY);
  if (gBlTopN < kBlTopSlideN) for (int i = 0; i < nd; i++) blit(d[i].dx, d[i].dy - gBlTopN, d[i].w, d[i].h, d[i].sx, d[i].sy);
  FILE *f = fopen(path, "wb"); if (!f) return; fprintf(f, "P6\n320 240\n255\n");
  for (int i = 0; i < 320 * 240; i++) { const uint32_t c = nat[i]; unsigned char p[3] = { (unsigned char)(c & 255), (unsigned char)(c >> 8), (unsigned char)(c >> 16) }; fwrite(p, 1, 3, f); }
  fclose(f); }
static int W() { return (kBlPanX1 - 2) - (kBlPanX0 + 2); }
int main(int argc, char **argv) {
  const char *base = argc > 1 ? argv[1] : "/tmp/dexnav"; char path[256];
  const SUiText T = { dr, wd, drS, wdS }; gBlHd = 1;
  static SMm m; mmUpdate(m, 1, 10, 10, 5, 5, 1, 1, "Route 32", 1);
  gPg.decoded = true; for (int i = 0; i < kPgW * kPgH; i++) gPg.img[i] = (i / kPgW / 8 + i % kPgW / 8) & 1 ? SUI_RGB(120, 180, 110) : SUI_RGB(110, 170, 104);
  gPg.find = 179; /* Mareep */
  dnLoaded = 1; dnOnV = 1; dnLevel[179] = 12; dnBest[179] = 23;
  struct St { const char *nm; int n; int target, chain, slot, revealed, notHere, brill; };
  const St st[] = { { "finder", 0, 0, 0, 0, 0, 0, 0 }, { "slide", -2, 0, 0, 0, 0, 0, 0 }, { "idle", -1, 0, 0, 0, 0, 0, 0 },
    { "searching", -1, 179, 7, 0, 0, 0, 0 }, { "nothere", -1, 179, 7, 0, 0, 1, 0 }, { "close", -1, 179, 7, 1, 0, 0, 0 },
    { "revealed", -1, 179, 12, 1, 1, 0, 1 } };
  for (const St &s : st) {
    dnTarget = s.target; dnChain = s.chain; dnSlot = s.slot; dnRevealed = s.revealed; dnNotHere = s.notHere; dnBrill = s.brill;
    dnSlotLv = 17; dnIvs = 3; dnEgg = 36; dnItem = 1;
    gPg.dnOpen = s.n != 0; gPg.dnN = s.n == -1 ? W() : s.n == -2 ? W() / 2 : 0;
    snprintf(path, sizeof path, "%s_%s.ppm", base, s.nm); compose(path, T, m, 0, 0, 0, 0); }
  /* touch targets (DS px) */
  gPg.dnN = W(); gPg.dnOpen = 1; { uint32_t tmp[256 * 192]; const char *lb[kBlButtonCount] = { "", "", "", "", "", "", "", "", "", "", "" }; bool on[kBlButtonCount] = {}; blDraw(tmp, T, m, -1, false, lb, lb, on, -1); }
  expect(pgDexNavHit(gPg, gPg.dnBkX0 + 4, gPg.dnBkY0 + 4) == 1, "back chip answers");
  expect(pgDexNavHit(gPg, (gPg.dnBtX0 + gPg.dnBtX1) / 2, gPg.dnBtY0 + 6) == 2, "START/STOP answers");
  expect(pgDexNavHit(gPg, (gPg.dnPX0 + gPg.dnPX1) / 2, (gPg.dnPY0 + gPg.dnPY1) / 2) == 3, "the rest of the panel is swallowed");
  gPg.dnN = 0; expect(pgDexNavHit(gPg, 50, 100) == 0, "closed: no panel hits");
  printf(fails ? "RESULT FAIL %d\n" : "RESULT PASS\n", fails);
  return fails ? 1 : 0; }
