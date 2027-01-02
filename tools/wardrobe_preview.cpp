/* The wardrobe screen on a PC: the page's own drawing code (ss3ds_wardrobe_ui.h) over the real port side (xmas_bridge.c), composed like the 3DS does it.
   NOT a runtime screenshot. tools/wardrobe_preview.sh builds and runs it. With the game font (ROM a/0/1/6 member 1) as third argument the text is the real
   one; without it a stand-in font. The player's own clothes come from the ROM at run time, so here a plain blue figure stands in for them.
   usage: wardrobe_preview <output prefix> <closet directory with / at the end> [font.bin] */
#define main dexnav_main
#define brCfg brCfgOff
#include "dexnav_preview.cpp"
#undef main
#include "xt_font.h"
extern "C" { int P3DS_XmasBind(unsigned b, unsigned ot); int P3DS_WardrobeUi(int open); int P3DS_WardrobeUiKeys(unsigned k); void P3DS_XmasOutfitApply(unsigned mid, unsigned char *buf, unsigned size); }
static int stubGlyph(int, int c, unsigned char (*o)[16]) { memset(o, 0, 16 * 16); if (c < 32 || c > 126) return 6; for (int y = 0; y < 11; y++) for (int x = 0; x < 6; x++) o[y + 2][x] = kXtFont[c - 32][y] >> (5 - x) & 1; return 6; }
/* an avatar file with 16 pictures like the game's: the figure of an outfit, all in blues */
static unsigned char file[40000];
static void w16(unsigned o, unsigned v) { file[o] = v & 255; file[o + 1] = v >> 8; }
static void stock(int girl) {
  const int nf = 16; const unsigned d = 0x3C + 12 + 4 * nf; memset(file, 0, sizeof file); memcpy(file, "TEX0", 4); w16(0x0E, 0x3C); w16(0x14, 0x1000); w16(0x34, 0x800); w16(0x38, 0x900); file[0x3D] = nf; w16(d, 8);
  for (int i = 0; i < nf; i++) { w16(d + 4 + 8 * i, 64 * i); sprintf((char *)file + d + 4 + 8 * nf + 16 * i, "a.%d", i + 1); } file[0x801] = 1; w16(0x810, 4);
  for (int v = 1; v < 4; v++) w16(0x900 + 2 * v, v == 1 ? 7 | 9 << 5 | 16 << 10 : v == 2 ? 13 | 18 << 5 | 26 << 10 : 20 | 25 << 5 | 30 << 10);
  for (int f = 1; f <= nf; f++) { unsigned short px[1024]; P3DS_WardrobeSprite(EV_EASTER, 2, girl, f, px);
    for (int i = 0; i < 1024; i++) { const int l = px[i] ? (px[i] & 31) + (px[i] >> 5 & 31) + (px[i] >> 10 & 31) : 0, v = !px[i] ? 0 : l < 24 ? 1 : l < 54 ? 2 : 3; file[0x1000 + 512 * (f - 1) + i / 2] |= v << (i & 1) * 4; } }
  P3DS_XmasOutfitApply(69 + girl, file, sizeof file); }
static int key(unsigned k, int frames = 30) { int r = P3DS_WardrobeUiKeys(k), last = r; for (int i = 0; i < frames; i++) { xwFrame(true); last = P3DS_WardrobeUiKeys(0); if ((last & 15) >= 2) break; } return (last & 15) >= 2 ? last : r; }
int main(int argc, char **argv) {
  if (argc < 3) return 1;
  if (argc > 3) { FILE *f = fopen(argv[3], "rb"); if (!f) return 1; static uint8_t font[65536]; const uint32_t n = (uint32_t)fread(font, 1, sizeof font, f); fclose(f); host_set_font(font, n); gBtxGlyph = P3DS_GameFontGlyph; }
  else gBtxGlyph = stubGlyph;
  const SUiText T = { dr, wd, drS, wdS }; gBlHd = 1; char p[300]; int side = 0, top = 0;
  static SMm m; mmUpdate(m, 1, 10, 10, 5, 5, 1, 1, "Goldenrod City", 1);
  gPg.decoded = true; for (int i = 0; i < kPgW * kPgH; i++) gPg.img[i] = (i / kPgW / 8 + i % kPgW / 8) & 1 ? SUI_RGB(120, 180, 110) : SUI_RGB(110, 170, 104);
  auto shot = [&](const char *n) { snprintf(p, sizeof p, "%s_%s.ppm", argv[1], n); compose(p, T, m, side, top, side ? kBlSideShiftN : 0, top ? kBlTopSlideN : 0); };
  XmasCloset c; memset(&c, 0, sizeof c); c.binding = 9; c.have[EV_XMAS] = c.have[EV_VALENTINE] = c.have[EV_EASTER] = c.have[EV_HALLOWEEN] = 14; expect(Xmas_ClosetSave(&c, argv[2]) == 1, "the test closet is written"); P3DS_XmasBind(9, 9);
  xwFrame(true); expect(!gXwOn, "closed until the game opens it"); shot("before");
  for (int girl = 0; girl < 2; girl++) { P3DS_PgGender = girl; stock(girl);
    expect(P3DS_WardrobeUi(1) == 13, "normal clothes and twelve outfits"); expect((P3DS_WardrobeUiKeys(0) & 15) == 0, "nothing counts before the page was drawn"); xwFrame(true); expect(gXwOn, "the page opens"); snprintf(p, sizeof p, "%d_0", girl); { char q[16]; snprintf(q, sizeof q, "%d_0", girl); shot(q); } key(0, 2);
    for (int i = 1; i < 13; i++) { char q[16]; snprintf(q, sizeof q, "%d_%d", girl, i); expect((key(XW_KEY_RIGHT) & 15) == 1 && gXw.cur == i, "right: the next outfit"); shot(q); }
    { int r = P3DS_WardrobeUiKeys(XW_KEY_LEFT); for (int i = 0; i < 6; i++) { P3DS_WardrobeUiKeys(0); xwFrame(true); } expect(r == 0x11, "a sound with every step"); shot(girl ? "1_turn" : "0_turn"); }
    { int r = P3DS_WardrobeUiKeys(XW_KEY_A); expect(r == 0x21, "A puts it on"); for (int i = 0; i < 12; i++) { P3DS_WardrobeUiKeys(0); xwFrame(true); } shot(girl ? "1_on" : "0_on"); for (int i = 0; i < 40 && (r & 15) == 1; i++) { r = P3DS_WardrobeUiKeys(0); xwFrame(true); } expect((r & 15) == 2, "after the twirl the map is loaded again"); xwFrame(true); expect(!gXwOn, "and the page closes"); }
    P3DS_WardrobeUi(1); xwFrame(true); P3DS_WardrobeUiKeys(0); shot(girl ? "1_worn" : "0_worn"); expect(gXw.cur == 11 && gXw.worn == 11, "it opens at the clothes that are on");
    xwFrame(true); P3DS_WardrobeUiKeys(0);
    /* the pen: every button does what its key does */
    auto tap = [&](int i) { xwTap((gXwBtn[i][0] + gXwBtn[i][2]) / 2, (gXwBtn[i][1] + gXwBtn[i][3]) / 2, (gXwBtn[i][0] + gXwBtn[i][2]) / 2); return key(0, 3); };
    tap(0); expect(gXw.cur == 10, "pen on the left arrow"); tap(1); tap(1); expect(gXw.cur == 12, "pen on the right arrow"); xwTap(120, 80, 60); key(0, 3); expect(gXw.cur == 0, "a stroke to the left: the next one, round to the first");
    expect((tap(3) & 15) == 3 || !gXw.on, "pen on Close"); xwFrame(true);
    /* put the normal clothes back for the next one */
    P3DS_WardrobeUi(1); xwFrame(true); shot("x"); xwFrame(true); P3DS_WardrobeUiKeys(0); while (gXw.cur != 0) key(XW_KEY_RIGHT, 2); P3DS_WardrobeUiKeys(XW_KEY_A); for (int i = 0; i < 40; i++) P3DS_WardrobeUiKeys(0); xwFrame(true); }
  /* other shapes of the panel: side column away, tabs away, both; one outfit only; no picture of the normal clothes */
  for (int k = 1; k < 4; k++) { side = k & 1; top = k >> 1; P3DS_WardrobeUi(1); xwFrame(true); shot("x"); xwFrame(true); P3DS_WardrobeUiKeys(0); key(XW_KEY_RIGHT); shot(k == 1 ? "wide" : k == 2 ? "tall" : "big"); for (int i = 0; i < 4; i++) expect(gXwBtn[i][0] >= kBlPanX0 && gXwBtn[i][2] <= kBlPanX1 && gXwBtn[i][3] <= kBlPanY1, "the buttons are on the panel"); P3DS_WardrobeUiKeys(XW_KEY_B); xwFrame(true); }
  side = top = 0; memset(c.have, 0, sizeof c.have); c.have[EV_XMAS] = 2; c.binding = 10; Xmas_ClosetSave(&c, argv[2]); P3DS_XmasBind(10, 10); P3DS_PgGender = 0;
  expect(P3DS_WardrobeUi(1) == 2, "one outfit and the normal clothes"); xwFrame(true); shot("two"); P3DS_WardrobeUi(0); xwFrame(true); expect(!gXwOn, "the game closes it");
  c.have[EV_XMAS] = 0; c.binding = 11; Xmas_ClosetSave(&c, argv[2]); P3DS_XmasBind(11, 11); expect(P3DS_WardrobeUi(1) == 0, "nothing earned: no page");
  printf("%d failed\n", fails); return fails != 0; }
