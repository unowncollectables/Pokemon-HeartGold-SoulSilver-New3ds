/* Layout check for the Christmas tree page, composed like the 3DS does it (compose() of dexnav_preview.cpp: tabs, column, sharp text).
   With the game font (ROM a/0/1/6 member 1) as second argument the text is the real one; without it a stand-in font. NOT a runtime screenshot.
   gcc -c -O1 -DACH_HOST_TEST -DACH_DIR=\"/tmp/ss3ds-ui-polish/\" -I soulsilver3ds/platform soulsilver3ds/platform/achievements.c -o /tmp/ach_host.o
   gcc -c -O1 -w -I soulsilver3ds/platform tools/sharp_text_font_host.c -o /tmp/font_host.o
   gcc -c -O1 -I soulsilver3ds/platform soulsilver3ds/platform/xmas.c -o /tmp/xmas_host.o
   python3 tools/xmas_art/font_stub.py /tmp/xt_font.h
   g++ -O1 -w -I /tmp -I soulsilver3ds/platform tools/xmas_ui_preview.cpp /tmp/ach_host.o /tmp/font_host.o /tmp/xmas_host.o -o /tmp/xmas_ui
   /tmp/xmas_ui /tmp/xmas_ui [font.bin]   (writes /tmp/xmas_ui_<count>.ppm) */
#define main dexnav_main
#define brCfg brCfgOff
#include "dexnav_preview.cpp"
#undef main
#include "xt_font.h"
static XmasView host; static int hostOn;
extern "C" int P3DS_XmasViewGet(XmasView *v) { *v = host; return hostOn; }
static int stubGlyph(int, int c, unsigned char (*o)[16]) { memset(o, 0, 16 * 16); if (c < 32 || c > 126) return 6; for (int y = 0; y < 11; y++) for (int x = 0; x < 6; x++) o[y + 2][x] = kXtFont[c - 32][y] >> (5 - x) & 1; return 6; }
int main(int argc, char **argv) {
  if (argc < 2) return 1;
  if (argc > 2) { FILE *f = fopen(argv[2], "rb"); if (!f) return 1; static uint8_t font[65536]; const uint32_t n = (uint32_t)fread(font, 1, sizeof font, f); fclose(f); host_set_font(font, n); gBtxGlyph = P3DS_GameFontGlyph; }
  else gBtxGlyph = stubGlyph;
  const SUiText T = { dr, wd, drS, wdS }; gBlHd = 1; const unsigned N = 68;
  static SMm m; mmUpdate(m, 1, 10, 10, 5, 5, 1, 1, "Goldenrod City", 1);
  gPg.decoded = true; for (int i = 0; i < kPgW * kPgH; i++) gPg.img[i] = (i / kPgW / 8 + i % kPgW / 8) & 1 ? SUI_RGB(120, 180, 110) : SUI_RGB(110, 170, 104);
  hostWeather = 1; char p[300]; hostOn = 0; xtFrame(gPg); snprintf(p, sizeof p, "%s_off.ppm", argv[1]); compose(p, T, m, 0, 0, 0, 0); expect(gPg.xtX1 == 0, "not joined: no tree chip");
  hostOn = 1; host.total = N; host.outfits = 3; xtFrame(gPg); snprintf(p, sizeof p, "%s_map.ppm", argv[1]); compose(p, T, m, 0, 0, 0, 0);
  expect(gPg.xtX1 - gPg.xtX0 == 16 && gPg.xtX1 < gPg.achX0 && gPg.wxX1 > 0 && gPg.xtX0 > gPg.wxX1, "the chip sits between WX and the folder without touching either");
  gPg.xtOpen = true; int prev = -1; const unsigned cs[] = { 0, 1, 16, 17, 33, 34, 50, 51, 67, 68 };
  for (unsigned c : cs) { host.count = c; host.percent = c == N ? 100 : c * 100 / N; host.earned = (4 * c >= N) | (2 * c >= N) << 1 | (4 * c >= 3 * N) << 2 | (c == N) << 3; host.paid = c == 54 ? 1 : host.earned; host.outfits = 3 | (host.earned & 2 ? 4 : 0) | (host.earned & 8 ? 8 : 0);
    xtFrame(gPg); const int n = xtSlots(c, N); expect(n >= prev && (n == kXtSlots) == (c == N) && (n == 0) == (c == 0), "baubles grow with the count and fill the tree only at the end"); prev = n;
    snprintf(p, sizeof p, "%s_%u.ppm", argv[1], c); compose(p, T, m, 0, 0, 0, 0);
    printf("info %u: %d strings drawn, %d of them sharp\n", c, gRec.n, gList.n); }
  host.outfits = 14; gXtTap = true; for (int w = 1; w <= 3; w++) { host.outfitActive = w; xtFrame(gPg); snprintf(p, sizeof p, "%s_worn%d.ppm", argv[1], w); compose(p, T, m, 0, 0, 0, 0); }
  /* Valentine's: 14 hearts, two items, three outfits */
  host = XmasView(); host.ev = EV_VALENTINE; host.total = 14; gXtTap = false; prev = -1;
  for (unsigned c : { 0u, 1u, 4u, 7u, 11u, 13u, 14u }) { host.count = c; host.percent = Xmas_Percent(c, 14); host.earned = Xmas_MilestoneCount(c, 14); host.paid = host.earned & 5; host.outfits = 3 | (host.earned & 2 ? 4 : 0) | (host.earned & 8 ? 8 : 0); host.outfitActive = c == 14 ? 3 : c >= 7 ? 1 : 0;
    xtFrame(gPg); snprintf(p, sizeof p, "%s_val%u.ppm", argv[1], c); compose(p, T, m, 0, 0, 0, 0); printf("info valentine %u: %d strings drawn, %d of them sharp\n", c, gRec.n, gList.n); }
  expect(gXtRow[2][0] >= 0, "the outfits can be tapped");
  struct { int ev; unsigned n; const char *name; } more[] = { { EV_EASTER, 18, "eas" }, { EV_HALLOWEEN, 13, "hal" }, { EV_NOEL, 68, "noel" } };
  for (auto &e : more) { host = XmasView(); host.ev = e.ev; host.total = e.n; for (unsigned c : { 0u, 1u, (e.n + 1) / 2, e.n - 1, e.n }) { host.count = c; host.percent = Xmas_Percent(c, e.n); host.earned = Xmas_MilestoneCount(c, e.n); host.paid = host.earned & 5;
      host.outfits = 3 | (host.earned & 2 ? 4 : 0) | (host.earned & 8 ? 8 : 0); host.outfitActive = c == e.n ? 3 : 1; xtFrame(gPg); snprintf(p, sizeof p, "%s_%s%u.ppm", argv[1], e.name, c); compose(p, T, m, 0, 0, 0, 0); } }
  host.ev = EV_VALENTINE; host.total = 14; xtFrame(gPg);
  gPg.xtOpen = false; snprintf(p, sizeof p, "%s_valmap.ppm", argv[1]); compose(p, T, m, 0, 0, 0, 0); gPg.xtOpen = true;
  hostOn = 0; xtFrame(gPg); expect(!gPg.xtOpen, "turned off in Settings: the page closes");
  return fails ? 1 : 0; }
