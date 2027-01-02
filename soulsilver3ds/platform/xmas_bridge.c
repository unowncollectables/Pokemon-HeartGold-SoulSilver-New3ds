/* Seasonal events (first: Christmas in Johto 2026): the port side of hooks 0348-0353 (see xmas.h, docs/EVENTS.md). The game thread (the hook) is the only caller that
 * changes gameplay; this file decides, journals and persists. Never touches the .sav. Files: sdmc:/3ds/soulsilver3ds/xmas_<hash>.bin (+.bak), one per event,
 * and outfits_<hash>.bin (+.bak): the outfits earned in any of them and the one worn, which outlive the event. */
#include "xmas.h"
#include <stdio.h>
#include <string.h>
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
static int over;                               /* S is an event that has ended and is only bound because it still owes this save something: no page, no hunt */
static XmasCloset C;
static int closetOn;                           /* C belongs to that save; true without any event, too */
static int setOf(int ev);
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
/* what this event's file has unlocked goes into the closet, where it stays when the event is over (bit 0 = normal clothes, not an outfit) */
static int closetAdd(int ev, unsigned unlocked) {
  const int set = setOf(ev); const unsigned char old = set < 0 ? 0 : C.have[set];
  if (set < 0) return 0;
  C.have[set] |= (unsigned char)(unlocked & 0xEu);
  return C.have[set] != old;
}
static void closetSave(const char *why) {
  if (!Xmas_ClosetSave(&C, XMAS_DIR)) PSPNativeMemLog("[XMAS] outfits write FAILED (%s); they stay in RAM", why);
}
static void persist(const char *why) {
  if (!bound) return;
  if (closetOn && closetAdd(Ev_Index(), S.outfitsUnlocked)) closetSave(why);
  if (!Xmas_Save(&S, XMAS_DIR)) PSPNativeMemLog("[XMAS] sidecar write FAILED (%s); the journal stays in RAM", why);
}
/* events on at all (Settings > PLAY > EVENTS; key still "xmas", from the first event; default ON; every event is date-gated anyway) */
int P3DS_XmasCfg(void) { return P3DS_CfgInt("xmas", 1) != 0; }
/* gifts this save got from any event, for the summary picture: it must not go away when another event runs */
#define MAX_OLD 64 /* four gifts a year */
static struct { unsigned pid, ot; int ev; } oldGift[MAX_OLD];
static int oldN;
static int eventToday(int *edition) { /* first event of the table whose dates include today, -1 = none */
  int y, m, d, i;
  now(&y, &m, &d);
  for (i = 0; i < EV_COUNT; i++) if ((*edition = Ev_Edition(Ev_Get(i), y, m, d)) != 0) return i;
  return -1;
}
/* Which event does this run show? Decided once per loaded save, so nothing changes under an open dialog:
 *   1. the one whose dates include today, 2. one that ended but still owes this save something: a gift chosen and never saved, or a hunt item
 *   earned and not in a finished save. -1 = none.
 * It reads every progress file of this save on the way: old gifts for the summary picture, earned outfits for the closet. *worn = the outfit the
 * latest of them had on (set << 2 | outfit), 0 = none: where a save from before the closet file starts. */
static int pick(unsigned binding, int *edition, unsigned *worn) {
  int y, m, d, i, yr, owed = -1, owedEd = 0, gift = 0, wornAt = 0;
  const int cur = eventToday(edition);
  now(&y, &m, &d); oldN = 0; *worn = 0;
  for (i = 0; i < EV_COUNT; i++) {
    const EvDef *e = Ev_Get(i);
    const int first = e->year ? e->year : e->firstYear;
    int last = e->year ? e->year : y;
    if (last > first + 30) last = first + 30; /* a clock set to nonsense */
    for (yr = first; yr <= last; yr++) {
      XmasState t; int r; const int at = yr * 16 + (e->easter ? 3 : e->m0);
      Ev_Use(i, yr);
      if ((r = Xmas_Load(&t, XMAS_DIR, binding)) == 0) continue;
      closetAdd(i, t.outfitsUnlocked); /* an unreadable file still counts as its gift outfit */
      if (r != 1) continue;
      if (t.outfitActive && setOf(i) >= 0 && at > wornAt) { wornAt = at; *worn = (unsigned)setOf(i) << 2 | t.outfitActive; }
      if (t.txn == XMAS_TXN_PENDING) { owed = i; owedEd = yr; gift = 1; }
      else if (!gift && Xmas_NextReward(&t, 0)) { owed = i; owedEd = yr; }
      if (t.txn == XMAS_TXN_COMMITTED && t.giftPid && oldN < MAX_OLD) { oldGift[oldN].pid = t.giftPid; oldGift[oldN].ot = t.giftOt; oldGift[oldN++].ev = i; }
    }
  }
  if (cur >= 0) return cur;
  *edition = owedEd;
  return owed;
}
/* the game thread says which save is loaded (a hash of its trainer id, never the id itself) */
int P3DS_XmasBind(unsigned binding, unsigned ot) {
  int ev, ed = 0, had; unsigned worn; XmasCloset was;
  LK();
  if (bound && S.binding == binding && bindOt == ot) { UK(); return 1; }
  bound = 0; over = 0; grantedBoot = 0; rewardRam = 0; bindOt = ot;
  had = Xmas_ClosetLoad(&C, XMAS_DIR, binding); was = C;
  ev = pick(binding, &ed, &worn);
  if (had != 1 && worn) { C.wornSet = worn >> 2; C.wornOut = worn & 3; } /* first start with this file: keep on what was on */
  closetOn = 1;
  if (memcmp(&was, &C, sizeof C)) closetSave("bind");
  PSPNativeMemLog("[XMAS] outfits: christmas %x valentine %x easter %x halloween %x, worn %u of set %u", C.have[EV_XMAS], C.have[EV_VALENTINE], C.have[EV_EASTER], C.have[EV_HALLOWEEN], C.wornOut, C.wornSet);
  if (ev < 0) { PSPNativeMemLog("[XMAS] no event today"); UK(); return 0; }
  Ev_Use(ev, ed);
  { int y, m, d; now(&y, &m, &d); over = !Xmas_InWindow(y, m, d); }
  if (Xmas_Load(&S, XMAS_DIR, binding) < 0) PSPNativeMemLog("[XMAS] sidecar and backup unreadable: gift stays closed (no duplicate)");
  bound = 1;
  PSPNativeMemLog("[XMAS] bound: event %s %d%s choice=%u txn=%u enrolled=%u seq=%u", Ev_Get(ev)->key, ed, over ? " (over, still owes something)" : "", S.choice, S.txn, S.enrolled, S.seq);
  UK();
  return 1;
}
/* ---- what the hooks ask about the event of this run (hook 0348 calls these only while bound: an offer or an enrolled save) ---- */
const char *P3DS_EvText(int id) { const char *t = id >= 0 && id < EVT_COUNT ? Ev_Get(Ev_Index())->text[id] : 0; return t ? t : ""; }
/* out: species, level, nature, ability slot, shiny, held item, 3 egg moves, 4 moves */
int P3DS_EvGift(int choice, unsigned short *out) {
  const EvGift *g; int i;
  if (choice < 1 || choice > 3) return 0;
  g = &Ev_Get(Ev_Index())->gift[choice - 1];
  out[0] = g->species; out[1] = g->level; out[2] = g->nature; out[3] = g->abilitySlot; out[4] = g->shiny; out[5] = g->item;
  for (i = 0; i < 3; i++) out[6 + i] = g->eggMoves[i];
  for (i = 0; i < 4; i++) out[9 + i] = g->moves[i];
  return 1;
}
int P3DS_EvPidOk(unsigned species, unsigned pid) { return Ev_PidOk(species, pid); } /* hook 0348 v12, while it looks for a PID */
int P3DS_EvCurrent(void) { return Ev_Index(); }
int P3DS_EvBonusItem(void) { return Ev_Get(Ev_Index())->bonusItem; }
int P3DS_EvInHunt(unsigned id) { return Ev_InHunt(Ev_Get(Ev_Index()), id); } /* does this event hide something at the fixed place id? */
/* milestone 0..3: its item, count and message; 0 = it pays no item */
int P3DS_EvReward(int ms, int *item, int *qty, const char **msg) {
  const EvReward *r;
  if (ms < 0 || ms > 3) return 0;
  r = &Ev_Get(Ev_Index())->reward[ms];
  *item = r->item; *qty = r->qty; *msg = r->msg ? r->msg : "";
  return r->item != 0;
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
/* Goldenrod decorations (hook 0353): the switch is on and today is inside an event's dates. The date is read again every 128 frames; nothing is saved.
 * Each event has two pieces: 0 = the thing beside the store door, 1 = one tile of the string above it. */
#include "../../tools/xmas_art/xmas_deco.inc"
#include "../../tools/xmas_art/val_deco.inc"
#include "../../tools/xmas_art/eas_deco.inc"
#include "../../tools/xmas_art/hal_deco.inc"
static const struct { const unsigned char *h; const unsigned short *n, (*rect)[6]; } kDeco[EV_COUNT] = {
  { kXmasDecoH, kXmasDecoN, kXmasDecoRect }, { kValDecoH, kValDecoN, kValDecoRect },
  { kEasDecoH, kEasDecoN, kEasDecoRect }, { kHalDecoH, kHalDecoN, kHalDecoRect }, { kXmasDecoH, kXmasDecoN, kXmasDecoRect } }; /* later Christmases use the first one's art */
static int decoEv = -1;
int P3DS_XmasDecoOn(void) {
  static unsigned n; int ed;
  if (!P3DS_XmasCfg()) { n = 0; decoEv = -1; return 0; }
  if (!(n++ & 127)) decoEv = eventToday(&ed);
  return decoEv >= 0;
}
/* rows of {x, y, w, h, RGB555, layer}, 32 pixels = one tile */
const unsigned short *P3DS_XmasDecoRects(int piece, int *n, int *h) {
  if (piece < 0 || piece > 1 || decoEv < 0) return 0;
  *n = kDeco[decoEv].n[piece]; *h = kDeco[decoEv].h[piece];
  return kDeco[decoEv].rect[piece ? kDeco[decoEv].n[0] : 0];
}
int P3DS_XmasChoice(void) { int r; LK(); r = bound ? (int)S.choice : 0; UK(); return r; }
/* the summary screen asks: is this the Pokemon the event recorded (PID + original trainer id, so it stays true after evolving, renaming or a box move)? Read only.
 * 0 = no, else 1 + the event it came from (picks the picture). */
int P3DS_XmasIsGift(unsigned pid, unsigned ot) {
  int r = 0, i;
  if (pid == 0 || !P3DS_XmasCfg()) return 0;
  LK();
  for (i = 0; i < oldN; i++) if (oldGift[i].pid == pid && oldGift[i].ot == ot) r = 1 + oldGift[i].ev;
  if (bound && S.choice != XMAS_GIFT_NONE && S.txn == XMAS_TXN_COMMITTED && S.giftPid == pid && S.giftOt == ot) r = 1 + Ev_Index();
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
int P3DS_XmasEnrolled(void) { int r; LK(); r = bound && !over && S.enrolled && P3DS_XmasCfg(); /* an unreadable record closes the gift, not the hunt */ UK(); return r; }
extern int SS3DS_XmasOrnSlots(void) __attribute__((weak)); /* hook 0349: size of the original id list */
extern int SS3DS_XmasOrnActive(unsigned id) __attribute__((weak));
static void xmasActInit(void) { /* fixed ids: tell xmas.c which ids are in this event's hunt (once per event) */
  static int done; unsigned char m[XMAS_MAX_ORN / 8]; int i, n;
  if (done == 1 + Ev_Index() || !SS3DS_XmasOrnSlots || !SS3DS_XmasOrnActive) return;
  n = SS3DS_XmasOrnSlots(); if (n <= 0 || n > XMAS_MAX_ORN) return;
  for (i = 0; i < (int)sizeof m; i++) m[i] = 0;
  for (i = 0; i < n; i++) if (SS3DS_XmasOrnActive((unsigned)i)) m[i >> 3] |= (unsigned char)(1u << (i & 7));
  Xmas_SetActive(m, (unsigned)n); done = 1 + Ev_Index();
}
int P3DS_XmasCollected(unsigned id) { int r; LK(); r = bound && id < XMAS_MAX_ORN && (S.orn[id >> 3] & (1u << (id & 7))); UK(); return r; }
/* 1 = newly collected (durable now: the bit is on the SD card before the object goes away) */
int P3DS_XmasCollect(unsigned id, unsigned n) {
  int r = 0;
  LK(); xmasActInit();
  if (bound && !over && Xmas_Collect(&S, id, n)) { r = 1; persist("ornament"); PSPNativeMemLog("[XMAS] ornament %u/%u", Xmas_Count(&S, n), n); }
  UK();
  return r;
}
unsigned P3DS_XmasCount(unsigned n) { unsigned r; LK(); xmasActInit(); r = bound ? Xmas_Count(&S, n) : 0; UK(); return r; }
/* 1 = a milestone's item (P3DS_EvReward) is earned and unpaid; also after the event's last day (hook 0349 v21 asks this before it asks for the hunt) */
int P3DS_XmasRewardPending(int *ms) { int r; LK(); r = bound && P3DS_XmasCfg() && Xmas_NextReward(&S, ms); UK(); return r; }
void P3DS_XmasRewardGranted(int ms) {
  LK();
  if (Xmas_RewardGranted(&S, ms)) { rewardRam = 1; rewardMark = txnCount; }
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
    lastOn = bound && !over && S.enrolled && last.total > 0;
    last.count = Xmas_Count(&S, last.total);
    last.percent = Xmas_Percent(last.count, last.total);
    last.earned = S.milestoneEarned;
    last.paid = (S.milestonePaid | S.milestonePaid >> 8) & 0xFu;
    last.ev = Ev_Index();
    { const int set = setOf(last.ev); /* also what an earlier year's run unlocked */
      last.outfits = 1u | (set >= 0 ? C.have[set] : 0);
      last.outfitActive = set >= 0 && C.wornSet == (unsigned)set ? C.wornOut : 0; }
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

/* ---- earned outfits: kept and worn whatever the date ---- */
static void wear(int set, int out) { C.wornSet = (unsigned)set; C.wornOut = (unsigned)out; closetSave("outfit"); }
/* tap on an earned name on the event's page: wear it; tap the worn one again: normal clothes. Saved on the SD card (never in the .sav). Returns the
 * one of this event's outfits now worn. */
int P3DS_XmasToggleOutfit(int out) {
  const int set = setOf(Ev_Index()), on = P3DS_XmasEnrolled();
  int r = 0;
  LK();
  if (closetOn && set >= 0) {
    r = C.wornSet == (unsigned)set ? (int)C.wornOut : 0;
    if (on && out >= 1 && out <= 3 && (C.have[set] >> out & 1)) { r = r == out ? 0 : out; wear(set, r); }
  }
  UK();
  return r;
}
/* The wardrobe in Goldenrod (hook 0348 v13 places it and plays the menu, hook 0353 v2 draws it): every earned outfit of every event, on any day. The port
 * decides what the menu says; the hook shows the lines and hands back the one that was picked. Game thread only. One list when one event's clothes are
 * there, else first the event, then its outfits. Every line is at most 20 characters, at most WARD_MAX lines. */
#include "../../tools/xmas_art/wardrobe.inc"
#define WARD_MAX 8 /* = SS3DS_WARD_LINES in hook 0348, what fits on the screen: six sets of clothes, normal clothes and the way out */
enum { WA_LEAVE, WA_NORMAL, WA_BACK, WA_SET, WA_OUT };
static struct { char label[24]; int act, arg; } ward[WARD_MAX];
static int wardN, wardSet;
int P3DS_WardrobeOn(void) { int r; LK(); r = closetOn && P3DS_XmasCfg(); UK(); return r; }
const unsigned short *P3DS_WardrobeRects(int *n, int *h) { *n = (int)(sizeof kWardrobeRect / sizeof kWardrobeRect[0]); *h = kWardrobeH; return kWardrobeRect[0]; }
static void wardAdd(const char *s, const char *tail, int act, int arg) {
  if (wardN >= WARD_MAX) return;
  snprintf(ward[wardN].label, sizeof ward[0].label, "%s%s", s, tail); ward[wardN].act = act; ward[wardN++].arg = arg;
}
static void wardBuild(void) { /* under the lock */
  int set[EV_COUNT], n = 0, i, one;
  wardN = 0;
  for (i = 0; i < EV_COUNT; i++) if (setOf(i) == i && C.have[i]) set[n++] = i;
  if (!n) return;
  one = n == 1; if (one) wardSet = set[0];
  if (wardSet < 0) {
    for (i = 0; i < n; i++) { /* "VALENTINE'S" -> "Valentine's" */
      char t[24]; int k; const char *s = Ev_Get(set[i])->title;
      for (k = 0; s[k] && k < 23; k++) t[k] = k && s[k] >= 'A' && s[k] <= 'Z' ? (char)(s[k] + 32) : s[k];
      t[k] = 0; wardAdd(t, "", WA_SET, set[i]);
    }
  } else for (i = 1; i <= 3; i++) if (C.have[wardSet] >> i & 1)
    wardAdd(Ev_Get(wardSet)->outfit[i - 1], C.wornOut == (unsigned)i && C.wornSet == (unsigned)wardSet ? " - on" : "", WA_OUT, i);
  if (C.wornOut) wardAdd("Normal clothes", "", WA_NORMAL, 0);
  if (wardSet < 0 || one) wardAdd("Not now", "", WA_LEAVE, 0); else wardAdd("Back", "", WA_BACK, 0);
}
/* open = 1: the player just pressed A on it, start from the top. Returns the number of lines, the last one is what B picks; 0 = no outfit earned yet */
int P3DS_WardrobeMenu(int open, const char **label) {
  int i;
  LK();
  if (open) wardSet = -1;
  if (closetOn) wardBuild(); else wardN = 0;
  for (i = 0; i < wardN; i++) label[i] = ward[i].label;
  i = wardN;
  UK();
  return i;
}
/* 0 = leave, 1 = show the menu again (it changed), 2 = other clothes: load the map again so they show, 3 = that one is already on */
int P3DS_WardrobePick(int i) {
  int r = 0;
  LK();
  if (closetOn && i >= 0 && i < wardN) switch (ward[i].act) {
    case WA_SET: wardSet = ward[i].arg; r = 1; break;
    case WA_BACK: wardSet = -1; r = 1; break;
    case WA_NORMAL: wear((int)C.wornSet, 0); r = 2; break;
    case WA_OUT: if (C.wornSet == (unsigned)wardSet && C.wornOut == (unsigned)ward[i].arg) r = 3; else { wear(wardSet, ward[i].arg); r = 2; } break;
  }
  if (r == 2) PSPNativeMemLog("[XMAS] wardrobe: outfit %u of set %u on", C.wornOut, C.wornSet);
  UK();
  return r;
}
/* ---- the wardrobe's own screen: the trainer in each outfit on the touch panel (ss3ds_wardrobe_ui.h) ----------------------------------------------
 * The hook opens it and hands over the buttons of every game frame; the render thread copies the state, draws it and says so (the beat). When nobody draws
 * it (panel off, another screen over it) Keys answers XW_LIST and the hook shows the plain list above instead. What is worn changes only here, in wear(). */
enum { XW_WAIT, XW_IDLE, XW_CHANGED, XW_LEAVE, XW_LIST, XW_SND_MOVE = 0x10, XW_SND_ON = 0x20 }; /* = SS3DS_XW_* in hook 0348 */
#define XW_FIRST 24 /* game frames until the page must have been drawn once */
#define XW_LOST 90  /* ... and without a sign of it later on */
static XwView xw;
static volatile unsigned xwBeat, xwTap;
static unsigned xwSeen;
static int xwAge, xwShown, xwHold;
typedef char xwFits[1 + 3 * EV_COUNT <= XW_MAX ? 1 : -1];
/* open = 1: build the row of clothes and start at the ones worn. Returns how many there are; 0 = no outfit earned yet */
int P3DS_WardrobeUi(int open) {
  int i, k, n = 1;
  LK();
  memset(&xw, 0, sizeof xw);
  if (open && closetOn) {
    for (i = 0; i < EV_COUNT; i++) if (setOf(i) == i) for (k = 1; k <= 3; k++) if (C.have[i] >> k & 1) {
      if (C.wornOut == (unsigned)k && C.wornSet == (unsigned)i) xw.worn = n;
      xw.it[n].set = (unsigned char)i; xw.it[n++].out = (unsigned char)k;
    }
    if (n > 1) { xw.on = 1; xw.n = n; xw.cur = xw.worn; }
    xwSeen = xwBeat; xwTap = 0; xwAge = xwShown = xwHold = 0;
  }
  i = xw.n;
  UK();
  return i;
}
/* game thread, once a frame while it is open: the buttons pressed in this frame. Low half = XW_WAIT (not drawn yet), XW_IDLE, XW_CHANGED (other clothes: load the
 * map again), XW_LEAVE, XW_LIST (show the plain list); plus a sound to play. The last three close it. */
int P3DS_WardrobeUiKeys(unsigned k) {
  int r = XW_IDLE;
  LK();
  xw.tick++;
  if (xwBeat != xwSeen) { xwSeen = xwBeat; xwAge = 0; xwShown = 1; } else xwAge++;
  k |= xwTap; xwTap = 0;
  if (xw.mood == 2 && --xwHold <= 0) xw.mood = 0;
  if (!xw.on) r = XW_LEAVE;
  else if (xw.mood == 1) { if (--xwHold <= 0) r = XW_CHANGED; } /* written already: it stays on whatever happens to the screen */
  else if (xwAge > (xwShown ? XW_LOST : XW_FIRST)) r = XW_LIST;
  else if (!xwShown) r = XW_WAIT;
  else if (k & XW_KEY_B) r = XW_LEAVE;
  else if (k & XW_KEY_A) {
    if (xw.cur == xw.worn) { xw.mood = 2; xwHold = 20; r |= XW_SND_MOVE; }
    else {
      const int out = xw.it[xw.cur].out;
      wear(out ? xw.it[xw.cur].set : (int)C.wornSet, out); xw.worn = xw.cur; xw.mood = 1; xwHold = 36; r |= XW_SND_ON; /* a twirl first, then the map */
      PSPNativeMemLog("[XMAS] wardrobe: outfit %u of set %u on", C.wornOut, C.wornSet);
    }
  }
  else if (k & (XW_KEY_LEFT | XW_KEY_UP)) { xw.cur = (xw.cur + xw.n - 1) % xw.n; r |= XW_SND_MOVE; }
  else if (k & (XW_KEY_RIGHT | XW_KEY_DOWN)) { xw.cur = (xw.cur + 1) % xw.n; r |= XW_SND_MOVE; }
  if ((r & 15) >= XW_CHANGED) xw.on = 0;
  if ((r & 15) == XW_LIST) PSPNativeMemLog("[XMAS] wardrobe: its screen %s, plain list instead", xwShown ? "went away" : "was not drawn (touch panel off or busy)");
  UK();
  return r;
}
void P3DS_WardrobeUiBeat(void) { xwBeat++; }
void P3DS_WardrobeUiTap(unsigned keys) { xwTap = keys; }
int P3DS_WardrobeUiGet(XwView *v) { /* never waits: the lock is held while an outfit is written to the SD card */
  static XwView last;
  if (lkInit && LightLock_TryLock(&lk) == 0) { last = xw; UK(); }
  *v = last;
  return last.on;
}
/* ---- swap the avatar's texels + palette in place after the game read the mmodel member (hook 0352) ----------------------------
   Table-driven, one table per event (made by tools/xmas_art/make_outfits.py and make_event_outfits.py). A state with no entry, or an outfit not drawn for it, stays stock.
   Same file size and TEX0 layout, so nothing else changes. */
#include "ss3ds_xmas_outfits.h"
#include "ss3ds_val_outfits.h"
#include "ss3ds_eas_outfits.h"
#include "ss3ds_hal_outfits.h"
#define XO_TAB(t) { t, (int)(sizeof t / sizeof t[0]) }
static const struct { const XoEntry *t; int n; } kEvOutfits[EV_COUNT] = { [EV_XMAS] = XO_TAB(kXoTab), [EV_VALENTINE] = XO_TAB(kXoTabVal),
  [EV_EASTER] = XO_TAB(kXoTabEas), [EV_HALLOWEEN] = XO_TAB(kXoTabHal), [EV_NOEL] = XO_TAB(kXoTab) }; /* an event without clothes stays empty */
typedef char setsFitTheFile[EV_COUNT <= XMAS_MAX_SETS ? 1 : -1];
/* events that share a table share the clothes, so Santa earned in 2026 is the Santa of every later Christmas: the set is the first event with that table. -1 = no clothes */
static int setOf(int ev) {
  int i;
  if (ev < 0 || ev >= EV_COUNT || !kEvOutfits[ev].t) return -1;
  for (i = 0; kEvOutfits[i].t != kEvOutfits[ev].t; i++) {}
  return i;
}
static unsigned u16le(const unsigned char *p) { return p[0] | (p[1] << 8); }
static unsigned u32le(const unsigned char *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24); }
/* the TEX0 block of one avatar mmodel: 32x32 pictures of 16 colours (two pixels a byte, the left one in the low half), named "....1", "....2" ... */
typedef struct { unsigned char *t, *pal, *dict; const char *names; unsigned tdo, dsz; int cnt; } XoTex;
static int texOpen(XoTex *x, unsigned char *buf, unsigned size) {
  unsigned texoff, palinfo, p; int i;
  x->t = 0;
  for (i = 0; i + 4 < (int)size; i++) if (buf[i] == 'T' && buf[i + 1] == 'E' && buf[i + 2] == 'X' && buf[i + 3] == '0') { x->t = buf + i; break; }
  if (!x->t) return 0;
  texoff = u16le(x->t + 0x0E); x->tdo = u32le(x->t + 0x14); palinfo = u16le(x->t + 0x34);
  p = palinfo + 4 + 8 + 4 * x->t[palinfo + 1]; p += 4; x->pal = x->t + u32le(x->t + 0x38) + u16le(x->t + p) * 8;
  x->cnt = x->t[texoff + 1]; p = texoff + 4 + 8 + 4 * x->cnt; x->dsz = u16le(x->t + p); p += 4;
  x->dict = x->t + p; x->names = (const char *)x->dict + x->cnt * x->dsz;
  return 1;
}
static int texFrame(const XoTex *x, int n, unsigned char **px) { /* entry n: its picture number (0 = not one) and its pixels */
  const char *nm = x->names + n * 16; int fno = 0, k;
  for (k = 0; k < 16 && nm[k]; k++) if (nm[k] == '.') { for (k++; k < 16 && nm[k] >= '0' && nm[k] <= '9'; k++) fno = fno * 10 + nm[k] - '0'; break; }
  *px = x->t + x->tdo + u16le(x->dict + n * x->dsz) * 8;
  return fno;
}
/* the player's own clothes for the wardrobe screen: the walk (pictures 1..16) as the game read it from the ROM, before any swap. In RAM only. */
static struct { unsigned mid, got; unsigned short pal[16]; unsigned char px[16][512]; } own;
static void ownKeep(unsigned mid, const XoTex *x) {
  int i, n, f; unsigned char *px;
  if (own.mid == mid && own.got == 0xFFFF) return;
  own.mid = mid; own.got = 0;
  for (i = 0; i < 16; i++) own.pal[i] = (unsigned short)u16le(x->pal + 2 * i);
  for (n = 0; n < x->cnt; n++) if ((f = texFrame(x, n, &px)) >= 1 && f <= 16) { memcpy(own.px[f - 1], px, 512); own.got |= 1u << (f - 1); }
}
int P3DS_WardrobeSprite(int set, int out, int girl, int frame, unsigned short *px) {
  const unsigned mid = girl ? 70 : 69; int e, i, f;
  if (frame < 1 || frame > 16 || set < 0 || set >= EV_COUNT) return 0;
  if (!out) {
    if (own.mid != mid || !(own.got >> (frame - 1) & 1)) return 0;
    for (i = 0; i < 1024; i++) { const int v = own.px[frame - 1][i >> 1] >> (i & 1 ? 4 : 0) & 15; px[i] = v ? (unsigned short)(own.pal[v] | 0x8000) : 0; }
    return 1;
  }
  for (e = 0; e < kEvOutfits[set].n; e++) if (kEvOutfits[set].t[e].mid == mid && kEvOutfits[set].t[e].outfit == out) {
    const uint8_t *r = kEvOutfits[set].t[e].pix; const uint16_t *pal = kEvOutfits[set].t[e].pal;
    if (frame > kEvOutfits[set].t[e].nfr) return 0;
    for (f = 1; f < frame; f++) for (i = 0; i < 1024; r += 2) i += r[0];
    for (i = 0; i < 1024; r += 2) { int len = r[0]; const unsigned v = r[1]; for (; len > 0 && i < 1024; len--) px[i++] = v && v < 16 ? (unsigned short)(pal[v] | 0x8000) : 0; }
    return 1;
  }
  return 0;
}
void P3DS_XmasOutfitApply(unsigned mid, unsigned char *buf, unsigned size) {
  XoTex x; int worn, e, n, i, ev, ne; const XoEntry *tab;
  if (mid != 69 && mid != 70 && (mid < 71 || mid > 90) && mid != 207 && mid != 208) return;
  if ((mid == 69 || mid == 70) && texOpen(&x, buf, size)) ownKeep(mid, &x);
  LK(); worn = closetOn && P3DS_XmasCfg() ? (int)C.wornOut : 0; ev = (int)C.wornSet; UK(); if (worn < 1 || worn > 3) return;
  tab = kEvOutfits[ev].t; ne = kEvOutfits[ev].n;
  for (e = 0; e < ne; e++) if (tab[e].mid == mid && tab[e].outfit == worn) break;
  if (e == ne || !texOpen(&x, buf, size)) return;
  for (i = 0; i < 16; i++) { x.pal[2 * i] = tab[e].pal[i] & 255; x.pal[2 * i + 1] = tab[e].pal[i] >> 8; }
  { const uint8_t *fr[256]; const uint8_t *r = tab[e].pix; int nf = tab[e].nfr;
    for (int f = 1; f <= nf && f < 256; f++) { fr[f] = r; int px = 0; while (px < 1024) { px += r[0]; r += 2; } }
    for (n = 0; n < x.cnt; n++) {
      unsigned char *tex; const int fno = texFrame(&x, n, &tex);
      if (fno < 1 || fno > nf) continue;
      { const uint8_t *q = fr[fno]; int px = 0;
        while (px < 1024) { int len = q[0], v = q[1]; q += 2;
          for (; len > 0; len--, px++) if (v != kXoKeep) { unsigned char *b = tex + (px >> 5) * 16 + ((px & 31) >> 1); if (px & 1) *b = (*b & 0x0F) | (v << 4); else *b = (*b & 0xF0) | v; } } } } }
  PSPNativeMemLog("[XMAS] %s outfit %d applied to mmodel %u", Ev_Get(ev)->key, worn, mid);
}
