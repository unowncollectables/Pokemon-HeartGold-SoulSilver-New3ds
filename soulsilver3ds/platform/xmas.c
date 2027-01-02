/* Seasonal events (see xmas.h, event_defs.h and docs/EVENTS.md). */
#include "xmas.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define XM_MAGIC 0x53584A43u /* "CJXS" little-endian bytes C J X S */
#define XM_LEN 112u
#include "event_defs.h"
static int gEv, gEdition = 2026;
const EvDef *Ev_Get(int i) { return i >= 0 && i < EV_COUNT ? &kEv[i] : 0; }
int Ev_Index(void) { return gEv; }
void Ev_Use(int i, int edition) { if (Ev_Get(i)) { gEv = i; gEdition = edition; } }
/* Easter Sunday as a day of March (22 = March 22, 32 = April 1; Gregorian, any year) */
int Ev_EasterDay(int y) {
  const int a = y % 19, b = y / 100, c = y % 100, h = (19 * a + b - b / 4 - (b - (b + 8) / 25 + 1) / 3 + 15) % 30, l = (32 + 2 * (b % 4) + 2 * (c / 4) - h - c % 4) % 7;
  return 22 + h + l - 7 * ((a + 11 * h + 22 * l) / 451);
}
int Ev_Edition(const EvDef *e, int y, int m, int d) {
  const int t = m * 100 + d, a = e->m0 * 100 + e->d0, b = e->m1 * 100 + e->d1; int ed = 0;
  if (e->easter) { const int o = m == 3 ? d : m == 4 ? 31 + d : m == 5 ? 61 + d : -99, s = y > 0 ? Ev_EasterDay(y) : 999; if (o >= s - e->d0 && o <= s + e->d1) ed = y; }
  else if (a <= b) { if (t >= a && t <= b) ed = y; }
  else if (t >= a) ed = y;
  else if (t <= b) ed = y - 1;          /* over New Year: January belongs to the year before */
  return ed && (e->year ? ed == e->year : ed >= e->firstYear) ? ed : 0;
}
unsigned Ev_ItemMask(const EvDef *e) { unsigned i, m = 0; for (i = 0; i < 4; i++) if (e->reward[i].item) m |= 1u << i; return m; }
/* Gen IV keeps the gender in the low byte of the PID, and evolving never changes the PID. These five only evolve from one gender of a species
 * that has both, so the byte must be right for the baby: a Froslass was a female Snorunt. PKHeX: "PID-Gender mismatch" otherwise. */
int Ev_PidOk(unsigned species, unsigned pid) {
  const unsigned b = pid & 0xFF;
  switch (species) {
    case 478: case 413: return b < 127;  /* Froslass (Snorunt), Wormadam (Burmy): female, half of them are */
    case 475: case 414: return b >= 127; /* Gallade (Ralts), Mothim (Burmy): male */
    case 416: return b < 31;             /* Vespiquen (Combee): female, one in eight */
  }
  return 1;
}
int Ev_InHunt(const EvDef *e, unsigned id) { return id < XMAS_MAX_ORN && (e->huntAll || (e->hunt[id >> 3] >> (id & 7) & 1)); }
int Xmas_InWindow(int y, int m, int d) { const int ed = Ev_Edition(&kEv[gEv], y, m, d); return ed != 0 && ed == gEdition; }
static void giftOutfit(XmasState *s) { if (kEv[gEv].giftOutfit) s->outfitsUnlocked |= 1u << kEv[gEv].giftOutfit; }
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
  if (s->txn == XMAS_TXN_PENDING) { s->txn = XMAS_TXN_COMMITTED; giftOutfit(s); ch = 1; }
  if (ram) { s->milestonePaid = (s->milestonePaid & 0xFu) | ram; s->milestonePaid &= 0xFu; ch = 1; } /* RAM grants become PAID only now */
  if (ch) s->seq++;
  return ch;
}
int Xmas_Reconcile(XmasState *s, int found) {
  if (s->txn != XMAS_TXN_PENDING) return 0;
  s->milestonePaid &= 0xFu; /* an unsaved RAM grant was lost with the RAM: the item is owed again */
  if (found == 1) { s->txn = XMAS_TXN_COMMITTED; giftOutfit(s); s->seq++; return 1; }
  if (found == -1) { s->txn = XMAS_TXN_AMBIGUOUS; s->seq++; return 1; } /* fail closed: no second gift */
  return 0; /* not found: stays PENDING; a regrant must reuse giftPid */
}
static void earn(XmasState *s, unsigned n) {
  int m = Xmas_MilestoneCount(Xmas_Count(s, n), n);
  s->milestoneEarned |= (unsigned)m;
  { int i; for (i = 0; i < 4; i++) if ((m >> i & 1) && kEv[gEv].reward[i].outfit) s->outfitsUnlocked |= 1u << kEv[gEv].reward[i].outfit; }
}
int Xmas_Collect(XmasState *s, unsigned id, unsigned n) {
  if (n == 0 || n > XMAS_MAX_ORN || !Xmas_IsActive(id, n) || !s->enrolled) return 0;
  if (s->orn[id >> 3] & (1u << (id & 7))) return 0;
  s->orn[id >> 3] |= (unsigned char)(1u << (id & 7)); s->manifestN = n; earn(s, n); s->seq++;
  return 1;
}
int Xmas_NextReward(const XmasState *s, int *milestone) {
  int i; const unsigned pays = Ev_ItemMask(&kEv[gEv]); /* the others are outfits */
  for (i = 0; i < 4; i++)
    if ((pays >> i & 1) && (s->milestoneEarned & (1u << i)) && !(s->milestonePaid & (0x101u << i))) { if (milestone) *milestone = i; return 1; }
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
/* tmp + read-back + rename; the old file becomes the backup only if it was good */
static int writeSafe(const char *a, const char *t, const char *bk, const unsigned char *b, unsigned n, int (*good)(const unsigned char *, unsigned)) {
  FILE *f; unsigned char old[XM_LEN + 1];
  f = fopen(t, "wb"); if (!f) return 0;
  if (fwrite(b, 1, n, f) != n) { fclose(f); remove(t); return 0; }
  if (fflush(f) != 0) { fclose(f); remove(t); return 0; }
  fclose(f);
  if (!readAll(t, old, n) || memcmp(old, b, n) != 0) { remove(t); return 0; } /* read-back verify */
  if (readAll(a, old, n) && good(old, n)) { remove(bk); rename(a, bk); } /* only a VALID file becomes the backup */
  else remove(a);
  if (rename(t, a) != 0) { remove(t); return 0; }
  return 1;
}
static void names(char *a, char *t, char *bk, const char *dir, unsigned binding) {
  char k[24]; /* a yearly event has one file per year: val2027_<hash>.bin */
  if (kEv[gEv].year) sprintf(k, "%.12s", kEv[gEv].key); else sprintf(k, "%.12s%d", kEv[gEv].key, gEdition);
  sprintf(a, "%s%s_%08x.bin", dir, k, binding); sprintf(t, "%s%s_%08x.tmp", dir, k, binding); sprintf(bk, "%s%s_%08x.bak", dir, k, binding);
}
int Xmas_Load(XmasState *s, const char *dir, unsigned binding) {
  char a[300], t[300], bk[300]; unsigned char b[XM_LEN + 1]; XmasState x;
  names(a, t, bk, dir, binding);
  if (readAll(a, b, XM_LEN) && Xmas_Decode(&x, b, XM_LEN) && x.binding == binding) { *s = x; return 1; }
  if (readAll(bk, b, XM_LEN) && Xmas_Decode(&x, b, XM_LEN) && x.binding == binding) { *s = x; return 1; } /* last good copy; never overwritten by a bad file */
  Xmas_Init(s, binding);
  if (!exists(a) && !exists(bk)) return 0; /* this save never started the event */
  /* A record existed but cannot be read: the gift may already be claimed, so never offer another one and never pay the item
   * milestones again. The hunt and the outfits (nothing in the save) stay usable. */
  s->enrolled = 1; s->txn = XMAS_TXN_AMBIGUOUS; s->milestonePaid = Ev_ItemMask(&kEv[gEv]); giftOutfit(s);
  return -1;
}
static int goodState(const unsigned char *b, unsigned n) { XmasState x; return Xmas_Decode(&x, b, n); }
int Xmas_Save(XmasState *s, const char *dir) {
  char a[300], t[300], bk[300]; unsigned char b[XM_LEN]; unsigned n;
  names(a, t, bk, dir, s->binding);
  n = Xmas_Encode(s, b, sizeof b); if (n != XM_LEN) return 0;
  return writeSafe(a, t, bk, b, n, goodState);
}
/* ---- earned outfits: one small file per save, independent of any event's progress file ---- */
#define XC_MAGIC 0x4F584A43u /* "CJXO" */
#define XC_LEN 40u           /* magic, version, binding, worn set, worn outfit, 16 sets, CRC */
static int closetDecode(XmasCloset *c, const unsigned char *b, unsigned n) {
  unsigned o = XC_LEN - 4, i; XmasCloset t;
  if (n != XC_LEN || g32(b, &o) != Xmas_Crc32(b, XC_LEN - 4)) return 0;
  o = 0; if (g32(b, &o) != XC_MAGIC || g32(b, &o) != 1) return 0;
  t.binding = g32(b, &o); t.wornSet = g32(b, &o); t.wornOut = g32(b, &o);
  for (i = 0; i < XMAS_MAX_SETS; i++) { t.have[i] = b[o++]; if (t.have[i] & ~0xEu) return 0; }
  if (t.wornOut > 3 || t.wornSet >= XMAS_MAX_SETS || (t.wornOut && !(t.have[t.wornSet] >> t.wornOut & 1))) return 0;
  *c = t; return 1;
}
static int goodCloset(const unsigned char *b, unsigned n) { XmasCloset x; return closetDecode(&x, b, n); }
static void closetNames(char *a, char *t, char *bk, const char *dir, unsigned binding) {
  sprintf(a, "%soutfits_%08x.bin", dir, binding); sprintf(t, "%soutfits_%08x.tmp", dir, binding); sprintf(bk, "%soutfits_%08x.bak", dir, binding);
}
int Xmas_ClosetLoad(XmasCloset *c, const char *dir, unsigned binding) {
  char a[300], t[300], bk[300]; unsigned char b[XM_LEN + 1]; XmasCloset x;
  closetNames(a, t, bk, dir, binding);
  if ((readAll(a, b, XC_LEN) && closetDecode(&x, b, XC_LEN) && x.binding == binding) || (readAll(bk, b, XC_LEN) && closetDecode(&x, b, XC_LEN) && x.binding == binding)) { *c = x; return 1; }
  memset(c, 0, sizeof *c); c->binding = binding;
  return exists(a) || exists(bk) ? -1 : 0;
}
int Xmas_ClosetSave(const XmasCloset *c, const char *dir) {
  char a[300], t[300], bk[300]; unsigned char b[XC_LEN]; unsigned o = 0, i;
  p32(b, &o, XC_MAGIC); p32(b, &o, 1); p32(b, &o, c->binding); p32(b, &o, c->wornSet); p32(b, &o, c->wornOut);
  for (i = 0; i < XMAS_MAX_SETS; i++) b[o++] = c->have[i];
  p32(b, &o, Xmas_Crc32(b, XC_LEN - 4));
  closetNames(a, t, bk, dir, c->binding);
  return writeSafe(a, t, bk, b, XC_LEN, goodCloset);
}
