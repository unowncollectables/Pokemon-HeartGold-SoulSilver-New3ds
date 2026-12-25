/* Christmas in Johto 2026 (see xmas.h and docs/CHRISTMAS.md). */
#include "xmas.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define XM_MAGIC 0x53584A43u /* "CJXS" little-endian bytes C J X S */
#define XM_LEN 112u
int Xmas_InWindow(int y, int m, int d) { return (y == 2026 && m == 12 && d >= 24 && d <= 31) || (y == 2027 && m == 1 && d == 1); }
int Xmas_MilestoneCount(unsigned c, unsigned n) {
  int m = 0;
  if (n == 0 || n > XMAS_MAX_ORN || c > n) return 0;
  if (4u * c >= n) m |= 1;
  if (2u * c >= n) m |= 2;
  if (4u * c >= 3u * n) m |= 4;
  if (c == n) m |= 8;
  return m;
}
int Xmas_Percent(unsigned c, unsigned n) { if (n == 0 || c > n) return 0; if (c == n) return 100; return (int)((c * 100u) / n); }
/* Fixed ids: an ornament's id is its slot in the ORIGINAL 72-entry list and never changes. A removed map keeps its id, unused (inactive); the total is the
 * number of active ids and counting, milestones and pickup only look at active ids. Without a mask (host tests) every id below n is active. */
static unsigned char gAct[XMAS_MAX_ORN / 8]; static unsigned gSlots;
void Xmas_SetActive(const unsigned char *mask, unsigned slots) {
  memset(gAct, 0, sizeof gAct); gSlots = 0;
  if (!mask || slots == 0 || slots > XMAS_MAX_ORN) return;
  memcpy(gAct, mask, (slots + 7) / 8); gSlots = slots;
}
int Xmas_IsActive(unsigned id, unsigned n) { if (gSlots) return id < gSlots && (gAct[id >> 3] & (1u << (id & 7))); return id < n; }
unsigned Xmas_Count(const XmasState *s, unsigned n) {
  unsigned i, c = 0;
  if (gSlots) { for (i = 0; i < gSlots; i++) if ((gAct[i >> 3] & (1u << (i & 7))) && (s->orn[i >> 3] & (1u << (i & 7)))) c++; return c; }
  if (n > XMAS_MAX_ORN) n = XMAS_MAX_ORN;
  for (i = 0; i < n; i++) if (s->orn[i >> 3] & (1u << (i & 7))) c++;
  return c;
}
unsigned Xmas_Crc32(const void *p, unsigned n) {
  const unsigned char *b = (const unsigned char *)p; unsigned c = 0xFFFFFFFFu, i, k;
  for (i = 0; i < n; i++) { c ^= b[i]; for (k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
  return ~c;
}
void Xmas_Init(XmasState *s, unsigned binding) { memset(s, 0, sizeof *s); s->version = 1; s->binding = binding; s->outfitActive = XMAS_OUT_NORMAL; s->outfitsUnlocked = 1u << XMAS_OUT_NORMAL; }
int Xmas_GiftMayGrant(const XmasState *s) { return s->txn == XMAS_TXN_NONE || s->txn == XMAS_TXN_PENDING; }
int Xmas_GiftBegin(XmasState *s, int y, int m, int d, int choice, unsigned pid, unsigned ot) {
  if (choice < XMAS_GIFT_DELIBIRD || choice > XMAS_GIFT_EEVEE) return 0;
  if (s->txn == XMAS_TXN_PENDING) { /* regrant after a lost save: the SAME gift and identity only */
    return (unsigned)choice == s->choice && pid == s->giftPid && ot == s->giftOt;
  }
  if (s->txn != XMAS_TXN_NONE || s->choice != XMAS_GIFT_NONE) return 0; /* committed or ambiguous: never again */
  if (!Xmas_InWindow(y, m, d)) return 0;                                /* only a NEW claim is window-gated */
  s->enrolled = 1; s->choice = (unsigned)choice; s->txn = XMAS_TXN_PENDING; s->txnId++; s->giftPid = pid; s->giftOt = ot; s->seq++;
  return 1;
}
int Xmas_GiftGranted(XmasState *s) { return s->txn == XMAS_TXN_PENDING; }
int Xmas_SaveDone(XmasState *s) {
  int ch = 0; unsigned ram = (s->milestonePaid >> 8) & 0xFu;
  if (s->txn == XMAS_TXN_PENDING) { s->txn = XMAS_TXN_COMMITTED; s->outfitsUnlocked |= 1u << XMAS_OUT_SANTA; ch = 1; }
  if (ram) { s->milestonePaid = (s->milestonePaid & 0xFu) | ram; s->milestonePaid &= 0xFu; ch = 1; } /* RAM grants become PAID only now */
  if (ch) s->seq++;
  return ch;
}
int Xmas_Reconcile(XmasState *s, int found) {
  if (s->txn != XMAS_TXN_PENDING) return 0;
  s->milestonePaid &= 0xFu; /* an unsaved RAM grant was lost with the RAM: the item is owed again */
  if (found == 1) { s->txn = XMAS_TXN_COMMITTED; s->outfitsUnlocked |= 1u << XMAS_OUT_SANTA; s->seq++; return 1; }
  if (found == -1) { s->txn = XMAS_TXN_AMBIGUOUS; s->seq++; return 1; } /* fail closed: no second gift */
  return 0; /* not found: stays PENDING; a regrant must reuse giftPid */
}
static void earn(XmasState *s, unsigned n) {
  int m = Xmas_MilestoneCount(Xmas_Count(s, n), n);
  s->milestoneEarned |= (unsigned)m;
  if (m & 2) s->outfitsUnlocked |= 1u << XMAS_OUT_ELF;
  if (m & 8) s->outfitsUnlocked |= 1u << XMAS_OUT_SNOWMAN;
}
int Xmas_Collect(XmasState *s, unsigned id, unsigned n) {
  if (n == 0 || n > XMAS_MAX_ORN || !Xmas_IsActive(id, n) || !s->enrolled) return 0;
  if (s->orn[id >> 3] & (1u << (id & 7))) return 0;
  s->orn[id >> 3] |= (unsigned char)(1u << (id & 7)); s->manifestN = n; earn(s, n); s->seq++;
  return 1;
}
int Xmas_NextReward(const XmasState *s, int *milestone) {
  int i; /* only milestones 0 (PP Max) and 2 (Rare Candy x5) pay a bag item; 1 and 3 are outfits */
  for (i = 0; i < 4; i += 2)
    if ((s->milestoneEarned & (1u << i)) && !(s->milestonePaid & (0x101u << i))) { if (milestone) *milestone = i; return 1; }
  return 0;
}
int Xmas_RewardGranted(XmasState *s, int ms) {
  if (ms < 0 || ms > 3 || !(s->milestoneEarned & (1u << ms)) || (s->milestonePaid & (0x101u << ms))) return 0;
  s->milestonePaid |= 1u << (8 + ms); /* RAM only until SaveDone; never persisted as PAID before the native save */
  return 1;
}
int Xmas_SetOutfit(XmasState *s, int out) {
  if (out < 0 || out > 3 || !(s->outfitsUnlocked & (1u << out))) return 0;
  if (s->outfitActive == (unsigned)out) return 0;
  s->outfitActive = (unsigned)out; s->seq++; return 1;
}
static void p32(unsigned char *b, unsigned *o, unsigned v) { b[(*o)++] = (unsigned char)v; b[(*o)++] = (unsigned char)(v >> 8); b[(*o)++] = (unsigned char)(v >> 16); b[(*o)++] = (unsigned char)(v >> 24); }
static unsigned g32(const unsigned char *b, unsigned *o) { unsigned v = b[*o] | (b[*o + 1] << 8) | (b[*o + 2] << 16) | ((unsigned)b[*o + 3] << 24); *o += 4; return v; }
unsigned Xmas_Encode(const XmasState *s, unsigned char *out, unsigned cap) {
  unsigned o = 0, i;
  if (cap < XM_LEN) return 0;
  memset(out, 0, XM_LEN);
  p32(out, &o, XM_MAGIC); p32(out, &o, s->version); p32(out, &o, s->binding); p32(out, &o, s->seq);
  p32(out, &o, s->enrolled); p32(out, &o, s->choice); p32(out, &o, s->txn); p32(out, &o, s->txnId);
  p32(out, &o, s->giftPid); p32(out, &o, s->giftOt); p32(out, &o, s->manifestN);
  p32(out, &o, s->milestoneEarned); p32(out, &o, s->milestonePaid & 0xFu); /* RAM-granted bits are never written */
  p32(out, &o, s->outfitsUnlocked); p32(out, &o, s->outfitActive);
  for (i = 0; i < XMAS_MAX_ORN / 8; i++) out[o++] = s->orn[i];
  /* o = 60 + 16 = 76; pad to XM_LEN - 4 then CRC */
  o = XM_LEN - 4; p32(out, &o, Xmas_Crc32(out, XM_LEN - 4));
  return XM_LEN;
}
int Xmas_Decode(XmasState *s, const unsigned char *in, unsigned n) {
  unsigned o = 0, i; XmasState t;
  if (n != XM_LEN) return 0;
  { unsigned o2 = XM_LEN - 4; if (g32(in, &o2) != Xmas_Crc32(in, XM_LEN - 4)) return 0; }
  memset(&t, 0, sizeof t);
  if (g32(in, &o) != XM_MAGIC) return 0;
  t.version = g32(in, &o); if (t.version != 1) return 0;
  t.binding = g32(in, &o); t.seq = g32(in, &o); t.enrolled = g32(in, &o); t.choice = g32(in, &o); t.txn = g32(in, &o); t.txnId = g32(in, &o);
  t.giftPid = g32(in, &o); t.giftOt = g32(in, &o); t.manifestN = g32(in, &o); t.milestoneEarned = g32(in, &o); t.milestonePaid = g32(in, &o);
  t.outfitsUnlocked = g32(in, &o); t.outfitActive = g32(in, &o);
  for (i = 0; i < XMAS_MAX_ORN / 8; i++) t.orn[i] = in[o++];
  if (t.choice > 3 || t.txn > 3 || t.enrolled > 1 || t.manifestN > XMAS_MAX_ORN || t.milestoneEarned > 15 || t.milestonePaid > 15 ||
      t.outfitActive > 3 || !(t.outfitsUnlocked & 1) || t.outfitsUnlocked > 15 || !(t.outfitsUnlocked & (1u << t.outfitActive))) return 0;
  *s = t; return 1;
}
static int readAll(const char *path, unsigned char *b, unsigned n) { FILE *f = fopen(path, "rb"); unsigned got; if (!f) return 0; got = (unsigned)fread(b, 1, n + 1, f); fclose(f); return got == n; }
static int exists(const char *path) { FILE *f = fopen(path, "rb"); if (!f) return 0; fclose(f); return 1; }
static void names(char *a, char *t, char *bk, const char *dir, unsigned binding) {
  sprintf(a, "%sxmas_%08x.bin", dir, binding); sprintf(t, "%sxmas_%08x.tmp", dir, binding); sprintf(bk, "%sxmas_%08x.bak", dir, binding);
}
int Xmas_Load(XmasState *s, const char *dir, unsigned binding) {
  char a[300], t[300], bk[300]; unsigned char b[XM_LEN]; XmasState x;
  names(a, t, bk, dir, binding);
  if (readAll(a, b, XM_LEN) && Xmas_Decode(&x, b, XM_LEN) && x.binding == binding) { *s = x; return 1; }
  if (readAll(bk, b, XM_LEN) && Xmas_Decode(&x, b, XM_LEN) && x.binding == binding) { *s = x; return 1; } /* last good copy; never overwritten by a bad file */
  Xmas_Init(s, binding);
  if (!exists(a) && !exists(bk)) return 0; /* this save never started the event */
  /* A record existed but cannot be read: the gift may already be claimed, so never offer another one and never pay the item
   * milestones again. The hunt and the outfits (nothing in the save) stay usable. */
  s->enrolled = 1; s->txn = XMAS_TXN_AMBIGUOUS; s->milestonePaid = 5; s->outfitsUnlocked |= 1u << XMAS_OUT_SANTA;
  return -1;
}
int Xmas_Save(XmasState *s, const char *dir) {
  char a[300], t[300], bk[300]; unsigned char b[XM_LEN]; unsigned n; FILE *f; unsigned char old[XM_LEN]; XmasState x;
  names(a, t, bk, dir, s->binding);
  n = Xmas_Encode(s, b, sizeof b); if (n != XM_LEN) return 0;
  f = fopen(t, "wb"); if (!f) return 0;
  if (fwrite(b, 1, n, f) != n) { fclose(f); remove(t); return 0; }
  if (fflush(f) != 0) { fclose(f); remove(t); return 0; }
  fclose(f);
  { unsigned char chk[XM_LEN]; if (!readAll(t, chk, XM_LEN) || memcmp(chk, b, n) != 0) { remove(t); return 0; } } /* read-back verify */
  if (readAll(a, old, XM_LEN) && Xmas_Decode(&x, old, XM_LEN)) { remove(bk); rename(a, bk); } /* only a VALID file becomes the backup */
  else remove(a);
  if (rename(t, a) != 0) { remove(t); return 0; }
  return 1;
}
