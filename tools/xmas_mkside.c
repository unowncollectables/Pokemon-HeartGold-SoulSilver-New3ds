/* TEST HELPER (host): copy an existing sidecar and set the first K ornament bits except one index, so a milestone can be crossed by picking up one ornament.
   gcc -I soulsilver3ds/platform tools/xmas_mkside.c soulsilver3ds/platform/xmas.c -o /tmp/mkside
   usage: mkside <dir with xmas_<hash>.bin> <hash-hex> <outdir> <count-set> <leave-out-index> [N=68] */
#include "xmas.h"
#include <stdio.h>
#include <stdlib.h>
int main(int c, char **v) {
  XmasState s; unsigned h; unsigned k, n = c > 6 ? (unsigned)atoi(v[6]) : 68, leave, i, set = 0;
  if (c < 6) return 2;
  h = (unsigned)strtoul(v[2], 0, 16); k = (unsigned)atoi(v[4]); leave = (unsigned)atoi(v[5]);
  if (Xmas_Load(&s, v[1], h) != 1) { printf("load failed\n"); return 1; }
  for (i = 0; i < XMAS_MAX_ORN / 8; i++) s.orn[i] = 0;
  s.milestoneEarned = 0; s.milestonePaid = 0; s.manifestN = n;
  for (i = 0; i < n && set < k; i++) { if (i == leave) continue; s.orn[i >> 3] |= 1u << (i & 7); set++; }
  if (getenv("IDS")) {                        /* IDS=3,29,56: set exactly these ids (fixed-id test) */
    const char *q = getenv("IDS"); for (i = 0; i < XMAS_MAX_ORN / 8; i++) s.orn[i] = 0; set = 0;
    while (*q) { unsigned id = (unsigned)strtoul(q, (char **)&q, 10); s.orn[id >> 3] |= (unsigned char)(1u << (id & 7)); set++; if (*q == ',') q++; }
  }
  s.outfitsUnlocked = 3;     /* normal + Santa (the gift is claimed) */
  s.outfitActive = 0;
  /* milestones already earned for the bits set (as the game would have paid them), so the next one is the one under test */
  { int m = Xmas_MilestoneCount(set, n); s.milestoneEarned = (unsigned)m; s.milestonePaid = (unsigned)m; if (m & 2) s.outfitsUnlocked |= 1u << XMAS_OUT_ELF; if (m & 8) s.outfitsUnlocked |= 1u << XMAS_OUT_SNOWMAN; }
  s.seq++;
  if (!Xmas_Save(&s, v[3])) { printf("save failed\n"); return 1; }
  printf("set %u bits, earned %u\n", set, s.milestoneEarned);
  return 0;
}
