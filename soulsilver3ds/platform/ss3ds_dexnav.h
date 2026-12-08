/* ss3ds_dexnav.h - DexNav-style search (hook 0313, 0110 block v31). Included once, from render3ds.cpp.
 *
 * Pick a species in the Pokedex finder (JOHTO map, tap a wild-list name) and tap SEARCH. While the search is on, the next
 * visible wild Pokemon that spawns on a map where that species lives right now (time of day, swarm, radio) is that species.
 * Sneak up on it: running or cycling within 3 tiles makes it flee and the chain is lost. Battle it (win or catch) and the
 * chain goes up by one and a new one steps out. Longer chains give better shiny odds (extra rolls at the Shiny odds setting),
 * perfect IVs (1 at chain 5, 2 at 10, 3 at 20) and a better chance of an egg move (from the game's own egg move list).
 * Random moment: now and then a "brilliant" one shows up (drawn big, +1 perfect IV, egg move for sure).
 * Chain state lives in sdmc:/3ds/soulsilver3ds/dexnav.txt, never in the save. Toggle: L+R+Y > BATTLE > DexNav search
 * (key dexnav, default ON; it does nothing until SEARCH is tapped). Log tag [DEXNAV].
 */
#pragma once
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "p3ds_speciesnames.h"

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
static int dnOnV = -1, dnLoaded, dnTarget, dnChain, dnSlot, dnSlotSp, dnSlotLv, dnBrill, dnBattle, dnNotHereMap = -1;
static unsigned short dnBest[DN_SPECIES];
static unsigned dnSeed;
static unsigned dnRand(unsigned n) {
  if (!dnSeed) dnSeed = (unsigned)svcGetSystemTick() | 1u;
  dnSeed ^= dnSeed << 13; dnSeed ^= dnSeed >> 17; dnSeed ^= dnSeed << 5;
  return n ? dnSeed % n : 0; }
static const char *dnName(int sp) { return sp > 0 && sp < DN_SPECIES ? kP3dsSpecies[sp] : "?"; }

static void dnLoad() {
  if (dnLoaded) return; dnLoaded = 1;
  FILE *f = fopen(DN_FILE, "r"); if (!f) { PSPNativeMemLog("[DEXNAV] no dexnav.txt yet (fresh start)"); return; }
  char l[64]; int a, b;
  while (fgets(l, sizeof l, f)) {
    if (sscanf(l, "target=%d", &a) == 1) dnTarget = a > 0 && a < DN_SPECIES ? a : 0;
    else if (sscanf(l, "chain=%d", &a) == 1) dnChain = a < 0 ? 0 : a > 9999 ? 9999 : a;
    else if (sscanf(l, "best %d=%d", &a, &b) == 2 && a > 0 && a < DN_SPECIES) dnBest[a] = (unsigned short)(b < 0 ? 0 : b > 9999 ? 9999 : b);
  }
  fclose(f);
  PSPNativeMemLog("[DEXNAV] loaded: searching %s, chain %d", dnTarget ? dnName(dnTarget) : "nothing", dnChain);
}
static void dnSave() {
  FILE *f = fopen(DN_FILE, "w"); if (!f) { PSPNativeMemLog("[DEXNAV] could not write dexnav.txt"); return; }
  fprintf(f, "# DexNav search (L+R+Y > BATTLE > DexNav search). Port file, never the save.\ntarget=%d\nchain=%d\n", dnTarget, dnChain);
  for (int s = 1; s < DN_SPECIES; s++) if (dnBest[s]) fprintf(f, "best %d=%d\n", s, dnBest[s]);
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

/* finder card SEARCH chip: start searching this species, or stop when it is already the one */
void P3DS_DexNavTap(int sp) {
  char t[64];
  if (sp <= 0 || sp >= DN_SPECIES) return;
  if (!P3DS_DexNavCfg()) { P3DS_Toast("DEXNAV SEARCH IS OFF (L+R+Y > BATTLE)"); return; }
  dnLoad();
  if (dnTarget == sp) {
    dnTarget = 0; dnSlot = 0; dnSave(); P3DS_DexNavGen++;
    snprintf(t, sizeof t, "SEARCH STOPPED. CHAIN KEPT: %d", dnChain); P3DS_Toast(t);
    PSPNativeMemLog("[DEXNAV] search for %s stopped (chain %d kept)", dnName(sp), dnChain); return; }
  const int was = dnChain, old = dnTarget;
  if (old && old != sp) dnChain = 0; /* a new species starts a new chain */
  dnTarget = sp; dnSlot = 0; dnNotHereMap = -1; dnSave(); P3DS_DexNavGen++;
  snprintf(t, sizeof t, "SEARCHING: %s  CHAIN %d", dnName(sp), dnChain); for (char *c = t; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
  P3DS_Toast(t);
  PSPNativeMemLog("[DEXNAV] search started: %s (chain %d%s)", dnName(sp), dnChain, old && old != sp && was ? ", the old chain ended" : "");
}

/* field side (0110 block): species to put in the next visible spawn, 0 = none */
int P3DS_DexNavWant(void) { if (!P3DS_DexNavCfg()) return 0; dnLoad(); return dnTarget && !dnSlot ? dnTarget : 0; }
int P3DS_DexNavSlot(void) { return dnSlot; }
/* the searched species does not live on this map right now: say so once per map */
void P3DS_DexNavNotHere(int map) {
  if (map == dnNotHereMap) return; dnNotHereMap = map;
  char t[64]; snprintf(t, sizeof t, "NO %s AROUND HERE RIGHT NOW", dnName(dnTarget)); for (char *c = t; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
  P3DS_Toast(t); PSPNativeMemLog("[DEXNAV] %s not in map %d's table now", dnName(dnTarget), map); }
int P3DS_DexNavLevelBonus(void) { const int b = dnChain / 10; return b > 5 ? 5 : b; }
/* random moment: a brilliant one (rarer early, likelier deep in a chain) */
int P3DS_DexNavBrilliantRoll(void) { const int n = dnChain >= 30 ? 10 : dnChain >= 10 ? 20 : 40; return dnRand(n) == 0; }
/* extra shiny rolls at the Shiny odds setting: 1 + chain/2 (up to 31), +5 for a brilliant one */
int P3DS_DexNavShinyRoll(int brilliant) {
  const int odds = P3DS_HuntRateOdds() > 1 ? P3DS_HuntRateOdds() : 8192;
  int rolls = 1 + (dnChain > 60 ? 60 : dnChain) / 2 + (brilliant ? 5 : 0);
  for (int r = 0; r < rolls; r++) if (dnRand((unsigned)odds) == 0) { PSPNativeMemLog("[DEXNAV] SHINY on roll %d of %d (chain %d, 1 in %d)", r + 1, rolls, dnChain, odds); return 1; }
  return 0; }
void P3DS_DexNavSpawned(int slot, int sp, int lv, int shiny, int brilliant) {
  dnSlot = slot; dnSlotSp = sp; dnSlotLv = lv; dnBrill = brilliant; dnBattle = 0; P3DS_DexNavGen++;
  char t[64];
  if (brilliant) { snprintf(t, sizeof t, "A BRILLIANT %s IS NEARBY!", dnName(sp)); for (char *c = t; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32; P3DS_Toast(t); }
  else { static const char *const kStir[4] = { "SOMETHING STIRS NEARBY...", "YOU HEAR A RUSTLE...", "A POKEMON IS CLOSE. SNEAK UP!", "SOMETHING IS WATCHING YOU..." }; P3DS_Toast(kStir[dnRand(4)]); }
  PSPNativeMemLog("[DEXNAV] spawn slot %d: %s lv %d%s%s (chain %d)", slot, dnName(sp), lv, shiny ? " SHINY" : "", brilliant ? " BRILLIANT" : "", dnChain);
}
static void dnBreak(const char *why) {
  char t[64]; const int was = dnChain; dnChain = 0; dnSlot = 0; dnSave(); P3DS_DexNavGen++;
  if (was) snprintf(t, sizeof t, "IT %s! CHAIN OF %d LOST", why, was); else snprintf(t, sizeof t, "IT %s!", why);
  P3DS_Toast(t); PSPNativeMemLog("[DEXNAV] chain broken (%s), was %d", why, was); }
/* the searched one heard the player (run / bike close by) */
void P3DS_DexNavFled(void) { dnBreak("HEARD YOU AND FLED"); }
/* any removal from the world (0110 SS3DS_WildKill): only frees the search slot; the chain stays */
void P3DS_DexNavGone(int slot, const char *why) {
  if (!dnSlot || slot != dnSlot) return;
  dnSlot = 0; P3DS_DexNavGen++; PSPNativeMemLog("[DEXNAV] searched one left the world (%s), chain %d kept", why ? why : "?", dnChain); }
/* encounter_check.c: is this forced battle the searched one? */
int P3DS_DexNavBattleMon(int sp, int lv) { const int y = dnSlot && sp == dnSlotSp && lv == dnSlotLv; if (y) dnBattle = 1; return y; }
int P3DS_DexNavIvs(void) { int n = dnChain >= 20 ? 3 : dnChain >= 10 ? 2 : dnChain >= 5 ? 1 : 0; if (dnBrill) n = (n < 2 ? 2 : n) + 1; return n > 4 ? 4 : n; }
/* one random egg move of this species from the game's own list (a/2/2/9 kowaza_list: species+20000, then its moves), 0 = none this time */
int P3DS_DexNavEggMove(int sp) {
  const int pct = dnBrill ? 100 : (10 + dnChain * 3 > 70 ? 70 : 10 + dnChain * 3);
  if ((int)dnRand(100) >= pct) return 0;
  static unsigned char buf[12288]; static int len = -1;
  if (len < 0) { len = P3DS_RomNarcMember("a/2/2/9", 0, buf, sizeof buf); PSPNativeMemLog("[DEXNAV] egg move list a/2/2/9: %d bytes", len); }
  if (len <= 0) return 0;
  const unsigned short *u = (const unsigned short *)buf; const int n = len / 2; int moves[16], m = 0;
  for (int i = 0; i < n; i++) {
    if (u[i] == 0xFFFF) break;
    if (u[i] == 20000 + sp) { for (int j = i + 1; j < n && u[j] < 20000 && m < 16; j++) if (u[j] > 0 && u[j] < 468) moves[m++] = u[j]; break; } }
  return m ? moves[dnRand((unsigned)m)] : 0; }
/* the battle with a visible one ended (0110 block); outcome 1 win, 4 caught, 5 ran, 6 foe fled */
int P3DS_DexNavBattleEnd(int slot, int outcome) {
  if (!dnSlot || slot != dnSlot) return 0;
  if (outcome == 1 || outcome == 4) {
    dnChain++; dnSlot = 0; if (dnTarget > 0 && dnTarget < DN_SPECIES && dnChain > dnBest[dnTarget]) dnBest[dnTarget] = (unsigned short)dnChain;
    dnSave(); P3DS_DexNavGen++;
    char t[64];
    if (dnChain % 10 == 0) snprintf(t, sizeof t, "CHAIN %d! THE ODDS GET BETTER", dnChain); else snprintf(t, sizeof t, "CHAIN %d", dnChain);
    P3DS_Toast(t); PSPNativeMemLog("[DEXNAV] chain %d (%s, outcome %d, best %d)", dnChain, dnName(dnTarget), outcome, dnTarget ? dnBest[dnTarget] : 0);
    return 1; }
  dnBreak(outcome == 6 ? "RAN AWAY" : "GOT AWAY");
  return 2; }
} /* extern "C" */
