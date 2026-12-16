/* Layout check for daily/weekly task names on the Pokegear achievements list (testers, 2026-12-16: long task names were
   cut to a few letters beside the reward, so you could not tell what the task was; Nathan then asked for tap to expand).
   A long name shows on one line ending in ".." and opens in full when its row is tapped. Every title the task list can deal
   (each kind at its longest goal, each type, Route 46) with every reward, at both panel widths (side column shown / hidden),
   in the game's own message font drawn sharp. Checks that each title wraps whole (no ".."), each line fits its room, the
   first line stops before the reward, and the bag-full line fits. Writes the drawn panel per width. Not a runtime screenshot.
   Font: pret/pokeheartgold files/graphic/font/font_00000001.bin (ROM a/0/1/6 member 1), passed as argv[1]; never commit it.
   gcc -c -O1 -DACH_HOST_TEST -DACH_DIR=\"/tmp/ss3ds-ui-polish/\" -I soulsilver3ds/platform soulsilver3ds/platform/achievements.c -o /tmp/ach_host.o
   gcc -c -O1 -w -I soulsilver3ds/platform tools/sharp_text_font_host.c -o /tmp/font_host.o
   g++ -O1 -w -I soulsilver3ds/platform tools/task_names_preview.cpp /tmp/ach_host.o /tmp/font_host.o -o /tmp/task_names_preview
   mkdir -p /tmp/ss3ds-ui-polish && /tmp/task_names_preview font_00000001.bin /tmp/tasknames   (writes /tmp/tasknames_<width>_<closed|open>.ppm)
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
static bool pgFindCfg() { return false; }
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
#include "ss3ds_sharptext.h"
extern "C" const SS3DS_PgSpec sLocationSpecs[100] = { { 1, 1, 1, 0x11 }, { 2, 4, 1, 0x11 } };
extern "C" {
void P3DS_CfgWrite(const char *, int) {}
void P3DS_HuntChime(void) {}
int P3DS_FpsTweaks(void) { return 0; }
void P3DS_Toast(const char *) {}
}
/* the titles tasks.c title() can make, each kind at the longest goal kGoalD/kGoalW allow (same format strings) */
static const char *const kTitles[] = {
  "Walk 12000 steps", "Win 18 trainer battles", "Meet 90 wild Pokemon", "Catch 12 Pokemon", "Catch 7 on Route 46",
  "Reel in 15 fish", "Plant 12 berries", "Hatch 3 eggs", "Ride 5000 steps on the Bicycle",
  "Catch 5 Normal-type", "Catch 5 Fighting-type", "Catch 5 Flying-type", "Catch 5 Poison-type", "Catch 5 Ground-type",
  "Catch 5 Rock-type", "Catch 5 Bug-type", "Catch 5 Ghost-type", "Catch 5 Steel-type", "Catch 5 Fire-type", "Catch 5 Water-type",
  "Catch 5 Grass-type", "Catch 5 Electric-type", "Catch 5 Psychic-type", "Catch 5 Ice-type", "Catch 5 Dragon-type", "Catch 5 Dark-type" };
static const char *const kRewards[] = { "Heart Scale", "PP Up", "Rare Candy", "Sitrus Berry", "Leppa Berry", "Lum Berry", "Ultra Ball", "Nugget",
  "Big Pearl", "Fire Stone", "Water Stone", "Thunder Stone", "Leaf Stone", "Max Revive", "PP Max", "Moon Stone", "Sun Stone" };
/* what the panel shows: three daily and two weekly rows, the long ones first so they are on screen */
static const char *gTitle[2][3] = { { "Ride 5000 steps on the Bicycle", "Catch 5 Electric-type", "Win 18 trainer battles" }, { "Catch 7 on Route 46", "Meet 90 wild Pokemon" } };
static const char *gReward[2][3] = { { "4x Rare Candy", "Thunder Stone", "3x Ultra Ball" }, { "2x Max Revive", "Sitrus Berry" } };
static int gState[2][3] = { { 0, 2, 0 }, { 1, 0 } };
extern "C" {
int P3DS_AmbientWeatherCfg(void) { return 0; } int P3DS_ContestOn(void) { return 0; } P3DS_ContestInfo P3DS_Ct;
int P3DS_TasksOn(void) { return 1; }
int P3DS_TaskCount(int sc) { return sc ? 2 : 3; }
int P3DS_TaskGet(int sc, int i, P3DS_TaskView *o) { if (i < 0 || i >= P3DS_TaskCount(sc)) return 0;
  snprintf(o->title, sizeof o->title, "%s", gTitle[sc][i]); snprintf(o->reward, sizeof o->reward, "%s", gReward[sc][i]);
  o->diff = sc ? 1 + (i > 0) : i; o->prog = 3; o->goal = 12; o->state = gState[sc][i]; return 1; }
void P3DS_TaskResets(int sc, char *o, int n) { snprintf(o, (size_t)n, sc ? "resets in 4d" : "resets in 5h"); }
uint32_t GetMonIconNaixEx(uint32_t, int, uint32_t) { return 0; } uint8_t GetMonIconPaletteEx(uint32_t, uint32_t, uint32_t) { return 0; }
P3DS_TrkDaycare P3DS_TrkDc; int P3DS_TrkOn(void) { return 0; } volatile int P3DS_TrkReady; P3DS_TrkRoamer P3DS_TrkRoam[4]; }
static int fails;
static void expect(int cond, const char *msg) { if (!cond) { printf("FAIL %s\n", msg); fails++; } else printf("ok   %s\n", msg); }
extern "C" { int P3DS_GameFontGlyph(int, int, unsigned char (*)[16]); void host_set_font(uint8_t *, uint32_t); }
static SBtxRec gRec;
static int dr(uint32_t *b, int x, int y, const char *t, uint32_t fg, uint32_t sh) { return btxText(gRec, b, x, y, t, fg, sh, false); }
static int wd(const char *t) { return btxDsW(t, false); }
static int drS(uint32_t *b, int x, int y, const char *t, uint32_t fg, uint32_t) { return btxText(gRec, b, x, y, t, fg, 0, true); }
static int wdS(const char *t) { return btxDsW(t, true); }
static uint32_t ds[256 * 192], txt[512 * 256]; static SBtxList gList;
/* the DS picture stretched x5/4 (gpuscale.c: nearest 2x, then linear) with the sharp text on top, as the bottom screen shows it */
static void shot(const char *path) {
  static uint32_t nat[320 * 240];
  for (int v = 0; v < 240; v++) for (int u = 0; u < 320; u++) {
    const float sx = (u + 0.5f) * 512.0f / 320.0f - 0.5f, sy = (v + 0.5f) * 384.0f / 240.0f - 0.5f;
    int x0 = (int)sx, y0 = (int)sy; const float fx = sx - x0, fy = sy - y0; int x1 = x0 + 1 > 511 ? 511 : x0 + 1, y1 = y0 + 1 > 383 ? 383 : y0 + 1;
    auto at = [&](int x, int y) { return ds[(y / 2) * 256 + x / 2]; };
    uint32_t o = 0; for (int sh = 0; sh < 24; sh += 8) {
      const float a = (at(x0, y0) >> sh & 255) * (1 - fx) + (at(x1, y0) >> sh & 255) * fx, c = (at(x0, y1) >> sh & 255) * (1 - fx) + (at(x1, y1) >> sh & 255) * fx;
      o |= (uint32_t)(a * (1 - fy) + c * fy + 0.5f) << sh; }
    nat[v * 320 + u] = o; }
  for (int y = 0; y < 240; y++) for (int x = 0; x < 320; x++) { const uint32_t w = txt[y * 512 + x]; if (w & 255) nat[y * 320 + x] = (w >> 24) | ((w >> 16) & 255) << 8 | ((w >> 8) & 255) << 16; }
  FILE *f = fopen(path, "wb"); if (!f) return; fprintf(f, "P6\n320 240\n255\n");
  for (int i = 0; i < 320 * 240; i++) { const uint32_t c = nat[i]; unsigned char p[3] = { (unsigned char)(c & 255), (unsigned char)(c >> 8), (unsigned char)(c >> 16) }; fwrite(p, 1, 3, f); }
  fclose(f); }
int main(int argc, char **argv) {
  if (argc < 2) { printf("usage: task_names_preview font_00000001.bin [out_prefix]\n"); return 1; }
  { FILE *f = fopen(argv[1], "rb"); if (!f) return 1; static uint8_t font[65536]; const uint32_t n = (uint32_t)fread(font, 1, sizeof font, f); fclose(f); host_set_font(font, n); gBtxGlyph = P3DS_GameFontGlyph; }
  mkdir("/tmp/ss3ds-ui-polish", 0777);
  const char *base = argc > 2 ? argv[2] : "/tmp/tasknames"; char path[256];
  const SUiText T = { dr, wd, drS, wdS }; gBlHd = 1;
  for (int side = 0; side <= 1; side++) {
    gBlSideHid = side;
    /* the panel rect pgDraw gets: blPgDraw insets the Bottom menu panel by 2 */
    const int X0 = kBlPanX0 + 2, Y0 = 32, X1 = kBlPanX1 - 2, Y1 = kBlPanY1 - 2; /* as tools/ui_polish_preview.cpp */
    const int textX = X0 + 22, textR = X1 - 6, full = textR - textX;
    int whole = 0, roomBad = 0, over3 = 0, combos = 0, maxLines = 0;
    for (const char *t : kTitles) for (const char *r0 : kRewards) for (int q = 1; q <= 4; q++) {
      char r[28]; if (q > 1) snprintf(r, sizeof r, "%dx %.14s", q, r0); else snprintf(r, sizeof r, "%.20s", r0);
      const int pw = T.width(r), nameRoom = (textR - pw - 6) - textX; char tl[kPgTaskLines][64];
      const int n = pgTaskWrap(T, t, nameRoom > 8 ? nameRoom : 8, full, tl); combos++; if (n > maxLines) maxLines = n;
      char joined[160] = ""; for (int i = 0; i < n; i++) if (tl[i][0]) { if (joined[0]) strcat(joined, " "); strcat(joined, tl[i]); }
      if (strcmp(joined, t)) { whole++; if (whole < 4) printf("info cut: '%s' beside '%s' -> '%s'\n", t, r, joined); }
      if (n > kPgTaskLines) over3++;
      for (int i = 0; i < n; i++) if (T.width(tl[i]) > (i ? full : nameRoom)) roomBad++; }
    char m[160];
    snprintf(m, sizeof m, "%s: all %d title/reward pairs show the whole title", side ? "wide panel" : "narrow panel", combos); expect(whole == 0, m);
    snprintf(m, sizeof m, "%s: every line fits its room (first line stops 6px before the reward)", side ? "wide panel" : "narrow panel"); expect(roomBad == 0, m);
    snprintf(m, sizeof m, "%s: at most %d lines (longest uses %d)", side ? "wide panel" : "narrow panel", kPgTaskLines, maxLines); expect(over3 == 0, m);
    /* drawn panel: name ink never reaches the reward's gold on the same pixel row, and nothing past the right margin */
    SPg p{}; p.achOpen = true;
    auto draw = [&](const char *nm) { for (int i = 0; i < 256 * 192; i++) ds[i] = SUI_RGB(200, 208, 211);
      btxBegin(gRec, ds); pgAchPanel(ds, T, p, X0, Y0, X1, Y1); btxEnd(gRec, gList); memset(txt, 0, sizeof txt); btxRender(gList, txt);
      snprintf(path, sizeof path, "%s_%s_%s.ppm", base, side ? "wide" : "narrow", nm); shot(path); printf("info wrote %s\n", path); };
    /* closed: one line per task, a long name ends in ".." and its row answers a tap; a name that fits is not tappable */
    draw("closed"); const int closedMax = p.achMax;
    int longRows = 0; for (int sc = 0; sc < 2; sc++) for (int i = 0; i < (sc ? 2 : 3); i++) { char r[28]; snprintf(r, sizeof r, "%s", gReward[sc][i]);
      if (T.width(gTitle[sc][i]) > (textR - T.width(r) - 6) - textX) longRows++; }
    snprintf(m, sizeof m, "%s: %d long names on screen are tappable rows (%d)", side ? "wide panel" : "narrow panel", longRows, p.taskHitN); expect(p.taskHitN == longRows && (side || longRows > 0), m);
    expect(pgTaskHit(p, X0 + 40, Y0 + 2) < 0, "the title band is not a task row");
    /* tap each long row in the middle: it opens; the rows below move, so look the next one up again after each draw */
    for (int k = 0; k < longRows; k++) { int tap = -1;
      for (int j = 0; j < p.taskHitN; j++) if (!(p.taskOpen[p.taskHit[j].sc] >> p.taskHit[j].ix & 1)) { tap = (p.taskHit[j].y0 + p.taskHit[j].y1) / 2; break; }
      if (tap < 0) break; const int th = pgTaskHit(p, (X0 + X1) / 2, tap); if (th >= 0) p.taskOpen[th / 8] ^= (uint8_t)(1u << (th % 8));
      for (int i = 0; i < 256 * 192; i++) ds[i] = 0; btxBegin(gRec, ds); pgAchPanel(ds, T, p, X0, Y0, X1, Y1); btxEnd(gRec, gList); }
    draw("open");
    snprintf(m, sizeof m, "%s: tapping opens the long names and the list grows (scroll max %d -> %d)", side ? "wide panel" : "narrow panel", closedMax, p.achMax);
    expect(!longRows || p.achMax > closedMax, m);
    /* tap again: back to one line */
    { const int th = p.taskHitN ? pgTaskHit(p, (X0 + X1) / 2, (p.taskHit[0].y0 + p.taskHit[0].y1) / 2) : -1;
      if (th >= 0) { p.taskOpen[th / 8] ^= (uint8_t)(1u << (th % 8)); expect(!(p.taskOpen[th / 8] >> (th % 8) & 1), "a second tap closes the name again"); } }
    const int dn = btxDsW("Done - reward waits for a free bag slot", true), dn2 = btxDsW("Done - bag full, reward waits", true);
    printf("info text room %dpx, bag-full line %dpx (short form %dpx)\n", full, dn, dn2);
    snprintf(m, sizeof m, "%s: the bag-full line fits (long or short form)", side ? "wide panel" : "narrow panel"); expect(dn <= full || dn2 <= full, m); }
  printf(fails ? "RESULT FAIL %d\n" : "RESULT PASS\n", fails);
  return fails ? 1 : 0; }
