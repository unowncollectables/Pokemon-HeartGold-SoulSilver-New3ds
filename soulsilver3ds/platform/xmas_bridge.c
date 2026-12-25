/* Christmas in Johto 2026: the port side of hook 0348 (see xmas.h, docs/CHRISTMAS.md). The game thread (the hook) is the only caller that
 * changes gameplay; this file decides, journals and persists. Never touches the .sav. Files: sdmc:/3ds/soulsilver3ds/xmas_<hash>.bin (+.bak). */
#include "xmas.h"
#include <stdio.h>
#include <time.h>
#include <3ds.h>
#ifndef XMAS_DIR
#define XMAS_DIR "sdmc:/3ds/soulsilver3ds/"
#endif
extern void PSPNativeMemLog(const char *, ...);
extern int P3DS_CfgInt(const char *, int);
static LightLock lk;
static int lkInit;
static XmasState S;
static int bound;                              /* S belongs to the save the game thread bound */
static int grantedBoot;                        /* the gift is in RAM this run: never offered again until the save is bound anew */
static unsigned bindOt;                        /* TID | SID << 16, only to tell another trainer apart; never logged */
static int rewardRam;                          /* a milestone item is in the Bag in RAM, not yet in a finished save */
static volatile unsigned txnCount, grantMark, rewardMark;  /* native save transactions seen / their count when the gift was granted */
#define LK() do { if (!lkInit) { LightLock_Init(&lk); lkInit = 1; } LightLock_Lock(&lk); } while (0)
#define UK() LightLock_Unlock(&lk)

static void now(int *y, int *m, int *d) {
  time_t t = time(NULL);
  struct tm *l = localtime(&t);
  if (!l) { *y = 0; *m = 0; *d = 0; return; }
  *y = l->tm_year + 1900; *m = l->tm_mon + 1; *d = l->tm_mday;
}
static void persist(const char *why) {
  if (!bound) return;
  if (!Xmas_Save(&S, XMAS_DIR)) PSPNativeMemLog("[XMAS] sidecar write FAILED (%s); the journal stays in RAM", why);
}
/* event on at all (Settings > PLAY > CHRISTMAS, key xmas, default ON; it is date-gated anyway) */
int P3DS_XmasCfg(void) { return P3DS_CfgInt("xmas", 1) != 0; }
/* the game thread says which save is loaded (a hash of its trainer id, never the id itself) */
int P3DS_XmasBind(unsigned binding, unsigned ot) {
  LK();
  if (bound && S.binding == binding && bindOt == ot) { UK(); return 1; }
  if (Xmas_Load(&S, XMAS_DIR, binding) < 0) PSPNativeMemLog("[XMAS] sidecar and backup unreadable: gift stays closed (no duplicate)");
  bound = 1; bindOt = ot; grantedBoot = 0;
  PSPNativeMemLog("[XMAS] bound: choice=%u txn=%u enrolled=%u seq=%u", S.choice, S.txn, S.enrolled, S.seq);
  UK();
  return 1;
}
/* 0 = nothing to offer, 1 = fresh offer (window open, nothing claimed), 2 = journaled gift not found in the save: regrant the SAME one */
int P3DS_XmasOffer(void) {
  int y, m, d, r = 0;
  LK();
  if (bound && !grantedBoot && P3DS_XmasCfg()) {
    if (S.txn == XMAS_TXN_PENDING) r = 2;
    else if (S.txn == XMAS_TXN_NONE && S.choice == XMAS_GIFT_NONE) { now(&y, &m, &d); r = Xmas_InWindow(y, m, d) ? 1 : 0; }
  }
  UK();
  return r;
}
/* Goldenrod decorations (hook 0353): the switch is on and today is inside the event window. The date is read again every 128 frames; nothing is saved. */
#include "../../tools/xmas_art/xmas_deco.inc"
int P3DS_XmasDecoOn(void) {
  static unsigned n; static int r; int y, m, d;
  if (!P3DS_XmasCfg()) return 0;
  if (!(n++ & 127)) { now(&y, &m, &d); r = Xmas_InWindow(y, m, d); }
  return r;
}
/* rows of {x, y, w, h, RGB555, layer}, 32 pixels = one tile */
const unsigned short *P3DS_XmasDecoRects(int piece, int *n, int *h) {
  if (piece < 0 || piece > 1) return 0;
  *n = kXmasDecoN[piece]; *h = kXmasDecoH[piece];
  return kXmasDecoRect[piece ? kXmasDecoN[0] : 0];
}
int P3DS_XmasChoice(void) { int r; LK(); r = bound ? (int)S.choice : 0; UK(); return r; }
/* the summary screen asks: is this the Pokemon the event recorded (PID + original trainer id, so it stays true after evolving, renaming or a box move)? Read only. */
int P3DS_XmasIsGift(unsigned pid, unsigned ot) {
  int r = 0;
  LK();
  if (bound && P3DS_XmasCfg() && S.choice != XMAS_GIFT_NONE && S.txn == XMAS_TXN_COMMITTED && S.giftPid == pid && S.giftOt == ot && pid != 0) r = 1;
  UK();
  return r;
}
unsigned P3DS_XmasGiftPid(void) { unsigned r; LK(); r = bound ? S.giftPid : 0; UK(); return r; }
/* once per bind: 1 = the game side must look for the journaled PID + OT in party and boxes and answer P3DS_XmasReconcile */
int P3DS_XmasNeedReconcile(unsigned *pid, unsigned *ot) {
  int r = 0;
  LK();
  if (bound && S.txn == XMAS_TXN_PENDING) { *pid = S.giftPid; *ot = S.giftOt; r = 1; }
  UK();
  return r;
}
void P3DS_XmasReconcile(int found) {
  LK();
  if (Xmas_Reconcile(&S, found)) { PSPNativeMemLog("[XMAS] reconcile found=%d -> txn=%u", found, S.txn); persist("reconcile"); }
  UK();
}
/* journal the intent BEFORE the grant (durable); 1 = go ahead */
int P3DS_XmasBegin(int choice, unsigned pid, unsigned ot) {
  int y, m, d, ok = 0;
  LK();
  if (bound) {
    now(&y, &m, &d);
    if (Xmas_GiftBegin(&S, y, m, d, choice, pid, ot)) {
      if (Xmas_Save(&S, XMAS_DIR)) { ok = 1; PSPNativeMemLog("[XMAS] journal: choice=%d txn=%u", choice, S.txn); }
      else PSPNativeMemLog("[XMAS] journal write FAILED; no gift granted");
    }
  }
  UK();
  return ok;
}
void P3DS_XmasGranted(void) {
  LK();
  if (Xmas_GiftGranted(&S)) { grantedBoot = 1; grantMark = txnCount; PSPNativeMemLog("[XMAS] gift granted in RAM; committed after the next native save"); }
  UK();
}
/* hook 0119 (game thread): one native save transaction finished */
void P3DS_XmasNoteSave(void) { txnCount++; }
/* ---- ornaments (hook 0349): n = the manifest size the game side compiled in ---- */
int P3DS_XmasEnrolled(void) { int r; LK(); r = bound && S.enrolled && P3DS_XmasCfg(); /* an unreadable record closes the gift, not the hunt */ UK(); return r; }
extern int SS3DS_XmasOrnSlots(void) __attribute__((weak)); /* hook 0349: size of the original id list */
extern int SS3DS_XmasOrnActive(unsigned id) __attribute__((weak));
static void xmasActInit(void) { /* fixed ids: tell xmas.c which ids are in the manifest (once) */
  static int done; unsigned char m[XMAS_MAX_ORN / 8]; int i, n;
  if (done || !SS3DS_XmasOrnSlots || !SS3DS_XmasOrnActive) return;
  n = SS3DS_XmasOrnSlots(); if (n <= 0 || n > XMAS_MAX_ORN) return;
  for (i = 0; i < (int)sizeof m; i++) m[i] = 0;
  for (i = 0; i < n; i++) if (SS3DS_XmasOrnActive((unsigned)i)) m[i >> 3] |= (unsigned char)(1u << (i & 7));
  Xmas_SetActive(m, (unsigned)n); done = 1;
}
int P3DS_XmasCollected(unsigned id) { int r; LK(); r = bound && id < XMAS_MAX_ORN && (S.orn[id >> 3] & (1u << (id & 7))); UK(); return r; }
/* 1 = newly collected (durable now: the bit is on the SD card before the object goes away) */
int P3DS_XmasCollect(unsigned id, unsigned n) {
  int r = 0;
  LK(); xmasActInit();
  if (bound && Xmas_Collect(&S, id, n)) { r = 1; persist("ornament"); PSPNativeMemLog("[XMAS] ornament %u/%u", Xmas_Count(&S, n), n); }
  UK();
  return r;
}
unsigned P3DS_XmasCount(unsigned n) { unsigned r; LK(); xmasActInit(); r = bound ? Xmas_Count(&S, n) : 0; UK(); return r; }
/* kind 0 = PP Max x1 (25%), 1 = Rare Candy x5 (75%); 1 = one is earned and unpaid */
int P3DS_XmasRewardPending(int *kind) {
  int ms = 0, r;
  LK();
  r = bound && Xmas_NextReward(&S, &ms);
  if (r) *kind = ms == 0 ? 0 : 1;
  UK();
  return r;
}
void P3DS_XmasRewardGranted(int kind) {
  LK();
  if (Xmas_RewardGranted(&S, kind == 0 ? 0 : 2)) { rewardRam = 1; rewardMark = txnCount; }
  UK();
}
/* render thread, every frame while the panel shows: a write in progress holds the lock for the SD card, so take the last copy then */
extern int SS3DS_XmasOrnTotal(void) __attribute__((weak)); /* hook 0349 */
int P3DS_XmasViewGet(XmasView *v) {
  static XmasView last;
  static int lastOn;
  if (lkInit && LightLock_TryLock(&lk) == 0) {
    xmasActInit();
    last.total = SS3DS_XmasOrnTotal ? (unsigned)SS3DS_XmasOrnTotal() : 0;
    lastOn = bound && S.enrolled && last.total > 0;
    last.count = Xmas_Count(&S, last.total);
    last.percent = Xmas_Percent(last.count, last.total);
    last.earned = S.milestoneEarned;
    last.paid = (S.milestonePaid | S.milestonePaid >> 8) & 0xFu;
    last.outfits = S.outfitsUnlocked;
    last.outfitActive = S.outfitActive;
    UK();
  }
  *v = last;
  return lastOn && P3DS_XmasCfg();
}
/* main3ds.c, 2 s after the last transaction: a save that began after the grant has finished -> PENDING becomes COMMITTED */
void P3DS_XmasSaveDone(void) {
  LK();
  if (bound && S.txn == XMAS_TXN_PENDING && !(grantedBoot && txnCount != grantMark)) { UK(); return; } /* only a save that began after THIS run's grant commits it (reconcile handles the rest) */
  if (rewardRam && txnCount == rewardMark) { UK(); return; } /* a milestone item is only PAID by a save that began after it was handed over */
  rewardRam = 0;
  if (bound && Xmas_SaveDone(&S)) { PSPNativeMemLog("[XMAS] native save done: txn=%u", S.txn); persist("save done"); }
  UK();
}

int P3DS_XmasOutfitActive(void) { int r; LK(); r = (bound && S.enrolled && P3DS_XmasCfg()) ? (int)S.outfitActive : 0; UK(); return r; }
/* tap on an unlocked name: wear it; tap the worn one again: normal clothes. Saved in the sidecar (never in the .sav). Returns the outfit now worn. */
int P3DS_XmasToggleOutfit(int out) {
  int r = 0;
  LK();
  if (bound && S.enrolled && out >= 1 && out <= 3 && (S.outfitsUnlocked >> out & 1)) {
    if (Xmas_SetOutfit(&S, S.outfitActive == (unsigned)out ? XMAS_OUT_NORMAL : out)) persist("outfit");
    r = (int)S.outfitActive;
  } else if (bound) r = (int)S.outfitActive;
  UK();
  return r;
}
/* ---- Christmas outfits: swap the avatar's texels + palette in place after the game read the mmodel member (hook 0352) ----------------------------
   Table-driven (ss3ds_xmas_outfits.h, made by tools/xmas_art/make_outfits.py). A state with no entry, or an outfit not drawn for it, stays stock.
   Same file size and TEX0 layout, so nothing else changes. */
#include "ss3ds_xmas_outfits.h"
static unsigned u16le(const unsigned char *p) { return p[0] | (p[1] << 8); }
static unsigned u32le(const unsigned char *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24); }
void P3DS_XmasOutfitApply(unsigned mid, unsigned char *buf, unsigned size) {
  unsigned char *t = 0, *dict, *names, *ent; unsigned texoff, tdo, palinfo, pdo, cnt, p, dsz; int worn, e, n, i;
  if (mid != 69 && mid != 70 && (mid < 71 || mid > 90) && mid != 207 && mid != 208) return;
  worn = P3DS_XmasOutfitActive(); if (worn < 1 || worn > 3) return;
  for (e = 0; e < (int)(sizeof kXoTab / sizeof kXoTab[0]); e++) if (kXoTab[e].mid == mid && kXoTab[e].outfit == worn) break;
  if (e == (int)(sizeof kXoTab / sizeof kXoTab[0])) return;
  for (i = 0; i + 4 < (int)size; i++) if (buf[i] == 'T' && buf[i + 1] == 'E' && buf[i + 2] == 'X' && buf[i + 3] == '0') { t = buf + i; break; }
  if (!t) return;
  texoff = u16le(t + 0x0E); tdo = u32le(t + 0x14); palinfo = u16le(t + 0x34); pdo = u32le(t + 0x38);
  cnt = t[palinfo + 1]; p = palinfo + 4 + 8 + 4 * cnt; dsz = u16le(t + p); p += 4;
  { unsigned po = u16le(t + p) * 8; for (i = 0; i < 16; i++) { t[pdo + po + 2 * i] = kXoTab[e].pal[i] & 255; t[pdo + po + 2 * i + 1] = kXoTab[e].pal[i] >> 8; } }
  { const uint8_t *fr[256]; const uint8_t *r = kXoTab[e].pix; int nf = kXoTab[e].nfr;
    for (int f = 1; f <= nf && f < 256; f++) { fr[f] = r; int px = 0; while (px < 1024) { px += r[0]; r += 2; } }
    cnt = t[texoff + 1]; p = texoff + 4 + 8 + 4 * cnt; dsz = u16le(t + p); p += 4;
    dict = t + p; names = dict + cnt * dsz;
    for (n = 0; n < (int)cnt; n++) {
      const char *nm = (const char *)names + n * 16; int fno = 0, k;
      for (k = 0; nm[k] && k < 16; k++) if (nm[k] == '.') { for (k++; nm[k] >= '0' && nm[k] <= '9'; k++) fno = fno * 10 + nm[k] - '0'; break; }
      if (fno < 1 || fno > nf) continue;
      ent = dict + n * dsz;
      { unsigned char *tex = t + tdo + u16le(ent) * 8; const uint8_t *q = fr[fno]; int px = 0;
        while (px < 1024) { int len = q[0], v = q[1]; q += 2;
          for (; len > 0; len--, px++) if (v != kXoKeep) { unsigned char *b = tex + (px >> 5) * 16 + ((px & 31) >> 1); if (px & 1) *b = (*b & 0x0F) | (v << 4); else *b = (*b & 0xF0) | v; } } } } }
  PSPNativeMemLog("[XMAS] outfit %d applied to mmodel %u", worn, mid);
}
