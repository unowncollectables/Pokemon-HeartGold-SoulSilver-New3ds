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
int P3DS_XmasToggleOutfit(int out); int P3DS_XmasOutfitActive(void); void P3DS_XmasOutfitApply(unsigned mid, unsigned char *buf, unsigned size);
static unsigned char file[40000];
static void w16(unsigned o, unsigned v) { file[o] = v & 255; file[o + 1] = v >> 8; }
static void blank(int nf) { int i; const unsigned d = 0x3C + 12 + 4 * nf; memset(file, 0, sizeof file); memcpy(file, "TEX0", 4); w16(0x0E, 0x3C); w16(0x14, 0x1000); w16(0x34, 0x800); w16(0x38, 0x900);
  file[0x3D] = nf; w16(d, 8); for (i = 0; i < nf; i++) { w16(d + 4 + 8 * i, 64 * i); sprintf((char *)file + d + 4 + 8 * nf + 16 * i, "a.%d", i + 1); } file[0x801] = 1; w16(0x810, 4); }
static int wears(const XoEntry *e) { int i, k, px = 0, bad = 0; const unsigned char *r = e->pix; for (i = 0; i < 16; i++) bad += (file[0x900 + 2 * i] | file[0x901 + 2 * i] << 8) != e->pal[i];
  for (i = 0; i < e->nfr; i++) for (px = 0; px < 1024; r += 2) for (k = 0; k < r[0]; k++, px++) bad += (file[0x1000 + 512 * i + px / 2] >> (px & 1) * 4 & 15) != r[1]; return !bad; }
static void clothes(const XoEntry *t, int n) { int o, i, seen = 0; for (o = 1; o <= 3; o++) { CK(P3DS_XmasToggleOutfit(o) == o); for (i = 0; i < n; i++) if (t[i].outfit == o) { blank(t[i].nfr); P3DS_XmasOutfitApply(t[i].mid, file, sizeof file); CK(wears(&t[i])); seen++; } CK(P3DS_XmasToggleOutfit(o) == 0); blank(4); P3DS_XmasOutfitApply(73, file, sizeof file); CK(!file[0x902]); } CK(seen == 48); }
#define TAB(t) t, (int)(sizeof t / sizeof t[0])
/* one whole run of an event: gift, hunt, rewards, clothes, then the day after */
static void season(int ev, int y, int m, int d, int y2, int m2, int d2, int n, const XoEntry *t, int nt) {
  XmasView v; int i, q = 0, ms, it, k; const char *s; const unsigned pid = 5000 + ev;
  CK(boot(y, m, d)); CK(P3DS_EvCurrent() == ev && P3DS_XmasOffer() == 1 && !P3DS_XmasEnrolled()); deco(1); CK(SS3DS_XmasOrnTotal() == n);
  CK(P3DS_XmasBegin(3, pid, 77)); P3DS_XmasGranted(); save(); CK(P3DS_XmasIsGift(pid, 77) == 1 + ev && P3DS_XmasOffer() == 0);
  for (i = 0; i < 72; i++) if (active((unsigned)i)) { CK(P3DS_XmasCollect((unsigned)i, n)); if (P3DS_XmasRewardPending(&ms)) { CK(ms == 2 * q++); CK(P3DS_EvReward(ms, &it, &k, &s) && it && k && s[0]); P3DS_XmasRewardGranted(ms); save(); } }
  CK(q == 2 && P3DS_XmasViewGet(&v) && v.percent == 100 && v.outfits == 15 && v.ev == ev); clothes(t, nt);
  CK(boot(y, m, d)); CK(P3DS_XmasOffer() == 0 && P3DS_XmasCount(n) == (unsigned)n);
  CK(boot(y2, m2, d2)); CK(P3DS_EvCurrent() == EV_XMAS && P3DS_XmasIsGift(pid, 77) == 1 + ev && P3DS_XmasIsGift(1001, 77) == 1 + EV_XMAS && P3DS_XmasCount(68) == 1); deco(0); }
int main(void) {
  XmasView v; unsigned pid, ot; int ms, it, q, i; const char *m; unsigned short g[13];
  /* before, during and after Christmas: as in the first release */
  CK(boot(2026, 12, 20)); CK(P3DS_XmasOffer() == 0 && !P3DS_XmasEnrolled()); deco(0);
  CK(boot(2026, 12, 25)); CK(P3DS_EvCurrent() == EV_XMAS && P3DS_XmasOffer() == 1); deco(1); CK(!strncmp(P3DS_EvText(EVT_GREET), "Happy holidays", 14));
  CK(P3DS_EvGift(3, g) && g[0] == 133 && g[4] == 1 && g[5] == 229 && g[12] == 216); CK(!P3DS_EvGift(0, g) && !P3DS_EvGift(4, g));
  CK(P3DS_XmasBegin(3, 1001, 77)); P3DS_XmasGranted(); CK(P3DS_XmasOffer() == 0); save(); CK(P3DS_XmasIsGift(1001, 77) == 1 + EV_XMAS);
  CK(P3DS_XmasCollect(0, 68) && P3DS_XmasCount(68) == 1 && SS3DS_XmasOrnTotal() == 68); CK(P3DS_XmasViewGet(&v) && v.total == 68 && v.ev == EV_XMAS);
  CK(boot(2027, 1, 20)); CK(P3DS_XmasEnrolled() && P3DS_XmasOffer() == 0 && P3DS_XmasCount(68) == 1); deco(0);    /* stays: the hunt goes on */
  /* Valentine's takes over for its days; the Christmas gift keeps its picture */
  CK(boot(2027, 2, 14)); CK(P3DS_EvCurrent() == EV_VALENTINE && P3DS_XmasOffer() == 1 && !P3DS_XmasEnrolled()); deco(1); CK(P3DS_XmasIsGift(1001, 77) == 1 + EV_XMAS);
  CK(!P3DS_XmasViewGet(&v)); CK(SS3DS_XmasOrnTotal() == 14);
  CK(P3DS_XmasBegin(2, 2002, 77)); P3DS_XmasGranted();
  /* power cut before the save; the next start is after the last day: still owed, the same Pokemon only */
  CK(boot(2027, 2, 20)); CK(P3DS_EvCurrent() == EV_VALENTINE); CK(P3DS_XmasNeedReconcile(&pid, &ot) && pid == 2002 && ot == 77); P3DS_XmasReconcile(0); CK(P3DS_XmasOffer() == 2);
  CK(!P3DS_XmasBegin(1, 2002, 77) && !P3DS_XmasBegin(2, 9, 77) && P3DS_XmasBegin(2, 2002, 77)); P3DS_XmasGranted(); save(); CK(P3DS_XmasIsGift(2002, 77) == 1 + EV_VALENTINE);
  /* the hunt: 14 places, two items, each once; the gift and the other two rewards are outfits, drawn from this event's own table */
  CK(boot(2027, 2, 15)); CK(P3DS_XmasEnrolled() && P3DS_XmasOffer() == 0); CK(!P3DS_XmasCollect(0, 14)); /* a Christmas place */
  for (i = 0, q = 0; i < 72; i++) if (active((unsigned)i)) { CK(P3DS_XmasCollect((unsigned)i, 14)); CK(!P3DS_XmasCollect((unsigned)i, 14)); if (P3DS_XmasRewardPending(&ms)) { int k; CK(ms == 2 * q++); CK(P3DS_EvReward(ms, &it, &k, &m) && it && k && m[0]); P3DS_XmasRewardGranted(ms); save(); } }
  CK(q == 2 && P3DS_XmasCount(14) == 14 && !P3DS_XmasRewardPending(&ms)); CK(P3DS_XmasViewGet(&v) && v.percent == 100 && (v.paid & 5) == 5 && v.earned == 15 && v.outfits == 15 && v.ev == EV_VALENTINE); clothes(TAB(kXoTabVal)); CK(P3DS_XmasToggleOutfit(3) == 3); save();
  /* over: back to Christmas, both gifts keep their pictures; next year a fresh Valentine's */
  CK(boot(2027, 2, 17)); CK(P3DS_EvCurrent() == EV_XMAS && P3DS_XmasCount(68) == 1 && P3DS_XmasOutfitActive() == 0); /* Cupid stays in February */ CK(P3DS_XmasIsGift(2002, 77) == 1 + EV_VALENTINE && P3DS_XmasIsGift(1001, 77) == 1 + EV_XMAS && !P3DS_XmasIsGift(1001, 78));
  CK(boot(2028, 2, 10)); CK(P3DS_EvCurrent() == EV_VALENTINE && P3DS_XmasOffer() == 1 && P3DS_XmasCount(14) == 0); CK(P3DS_XmasIsGift(2002, 77) == 1 + EV_VALENTINE);
  season(EV_EASTER, 2027, 3, 28, 2027, 3, 30, 18, TAB(kXoTabEas)); season(EV_HALLOWEEN, 2027, 10, 31, 2027, 11, 2, 13, TAB(kXoTabHal)); season(EV_NOEL, 2027, 12, 31, 2028, 1, 2, 68, TAB(kXoTab));
  season(EV_EASTER, 2028, 4, 17, 2028, 4, 18, 18, TAB(kXoTabEas)); /* another date, a fresh file */
  CK(boot(2027, 1, 20)); for (i = 0; i < 72; i++) if (active((unsigned)i)) P3DS_XmasCollect((unsigned)i, 68); clothes(TAB(kXoTab));
  CK(boot(2028, 2, 10)); cfg = 0; CK(P3DS_XmasOffer() == 0 && !P3DS_XmasEnrolled() && !P3DS_XmasIsGift(2002, 77)); deco(0); cfg = 1;
  printf("bridge: %d checks, %d failed\n", checks, fails); return fails != 0;
}
