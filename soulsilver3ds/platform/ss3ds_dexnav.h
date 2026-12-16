/* ss3ds_dexnav.h - DexNav-style search (hook 0313, 0110 block v31). Included once, from render3ds.cpp.
 *
 * Pick a species in the Pokedex finder (JOHTO map, tap a wild-list name) and tap SEARCH. While the search is on, the next
 * visible wild Pokemon that spawns on a map where that species lives right now (time of day, swarm, radio) is that species.
 * Sneak up on it: running or cycling within 3 tiles makes it flee and the chain is lost. Battle it (win or catch) and the
 * chain goes up by one and a new one steps out. Longer chains give better shiny odds (extra rolls at the Shiny odds setting),
 * perfect IVs (1 at chain 5, 2 at 10, 3 at 20) and a better chance of an egg move (from the game's own egg move list).
 * Random moment: now and then a "brilliant" one shows up (drawn big, +1 perfect IV, egg move for sure).
 * Search level (per species, permanent): +1 for each searched one battled. It adds shiny rolls (+1 per 10), egg move and
 * held item chances, and makes brilliant ones likelier. Its details (level, perfect IVs, egg move, held item) are decided
 * when it appears and shown on the finder card / a toast once the player is within 4 tiles.
 * The shared top-screen notification renderer wraps long messages.
 * Chain state lives in sdmc:/3ds/soulsilver3ds/dexnav.txt, never in the save. Toggle: L+R+Y > BATTLE > DexNav search
 * (key dexnav, default ON; it does nothing until SEARCH is tapped). Log tag [DEXNAV].
 */
#pragma once
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#include "p3ds_speciesnames.h"
/* kP3dsMove (p3ds_movenames.h) comes from render3ds.cpp, which includes it right before this file */

extern "C" {
int P3DS_CfgInt(const char *, int);
void P3DS_CfgWrite(const char *, int);
void P3DS_Toast(const char *);
void PSPNativeMemLog(const char *, ...);
int P3DS_HuntRateOdds(void);
int P3DS_RomNarcMember(const char *path, int member, unsigned char *dst, unsigned cap);

volatile unsigned P3DS_DexNavGen; /* bumped on every change the finder card shows (render3ds.cpp redraws the panel) */

#define DN_FILE "sdmc:/3ds/soulsilver3ds/dexnav.txt"
#define DN_SPECIES 494
static int dnOnV = -1, dnLoaded, dnTarget, dnChain, dnNotHereMap = -1, dnNotHere;
/* the species dnChain belongs to: kept when a search is stopped, so restarting the same species resumes the chain but any
   other species starts at 0 (before 2026-12-16 a stop set dnTarget to 0 and the next species inherited the old chain;
   Platinum sweep 2026-12-15) */
static int dnChainSp;
/* the one out in the world right now (slot 1..6, 0 none) and what was decided for it at spawn */
static int dnSlot, dnSlotSp, dnSlotLv, dnBrill, dnIvs, dnEgg, dnItem, dnShiny, dnRevealed;
static unsigned short dnBest[DN_SPECIES], dnLevel[DN_SPECIES];
static unsigned dnSeed;
static unsigned dnRand(unsigned n) {
  if (!dnSeed) dnSeed = (unsigned)svcGetSystemTick() | 1u;
  dnSeed ^= dnSeed << 13; dnSeed ^= dnSeed >> 17; dnSeed ^= dnSeed << 5;
  return n ? dnSeed % n : 0; }
static const char *dnName(int sp) { return sp > 0 && sp < DN_SPECIES ? kP3dsSpecies[sp] : "?"; }
static void dnToast(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void dnToast(const char *fmt, ...) {
  char t[64]; va_list ap; va_start(ap, fmt); vsnprintf(t, sizeof t, fmt, ap); va_end(ap);
  for (char *c = t; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
  P3DS_Toast(t); }

static void dnLoad() {
  if (dnLoaded) return;
  dnLoaded = 1;
  FILE *f = fopen(DN_FILE, "r"); if (!f) { PSPNativeMemLog("[DEXNAV] no dexnav.txt yet (fresh start)"); return; }
  char l[64]; int a, b, haveSp = 0;
  while (fgets(l, sizeof l, f)) {
    if (sscanf(l, "chainsp=%d", &a) == 1) { dnChainSp = a > 0 && a < DN_SPECIES ? a : 0; haveSp = 1; continue; }
    if (sscanf(l, "target=%d", &a) == 1) dnTarget = a > 0 && a < DN_SPECIES ? a : 0;
    else if (sscanf(l, "chain=%d", &a) == 1) dnChain = a < 0 ? 0 : a > 9999 ? 9999 : a;
    else if (sscanf(l, "best %d=%d", &a, &b) == 2 && a > 0 && a < DN_SPECIES) dnBest[a] = (unsigned short)(b < 0 ? 0 : b > 9999 ? 9999 : b);
    else if (sscanf(l, "level %d=%d", &a, &b) == 2 && a > 0 && a < DN_SPECIES) dnLevel[a] = (unsigned short)(b < 0 ? 0 : b > 999 ? 999 : b);
  }
  fclose(f);
  if (!haveSp) dnChainSp = dnTarget; /* file from before chainsp= existed: the chain is the current target's (or nobody's) */
  if (!dnChainSp) dnChain = 0;
  PSPNativeMemLog("[DEXNAV] loaded: searching %s, chain %d, search lv %d", dnTarget ? dnName(dnTarget) : "nothing", dnChain, dnTarget ? dnLevel[dnTarget] : 0);
}
static void dnSave() {
  FILE *f = fopen(DN_FILE, "w"); if (!f) { PSPNativeMemLog("[DEXNAV] could not write dexnav.txt"); return; }
  fprintf(f, "# DexNav search (L+R+Y > BATTLE > DexNav search). Port file, never the save.\ntarget=%d\nchain=%d\nchainsp=%d\n", dnTarget, dnChain, dnChainSp);
  for (int s = 1; s < DN_SPECIES; s++) { if (dnBest[s]) fprintf(f, "best %d=%d\n", s, dnBest[s]); if (dnLevel[s]) fprintf(f, "level %d=%d\n", s, dnLevel[s]); }
  fclose(f);
}

int P3DS_DexNavCfg(void) {
  if (dnOnV < 0) { dnOnV = P3DS_CfgInt("dexnav", 1) != 0; PSPNativeMemLog("[DEXNAV] dexnav=%d (finder SEARCH chip, chain in dexnav.txt)", dnOnV); }
  return dnOnV; }
void P3DS_DexNavSetCfg(int v) {
  dnOnV = v != 0; P3DS_CfgWrite("dexnav", dnOnV); dnSlot = 0; P3DS_DexNavGen++;
  PSPNativeMemLog("[DEXNAV] dexnav=%d from settings", dnOnV); }
int P3DS_DexNavTarget(void) { if (!P3DS_DexNavCfg()) return 0; dnLoad(); return dnTarget; }
int P3DS_DexNavChain(void) { dnLoad(); return dnChain; }
int P3DS_DexNavBest(int sp) { dnLoad(); return sp > 0 && sp < DN_SPECIES ? dnBest[sp] : 0; }
int P3DS_DexNavLevel(int sp) { dnLoad(); return sp > 0 && sp < DN_SPECIES ? dnLevel[sp] : 0; }

/* ---- odds (all from the chain and the species' search level) ---- */
static int dnLvOf(int sp) { return sp > 0 && sp < DN_SPECIES ? dnLevel[sp] : 0; }
static int dnLv() { return dnLvOf(dnTarget); }
static int dnOdds() { const int o = P3DS_HuntRateOdds(); return o > 1 ? o : 8192; }
/* shiny rolls: 1 + chain/2 (max +30), +1 per 10 search levels (max +10), +20 on every 50th in a chain, +5 brilliant */
static int dnRollsLv(int chain, int brilliant, int lvS) {
  int r = 1 + (chain > 60 ? 60 : chain) / 2 + (lvS / 10 > 10 ? 10 : lvS / 10);
  if (chain > 0 && (chain + 1) % 50 == 0) r += 20; /* the one that would make the chain 50, 100, ... */
  return r + (brilliant ? 5 : 0); }
static int dnRolls(int chain, int brilliant) { return dnRollsLv(chain, brilliant, dnLv()); }
static int dnIvsFor(int chain, int lvS) { int iv = chain >= 20 ? 3 : chain >= 10 ? 2 : chain >= 5 ? 1 : 0; if (lvS >= 30 && iv < 1) iv = 1; return iv; }
static int dnEggPctFor(int chain, int lvS) { const int e = 10 + chain * 3 + lvS / 2; return e > 75 ? 75 : e; }
static int dnItemPctFor(int chain, int lvS) { const int e = 5 + lvS / 2 + chain; return e > 50 ? 50 : e; }
/* "1 in N" for the next one, for the card and the chain toast */
int P3DS_DexNavShinyOneIn(void) { dnLoad(); const int r = dnRolls(dnChain, 0); const int n = dnOdds() / (r > 0 ? r : 1); return n > 1 ? n : 1; }

/* finder card SEARCH chip: start searching this species, or stop when it is already the one */
void P3DS_DexNavTap(int sp) {
  if (sp <= 0 || sp >= DN_SPECIES) return;
  if (!P3DS_DexNavCfg()) { dnToast("DEXNAV IS OFF"); return; }
  dnLoad();
  if (dnTarget == sp) {
    dnTarget = 0; dnSlot = 0; dnSave(); P3DS_DexNavGen++;
    dnToast("SEARCH STOPPED");
    PSPNativeMemLog("[DEXNAV] search for %s stopped (chain %d kept)", dnName(sp), dnChain); return; }
  const int was = dnChain, old = dnChainSp;
  if (old != sp) dnChain = 0; /* a new species starts a new chain, also after a stop */
  dnChainSp = sp;
  dnTarget = sp; dnSlot = 0; dnNotHereMap = -1; dnNotHere = 0; dnSave(); P3DS_DexNavGen++;
  dnToast("SEARCHING %s", dnName(sp));
  PSPNativeMemLog("[DEXNAV] search started: %s (chain %d, search lv %d, shiny 1 in %d%s)", dnName(sp), dnChain, dnLevel[sp], P3DS_DexNavShinyOneIn(), old != sp && was ? ", the old chain ended" : "");
}

/* field side (0110 block): species to put in the next visible spawn, 0 = none */
int P3DS_DexNavWant(void) { if (!P3DS_DexNavCfg()) return 0; dnLoad(); return dnTarget && !dnSlot ? dnTarget : 0; }
int P3DS_DexNavSlot(void) { return dnSlot; }
/* the searched species does not live on this map right now: say so once per map */
void P3DS_DexNavNotHere(int map) {
  if (map == dnNotHereMap) return;
  dnNotHereMap = map; dnNotHere = 1; P3DS_DexNavGen++;
  dnToast("NO %s HERE NOW", dnName(dnTarget)); PSPNativeMemLog("[DEXNAV] %s not in map %d's table now", dnName(dnTarget), map); }
/* +1 level per 10 in the chain (max +5) */
int P3DS_DexNavLevelBonus(void) { const int b = dnChain / 10; return b > 5 ? 5 : b; }
/* random moment: a brilliant one. 1 in 40 / 20 / 10 by chain, one step likelier from search level 20 */
int P3DS_DexNavBrilliantRoll(void) { int n = dnChain >= 30 ? 10 : dnChain >= 10 ? 20 : 40; if (dnLv() >= 20) n = n * 2 / 3; return dnRand((unsigned)n) == 0; }
int P3DS_DexNavShinyRoll(int brilliant) {
  const int odds = dnOdds(), rolls = dnRolls(dnChain, brilliant);
  for (int r = 0; r < rolls; r++) if (dnRand((unsigned)odds) == 0) { PSPNativeMemLog("[DEXNAV] SHINY on roll %d of %d (chain %d, search lv %d, 1 in %d)", r + 1, rolls, dnChain, dnLv(), odds); return 1; }
  return 0; }
/* one random egg move of this species from the game's own list (a/2/2/9 kowaza_list: species+20000, then its moves), 0 = none */
static int dnEggMovePick(int sp) {
  static unsigned char buf[12288]; static int len = -1;
  if (len < 0) { len = P3DS_RomNarcMember("a/2/2/9", 0, buf, sizeof buf); PSPNativeMemLog("[DEXNAV] egg move list a/2/2/9: %d bytes", len); }
  if (len <= 0) return 0;
  const unsigned short *u = (const unsigned short *)buf; const int n = len / 2; int moves[16], m = 0;
  for (int i = 0; i < n; i++) {
    if (u[i] == 0xFFFF) break;
    if (u[i] == 20000 + sp) { for (int j = i + 1; j < n && u[j] < 20000 && m < 16; j++) if (u[j] > 0 && u[j] < 468) moves[m++] = u[j]; break; } }
  return m ? moves[dnRand((unsigned)m)] : 0; }
/* everything about this one is decided now, so the card can show it and the battle gets exactly that */
void P3DS_DexNavSpawned(int slot, int sp, int lv, int shiny, int brilliant) {
  dnSlot = slot; dnSlotSp = sp; dnSlotLv = lv; dnBrill = brilliant; dnShiny = shiny; dnRevealed = 0; dnNotHere = 0; dnNotHereMap = -1;
  const int lvS = dnLv();
  int iv = dnIvsFor(dnChain, lvS); if (brilliant) iv = (iv < 2 ? 2 : iv) + 1;
  dnIvs = iv > 4 ? 4 : iv;
  const int eggPct = brilliant ? 100 : dnEggPctFor(dnChain, lvS);
  dnEgg = (int)dnRand(100) < eggPct ? dnEggMovePick(sp) : 0;
  int itemPct = dnItemPctFor(dnChain, lvS); if (brilliant) itemPct += 25;
  dnItem = (int)dnRand(100) < itemPct ? ((int)dnRand(100) < 20 + lvS / 5 ? 2 : 1) : 0;
  P3DS_DexNavGen++;
  if (brilliant) dnToast("A BRILLIANT ONE!");
  else { static const char *const kStir[4] = { "SOMETHING STIRS...", "THE GRASS RUSTLES...", "SNEAK UP ON IT!", "SOMETHING IS NEAR..." }; dnToast("%s", kStir[dnRand(4)]); }
  PSPNativeMemLog("[DEXNAV] spawn slot %d: %s lv %d%s%s (chain %d, search lv %d): %d perfect IVs, egg move %d, item slot %d", slot, dnName(sp), lv, shiny ? " SHINY" : "", brilliant ? " BRILLIANT" : "", dnChain, lvS, dnIvs, dnEgg, dnItem);
}
/* tick (0110 block): distance to the searched one. At 4 tiles or closer its details show (once) */
void P3DS_DexNavNear(int dist, int loud) {
  (void)loud;
  if (!dnSlot || dnRevealed || dist > 4) return;
  dnRevealed = 1; P3DS_DexNavGen++;
  char t[40]; int o = snprintf(t, sizeof t, "LV%d", dnSlotLv);
  if (dnIvs) o += snprintf(t + o, sizeof t - o, " IV+%d", dnIvs);
  if (dnEgg) o += snprintf(t + o, sizeof t - o, " EGG");
  if (dnItem) snprintf(t + o, sizeof t - o, " ITEM");
  dnToast("%s", t);
  PSPNativeMemLog("[DEXNAV] close to it: %s", t); }
/* everything the DexNav panel (ss3ds_pgmap.h pgDexNavPanel) shows for species sp.
   state: 0 not searching this one, 1 searching (none out yet), 2 searching but it does not live on this map now,
   3 one is out there (details hidden), 4 one is out there and the player was close (details known) */
struct P3DS_DnInfo { int state, level, best, chain, shinyOneIn, ivs, eggPct, itemPct, nextAt, prevAt, lv, egg, item, brill, shiny; };
void P3DS_DexNavInfo(int sp, P3DS_DnInfo *o) {
  dnLoad(); memset(o, 0, sizeof *o);
  if (sp <= 0 || sp >= DN_SPECIES) return;
  const bool on = P3DS_DexNavCfg() && dnTarget == sp, out = on && dnSlot;
  const int chain = on ? dnChain : 0, lvS = dnLvOf(sp);
  o->state = !on ? 0 : out ? (dnRevealed ? 4 : 3) : dnNotHere ? 2 : 1;
  o->level = lvS; o->best = dnBest[sp]; o->chain = chain;
  const int r = dnRollsLv(chain, 0, lvS); o->shinyOneIn = dnOdds() / (r > 0 ? r : 1); if (o->shinyOneIn < 1) o->shinyOneIn = 1;
  o->ivs = dnIvsFor(chain, lvS); o->eggPct = dnEggPctFor(chain, lvS); o->itemPct = dnItemPctFor(chain, lvS);
  static const int kMile[] = { 5, 10, 20, 50 }; o->prevAt = 0; o->nextAt = 0;
  for (int m : kMile) { if (chain < m) { o->nextAt = m; break; } o->prevAt = m; }
  if (!o->nextAt) { o->prevAt = chain / 50 * 50; o->nextAt = o->prevAt + 50; }
  if (out && dnRevealed) { o->lv = dnSlotLv; o->ivs = dnIvs; o->egg = dnEgg; o->item = dnItem; }
  o->brill = out && dnBrill; o->shiny = out && dnRevealed && dnShiny; }
static void dnBreak(const char *why) {
  const int was = dnChain; dnChain = 0; dnSlot = 0; dnSave(); P3DS_DexNavGen++;
  if (was) dnToast("%s CHAIN LOST", why); else dnToast("%s", why);
  PSPNativeMemLog("[DEXNAV] chain broken (%s), was %d", why, was); }
/* the searched one heard the player (run / bike close by) */
void P3DS_DexNavFled(void) { dnBreak("IT FLED!"); }
/* any other removal from the world (0110 SS3DS_WildKill): only frees the search slot; the chain stays */
void P3DS_DexNavGone(int slot, const char *why) {
  if (!dnSlot || slot != dnSlot) return;
  dnSlot = 0; P3DS_DexNavGen++; PSPNativeMemLog("[DEXNAV] searched one left the world (%s), chain %d kept", why ? why : "?", dnChain); }
/* encounter_check.c: is this forced battle the searched one? */
int P3DS_DexNavBattleMon(int sp, int lv) { return dnSlot && sp == dnSlotSp && lv == dnSlotLv; }
int P3DS_DexNavIvs(void) { return dnIvs; }
int P3DS_DexNavEggMove(int sp) { return sp == dnSlotSp ? dnEgg : 0; }
int P3DS_DexNavItemSlot(void) { return dnItem; }
/* the battle with a visible one ended (0110 block); outcome 1 win, 4 caught, 5 ran, 6 foe fled */
int P3DS_DexNavBattleEnd(int slot, int outcome) {
  if (!dnSlot || slot != dnSlot) return 0;
  if (outcome == 1 || outcome == 4) {
    dnChain++; dnSlot = 0;
    if (dnTarget > 0 && dnTarget < DN_SPECIES) { if (dnChain > dnBest[dnTarget]) dnBest[dnTarget] = (unsigned short)dnChain; if (dnLevel[dnTarget] < 999) dnLevel[dnTarget]++; }
    dnSave(); P3DS_DexNavGen++;
    if (dnChain % 50 == 49) dnToast("CHAIN %d! NEXT IS BIG", dnChain);
    else if (dnChain % 10 == 0) dnToast("CHAIN %d! ODDS UP", dnChain);
    else dnToast("CHAIN %d", dnChain);
    PSPNativeMemLog("[DEXNAV] chain %d (%s, outcome %d, best %d, search lv %d, next shiny 1 in %d)", dnChain, dnName(dnTarget), outcome, dnTarget ? dnBest[dnTarget] : 0, dnLv(), P3DS_DexNavShinyOneIn());
    return 1; }
  dnBreak(outcome == 6 ? "IT RAN AWAY!" : "IT GOT AWAY!");
  return 2; }
} /* extern "C" */
