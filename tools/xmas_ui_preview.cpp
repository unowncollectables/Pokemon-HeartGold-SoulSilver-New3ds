/* Layout check for the TREE tab (Christmas 2026). A plain 6x11 stand-in font, no ROM; this is NOT a runtime screenshot.
   gcc -c -O1 -DACH_HOST_TEST -DACH_DIR=\"/tmp/ss3ds-ui-polish/\" -I soulsilver3ds/platform soulsilver3ds/platform/achievements.c -o /tmp/ach_host.o
   gcc -c -O1 -w -I soulsilver3ds/platform tools/sharp_text_font_host.c -o /tmp/font_host.o
   gcc -c -O1 -I soulsilver3ds/platform soulsilver3ds/platform/xmas.c -o /tmp/xmas_host.o
   python3 tools/xmas_art/font_stub.py /tmp/xt_font.h
   g++ -O1 -w -I /tmp -I soulsilver3ds/platform tools/xmas_ui_preview.cpp /tmp/ach_host.o /tmp/font_host.o /tmp/xmas_host.o -o /tmp/xmas_ui
   /tmp/xmas_ui /tmp/xmas_ui   (writes /tmp/xmas_ui_<count>.ppm) */
#define main dexnav_main
#include "dexnav_preview.cpp"
#undef main
#include "xt_font.h"
static int fdr(uint32_t *b, int x, int y, const char *t, uint32_t fg, int adv) { int n = 0; for (; t[n]; n++) for (int r = 0; r < 11; r++) for (int c = 0; c < 6; c++) if (kXtFont[(unsigned char)t[n] - 32][r] >> (5 - c) & 1) suiPx(b, x + n * adv + c, y + r, fg); return n * adv; }
static void ppm(const char *path, const uint32_t *b, int w, int h, int stride) {
  FILE *f = fopen(path, "wb"); if (!f) return; fprintf(f, "P6\n%d %d\n255\n", w, h);
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { uint32_t c = b[y * stride + x]; unsigned char p[3] = { (unsigned char)c, (unsigned char)(c >> 8), (unsigned char)(c >> 16) }; fwrite(p, 1, 3, f); }
  fclose(f); }
static XmasView host; static int hostOn = 1;
extern "C" int P3DS_XmasViewGet(XmasView *v) { *v = host; return hostOn; }
static int maxR; /* right-most text pixel */
static int tdr(uint32_t *b, int x, int y, const char *t, uint32_t fg, uint32_t) { const int w = fdr(b, x, y, t, fg, 6); if (x + w > maxR) maxR = x + w; return w; }
static int tw(const char *t) { return 6 * (int)strlen(t); }
static int twS(const char *t) { return 5 * (int)strlen(t); }
static int tdrS(uint32_t *b, int x, int y, const char *t, uint32_t fg, uint32_t) { const int w = fdr(b, x, y, t, fg, 5); if (x + w > maxR) maxR = x + w; return w; }
int main(int argc, char **argv) {
  if (argc < 2) return 1;
  const SUiText T = { tdr, tw, tdrS, twS }; const unsigned N = 72;
  const unsigned cs[] = { 0, 1, 17, 18, 36, 54, 71, 72 };
  hostOn = 0; xtFrame(); expect(pxNTab() == 5 && !pxIsTree(5), "not joined: no TREE tab");
  hostOn = 1; host.total = N; xtFrame(); expect(pxNTab() == 6 && pxIsTree(5) && !pxIsBreed(5) && !strcmp(kPxTabs[5], "TREE"), "joined: TREE is the sixth tab");
  int prev = -1;
  for (unsigned i = 0; i < sizeof cs / sizeof cs[0]; i++) { const unsigned c = cs[i];
    host.count = c; host.percent = Xmas_Percent(c, N); host.earned = Xmas_MilestoneCount(c, N); host.paid = c == 54 ? 1 : host.earned; host.outfits = 3 | (host.earned & 2 ? 4 : 0) | (host.earned & 8 ? 8 : 0);
    xtFrame(); gPx.pane = 5; maxR = 0;
    for (uint32_t &p : ds) p = SUI_RGB(200, 208, 211);
    pxBar(ds, T, kBlPanX0, kBlPanY0, kBlPanX1, "Goldenrod City"); pxPaneDraw(ds, T, kBlPanX0, kBlPanY0 + 17, kBlPanX1, kBlPanY1);
    const int n = xtSlots(c, N); expect(n >= prev && (n == kXtSlots) == (c == N) && (n == 0) == (c == 0), "baubles grow with the count and fill the tree only at the end"); prev = n;
    expect(maxR <= kBlPanX1 - 6, "text stays inside the cards");
    bool in = true; for (int y = 0; y < 192; y++) for (int x = kBlPanX1; x < 256; x++) if (ds[y * 256 + x] != SUI_RGB(200, 208, 211)) in = false; expect(in, "nothing is drawn over the side column");
    char p[300]; snprintf(p, sizeof p, "%s_%u.ppm", argv[1], c); ppm(p, ds, 192, 192, 256); }
  return fails ? 1 : 0; }
