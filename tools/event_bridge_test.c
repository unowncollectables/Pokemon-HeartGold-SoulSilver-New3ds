/* Host test of platform/xmas_bridge.c, the part that decides which event runs (tools/event_check.sh builds it with a stub 3ds.h).
 * A "boot" is a new process on the console; here the statics are reset by binding another trainer first. */
#include "xmas.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "ss3ds_xmas_outfits.h"
#include "ss3ds_val_outfits.h"
#include "ss3ds_eas_outfits.h"
#include "ss3ds_hal_outfits.h"
static int fails, checks, cfg = 1; static time_t clk;
#define CK(c) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
time_t time(time_t *t) { if (t) *t = clk; return clk; }
void PSPNativeMemLog(const char *f, ...) { (void)f; }
int P3DS_CfgInt(const char *k, int d) { (void)k; (void)d; return cfg; }
int P3DS_EvInHunt(unsigned id); const char *P3DS_EvText(int id); int P3DS_EvGift(int c, unsigned short *o); int P3DS_EvReward(int ms, int *i, int *q, const char **m); int P3DS_EvCurrent(void);
int P3DS_XmasBind(unsigned b, unsigned ot); int P3DS_XmasOffer(void); int P3DS_XmasBegin(int c, unsigned pid, unsigned ot); void P3DS_XmasGranted(void); void P3DS_XmasNoteSave(void); void P3DS_XmasSaveDone(void);
int P3DS_XmasEnrolled(void); int P3DS_XmasCollect(unsigned id, unsigned n); unsigned P3DS_XmasCount(unsigned n); int P3DS_XmasRewardPending(int *ms); void P3DS_XmasRewardGranted(int ms);
int P3DS_XmasIsGift(unsigned pid, unsigned ot); int P3DS_XmasDecoOn(void); const unsigned short *P3DS_XmasDecoRects(int p, int *n, int *h); int P3DS_XmasNeedReconcile(unsigned *p, unsigned *o); void P3DS_XmasReconcile(int f);
/* hook 0349 */
static int active(unsigned id) { return id < 72 && id != 29 && id != 50 && id != 70 && id != 71 && P3DS_EvInHunt(id); }
int SS3DS_XmasOrnSlots(void) { return 72; }
int SS3DS_XmasOrnActive(unsigned id) { return active(id); }
int SS3DS_XmasOrnTotal(void) { int i, n = 0; for (i = 0; i < 72; i++) n += active((unsigned)i); return n; }
static void day(int y, int m, int d) { struct tm t; memset(&t, 0, sizeof t); t.tm_year = y - 1900; t.tm_mon = m - 1; t.tm_mday = d; t.tm_hour = 12; clk = timegm(&t); }
static int boot(int y, int m, int d) { day(y, m, d); P3DS_XmasBind(0xFFFF, 0xFFFF); return P3DS_XmasBind(5, 77); }
static void save(void) { P3DS_XmasNoteSave(); P3DS_XmasSaveDone(); }
static void deco(int want) { int i, n, h, on = 0; for (i = 0; i < 128; i++) on = P3DS_XmasDecoOn(); CK(on == want); CK((P3DS_XmasDecoRects(0, &n, &h) != 0) == want); if (want) CK(n > 0 && h == 48 && P3DS_XmasDecoRects(1, &n, &h) && h == 12); }
/* a little avatar file: a TEX0 block with one 32x32 texture per frame ("a.1", "a.2", ...) and one palette */
int P3DS_XmasToggleOutfit(int out); void P3DS_XmasOutfitApply(unsigned mid, unsigned char *buf, unsigned size);
static unsigned char file[40000];
static void w16(unsigned o, unsigned v) { file[o] = v & 255; file[o + 1] = v >> 8; }
static void blank(int nf) { int i; const unsigned d = 0x3C + 12 + 4 * nf; memset(file, 0, sizeof file); memcpy(file, "TEX0", 4); w16(0x0E, 0x3C); w16(0x14, 0x1000); w16(0x34, 0x800); w16(0x38, 0x900);
  file[0x3D] = nf; w16(d, 8); for (i = 0; i < nf; i++) { w16(d + 4 + 8 * i, 64 * i); sprintf((char *)file + d + 4 + 8 * nf + 16 * i, "a.%d", i + 1); } file[0x801] = 1; w16(0x810, 4); }
static int wears(const XoEntry *e) { int i, k, px = 0, bad = 0; const unsigned char *r = e->pix; for (i = 0; i < 16; i++) bad += (file[0x900 + 2 * i] | file[0x901 + 2 * i] << 8) != e->pal[i];
  for (i = 0; i < e->nfr; i++) for (px = 0; px < 1024; r += 2) for (k = 0; k < r[0]; k++, px++) bad += (file[0x1000 + 512 * i + px / 2] >> (px & 1) * 4 & 15) != r[1]; return !bad; }
static void clothes(const XoEntry *t, int n) { int o, i, seen = 0; for (o = 1; o <= 3; o++) { CK(P3DS_XmasToggleOutfit(o) == o); for (i = 0; i < n; i++) if (t[i].outfit == o) { blank(t[i].nfr); P3DS_XmasOutfitApply(t[i].mid, file, sizeof file); CK(wears(&t[i])); seen++; } CK(P3DS_XmasToggleOutfit(o) == 0); blank(4); P3DS_XmasOutfitApply(73, file, sizeof file); CK(!file[0x902]); } CK(seen == 48); }
#define TAB(t) t, (int)(sizeof t / sizeof t[0])
/* does the avatar come out of a map load in this outfit? o = 0: in the game's own clothes */
static int dressed(const XoEntry *t, int n, int o) { int i, seen = 0; for (i = 0; i < n; i++) if (o ? t[i].outfit == o : t[i].outfit == 1) { blank(t[i].nfr); P3DS_XmasOutfitApply(t[i].mid, file, sizeof file); if (o ? !wears(&t[i]) : file[0x902] != 0) return 0; seen++; } return seen == 16; }
/* the wardrobe in Goldenrod, driven like the player does: by the lines it shows */
int P3DS_WardrobeOn(void); int P3DS_WardrobeMenu(int open, const char **label); int P3DS_WardrobePick(int i); const unsigned short *P3DS_WardrobeRects(int *n, int *h);
static const char *line[8]; static int lines; static int menu(int open) { lines = P3DS_WardrobeMenu(open, line); CK(lines >= 0 && lines <= 8); return lines; }
static int find(const char *s) { int i; for (i = 0; i < lines; i++) { CK(strlen(line[i]) <= 20 && strspn(line[i], "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 .,!?'-:/") == strlen(line[i])); if (!strncmp(line[i], s, strlen(s))) return i; } return -1; }
static const char *const kName[] = { "Christmas", "Valentine's", "Easter", "Halloween" };
static int at(int set) { int i; if (!menu(1)) return 0; i = find(kName[set]); if (i >= 0) { CK(P3DS_WardrobePick(i) == 1); menu(0); } else for (i = 0; i < 4; i++) if (i != set && find(Ev_Get(i)->outfit[0]) >= 0) return 0; return 1; } /* open it at this set's outfits */
static int P3DS_OutfitToggle(int set, int out) { int i, r; if (set < 0 || set > 3 || out < 1 || !at(set)) return 0; i = find(Ev_Get(set)->outfit[out - 1]); if (i < 0) return 0; r = P3DS_WardrobePick(i); if (r == 3) { menu(0); i = find("Normal clothes"); CK(i >= 0); r = P3DS_WardrobePick(i); } return r == 2; }
static int closet(int set, int have, int wornSet, int wornOut) { int i, h = 0, on = 0, out = 0, set2; CK(P3DS_WardrobeOn()); for (set2 = 0; set2 < 4; set2++) if (at(set2)) for (i = 1; i <= 3; i++) { const int k = find(Ev_Get(set2)->outfit[i - 1]); if (k < 0) continue; if (set2 == set) h |= 1 << i; if (strstr(line[k], " - on")) { on++; out = set2 << 2 | i; } }
  if (menu(1)) { CK(!strcmp(line[lines - 1], "Not now") && P3DS_WardrobePick(lines - 1) == 0 && (find("Normal clothes") >= 0) == (wornOut != 0)); } return h == have && on == (wornOut != 0) && (!wornOut || out == (wornSet << 2 | wornOut)); }
static const char *dir;
/* the wardrobe's own screen: the same clothes, put on through the buttons; seen = the panel draws it */
int P3DS_WardrobeUi(int open); int P3DS_WardrobeUiKeys(unsigned k);
static int uiKey(unsigned k, int seen) { XwView v; if (P3DS_WardrobeUiGet(&v) && seen) P3DS_WardrobeUiBeat(); return P3DS_WardrobeUiKeys(k) & 15; }
static const XoEntry *entry(int set, int out, int mid) { static const struct { const XoEntry *t; int n; } T[] = { { TAB(kXoTab) }, { TAB(kXoTabVal) }, { TAB(kXoTabEas) }, { TAB(kXoTabHal) } }; int i; for (i = 0; i < T[set].n; i++) if (T[set].t[i].outfit == out && T[set].t[i].mid == mid) return &T[set].t[i]; return 0; }
static void screen(int want) { XwView v; XmasCloset c0, c1; int i, k, girl, f, n = P3DS_WardrobeUi(1); unsigned short px[1024]; const unsigned who = 5;
  CK(n == want); if (!n) { CK(!P3DS_WardrobeUiGet(&v)); return; }
  CK(Xmas_ClosetLoad(&c0, dir, who) == 1 && P3DS_WardrobeUiGet(&v) && v.n == n && v.it[0].out == 0 && v.cur == v.worn && v.it[v.worn].out == c0.wornOut && (!c0.wornOut || v.it[v.worn].set == c0.wornSet));
  CK(uiKey(XW_KEY_RIGHT, 0) == 0 && P3DS_WardrobeUiGet(&v) && v.cur == v.worn); /* not drawn yet: nothing counts */
  for (i = 0, k = 0; i < 60 && k != 4; i++) k = uiKey(0, 0); CK(k == 4 && i < 30 && !P3DS_WardrobeUiGet(&v)); /* never drawn: the plain list, soon */
  P3DS_WardrobeUi(1); CK(uiKey(0, 1) == 1); for (i = 0, k = 0; i < 200 && k != 4; i++) k = uiKey(0, 0); CK(k == 4 && i > 30); /* drawn, then gone */
  P3DS_WardrobeUi(1); uiKey(0, 1); CK(uiKey(XW_KEY_RIGHT, 1) == 1 && uiKey(XW_KEY_B, 1) == 3 && uiKey(XW_KEY_A, 1) == 3); CK(Xmas_ClosetLoad(&c1, dir, who) == 1 && !memcmp(&c0, &c1, sizeof c0)); /* looking changes nothing */
  for (i = 0; i <= n; i++) { /* every one of them, and back to what was on */
    P3DS_WardrobeUi(1); uiKey(0, 1); P3DS_WardrobeUiGet(&v); while (v.cur != (i == n ? (c0.wornOut ? want - 1 : 0) : i)) { uiKey(i & 1 ? XW_KEY_RIGHT : XW_KEY_UP, 1); P3DS_WardrobeUiGet(&v); }
    if (i == n && c0.wornOut) while (v.it[v.cur].out != c0.wornOut || v.it[v.cur].set != c0.wornSet) { P3DS_WardrobeUiTap(XW_KEY_RIGHT); uiKey(0, 1); P3DS_WardrobeUiGet(&v); }
    if (v.cur == v.worn) { CK(uiKey(XW_KEY_A, 1) == 1); P3DS_WardrobeUiGet(&v); CK(v.mood == 2 && uiKey(XW_KEY_B, 1) == 3); }
    else { CK(uiKey(XW_KEY_A, 1) == 1); CK(Xmas_ClosetLoad(&c1, dir, who) == 1 && c1.wornOut == v.it[v.cur].out && (!c1.wornOut || c1.wornSet == v.it[v.cur].set)); for (k = 1, f = 0; f < 90 && k == 1; f++) k = uiKey(XW_KEY_B, f & 1); CK(k == 2 && !P3DS_WardrobeUiGet(&v)); }
    CK(Xmas_ClosetLoad(&c1, dir, who) == 1 && !memcmp(c0.have, c1.have, sizeof c0.have));
    for (girl = 0; girl < 2; girl++) { /* the picture on the screen = the picture the map loads */
      const XoEntry *e = c1.wornOut ? entry(c1.wornSet, c1.wornOut, 69 + girl) : 0; int bad = 0, j; blank(32); for (j = 0; j < 1024 * 16; j++) file[0x1000 + j / 2] |= ((j * 7 + girl) % 16) << (j & 1) * 4; for (j = 1; j < 16; j++) w16(0x900 + 2 * j, j * 1000 + girl);
      P3DS_XmasOutfitApply(69 + girl, file, sizeof file); CK(!c1.wornOut || (e && wears(e)));
      for (f = 1; f <= 16; f++) { CK(P3DS_WardrobeSprite(c1.wornSet, c1.wornOut, girl, f, px)); for (j = 0; j < 1024; j++) { const int q = file[0x1000 + 512 * (f - 1) + j / 2] >> (j & 1) * 4 & 15, w = q ? (file[0x900 + 2 * q] | file[0x901 + 2 * q] << 8) | 0x8000 : 0; bad += px[j] != w; } }
      CK(!bad); CK(P3DS_WardrobeSprite(0, 0, girl, 5, px) && !P3DS_WardrobeSprite(0, 0, !girl, 5, px) && !P3DS_WardrobeSprite(0, 0, girl, 17, px) && !P3DS_WardrobeSprite(0, 0, girl, 0, px)); } }
  CK(Xmas_ClosetLoad(&c1, dir, who) == 1 && c1.wornOut == c0.wornOut && (!c0.wornOut || c1.wornSet == c0.wornSet)); }
/* nothing of an event is left: no girl, no hunt, no page, no decorations */
static void quiet(void) { XmasView v; int ms; CK(P3DS_XmasOffer() == 0 && !P3DS_XmasEnrolled() && !P3DS_XmasViewGet(&v) && !P3DS_XmasCollect(1, 68) && !P3DS_XmasRewardPending(&ms)); deco(0); }
static char path[2][300];
static void drop(const char *key, unsigned who, int bak) { sprintf(path[0], "%s%s_%08x.bin", dir, key, who); sprintf(path[1], "%s%s_%08x.bak", dir, key, who); remove(path[0]); if (bak) remove(path[1]); }
static void spoil(int i) { FILE *f = fopen(path[i], "r+b"); if (f) { fputc(0x55, f); fclose(f); } }
/* one whole run of an event: gift, hunt, rewards, clothes, then the day after */
static void season(int ev, int y, int m, int d, int y2, int m2, int d2, int n, const XoEntry *t, int nt) {
  XmasView v; int i, q = 0, ms, it, k; const char *s; const unsigned pid = 5000 + ev;
  CK(boot(y, m, d)); CK(P3DS_EvCurrent() == ev && P3DS_XmasOffer() == 1 && !P3DS_XmasEnrolled()); deco(1); CK(SS3DS_XmasOrnTotal() == n);
  CK(P3DS_XmasBegin(3, pid, 77)); P3DS_XmasGranted(); save(); CK(P3DS_XmasIsGift(pid, 77) == 1 + ev && P3DS_XmasOffer() == 0);
  for (i = 0; i < 72; i++) if (active((unsigned)i)) { CK(P3DS_XmasCollect((unsigned)i, n)); if (P3DS_XmasRewardPending(&ms)) { CK(ms == 2 * q++); CK(P3DS_EvReward(ms, &it, &k, &s) && it && k && s[0]); P3DS_XmasRewardGranted(ms); save(); } }
  CK(q == 2 && P3DS_XmasViewGet(&v) && v.percent == 100 && v.outfits == 15 && v.ev == ev); clothes(t, nt);
  CK(boot(y, m, d)); CK(P3DS_XmasOffer() == 0 && P3DS_XmasCount(n) == (unsigned)n);
  CK(P3DS_XmasToggleOutfit(3) == 3); CK(!boot(y2, m2, d2)); quiet(); CK(P3DS_XmasIsGift(pid, 77) == 1 + ev && P3DS_XmasIsGift(1001, 77) == 1 + EV_XMAS);
  { const int set = ev == EV_NOEL ? EV_XMAS : ev; CK(closet(set, 14, set, 3) && dressed(t, nt, 3)); CK(P3DS_OutfitToggle(set, 1) && dressed(t, nt, 1)); CK(P3DS_OutfitToggle(set, 1) && dressed(t, nt, 0) && closet(set, 14, 0, 0)); } }
int main(int argc, char **argv) {
  XmasView v; dir = argc > 1 ? argv[1] : ""; unsigned pid, ot; int ms, it, q, i; const char *m; unsigned short g[13];
  /* before, during and after Christmas: as in the first release */
  CK(!boot(2026, 12, 20)); quiet(); CK(closet(EV_XMAS, 0, 0, 0) && !P3DS_OutfitToggle(EV_XMAS, 1)); screen(0);
  CK(boot(2026, 12, 25)); CK(P3DS_EvCurrent() == EV_XMAS && P3DS_XmasOffer() == 1); deco(1); CK(!strncmp(P3DS_EvText(EVT_GREET), "Happy holidays", 14));
  CK(P3DS_EvGift(3, g) && g[0] == 133 && g[4] == 1 && g[5] == 229 && g[12] == 216); CK(!P3DS_EvGift(0, g) && !P3DS_EvGift(4, g));
  CK(P3DS_XmasBegin(3, 1001, 77)); P3DS_XmasGranted(); CK(P3DS_XmasOffer() == 0); save(); CK(P3DS_XmasIsGift(1001, 77) == 1 + EV_XMAS);
  CK(P3DS_XmasCollect(0, 68) && P3DS_XmasCount(68) == 1 && SS3DS_XmasOrnTotal() == 68); CK(P3DS_XmasViewGet(&v) && v.total == 68 && v.ev == EV_XMAS);
  CK(P3DS_XmasToggleOutfit(1) == 1 && P3DS_XmasToggleOutfit(2) == 1 && closet(EV_XMAS, 2, EV_XMAS, 1)); /* Elf is not earned yet */
  CK(boot(2027, 1, 1)); CK(P3DS_XmasEnrolled());      /* the last day */
  /* the day after: all of it is gone, and Santa stays on. Off and on again without an event, across a restart */
  CK(!boot(2027, 1, 2)); quiet(); CK(P3DS_XmasIsGift(1001, 77) == 1 + EV_XMAS); CK(closet(EV_XMAS, 2, EV_XMAS, 1) && dressed(TAB(kXoTab), 1)); screen(2);
  CK(!P3DS_OutfitToggle(EV_XMAS, 2) && !P3DS_OutfitToggle(EV_VALENTINE, 1) && !P3DS_OutfitToggle(-1, 1) && !P3DS_OutfitToggle(99, 1) && !P3DS_OutfitToggle(EV_XMAS, 0));
  CK(P3DS_OutfitToggle(EV_XMAS, 1) && dressed(TAB(kXoTab), 0)); CK(!boot(2027, 1, 3)); CK(closet(EV_XMAS, 2, 0, 0) && dressed(TAB(kXoTab), 0)); CK(P3DS_OutfitToggle(EV_XMAS, 1));
  /* another trainer on the same card has nothing */
  CK(!P3DS_XmasBind(6, 78)); CK(closet(EV_XMAS, 0, 0, 0) && dressed(TAB(kXoTab), 0));
  /* the outfits file: a bad one falls back to its backup; with both bad the earned outfits come back from the events' own files */
  CK(!boot(2027, 1, 4)); drop("outfits", 99, 0); sprintf(path[0], "%soutfits_%08x.bin", dir, 5); sprintf(path[1], "%soutfits_%08x.bak", dir, 5); spoil(0); CK(!boot(2027, 1, 4)); CK(closet(EV_XMAS, 2, 0, 0)); /* the backup is from before the last tap */
  CK(P3DS_OutfitToggle(EV_XMAS, 1)); spoil(0); spoil(1); CK(!boot(2027, 1, 4)); CK(closet(EV_XMAS, 2, 0, 0)); CK(P3DS_OutfitToggle(EV_XMAS, 1));
  /* Valentine's takes over for its days; the Christmas gift keeps its picture */
  CK(boot(2027, 2, 14)); CK(P3DS_EvCurrent() == EV_VALENTINE && P3DS_XmasOffer() == 1 && !P3DS_XmasEnrolled()); deco(1); CK(P3DS_XmasIsGift(1001, 77) == 1 + EV_XMAS);
  CK(!P3DS_XmasViewGet(&v)); CK(SS3DS_XmasOrnTotal() == 14); CK(closet(EV_XMAS, 2, EV_XMAS, 1) && dressed(TAB(kXoTab), 1)); /* Santa in February, not Valentine's first outfit */
  CK(P3DS_XmasBegin(2, 2002, 77)); P3DS_XmasGranted();
  /* power cut before the save; the next start is after the last day: still owed, the same Pokemon only */
  CK(boot(2027, 2, 20)); CK(P3DS_EvCurrent() == EV_VALENTINE); CK(P3DS_XmasNeedReconcile(&pid, &ot) && pid == 2002 && ot == 77); P3DS_XmasReconcile(0); CK(P3DS_XmasOffer() == 2);
  CK(!P3DS_XmasEnrolled() && !P3DS_XmasViewGet(&v)); deco(0); /* the girl is there for the gift she owes, nothing else */
  CK(!P3DS_XmasBegin(1, 2002, 77) && !P3DS_XmasBegin(2, 9, 77) && P3DS_XmasBegin(2, 2002, 77)); P3DS_XmasGranted(); save(); CK(P3DS_XmasIsGift(2002, 77) == 1 + EV_VALENTINE); CK(closet(EV_VALENTINE, 2, EV_XMAS, 1)); quiet(); CK(!boot(2027, 2, 20)); quiet();
  /* the hunt: 14 places, two items, each once; the gift and the other two rewards are outfits, drawn from this event's own table */
  CK(boot(2027, 2, 15)); CK(P3DS_XmasEnrolled() && P3DS_XmasOffer() == 0); CK(!P3DS_XmasCollect(0, 14)); /* a Christmas place */
  for (i = 0, q = 0; i < 72; i++) if (active((unsigned)i)) { CK(P3DS_XmasCollect((unsigned)i, 14)); CK(!P3DS_XmasCollect((unsigned)i, 14)); if (P3DS_XmasRewardPending(&ms)) { int k; CK(ms == 2 * q++); CK(P3DS_EvReward(ms, &it, &k, &m) && it && k && m[0]); P3DS_XmasRewardGranted(ms); save(); } }
  CK(q == 2 && P3DS_XmasCount(14) == 14 && !P3DS_XmasRewardPending(&ms)); CK(P3DS_XmasViewGet(&v) && v.percent == 100 && (v.paid & 5) == 5 && v.earned == 15 && v.outfits == 15 && v.ev == EV_VALENTINE && v.outfitActive == 0); clothes(TAB(kXoTabVal)); CK(P3DS_XmasToggleOutfit(3) == 3); save();
  /* over: both gifts keep their pictures and Cupid stays on; next year a fresh Valentine's that already has all three outfits */
  CK(!boot(2027, 2, 17)); quiet(); CK(closet(EV_VALENTINE, 14, EV_VALENTINE, 3) && dressed(TAB(kXoTabVal), 3)); CK(P3DS_XmasIsGift(2002, 77) == 1 + EV_VALENTINE && P3DS_XmasIsGift(1001, 77) == 1 + EV_XMAS && !P3DS_XmasIsGift(1001, 78));
  CK(boot(2028, 2, 10)); CK(P3DS_EvCurrent() == EV_VALENTINE && P3DS_XmasOffer() == 1 && P3DS_XmasCount(14) == 0); CK(P3DS_XmasIsGift(2002, 77) == 1 + EV_VALENTINE);
  season(EV_EASTER, 2027, 3, 28, 2027, 3, 30, 18, TAB(kXoTabEas)); season(EV_HALLOWEEN, 2027, 10, 31, 2027, 11, 2, 13, TAB(kXoTabHal)); season(EV_NOEL, 2027, 12, 31, 2028, 1, 2, 68, TAB(kXoTab));
  season(EV_EASTER, 2028, 4, 17, 2028, 4, 18, 18, TAB(kXoTabEas)); /* another date, a fresh file */
  /* Christmas 2026 to the end: two items, the second one is in the Bag but the game is closed without a save. It is handed over after the last day */
  CK(boot(2026, 12, 30)); for (i = 0, q = 0; i < 72; i++) if (active((unsigned)i)) { P3DS_XmasCollect((unsigned)i, 68); if (P3DS_XmasRewardPending(&ms)) { P3DS_XmasRewardGranted(ms); if (!q++) save(); } } CK(q == 2 && P3DS_XmasCount(68) == 68); clothes(TAB(kXoTab)); CK(P3DS_XmasToggleOutfit(3) == 3);
  for (i = 0; i < 2; i++) { int k; CK(boot(2027, 1, 2)); CK(P3DS_EvCurrent() == EV_XMAS && P3DS_XmasOffer() == 0 && !P3DS_XmasEnrolled() && !P3DS_XmasViewGet(&v)); deco(0); CK(P3DS_XmasRewardPending(&ms) && ms == 2 && P3DS_EvReward(ms, &it, &k, &m) && it == 50 && k == 5); P3DS_XmasRewardGranted(ms); quiet(); } /* the first time without a save again */
  save(); CK(!boot(2027, 1, 2)); quiet(); CK(closet(EV_XMAS, 14, EV_XMAS, 3) && dressed(TAB(kXoTab), 3));
  /* an update from the first release: its progress file says Snowman is on, and there is no outfits file */
  drop("outfits", 5, 1); { XmasState t; Ev_Use(EV_XMAS, 2026); CK(Xmas_Load(&t, dir, 5) == 1 && Xmas_SetOutfit(&t, 3) && Xmas_Save(&t, dir)); } CK(!boot(2027, 1, 2)); CK(closet(EV_XMAS, 14, EV_XMAS, 3) && dressed(TAB(kXoTab), 3)); CK(!boot(2027, 1, 2)); CK(closet(EV_XMAS, 14, EV_XMAS, 3));
  /* an earned outfit stays earned even if the event's own file is lost */
  drop("xmas", 5, 1); CK(!boot(2027, 1, 2)); CK(closet(EV_XMAS, 14, EV_XMAS, 3) && dressed(TAB(kXoTab), 3));
  screen(13); CK(!boot(2027, 1, 2)); CK(closet(EV_XMAS, 14, EV_XMAS, 3) && dressed(TAB(kXoTab), 3));
  CK(boot(2028, 2, 10)); cfg = 0; CK(P3DS_XmasOffer() == 0 && !P3DS_XmasEnrolled() && !P3DS_XmasIsGift(2002, 77)); CK(!P3DS_WardrobeOn() && dressed(TAB(kXoTab), 0)); deco(0); cfg = 1; CK(closet(EV_XMAS, 14, EV_XMAS, 3) && dressed(TAB(kXoTab), 3));
  { int n, h; const unsigned short *q = P3DS_WardrobeRects(&n, &h); CK(n > 0 && n < 60 && h == 56); for (i = 0; i < n; i++, q += 6) CK(q[0] + q[2] <= 32 && q[1] + q[3] <= h && q[4] < 0x8000); }
  CK(menu(1) == 6 && P3DS_WardrobePick(-1) == 0 && P3DS_WardrobePick(6) == 0); /* four sets, normal clothes, not now */
  printf("bridge: %d checks, %d failed\n", checks, fails); return fails != 0;
}
