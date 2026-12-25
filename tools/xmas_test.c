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
int main(void) {
  XmasState s, t; unsigned char b[200]; unsigned n; int i, m; char dir[] = "/tmp/xmasXXXXXX"; char d2[300];
  if (!mkdtemp(dir)) return 2; sprintf(d2, "%s/", dir);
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
printf("%d checks, %d failed\n", checks, fails);
  return fails != 0;
}
