/* Christmas in Johto 2026: event state, durable sidecar and exactly-once reward bookkeeping (port side only; never touches the save).
 * Pure C with no 3DS calls except the log line, so tools/xmas_test.c runs it on a PC. The game thread (hook 0348) is the only caller
 * that mutates gameplay; this module only decides, records and persists. See docs/CHRISTMAS.md. */
#ifndef P3DS_XMAS_H
#define P3DS_XMAS_H
#ifdef __cplusplus
extern "C" {
#endif
#define XMAS_MAX_ORN 128                 /* bitset capacity; manifest size N must be 1..XMAS_MAX_ORN */
enum { XMAS_GIFT_NONE = 0, XMAS_GIFT_DELIBIRD = 1, XMAS_GIFT_STANTLER = 2, XMAS_GIFT_EEVEE = 3 };
enum { XMAS_TXN_NONE = 0, XMAS_TXN_PENDING = 1, XMAS_TXN_COMMITTED = 2, XMAS_TXN_AMBIGUOUS = 3 };
enum { XMAS_OUT_NORMAL = 0, XMAS_OUT_SANTA = 1, XMAS_OUT_ELF = 2, XMAS_OUT_SNOWMAN = 3 };
/* milestone index: 0 = 25% PP Max x1, 1 = 50% elf, 2 = 75% Rare Candy x5, 3 = 100% snowman */
typedef struct {
  unsigned version;            /* schema version, 1 */
  unsigned binding;            /* opaque hash of the save's identity (supplied by the game side, never logged) */
  unsigned seq;                /* bumped on every durable write */
  unsigned enrolled;           /* 1 once this save claimed or started during the window */
  unsigned choice;             /* XMAS_GIFT_* */
  unsigned txn, txnId;         /* XMAS_TXN_*, monotonic id */
  unsigned giftPid;            /* PID chosen BEFORE the grant (reconciliation evidence) */
  unsigned giftOt;             /* TID | SID<<16 of the player at grant time (reconciliation evidence) */
  unsigned manifestN;          /* denominator when the bitset was last written */
  unsigned char orn[XMAS_MAX_ORN / 8];
  unsigned milestoneEarned, milestonePaid; /* bit per milestone */
  unsigned outfitsUnlocked;    /* bit per XMAS_OUT_* (1 << out) */
  unsigned outfitActive;
} XmasState;
/* what the Pokegear tree page draws: a copy, no ids or trainer data in it (xmas_bridge.c) */
typedef struct { unsigned total, count; int percent; unsigned earned, paid; unsigned outfits, outfitActive; } XmasView;
int P3DS_XmasViewGet(XmasView *v);                      /* 1 = this save joined the event and the event is on; never waits for the SD card */
/* ---- pure rules (host-testable) ---- */
int Xmas_InWindow(int y, int m, int d);                 /* Dec 24 2026 .. Jan 1 2027 inclusive */
int Xmas_MilestoneCount(unsigned c, unsigned n);        /* bitmask of milestones reached by c of n (integer math, n==0 -> 0) */
int Xmas_Percent(unsigned c, unsigned n);               /* rounded down, 100 only when c == n */
void Xmas_SetActive(const unsigned char *mask, unsigned slots); /* fixed ids: slots = original list size, mask bit = id is in the manifest; slots 0 = every id below n */
int Xmas_IsActive(unsigned id, unsigned n);
unsigned Xmas_Count(const XmasState *s, unsigned n);    /* unique collected IDs below n, derived from the bitset */
unsigned Xmas_Crc32(const void *p, unsigned n);
/* ---- state transitions (each returns 1 if it changed state; 0 = refused/no-op) ---- */
void Xmas_Init(XmasState *s, unsigned binding);
int Xmas_GiftBegin(XmasState *s, int y, int m, int d, int choice, unsigned pid, unsigned ot); /* journal intent; no grant yet */
int Xmas_GiftGranted(XmasState *s);                     /* game granted in RAM: nothing durable changes until SaveDone */
int Xmas_SaveDone(XmasState *s);                        /* native save finished: PENDING -> COMMITTED, milestones PAID, Santa unlocked */
int Xmas_Reconcile(XmasState *s, int foundInSave);      /* boot: 1 = gift identity found in party/PC, 0 = not found, -1 = cannot tell */
int Xmas_GiftMayGrant(const XmasState *s);              /* 1 only for a fresh claim or a pending regrant of the SAME pid */
int Xmas_Collect(XmasState *s, unsigned id, unsigned n);/* set bit; once only; refuses id >= n or n == 0; updates earned/unlocks */
int Xmas_NextReward(const XmasState *s, int *milestone);/* lowest earned-but-unpaid milestone needing a bag item; 1 = yes */
int Xmas_RewardGranted(XmasState *s, int milestone);    /* RAM grant done; becomes PAID at SaveDone (until then stays earned) */
int Xmas_SetOutfit(XmasState *s, int out);              /* refuses locked outfits */
/* ---- persistence: explicit little-endian bytes, CRC32, tmp+rename, .bak fallback ---- */
unsigned Xmas_Encode(const XmasState *s, unsigned char *out, unsigned cap);  /* returns length or 0 */
int Xmas_Decode(XmasState *s, const unsigned char *in, unsigned n);          /* 1 ok; 0 bad magic/version/crc/range */
int Xmas_Load(XmasState *s, const char *dir, unsigned binding);              /* 1 loaded; 0 fresh (no file for this save); -1 files exist but none is readable: AMBIGUOUS, no gift */
int Xmas_Save(XmasState *s, const char *dir);                                /* 1 ok */
#ifdef __cplusplus
}
#endif
#endif
