/* Seasonal events (first one: Christmas in Johto 2026, hence the names): event state, durable sidecar and exactly-once reward bookkeeping
 * (port side only; never touches the save). What an event IS (dates, gifts, texts, hunt, rewards) is the table in event_defs.h; see docs/EVENTS.md.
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
enum { XMAS_OUT_NORMAL = 0, XMAS_OUT_SANTA = 1, XMAS_OUT_ELF = 2, XMAS_OUT_SNOWMAN = 3 }; /* another event has its own three under the same numbers (EvDef.outfit) */
/* ---- the event table ---- */
enum { EV_XMAS, EV_VALENTINE, EV_EASTER, EV_HALLOWEEN, EV_NOEL, EV_COUNT }; /* index = art slot too: append only */
/* line numbers of EvDef.text; hook 0348 has the same list (three lines from EVT_PICK on: one per gift) */
enum { EVT_GREET, EVT_BYE, EVT_DONE, EVT_PROGRESS, EVT_FOUND, EVT_PICK, EVT_REVEAL = EVT_PICK + 3, EVT_REVEALB = EVT_REVEAL + 3, EVT_MOVES = EVT_REVEALB + 3, EVT_COUNT = EVT_MOVES + 3 };
typedef struct { unsigned short species; unsigned char level, nature, abilitySlot, shiny; unsigned short item, eggMoves[3], moves[4]; } EvGift;
typedef struct { unsigned short item; unsigned char qty, outfit; const char *label, *msg; } EvReward; /* an item (with its message) or an outfit */
typedef struct {
  const char *key, *title;               /* key = progress file name; title = band of the panel page */
  unsigned short year, firstYear;        /* year: only that year; 0 = every year from firstYear on, each with a fresh progress file */
  unsigned char m0, d0, m1, d1;          /* first and last day, both included; may run over New Year */
  unsigned char easter;                  /* 1 = the date moves with Easter Sunday: d0 days before it to d1 days after it; m0 and m1 unused */
  EvGift gift[3]; unsigned short bonusItem; unsigned char giftOutfit;
  const char *text[EVT_COUNT];
  unsigned char huntAll, hunt[XMAS_MAX_ORN / 8]; /* which of the fixed places (hook 0349) hide something: all, or a mask of ids */
  EvReward reward[4];                    /* 25, 50, 75, 100% */
  const char *things, *complete, *outfit[3]; /* page: card title, first half of "... complete!", outfit names (0 = none) */
} EvDef;
const EvDef *Ev_Get(int i);              /* 0 when out of range */
int Ev_EasterDay(int y);                 /* Easter Sunday as a day of March: 32 = April 1 */
int Ev_Edition(const EvDef *e, int y, int m, int d); /* the year this run of the event STARTED in; 0 = not on that day */
void Ev_Use(int i, int edition);         /* the event every rule below works on; Christmas 2026 until told otherwise */
int Ev_Index(void);
unsigned Ev_ItemMask(const EvDef *e);    /* bit per milestone that pays a bag item */
int Ev_InHunt(const EvDef *e, unsigned id);
int Ev_PidOk(unsigned species, unsigned pid); /* can this evolved gift have grown up with this PID? (gender rule, xmas.c) */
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
typedef struct { unsigned total, count; int percent; unsigned earned, paid; unsigned outfits, outfitActive; int ev; } XmasView; /* ev = Ev_Get index */
int P3DS_XmasViewGet(XmasView *v);                      /* 1 = this save joined the event and the event is on; never waits for the SD card */
/* ---- the wardrobe screen (ss3ds_wardrobe_ui.h draws it, xmas_bridge.c runs it, hook 0348 feeds it the buttons) ---- */
#define XW_MAX 24                                       /* normal clothes + every outfit of every event */
enum { XW_KEY_A = 1, XW_KEY_B = 2, XW_KEY_RIGHT = 0x10, XW_KEY_LEFT = 0x20, XW_KEY_UP = 0x40, XW_KEY_DOWN = 0x80 }; /* the DS key register's bits */
typedef struct { int on, n, cur, worn, mood; unsigned tick; struct { unsigned char set, out; } it[XW_MAX]; } XwView; /* out 0 = normal clothes; mood 1 = just put on, 2 = was on already */
int P3DS_WardrobeUiGet(XwView *v);                      /* render thread: a copy; 1 = open. tick moves with every game frame of the wardrobe */
void P3DS_WardrobeUiBeat(void);                         /* render thread: the page is on the screen now */
void P3DS_WardrobeUiTap(unsigned keys);                 /* render thread: a tap on the page = this button */
int P3DS_WardrobeSprite(int set, int out, int girl, int frame, unsigned short *px); /* 32x32 RGB555 | 0x8000, 0 = clear; frame 1..16 of the walk; 0 = no picture */
/* ---- earned outfits: every set the save ever earned, and the one outfit it wears. They outlive their event (outfits_<hash>.bin) ---- */
#define XMAS_MAX_SETS 16
typedef struct {
  unsigned binding;
  unsigned char have[XMAS_MAX_SETS];     /* by set (the first event that has those clothes): bit 1 << out for each earned outfit */
  unsigned wornSet, wornOut;             /* wornOut 0 = normal clothes */
} XmasCloset;
int Xmas_ClosetLoad(XmasCloset *c, const char *dir, unsigned binding); /* 1 loaded; 0 no file yet; -1 unreadable. Empty unless 1 */
int Xmas_ClosetSave(const XmasCloset *c, const char *dir);             /* 1 ok */
/* ---- pure rules (host-testable) ---- */
int Xmas_InWindow(int y, int m, int d);                 /* the used event, in the used edition */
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
int Xmas_SaveDone(XmasState *s);                        /* native save finished: PENDING -> COMMITTED, milestones PAID, gift outfit unlocked */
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
