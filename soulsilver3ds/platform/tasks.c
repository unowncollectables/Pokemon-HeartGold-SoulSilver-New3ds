/* Daily and weekly tasks: see tasks.h. File sdmc:/3ds/soulsilver3ds/tasks.txt. Log: [TASK] lines (new day/week, progress milestones, done, reward). */
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <time.h>
#include <sys/stat.h>
#ifndef TASK_HOST_TEST
#include <3ds.h>
#endif
#include "tasks.h"
#include "achievements.h"

extern void PSPNativeMemLog(const char *, ...);
extern int P3DS_CfgInt(const char *, int);
extern void P3DS_CfgWrite(const char *, int);
extern void P3DS_Toast(const char *);
extern volatile int P3DS_PgLoc; extern char P3DS_PgName[100][20];
#ifndef TASK_DIR
#define TASK_DIR "sdmc:/3ds/soulsilver3ds/"
#endif

/* reward items: the game thread maps this index to an ITEM_* in hook 0312 (same order) */
enum { R_HEART_SCALE, R_PP_UP, R_RARE_CANDY, R_SITRUS, R_LEPPA, R_LUM, R_ULTRA_BALL, R_NUGGET, R_BIG_PEARL, R_FIRE_STONE, R_WATER_STONE, R_THUNDER_STONE,
       R_LEAF_STONE, R_MAX_REVIVE, R_PP_MAX, R_MOON_STONE, R_SUN_STONE, R_COUNT };
static const char *const kItemName[R_COUNT] = { "Heart Scale", "PP Up", "Rare Candy", "Sitrus Berry", "Leppa Berry", "Lum Berry", "Ultra Ball", "Nugget", "Big Pearl",
  "Fire Stone", "Water Stone", "Thunder Stone", "Leaf Stone", "Max Revive", "PP Max", "Moon Stone", "Sun Stone" };
typedef struct { unsigned char item, qty; } Rw;
enum { K_STEPS, K_BATTLES, K_WILD, K_CATCH, K_CATCHTYPE, K_CATCHROUTE, K_FISH, K_BERRY, K_HATCH, K_BIKE, K_COUNT };
/* GameStats slot (index into the v[] array of P3DS_TaskStep) behind each counter kind */
enum { S_STEPS, S_BIKE, S_BERRY, S_WILD, S_TRAINER, S_CATCH, S_FISH, S_HATCH, S_COUNT };
static const char *const kTypeName[18] = { "Normal", "Fighting", "Flying", "Poison", "Ground", "Rock", "Bug", "Ghost", "Steel", "???", "Fire", "Water", "Grass", "Electric", "Psychic", "Ice", "Dragon", "Dark" };
static const unsigned char kTypeOk[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 12, 13, 14, 15, 16, 17 };
/* goal ranges {min, max} per kind, daily and weekly (0 = kind not offered); every task rolls its own number in the range */
static const unsigned short kGoalD[K_COUNT][2] = { { 400, 2000 }, { 2, 6 }, { 4, 18 }, { 1, 4 }, { 1, 2 }, { 1, 3 }, { 2, 6 }, { 2, 6 }, { 0, 0 }, { 200, 1000 } };
static const unsigned short kGoalW[K_COUNT][2] = { { 3000, 12000 }, { 6, 18 }, { 30, 90 }, { 5, 12 }, { 2, 5 }, { 3, 7 }, { 6, 15 }, { 5, 12 }, { 1, 3 }, { 1500, 5000 } };
static const unsigned char kStatOf[K_COUNT] = { S_STEPS, S_TRAINER, S_WILD, S_CATCH, S_CATCH, S_CATCH, S_FISH, S_BERRY, S_HATCH, S_BIKE };

typedef struct { unsigned char kind, arg, state, item, qty; unsigned short goal, prog; } Task; /* state 0 active, 1 done and paid, 2 done and waiting; arg = type or route number */
enum { ND = 3, NW = 2 };
static Task td[ND], tw[NW];
static int dayNo = -1, weekNo = -1, loaded, onV = -1, haveBase, done_total; static unsigned rng;
static unsigned prev[S_COUNT];
typedef struct { unsigned char scope, idx, item, qty; } Pending;
static Pending pend[8]; static int npend; /* finished tasks whose reward is not in the bag yet, oldest first; survives the next rotation and a restart */
static int bagFullLogged;

/* The log writer already wakes every 100 ms. It copies progress under lk,
   then releases lk before touching the card. Only flushes take ioLock and
   they always take it first, so an old write cannot overtake a new reward. */
#ifdef TASK_HOST_TEST
#include <pthread.h>
static pthread_mutex_t lk = PTHREAD_MUTEX_INITIALIZER, ioLock = PTHREAD_MUTEX_INITIALIZER;
#define TAKE(m) pthread_mutex_lock(&(m))
#define DROP(m) pthread_mutex_unlock(&(m))
#ifndef TASK_MS
#define TASK_MS() ((unsigned long long)time(NULL) * 1000)
#endif
#else
static LightLock lk, ioLock;
#define TAKE(m) LightLock_Lock(&(m))
#define DROP(m) LightLock_Unlock(&(m))
#define TASK_MS() (svcGetSystemTick() / (SYSCLOCK_ARM11 / 1000))
#endif
#define LOCK() TAKE(lk)
#define UNLOCK() DROP(lk)
void P3DS_TaskInit(void) {
#ifndef TASK_HOST_TEST
  LightLock_Init(&lk);
  LightLock_Init(&ioLock);
#endif
}

static int daysFromCivil(int y, int m, int d) { y -= m <= 2; const int era = (y >= 0 ? y : y - 399) / 400; const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (unsigned)((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1); const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy; return era * 146097 + (int)doe - 719468; }
static int nowDay(int *secsToMidnight) { time_t t = time(NULL); struct tm *lt = localtime(&t); if (!lt) { if (secsToMidnight) *secsToMidnight = 3600; return 0; }
  if (secsToMidnight) *secsToMidnight = 86400 - (lt->tm_hour * 3600 + lt->tm_min * 60 + lt->tm_sec);
  return daysFromCivil(lt->tm_year + 1900, lt->tm_mon + 1, lt->tm_mday); } /* days since 1970-01-01 */
static unsigned hash(unsigned x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
/* badges earned (Johto + Kanto), read from the achievements the port already keeps: the only progress measure, used so every goal is doable at that point of the game */
static int badges(void) { int n = 0; for (int i = 0; i < 16; i++) if (P3DS_AchDate(i)) n++; return n; }
static int routeOk(int r) { const int b = badges(); const int mx = b < 1 ? 31 : b < 3 ? 36 : b < 5 ? 39 : 46; if (r > mx) return 0; if ((r == 40 || r == 41) && b < 5) return 0; return 1; }
static int typeOk(int t) { const int b = badges();
  if (t == 0 || t == 2 || t == 3 || t == 4 || t == 6 || t == 11 || t == 12 || t == 13) return 1; /* Normal Flying Poison Ground Bug Water Grass Electric */
  if (t == 1 || t == 5 || t == 10 || t == 14) return b >= 3; /* Fighting Rock Fire Psychic */
  if (t == 7 || t == 8 || t == 15 || t == 17) return b >= 5; /* Ghost Steel Ice Dark */
  return b >= 7; } /* Dragon */
static int kindOk(int kind) { const int b = badges(); switch (kind) { case K_FISH: case K_BERRY: return b >= 1; case K_BIKE: return b >= 3; case K_HATCH: return b >= 2; default: return 1; } }
static int routeKnown(int r) { if (!routeOk(r)) return 0; char want[16]; snprintf(want, sizeof want, "route %d", r);
  for (int i = 0; i < 100; i++) { const char *n = P3DS_PgName[i]; if (!n[0]) continue; char lo[20]; int k = 0; for (; n[k] && k < 19; k++) lo[k] = (char)tolower((unsigned char)n[k]); lo[k] = 0; if (!strcmp(lo, want)) return 1; }
  return 0; }
static int atRoute(int r) { if (P3DS_PgLoc < 0 || P3DS_PgLoc >= 100) return 0; const char *n = P3DS_PgName[P3DS_PgLoc]; char want[16]; snprintf(want, sizeof want, "route %d", r);
  char lo[20]; int k = 0; for (; n[k] && k < 19; k++) lo[k] = (char)tolower((unsigned char)n[k]); lo[k] = 0; return !strcmp(lo, want); }

static unsigned rnd(void) { if (!rng) { rng = (unsigned)time(NULL) * 2654435761u
#ifndef TASK_HOST_TEST
    ^ (unsigned)svcGetSystemTick()
#endif
    ; if (!rng) rng = 1; } rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static int taken(const Task *t, int n, int kind) { for (int i = 0; i < n; i++) if (t[i].goal && t[i].state == 0 && t[i].kind == kind) return 1; return 0; }
/* difficulty of a slot: daily slots are easy, medium, hard; weekly slots medium, hard. The goal number is rolled inside that third of the kind's range and the reward is drawn from that tier. */
static int slotDiff(int weekly, int i) { return weekly ? (i == 0 ? 1 : 2) : (i > 2 ? 2 : i); }
static const unsigned char kPoolEasy[] = { R_HEART_SCALE, R_SITRUS, R_LEPPA, R_ULTRA_BALL, R_PP_UP };
static const unsigned char kPoolMed[] = { R_PP_UP, R_RARE_CANDY, R_LUM, R_MAX_REVIVE, R_HEART_SCALE, R_ULTRA_BALL };
static const unsigned char kPoolHard[] = { R_RARE_CANDY, R_PP_MAX, R_NUGGET, R_BIG_PEARL, R_FIRE_STONE, R_WATER_STONE, R_THUNDER_STONE, R_LEAF_STONE, R_MOON_STONE, R_SUN_STONE, R_MAX_REVIVE };
static void genOne(Task *t, int n, int i, int weekly) {
  int kind = 0; const int diff = slotDiff(weekly, i);
  for (int tries = 0; tries < 80; tries++) { kind = (int)(rnd() % K_COUNT); const unsigned short *g = weekly ? kGoalW[kind] : kGoalD[kind];
    if (!g[1] || !kindOk(kind) || (tries < 50 && taken(t, n, kind))) continue;
    if (kind == K_CATCHROUTE) { int any = 0; for (int r = 29; r <= 46; r++) if (routeKnown(r)) any = 1; if (!any) continue; }
    break; }
  const unsigned short *g = weekly ? kGoalW[kind] : kGoalD[kind]; Task k; memset(&k, 0, sizeof k); k.kind = (unsigned char)kind;
  const unsigned lo = g[0] + (unsigned)(g[1] - g[0]) * (unsigned)diff / 3u, hi = g[0] + (unsigned)(g[1] - g[0]) * (unsigned)(diff + 1) / 3u;
  k.goal = (unsigned short)(lo + rnd() % (hi - lo + 1u));
  if (onV == 2) k.goal = (unsigned short)(kind == K_STEPS || kind == K_BIKE ? 10 : 1); /* TEST mode */
  if (kind == K_CATCHTYPE) { do k.arg = kTypeOk[rnd() % sizeof kTypeOk]; while (!typeOk(k.arg)); }
  if (kind == K_CATCHROUTE) { int c = 0; for (int r = 29; r <= 46; r++) if (routeKnown(r)) c++; int pick = (int)(rnd() % (unsigned)c); for (int r = 29; r <= 46; r++) if (routeKnown(r) && pick-- == 0) { k.arg = (unsigned char)r; break; } }
  const unsigned char *pool = diff == 0 ? kPoolEasy : diff == 1 ? kPoolMed : kPoolHard; const unsigned pn = diff == 0 ? sizeof kPoolEasy : diff == 1 ? sizeof kPoolMed : sizeof kPoolHard;
  k.item = pool[rnd() % pn];
  const int rare = k.item == R_NUGGET || k.item == R_BIG_PEARL || k.item == R_PP_MAX || (k.item >= R_FIRE_STONE && k.item <= R_THUNDER_STONE) || k.item == R_LEAF_STONE || k.item == R_MOON_STONE || k.item == R_SUN_STONE || k.item == R_MAX_REVIVE || k.item == R_HEART_SCALE;
  k.qty = (unsigned char)(rare ? 1u + (unsigned)(weekly && k.item == R_MAX_REVIVE) : 1 + rnd() % (unsigned)(diff + 1 + weekly));
  if (k.item == R_RARE_CANDY && diff == 2) k.qty = (unsigned char)(2 + rnd() % 2 + weekly);
  t[i] = k;
  PSPNativeMemLog("[TASK] %s %d (%s): kind %d arg %d goal %d reward %s x%d [badges %d]", weekly ? "weekly" : "daily", i, diff == 0 ? "easy" : diff == 1 ? "medium" : "hard", kind, k.arg, k.goal, kItemName[k.item], k.qty, badges()); }
static void gen(Task *t, int n, int weekly) { memset(t, 0, (size_t)n * sizeof *t); for (int i = 0; i < n; i++) genOne(t, n, i, weekly); }

typedef struct {
  Task daily[ND], weekly[NW];
  Pending rewards[8];
  int day, week, done, count;
  unsigned seed;
} TaskFile;
static unsigned changes;
static unsigned long long due;

static void dirty(void) {  /* lk held. Continuous movement must not postpone the deadline. */
  if (!changes++) due = TASK_MS() + 3000;
}

static int writeTasks(const TaskFile *data) {
  FILE *f = fopen(TASK_DIR "tasks.tmp", "w");
  if (!f) {
    if (errno != ENOENT) return 0;
    mkdir(TASK_DIR, 0777);
    f = fopen(TASK_DIR "tasks.tmp", "w");
    if (!f) return 0;
  }
  fprintf(f, "day=%d\nweek=%d\ndone=%d\nrng=%u\n", data->day, data->week, data->done, data->seed);
  for (int w = 0; w < 2; w++) for (int i = 0; i < (w ? NW : ND); i++) {
    const Task *t = w ? &data->weekly[i] : &data->daily[i];
    fprintf(f, "%c%d=%d,%d,%d,%d,%d,%d,%d\n", w ? 'w' : 'd', i, t->kind, t->arg, t->state, t->item, t->qty, t->goal, t->prog);
  }
  for (int i = 0; i < data->count; i++) {
    const Pending *p = &data->rewards[i];
    fprintf(f, "p=%d,%d,%d,%d\n", p->scope, p->idx, p->item, p->qty);
  }
  int failed = ferror(f);
  if (fclose(f) || failed) return 0;
  /* Keep the existing .tmp recovery convention when rename cannot replace. */
  if (remove(TASK_DIR "tasks.txt") && errno != ENOENT) return 0;
  return rename(TASK_DIR "tasks.tmp", TASK_DIR "tasks.txt") == 0;
}

void P3DS_TaskFlush(int force) {
  TaskFile data;
  TAKE(ioLock);
  LOCK();
  if (!changes || (!force && TASK_MS() < due)) {
    UNLOCK();
    DROP(ioLock);
    return;
  }
  const unsigned n = changes;
  changes = 0;
  data.day = dayNo; data.week = weekNo; data.done = done_total;
  data.seed = rng; data.count = npend;
  memcpy(data.daily, td, sizeof td);
  memcpy(data.weekly, tw, sizeof tw);
  memcpy(data.rewards, pend, sizeof pend);
  UNLOCK();

  const unsigned long long start = TASK_MS();
  const int ok = writeTasks(&data);
  const unsigned ms = (unsigned)(TASK_MS() - start);
  if (!ok) {
    LOCK();
    changes += n;
    due = TASK_MS() + 3000;
    UNLOCK();
    PSPNativeMemLog("[TASK] tasks.txt write failed, retry scheduled");
  } else {
    static unsigned writes;
    if (++writes <= 12 || writes % 30 == 0)
      PSPNativeMemLog("[TASK] write %s changes=%u time=%u ms total=%u", force ? "sync" : "background", n, ms, writes);
  }
  DROP(ioLock);
}
static void parseTask(Task *t, const char *s) { int a[7]; if (sscanf(s, "%d,%d,%d,%d,%d,%d,%d", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5], &a[6]) != 7) return;
  if (a[0] < 0 || a[0] >= K_COUNT || a[2] < 0 || a[2] > 2 || a[3] < 0 || a[3] >= R_COUNT || a[4] <= 0 || a[4] > 99 || a[5] <= 0) return;
  t->kind = (unsigned char)a[0]; t->arg = (unsigned char)a[1]; t->state = (unsigned char)a[2]; t->item = (unsigned char)a[3]; t->qty = (unsigned char)a[4]; t->goal = (unsigned short)a[5]; t->prog = (unsigned short)a[6]; }
static void load(void) {
  if (loaded) return; loaded = 1;
  FILE *f = fopen(TASK_DIR "tasks.txt", "r"); if (!f) f = fopen(TASK_DIR "tasks.tmp", "r"); if (!f) { PSPNativeMemLog("[TASK] no tasks.txt yet"); return; }
  char ln[96]; while (fgets(ln, sizeof ln, f)) { char *e = strchr(ln, '='); if (!e) continue; *e = 0; const char *v = e + 1;
    if (!strcmp(ln, "day")) dayNo = atoi(v); else if (!strcmp(ln, "week")) weekNo = atoi(v); else if (!strcmp(ln, "done")) done_total = atoi(v); else if (!strcmp(ln, "rng")) rng = (unsigned)strtoul(v, 0, 10);
    else if (!strcmp(ln, "p")) { int a[4]; if (npend < 8 && sscanf(v, "%d,%d,%d,%d", &a[0], &a[1], &a[2], &a[3]) == 4 && a[2] >= 0 && a[2] < R_COUNT && a[3] > 0 && a[3] < 100) { pend[npend].scope = (unsigned char)a[0]; pend[npend].idx = (unsigned char)a[1]; pend[npend].item = (unsigned char)a[2]; pend[npend++].qty = (unsigned char)a[3]; } }
    else if (ln[0] == 'd' && ln[1] >= '0' && ln[1] < '0' + ND && !ln[2]) parseTask(&td[ln[1] - '0'], v);
    else if (ln[0] == 'w' && ln[1] >= '0' && ln[1] < '0' + NW && !ln[2]) parseTask(&tw[ln[1] - '0'], v); }
  fclose(f);
  PSPNativeMemLog("[TASK] loaded day %d week %d (%d finished so far, %d rewards waiting)", dayNo, weekNo, done_total, npend); }
/* a new calendar day / week deals that list again, unfinished goals included (nothing goes stale); finished goals are replaced at once when paid (see P3DS_TaskGranted),
 * and a paid-out reward that still waits keeps waiting in the queue. Weeks start on Monday (1970-01-01 was a Thursday). */
static int rollover(void) {
  const int day = nowDay(NULL), week = (day + 3) / 7; int ch = 0;
  if (day != dayNo) { dayNo = day; gen(td, ND, 0); ch = 1; }
  if (week != weekNo) { weekNo = week; gen(tw, NW, 1); ch = 1; }
  return ch; }

int P3DS_TasksOn(void) { if (onV < 0) { const int c = P3DS_CfgInt("daily_tasks", 1); onV = c < 0 ? 0 : c > 3 ? 1 : c; PSPNativeMemLog("[TASK] daily_tasks=%d (0 off, 1 on, 2 TEST: tiny goals, 3 SYNC: write each change; port-side sidecar tasks.txt, rewards are plain bag items)", onV); } return onV != 0; }
int P3DS_TasksMode(void) { P3DS_TasksOn(); return onV; }
void P3DS_TasksSetOn(int v) { v = v < 0 ? 0 : v > 3 ? 1 : v; const int was = onV; onV = v; P3DS_CfgWrite("daily_tasks", onV); PSPNativeMemLog("[TASK] daily_tasks=%d from settings", onV);
  if (v == 2 && was != 2) { LOCK(); load(); gen(td, ND, 0); gen(tw, NW, 1); haveBase = 0; dirty(); UNLOCK(); }
  /* the field hook stops calling P3DS_TaskStep while tasks are off, so prev[] goes stale; take a new baseline when they come
     back on, or every step/catch made while off would count at once (2026-12-15 sweep) */
  else if (v && was <= 0) { LOCK(); haveBase = 0; UNLOCK(); }
  P3DS_TaskFlush(1); } /* TEST deals a fresh tiny list at once */
int P3DS_TaskCount(int scope) { return scope ? NW : ND; }
static void title(const Task *t, char *o, int n) {
  switch (t->kind) {
    case K_STEPS: snprintf(o, (size_t)n, "Walk %d steps", t->goal); break;
    case K_BATTLES: snprintf(o, (size_t)n, "Win %d trainer battle%s", t->goal, t->goal == 1 ? "" : "s"); break;
    case K_WILD: snprintf(o, (size_t)n, "Meet %d wild Pokemon", t->goal); break;
    case K_CATCH: snprintf(o, (size_t)n, "Catch %d Pokemon", t->goal); break;
    case K_CATCHTYPE: snprintf(o, (size_t)n, "Catch %d %s-type", t->goal, kTypeName[t->arg < 18 ? t->arg : 9]); break;
    case K_CATCHROUTE: snprintf(o, (size_t)n, "Catch %d on Route %d", t->goal, t->arg); break;
    case K_FISH: snprintf(o, (size_t)n, "Reel in %d fish", t->goal); break;
    case K_BERRY: snprintf(o, (size_t)n, "Plant %d berr%s", t->goal, t->goal == 1 ? "y" : "ies"); break;
    case K_HATCH: snprintf(o, (size_t)n, "Hatch %d egg%s", t->goal, t->goal == 1 ? "" : "s"); break;
    default: snprintf(o, (size_t)n, "Ride %d steps on the Bicycle", t->goal); } }
int P3DS_TaskGet(int scope, int i, P3DS_TaskView *o) {
  LOCK(); load(); if (dayNo < 0 || (scope ? weekNo < 0 : dayNo < 0)) rollover(); const Task *t = scope ? (i >= 0 && i < NW ? &tw[i] : 0) : (i >= 0 && i < ND ? &td[i] : 0);
  if (!t || !t->goal) { UNLOCK(); return 0; }
  title(t, o->title, sizeof o->title); snprintf(o->reward, sizeof o->reward, "%.20s", kItemName[t->item]);
  if (t->qty > 1) snprintf(o->reward, sizeof o->reward, "%dx %.14s", t->qty, kItemName[t->item]);
  o->diff = slotDiff(scope, i); o->prog = t->prog > t->goal ? t->goal : t->prog; o->goal = t->goal; o->state = t->state; UNLOCK(); return 1; }
void P3DS_TaskResets(int scope, char *out, int n) {
  int secs = 0; const int day = nowDay(&secs);
  if (!scope) { if (secs >= 3600) snprintf(out, (size_t)n, "resets in %dh", (secs + 1800) / 3600); else snprintf(out, (size_t)n, "resets in %dm", secs / 60 + 1); }
  else { const int left = 6 - (day + 3) % 7; if (left > 0) snprintf(out, (size_t)n, "resets in %dd", left + 1); else snprintf(out, (size_t)n, "resets in %dh", (secs + 1800) / 3600); } }

static void finish(int weekly, int i) {
  Task *t = weekly ? &tw[i] : &td[i]; t->state = 2; done_total++; 
  if (npend < 8) { pend[npend].scope = (unsigned char)weekly; pend[npend].idx = (unsigned char)i; pend[npend].item = t->item; pend[npend++].qty = t->qty; } else t->state = 1; /* queue full: nothing to wait for */
  char tt[48]; title(t, tt, sizeof tt); PSPNativeMemLog("[TASK] DONE %s: %s", weekly ? "weekly" : "daily", tt); }
static void add(Task *t, int weekly, int i, unsigned d) {
  if (!d || t->state || !t->goal) return; const unsigned np = t->prog + d > 60000u ? 60000u : t->prog + d; t->prog = (unsigned short)np;
  if (t->prog >= t->goal) finish(weekly, i); }
void P3DS_TaskStep(const unsigned *v, int n, int sp, int t1, int t2) {
  LOCK(); load(); unsigned d[S_COUNT]; const int first = !haveBase;
  for (int s = 0; s < S_COUNT; s++) { const unsigned cur = s < n ? v[s] : prev[s]; d[s] = first || cur < prev[s] ? 0 : cur - prev[s]; prev[s] = cur; }
  haveBase = 1; int ch = rollover(), urgent = ch;
  if (P3DS_TasksOn()) {
    for (int w = 0; w < 2; w++) for (int i = 0; i < (w ? NW : ND); i++) { Task *t = w ? &tw[i] : &td[i]; unsigned a = d[kStatOf[t->kind]]; if (!a) continue;
      if (t->kind == K_CATCHTYPE) a = (sp > 0 && (t1 == t->arg || t2 == t->arg)) ? 1 : 0; /* one catch per step call is the normal case */
      else if (t->kind == K_CATCHROUTE) a = atRoute(t->arg) ? a : 0;
      if (a && !t->state && t->goal) {
        add(t, w, i, a);
        ch = 1;
        if (onV == 3 || t->state || (t->kind != K_STEPS && t->kind != K_BIKE)) urgent = 1;
      } }
    if (d[S_CATCH]) PSPNativeMemLog("[TASK] %u catch(es): species %d types %d/%d at '%s'", d[S_CATCH], sp, t1, t2, P3DS_PgLoc >= 0 && P3DS_PgLoc < 100 ? P3DS_PgName[P3DS_PgLoc] : ""); }
  if (ch) dirty();
  UNLOCK();
  if (urgent) P3DS_TaskFlush(1); }
int P3DS_TaskPending(int *item, int *qty) {
  LOCK(); int ok = 0;
  if (P3DS_TasksOn() && npend > 0) { *item = pend[0].item; *qty = pend[0].qty; ok = 1; }
  UNLOCK(); return ok; }
void P3DS_TaskGranted(int ok) {
  LOCK(); if (npend <= 0) { UNLOCK(); return; }
  const int w = pend[0].scope, i = pend[0].idx; Task *t = w ? (i < NW ? &tw[i] : 0) : (i < ND ? &td[i] : 0); struct { unsigned char item, qty; } rs = { pend[0].item, pend[0].qty }; 
  if (ok) { char tx[64]; if (t && t->state == 2) genOne(w ? tw : td, w ? NW : ND, i, w); memmove(pend, pend + 1, (size_t)(npend - 1) * sizeof pend[0]); npend--; bagFullLogged = 0; dirty();
    PSPNativeMemLog("[TASK] reward paid: %dx %s", rs.qty, kItemName[rs.item]); snprintf(tx, sizeof tx, "TASK DONE: +%d %s", rs.qty, kItemName[rs.item]); P3DS_Toast(tx); }
  else if (!bagFullLogged) { bagFullLogged = 1; PSPNativeMemLog("[TASK] bag full: %dx %s waits", rs.qty, kItemName[rs.item]); P3DS_Toast("TASK DONE: BAG FULL, REWARD WAITS"); }
  UNLOCK();
  if (ok) P3DS_TaskFlush(1); }
