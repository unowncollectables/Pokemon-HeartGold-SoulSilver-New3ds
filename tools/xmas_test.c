/* Host test for soulsilver3ds/platform/xmas.c: gcc -I soulsilver3ds/platform tools/xmas_test.c soulsilver3ds/platform/xmas.c -o /tmp/xmas_test && /tmp/xmas_test */
#include "xmas.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static int fails, checks;
#define CK(c) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
/* tiny model of the native game: RAM holds what the player has now; DISK is the last in-game save */
typedef struct { int mon, ball, ppmax, candy; } Nat;
static Nat ram, disk;
static void nsave(void) { disk = ram; }
static void ncrash(void) { ram = disk; }
/* the event table (event_defs.h): dates, texts that the game's converter and message box can take, sane data */
static void line(const char *t, int lines, int cap) { /* printable, at most `lines` lines of 40 characters, fits the hook's buffer */
  int n = 0, l = 1, i; CK(t != 0 && t[0]); if (!t) return;
  for (i = 0; t[i]; i++) { if (t[i] == '\n') { l++; n = 0; continue; } n++; CK(n <= 40); CK((t[i] >= '0' && t[i] <= '9') || (t[i] >= 'A' && t[i] <= 'Z') || (t[i] >= 'a' && t[i] <= 'z') || strchr(" .,!?'-:/", t[i])); }
  CK(l <= lines); CK(i < cap);
}
static void events(void) {
  int e, i, j, d; char dir[] = "/tmp/evXXXXXX", d2[64]; XmasState s, t; const EvDef *v = Ev_Get(EV_VALENTINE), *x = Ev_Get(EV_XMAS);
  static const int dim[13] = { 0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
  CK(!Ev_Get(-1) && !Ev_Get(EV_COUNT));
  CK(Ev_Edition(x, 2026, 12, 24) == 2026 && Ev_Edition(x, 2027, 1, 1) == 2026 && !Ev_Edition(x, 2027, 1, 2) && !Ev_Edition(x, 2026, 1, 1) && !Ev_Edition(x, 2027, 12, 25));
  CK(!Ev_Edition(v, 2027, 2, 7) && Ev_Edition(v, 2027, 2, 8) == 2027 && Ev_Edition(v, 2027, 2, 14) == 2027 && Ev_Edition(v, 2027, 2, 16) == 2027 && !Ev_Edition(v, 2027, 2, 17));
  CK(Ev_Edition(v, 2031, 2, 14) == 2031 && !Ev_Edition(v, 2026, 2, 14) && !Ev_Edition(v, 0, 0, 0));
  { static const int es[][3] = { { 2027, 3, 28 }, { 2028, 4, 16 }, { 2029, 4, 1 }, { 2030, 4, 21 }, { 2035, 3, 25 }, { 2038, 4, 25 }, { 2285, 3, 22 } }; const EvDef *q = Ev_Get(EV_EASTER);
    for (i = 0; i < 7; i++) { CK(Ev_EasterDay(es[i][0]) == es[i][2] + (es[i][1] == 4 ? 31 : 0)); CK(Ev_Edition(q, es[i][0], es[i][1], es[i][2]) == es[i][0]); }
    CK(!Ev_Edition(q, 2027, 3, 20) && Ev_Edition(q, 2027, 3, 21) && Ev_Edition(q, 2027, 3, 29) && !Ev_Edition(q, 2027, 3, 30) && !Ev_Edition(q, 2026, 4, 5) && Ev_Edition(q, 2029, 3, 25) && Ev_Edition(q, 2029, 4, 2) && !Ev_Edition(q, 2029, 4, 3)); }
  { const EvDef *h = Ev_Get(EV_HALLOWEEN), *n = Ev_Get(EV_NOEL); CK(!Ev_Edition(h, 2027, 10, 23) && Ev_Edition(h, 2027, 10, 24) && Ev_Edition(h, 2027, 11, 1) && !Ev_Edition(h, 2027, 11, 2));
    CK(!Ev_Edition(n, 2026, 12, 25) && !Ev_Edition(n, 2027, 1, 1) && Ev_Edition(n, 2027, 12, 24) == 2027 && Ev_Edition(n, 2028, 1, 1) == 2027 && !Ev_Edition(n, 2028, 1, 2)); }
  for (i = 2026; i < 2060; i++) for (j = 1; j <= 12; j++) for (d = 1; d <= dim[j]; d++) { int on = 0; for (e = 0; e < EV_COUNT; e++) on += Ev_Edition(Ev_Get(e), i, j, d) != 0; if (on > 1) CK(!"two events on one day"); }
  for (e = 0; e < EV_COUNT; e++) {
    const EvDef *q = Ev_Get(e); int hunt = 0;
    CK(strlen(q->key) <= 12); for (i = 0; i < e; i++) CK(strcmp(q->key, Ev_Get(i)->key));
    CK((q->year != 0) != (q->firstYear != 0)); CK(q->bonusItem != 0);
    for (i = 0; i < EVT_COUNT; i++) line(q->text[i], i == EVT_PICK || i == EVT_PICK + 1 || i == EVT_PICK + 2 ? 1 : 2, i == EVT_PROGRESS || i == EVT_FOUND ? 84 : 159);
    for (i = 0; i < 3; i++) { const EvGift *g = &q->gift[i]; CK(g->species && g->species <= 493 && g->level && g->level <= 100 && g->nature < 25 && g->abilitySlot < 2 && g->item && g->moves[0]);
      for (j = 0; j < 3; j++) if (g->eggMoves[j]) CK(g->eggMoves[j] == g->moves[0] || g->eggMoves[j] == g->moves[1] || g->eggMoves[j] == g->moves[2] || g->eggMoves[j] == g->moves[3]); }
    for (i = 0; i < 4; i++) { const EvReward *r = &q->reward[i]; CK((r->item != 0) != (r->outfit != 0)); CK(r->label != 0); if (r->item) { CK(r->qty > 0); line(r->msg, 2, 96); } else CK(q->outfit[r->outfit - 1] != 0); }
    for (i = 0; i < 72; i++) hunt += Ev_InHunt(q, (unsigned)i); CK(hunt >= 4); if (!q->huntAll) CK(hunt < 72);
  }
  CK(Ev_PidOk(478, 0x1200007E) && !Ev_PidOk(478, 0x1200007F) && !Ev_PidOk(475, 126) && Ev_PidOk(475, 127) && Ev_PidOk(416, 30) && !Ev_PidOk(416, 31) && Ev_PidOk(94, 255) && Ev_PidOk(94, 0));
  /* the hook's PID search (same steps, same generator, same limit) finds a PID for every gift, whoever the trainer is */
  for (e = 0; e < EV_COUNT; e++) for (i = 0; i < 3; i++) { const EvGift *g = &Ev_Get(e)->gift[i]; unsigned r = 0x1234567u * (unsigned)(e * 3 + i + 1), k, worst = 0;
    for (j = 0; j < 40; j++) { const unsigned ot = 0x9E3779B1u * (unsigned)(j + 1) ^ r; unsigned pid = 0, ok = 0;
      for (k = 0; k < 12000000 && !ok; k++) { unsigned lo, hi, x; r = r * 1103515245u + 24691u; lo = r >> 16; r = r * 1103515245u + 24691u; hi = r >> 16; pid = lo | hi << 16;
        x = (ot & 0xFFFF) ^ (ot >> 16) ^ lo ^ hi; ok = pid && (pid & 1) == g->abilitySlot && pid % 25 == g->nature && Ev_PidOk(g->species, pid) && (x < 8) == (g->shiny != 0); }
      CK(ok); if (k > worst) worst = k; }
    if (g->shiny) printf("PID search %s %d: worst of 40 trainers %u tries\n", Ev_Get(e)->key, g->species, worst); }
  { int n = 0; for (i = 0; i < XMAS_MAX_ORN; i++) n += Ev_InHunt(v, (unsigned)i); CK(n == 14); } /* one place on the wreath each */
  /* Valentine's plays on its own file, once per year, and leaves Christmas alone */
  if (!mkdtemp(dir)) { CK(0); return; }
  sprintf(d2, "%s/", dir);
  Ev_Use(EV_XMAS, 2026); Xmas_Init(&s, 7); CK(Xmas_GiftBegin(&s, 2026, 12, 25, 1, 11, 22)); CK(Xmas_SaveDone(&s)); CK(Xmas_Save(&s, d2));
  Ev_Use(EV_VALENTINE, 2027); CK(!Xmas_InWindow(2026, 12, 25) && Xmas_InWindow(2027, 2, 14) && !Xmas_InWindow(2028, 2, 14));
  CK(Xmas_Load(&t, d2, 7) == 0 && t.choice == 0); CK(Xmas_GiftBegin(&t, 2027, 2, 14, 3, 33, 22)); CK(!Xmas_SetOutfit(&t, 1)); CK(Xmas_SaveDone(&t)); CK(t.outfitsUnlocked == 3); CK(Xmas_Save(&t, d2)); /* the gift brings the first outfit */
  { int m = -1, got = 0; for (i = 0; i < 14; i++) { CK(Xmas_Collect(&t, (unsigned)i, 14)); if (Xmas_NextReward(&t, &m)) { CK(m == 2 * got); got++; CK(Xmas_RewardGranted(&t, m)); CK(Xmas_SaveDone(&t)); } } CK(got == 2); CK(!Xmas_NextReward(&t, &m)); CK(t.outfitsUnlocked == 15); }
  Ev_Use(EV_VALENTINE, 2028); CK(Xmas_Load(&t, d2, 7) == 0 && t.choice == 0);
  Ev_Use(EV_VALENTINE, 2027); CK(Xmas_Load(&t, d2, 7) == 1 && t.giftPid == 33);
  Ev_Use(EV_XMAS, 2026); CK(Xmas_Load(&t, d2, 7) == 1 && t.giftPid == 11);
}
/* one line per gift for tools/xmas_pkhex: event, species, level, nature, ability slot, shiny, item, four moves, then the bag items the event hands out */
static void dump(void) {
  int e, i; for (e = 0; e < EV_COUNT; e++) { const EvDef *q = Ev_Get(e);
    for (i = 0; i < 3; i++) { const EvGift *g = &q->gift[i]; printf("gift %s %d %d %d %d %d %d %d %d %d %d\n", q->key, g->species, g->level, g->nature, g->abilitySlot, g->shiny, g->item, g->moves[0], g->moves[1], g->moves[2], g->moves[3]); }
    printf("item %s bonus %d 1\n", q->key, q->bonusItem); for (i = 0; i < 4; i++) if (q->reward[i].item) printf("item %s %d%% %d %d\n", q->key, 25 * (i + 1), q->reward[i].item, q->reward[i].qty); }
}
int main(int argc, char **argv) {
  XmasState s, t; unsigned char b[200]; unsigned n; int i, m; char dir[] = "/tmp/xmasXXXXXX"; char d2[300];
  if (argc > 1 && !strcmp(argv[1], "gifts")) { dump(); return 0; }
  if (!mkdtemp(dir)) return 2;
  sprintf(d2, "%s/", dir);
  /* milestone arithmetic, N not divisible by 4: N=61 -> 16, 31, 46, 61 */
  { unsigned c; for (c = 0; c <= 61; c++) { int e = (c >= 16) | ((c >= 31) << 1) | ((c >= 46) << 2) | ((c == 61) << 3); CK(Xmas_MilestoneCount(c, 61) == e); } }
  CK(Xmas_MilestoneCount(0, 0) == 0); CK(Xmas_Percent(60, 61) == 98); CK(Xmas_Percent(61, 61) == 100);
  CK(Xmas_MilestoneCount(1, 4) == 1); CK(Xmas_MilestoneCount(3, 4) == 7); CK(Xmas_MilestoneCount(4, 4) == 15);
  /* date window */
  CK(!Xmas_InWindow(2026, 12, 23)); CK(Xmas_InWindow(2026, 12, 24)); CK(Xmas_InWindow(2027, 1, 1)); CK(!Xmas_InWindow(2027, 1, 2)); CK(!Xmas_InWindow(2025, 12, 25));
  /* G04/G12: outside window refuses a NEW claim, nothing changes */
  Xmas_Init(&s, 0xA1); CK(!Xmas_GiftBegin(&s, 2026, 12, 20, XMAS_GIFT_EEVEE, 5, 6)); CK(s.txn == 0 && !s.enrolled && s.seq == 0);
  CK(!Xmas_GiftBegin(&s, 2026, 12, 25, 0, 5, 6)); CK(!Xmas_GiftBegin(&s, 2026, 12, 25, 4, 5, 6));
  /* G01: happy path: begin -> grant in RAM -> in-game save -> commit; G05: repeat is refused */
  CK(Xmas_GiftBegin(&s, 2026, 12, 25, XMAS_GIFT_DELIBIRD, 0x1234, 0x99)); CK(s.txn == XMAS_TXN_PENDING);
  ram.mon++; ram.ball++; CK(Xmas_GiftGranted(&s)); nsave(); CK(Xmas_SaveDone(&s)); CK(s.txn == XMAS_TXN_COMMITTED);
  CK(s.outfitsUnlocked & (1u << XMAS_OUT_SANTA)); CK(!Xmas_GiftMayGrant(&s));
  CK(!Xmas_GiftBegin(&s, 2026, 12, 26, XMAS_GIFT_STANTLER, 7, 7)); CK(!Xmas_GiftBegin(&s, 2026, 12, 26, XMAS_GIFT_DELIBIRD, 0x1234, 0x99));
  CK(disk.mon == 1 && disk.ball == 1);
  /* persistence round trip + corruption + foreign save */
  CK(Xmas_Save(&s, d2)); CK(Xmas_Load(&t, d2, 0xA1) && !memcmp(&s, &t, sizeof s));
  CK(!Xmas_Load(&t, d2, 0xB2) && t.txn == 0 && t.binding == 0xB2);           /* G11: a different save inherits nothing */
  { char p[300]; FILE *f; sprintf(p, "%sxmas_000000a1.bin", d2); f = fopen(p, "r+b"); fseek(f, 20, SEEK_SET); fputc(0x7F, f); fclose(f); }
  CK(Xmas_Load(&t, d2, 0xA1) == -1 && t.txn == XMAS_TXN_AMBIGUOUS);            /* G14: bad file, no .bak -> closed, never a second gift */
  CK(!Xmas_GiftMayGrant(&t) && !Xmas_GiftBegin(&t, 2026, 12, 25, XMAS_GIFT_EEVEE, 1, 2));
  { unsigned k; for (k = 0; k < 4; k++) CK(Xmas_Collect(&t, k, 4)); CK(!Xmas_NextReward(&t, &m)); CK(t.outfitsUnlocked == 15); }
  CK(Xmas_Save(&s, d2)); s.seq++; CK(Xmas_Save(&s, d2));                      /* second write makes .bak from the valid first file */
  { char p[300]; FILE *f; sprintf(p, "%sxmas_000000a1.bin", d2); f = fopen(p, "wb"); fwrite("junk", 1, 4, f); fclose(f); }
  CK(Xmas_Load(&t, d2, 0xA1) == 1 && t.txn == XMAS_TXN_COMMITTED);            /* corrupt main -> last good .bak */
  n = Xmas_Encode(&s, b, sizeof b); CK(n == 112); b[50] ^= 1; CK(!Xmas_Decode(&t, b, n)); b[50] ^= 1; CK(Xmas_Decode(&t, b, n)); CK(!Xmas_Decode(&t, b, n - 1));
  /* G10: crash at every stage of a gift; never two gifts, never a lost claim */
  { int stage;
    for (stage = 0; stage < 5; stage++) {
      memset(&ram, 0, sizeof ram); memset(&disk, 0, sizeof disk); Xmas_Init(&s, 0xC3);
      CK(Xmas_GiftBegin(&s, 2026, 12, 24, XMAS_GIFT_EEVEE, 0xBEEF, 0x42)); CK(Xmas_Save(&s, d2));    /* journal on disk first */
      if (stage >= 1) { ram.mon++; ram.ball++; Xmas_GiftGranted(&s); }
      if (stage >= 2) nsave();                                            /* native save done, sidecar not yet committed */
      if (stage >= 3) { Xmas_SaveDone(&s); Xmas_Save(&s, d2); }
      if (stage == 4) { ncrash(); }
      ncrash();                                                           /* power cut: RAM = last native save */
      Xmas_Load(&s, d2, 0xC3);                                            /* cold boot */
      Xmas_Reconcile(&s, disk.mon ? 1 : 0);                               /* evidence = identity found in the saved party/PC */
      if (disk.mon) { CK(s.txn == XMAS_TXN_COMMITTED); CK(!Xmas_GiftMayGrant(&s)); }
      else { CK(s.txn == XMAS_TXN_PENDING); CK(Xmas_GiftMayGrant(&s)); CK(Xmas_GiftBegin(&s, 2026, 12, 24, XMAS_GIFT_EEVEE, 0xBEEF, 0x42));
             CK(!Xmas_GiftBegin(&s, 2026, 12, 24, XMAS_GIFT_EEVEE, 0xBEF0, 0x42)); /* a regrant must reuse the same PID */
             CK(!Xmas_GiftBegin(&s, 2026, 12, 24, XMAS_GIFT_STANTLER, 0xBEEF, 0x42)); }  /* and the same choice */
      CK(disk.mon <= 1);
    } }
  Xmas_Init(&s, 1); s.enrolled = 1; s.txn = XMAS_TXN_PENDING; s.choice = 1; Xmas_Reconcile(&s, -1); CK(s.txn == XMAS_TXN_AMBIGUOUS); CK(!Xmas_GiftMayGrant(&s));
  /* ornaments: unique IDs, arbitrary order, thresholds, rewards exactly once, bag-full redeem, outfits */
  { unsigned N = 7, id; Xmas_Init(&s, 9); CK(!Xmas_Collect(&s, 0, N));  /* not enrolled */
    s.enrolled = 1; CK(!Xmas_Collect(&s, 7, N)); CK(!Xmas_Collect(&s, 0, 0)); CK(!Xmas_Collect(&s, 0, XMAS_MAX_ORN + 1));
    for (i = 0; i < 7; i++) { id = (unsigned)((i * 3) % 7); CK(Xmas_Collect(&s, id, N)); CK(!Xmas_Collect(&s, id, N)); CK(Xmas_Count(&s, N) == (unsigned)i + 1);
      if (i == 1) CK(Xmas_NextReward(&s, &m) && m == 0);                /* 2*4 >= 7 -> 25% at 2 */
      if (i == 3) CK(s.outfitsUnlocked & (1u << XMAS_OUT_ELF));          /* 4*2 >= 7 */
      if (i == 5) CK(s.milestoneEarned & 4);                            /* 6*4 >= 21 */
      if (i == 5) CK(!(s.outfitsUnlocked & (1u << XMAS_OUT_SNOWMAN))); }
    CK(s.outfitsUnlocked & (1u << XMAS_OUT_SNOWMAN)); CK(Xmas_Percent(6, 7) == 85);
    CK(Xmas_NextReward(&s, &m) && m == 0); CK(Xmas_RewardGranted(&s, 0)); CK(!Xmas_RewardGranted(&s, 0));
    CK(Xmas_NextReward(&s, &m) && m == 2);                              /* 25% is in RAM, next owed is 75% */
    CK(Xmas_Encode(&s, b, sizeof b) == 112); Xmas_Decode(&t, b, 112); CK(!(t.milestonePaid & 0xF00));  /* RAM grants never reach disk */
    Xmas_Reconcile(&s, 0);                                              /* no gift pending: RAM item grants stay until a save */
    CK(Xmas_SaveDone(&s)); CK(s.milestonePaid == 1); CK(Xmas_NextReward(&s, &m) && m == 2);
    CK(Xmas_RewardGranted(&s, 2)); CK(Xmas_SaveDone(&s)); CK(!Xmas_NextReward(&s, &m));
    CK(Xmas_SetOutfit(&s, XMAS_OUT_ELF)); CK(!Xmas_SetOutfit(&s, 9));
    Xmas_Init(&t, 9); t.enrolled = 1; CK(!Xmas_SetOutfit(&t, XMAS_OUT_SNOWMAN)); /* locked cannot equip */
  }
  /* crash with a RAM-granted reward and no save: owed again, once */
  { unsigned N = 4, k; Xmas_Init(&s, 5); s.enrolled = 1; for (k = 0; k < 1; k++) Xmas_Collect(&s, k, N);
    CK(Xmas_RewardGranted(&s, 0)); ram.ppmax = 1; ncrash(); Xmas_Save(&s, d2); Xmas_Load(&t, d2, 5); CK(Xmas_NextReward(&t, &m) && m == 0); CK(ram.ppmax == 0); }
    /* fixed ids (save safety): ids are the slots of the original 72-entry list; retired maps keep their id, unused */
  { XmasState f; unsigned char mask[16]; unsigned k, slots = 72, total = 0; Xmas_Init(&f, 77); f.enrolled = 1; memset(mask, 0xFF, sizeof mask);
    mask[29 >> 3] &= (unsigned char)~(1u << (29 & 7)); mask[20 >> 3] &= (unsigned char)~(1u << (20 & 7)); mask[71 >> 3] &= (unsigned char)~(1u << (71 & 7));
    for (k = 0; k < slots; k++) if (mask[k >> 3] >> (k & 7) & 1) total++;
    CK(total == 69); Xmas_SetActive(mask, slots);
    f.orn[0] = 0x07; f.orn[7] = 0x80;                        /* an old sidecar (72-id era): ids 0,1,2 and 63 collected */
    CK(Xmas_Count(&f, total) == 4); CK(!Xmas_Collect(&f, 29, total)); CK(!Xmas_Collect(&f, 20, total)); CK(!Xmas_Collect(&f, 71, total)); CK(!Xmas_Collect(&f, 72, total));
    CK(Xmas_Collect(&f, 30, total)); CK(f.orn[3] == 0x40); CK(Xmas_Count(&f, total) == 5); CK(!Xmas_Collect(&f, 30, total));
    f.orn[3] |= 0x20; f.orn[2] |= 0x10;                       /* bits of retired ids 29 and 20 never count */
    CK(Xmas_Count(&f, total) == 5); CK(Xmas_Percent(Xmas_Count(&f, total), total) == 7);
    for (k = 0; k < slots; k++) if (mask[k >> 3] >> (k & 7) & 1) f.orn[k >> 3] |= (unsigned char)(1u << (k & 7));
    CK(Xmas_Count(&f, total) == 69); CK(Xmas_MilestoneCount(69, total) == 15); Xmas_SetActive(0, 0); }
  events();
printf("%d checks, %d failed\n", checks, fails);
  return fails != 0;
}
