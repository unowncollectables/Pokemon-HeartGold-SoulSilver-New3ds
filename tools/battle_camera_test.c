/* PC check of the Battle area CAMERA finishing pass (soulsilver3ds/platform/battlearea.c camBack + camFinish).
 *   gcc -O2 -Wall -Wextra -o /tmp/bct tools/battle_camera_test.c soulsilver3ds/platform/battlearea.c -lm && /tmp/bct /tmp/bct_out
 * Paints the sky, lays a made-up striped 3D picture over it (marked as drawn, like render3ds' readback) and runs the
 * finishing pass for each framing; writes before/after PPMs (320x192). It does not show the game's map. */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
typedef uint32_t u32;
void P3DS_BaCamFinishForTest(u32 *buf, int f, int indoor, int tod);
void P3DS_BaCamBackForTest(u32 *buf, int f, int indoor);
int P3DS_BaFarForTest(int indoor, int f);
void P3DS_BaEyePoseForTest(int indoor, int *o);
int P3DS_BattleCamDraw3(int *p);
int P3DS_BaPlatTintOn(void);
u32 P3DS_BaPlatColor(u32 c);
void P3DS_BaCpuArm(int on, const unsigned char *bgv, unsigned charb, unsigned mapb, unsigned w, unsigned h, unsigned hofs, unsigned vofs);
void P3DS_BaCpuLine(u32 line, u32 *bg, int layers);
void P3DS_BattleAreaNote(int battleBg, int terrain);
int P3DS_BattleCamHold(void);
int P3DS_BattleCamDraw2(int *p);
void P3DS_BattleCamDrew(void);
int P3DS_BaCamGrabNow(void);
void P3DS_BaCamGrabCpu(const u32 *nf, const u32 *strip);
void P3DS_BaCamTakeNative(const u32 *rb);
extern int P3DS_BaPicFull;
const u32 *P3DS_BaBattleStart(void);
void P3DS_BaBattleEnd(void);
void PSPNativeMemLog(const char *f, ...) { va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); fputc('\n', stderr); }
static char lastPin[8][400]; void P3DS_LogPin(int s, const char *l) { if (s >= 0 && s < 8) snprintf(lastPin[s], sizeof lastPin[0], "%s", l); }
int P3DS_BattleLiveCfg(void){return 0;} void G3G_LiveRecord(int o){(void)o;} int G3G_LiveLatch(float a,float b,float*s,char*w,int n){(void)a;(void)b;(void)s;w[0]=0;(void)n;return 0;} void G3G_LiveFree(void){} int G3G_LiveKept(void){return 0;} void *G3G_LiveRender(void*b,const float*p){(void)b;(void)p;return 0;}
static int tTreeMode[3]; void G3S_TreeStandFrame(int m){ if (m >= 0 && m <= 2) tTreeMode[m]++; } void G3S_TreeStandStats(unsigned *o, int r){ (void)r; if (o) { for (int i = 0; i < 7; i++) o[i] = 0; } } int P3DS_BattleTreesCfg(void){ return 1; }
unsigned G3G_LiveEdge[4]; static char lastHist[400]; void P3DS_LogPinBattle(const char *l) { snprintf(lastHist, sizeof lastHist, "%s", l); }
int P3DS_GcCapDx, P3DS_GcRowSd = -1, P3DS_GcRowOn[4]; int P3DS_BattleRowExtra(int y, int sd){(void)y;(void)sd;return 0;}
int P3DS_BattleAreaCfg(void) { return 1; }
/* render3ds.cpp Battle layout NATIVE: the battle sits this many rows lower (0 or 24) */
int tOy; int P3DS_BattleOy(void) { return tOy; } int P3DS_BattleOyCfg(void) { return tOy; }
void P3DS_BaAimForTest(int *p, int ahead, int lookL, int atUp); int P3DS_BaAimAtUpForTest(void);
int P3DS_BattleCameraCfg(void) { return 1; }
int P3DS_InField = 1, P3DS_InBattle;
unsigned char PSPNative_GfxRegisters[0x2000];
static void save(const u32 *b, const char *path) {
    FILE *f = fopen(path, "wb"); if (!f) return; fprintf(f, "P6\n320 192\n255\n");
    for (int y = 0; y < 192; y++) for (int x = -32; x < 288; x++) { const u32 c = b[(y + 24) * 512 + 72 + x]; const unsigned char p[3] = { c >> 24, c >> 16, c >> 8 }; fwrite(p, 1, 3, f); }
    fclose(f);
}
int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : ".";
    u32 *b = calloc(512 * 256, 4); if (!b) return 1;
    for (int f = 0; f < 3; f++) {
        P3DS_BaCamBackForTest(b, f, 0);
        for (int x = -32; x < 288; x++) {   /* a cliff, then ground; stripes like DS textures at a low angle */
            const int top = 40 + (int)(12 * sinf(x * 0.05f)) + (x > 150 ? 30 : 0);
            for (int y = top; y < 192; y++) {
                const int stripe = ((y * 3 + (x >> 3)) & 7) < 3, ground = y > 80;
                const unsigned r = ground ? (stripe ? 200 : 170) : (stripe ? 170 : 120), g = ground ? (stripe ? 190 : 160) : (stripe ? 140 : 100), bb = ground ? 140 : (stripe ? 130 : 90);
                b[(y + 24) * 512 + 72 + x] = (r << 24) | (g << 16) | (bb << 8) | 0xFE; } }
        char p[512]; snprintf(p, sizeof p, "%s/frame%d-before.ppm", dir, f); save(b, p);
        P3DS_BaCamFinishForTest(b, f, 0, 1);
        for (int y = 0; y < 192; y++) for (int x = -32; x < 288; x++) if ((b[(y + 24) * 512 + 72 + x] & 0xFF) != 0xFF) { fprintf(stderr, "mark left at %d,%d\n", x, y); return 2; }
        snprintf(p, sizeof p, "%s/frame%d-after.ppm", dir, f); save(b, p);
    }
    /* far plane: NitroSDK MTX_PerspectiveW computes FX_Mul(n << 1, f) in fx32; with the field near plane (150) it must stay under 2^19 */
    for (int in = 0; in < 2; in++) for (int f = 0; f < 3; f++) { const long long far = P3DS_BaFarForTest(in, f);
        if (2LL * 150 * far >= (1LL << 19)) { fprintf(stderr, "pose %d/%d: far %lld overflows the projection\n", in, f, far); return 3; } }
    /* eye-level WIDE (hook 0342): flat ground must reach the bottom of the picture in front of the near plane (no pale band, run
       1137 photos), the horizon must sit in the upper part (less sky), and 2 * near * far must not overflow the projection */
    for (int in = 0; in < 2; in++) {
        int o[7]; P3DS_BaEyePoseForTest(in, o);
        const double fov = o[4] * 6.283185307179586 / 65536.0, pitch = atan2(o[1] - o[3], o[2]), down = pitch + fov;
        const double hz = 96.0 - 96.0 * tan(pitch) / tan(fov);
        const double hit = o[1] / tan(down), depth = hit * cos(fov) / cos(down - pitch) * cos(down - pitch);   /* distance along the view axis */
        fprintf(stderr, "eye pose %s: horizon y %.0f, bottom row meets the ground %.0f units ahead (depth %.0f), near %d\n", in ? "inside" : "outdoors", hz, hit, depth, o[6]);
        if (!(hz > 36 && hz < 64)) { fputs("eye pose horizon out of range\n", stderr); return 8; }
        if (depth * cos(pitch) <= o[6]) { fputs("near plane clips the ground at the bottom\n", stderr); return 9; }
        if (2LL * o[6] * o[5] >= (1LL << 19)) { fputs("eye pose far/near overflows\n", stderr); return 10; }
    }
    /* a whole camera pass on the CPU path: an empty 3D layer must give the game's own background (NULL), a drawn one the picture */
    static u32 nf[256 * 192];
    for (int pass = 0; pass < 2; pass++) {
        P3DS_BaBattleEnd();
        PSPNative_GfxRegisters[0x6C] = 0x1F; PSPNative_GfxRegisters[0x6D] = 0x40;   /* MASTER_BRIGHT: fully black (fade to black, 31) */
        P3DS_BattleAreaNote(0, 2);   /* plain grass, as in run 1137 */
        int held = 0, p[8], jit[16], njit = 0, grabs = 0;
        while (P3DS_BattleCamHold()) {
            if (++held > 12) { fputs("camera hold never ended\n", stderr); return 4; }
            memset(p, 0, sizeof p); if (P3DS_BattleCamDraw3(p)) { P3DS_BattleCamDrew(); if (p[6] <= 0 || 2LL * p[6] * p[4] >= (1LL << 19) || p[0] != 24 || p[2] != 320 * 16) { fputs("hook 0342 got a bad pose\n", stderr); return 5; }
                jit[njit++ & 15] = p[5]; }
            if (P3DS_BaCamGrabNow()) { grabs++;
                /* brown ground (6-bit B 10 G 20 R 30); row 100 is drawn in 2 of the 4 shots only (an outline seen by half the shots) */
                /* pass 1: the first shot is still the normal view (3D delay: green everywhere), and must be dropped */
                if (pass && grabs == 1) for (int i = 0; i < 256 * 192; i++) nf[i] = 0x3F083808u;
                else for (int i = 0; i < 256 * 192; i++) nf[i] = pass && i >= 256 * 60 && (i / 256 != 100 || (grabs & 1)) ? 0x3F102030u : 0;
                P3DS_BaCamGrabCpu(nf, NULL); }
        }
        /* 4 shots, each looking a different quarter pixel row (hook 0342 pose); pass 1 drops its first (stale) shot */
        if (grabs != 4 + pass) { fprintf(stderr, "%d shots taken, want %d\n", grabs, 4 + pass); return 15; }
        if (pass && held > 6) { fprintf(stderr, "camera held %d frames for 1 stale + 4 shots\n", held); return 22; }
        { int d = 0; for (int a = 0; a < 4 && a < njit; a++) for (int b2 = a + 1; b2 < 4 && b2 < njit; b2++) d += jit[a] != jit[b2];
          if (d < 6) { fprintf(stderr, "shots do not look at 4 different rows (%d %d %d %d)\n", jit[0], jit[1], jit[2], jit[3]); return 16; } }
        const u32 *pic = P3DS_BaBattleStart();
        if (pass == 0 && pic) { fputs("empty picture was shown\n", stderr); return 6; }
        if (pass == 1 && !pic) { fputs("drawn picture was not shown\n", stderr); return 7; }
        /* platforms: off for the empty picture; on the brown ground a green platform colour turns brown and keeps its brightness */
        if (pass == 0 && P3DS_BaPlatTintOn()) { fputs("platforms tinted with no picture\n", stderr); return 11; }
        if (pass == 1) {
            if (!P3DS_BaPlatTintOn()) { fputs("platforms not tinted\n", stderr); return 12; }
            const u32 green = 0x40B048FFu, dark = 0x204020FFu, o = P3DS_BaPlatColor(green), od = P3DS_BaPlatColor(dark);
            const float lin = 0.30f * 0x40 + 0.59f * 0xB0 + 0.11f * 0x48, lout = 0.30f * (o >> 24) + 0.59f * ((o >> 16) & 255) + 0.11f * ((o >> 8) & 255);
            fprintf(stderr, "platform green %08x -> %08x, dark %08x -> %08x\n", green, o, dark, od);
            if (!((o >> 24) > ((o >> 16) & 255) && ((o >> 16) & 255) > ((o >> 8) & 255))) { fputs("platform colour is not the ground's hue\n", stderr); return 13; }
            { const u32 sky = pic[(30 + 24) * 512 + 72 + 128], gr = pic[(150 + 24) * 512 + 72 + 128];
              if (((sky >> 16) & 255) > 200 && (sky >> 24) < 80) { fputs("the stale green frame was kept\n", stderr); return 23; }
              if (((gr >> 16) & 255) > (gr >> 24)) { fprintf(stderr, "the ground is not brown (%08x): stale shot mixed in\n", gr); return 24; } }
            if (lout < lin * 0.85f || lout > lin * 1.15f || (od & 0xFF) != 0xFF || (od >> 24) >= (o >> 24)) { fputs("platform brightness not kept\n", stderr); return 14; }
            /* row 100 (drawn in half the shots): half ground, half sky */
            { const u32 g = pic[(100 + 24) * 512 + 72 + 128], full = pic[(110 + 24) * 512 + 72 + 128], sky = pic[(100 + 24) * 512 + 72 + 128 - 0];
              (void)sky; if (g == full) { fputs("an outline seen by half the shots is not blended\n", stderr); return 17; } }
            /* CPU frame splice (hook 0343): BG3 pixels take the picture, platform pixels (tile 608+, index 0x71-0x7F) stay, other layers stay */
            static unsigned char vram[0x80000]; memset(vram, 0, sizeof vram);
            const unsigned charb = 0x10000, mapb = 0x8000;
            for (int ty = 0; ty < 32; ty++) for (int tx = 0; tx < 32; tx++) { const unsigned short me = (tx == 5 && ty == 12) ? 700 : 1;
                vram[mapb + (ty * 32 + tx) * 2] = me & 255; vram[mapb + (ty * 32 + tx) * 2 + 1] = me >> 8; }
            memset(vram + charb + 700 * 64, 0x75, 64);   /* the platform tile: every pixel index 0x75 */
            memset(vram + charb + 1 * 64, 0x22, 64);
            P3DS_BaCpuArm(1, vram, charb, mapb, 32, 32, 0, 0);
            static u32 line[256 * 3];
            for (int x = 0; x < 256; x++) { line[x] = 0x08000000u | 0x000F0F0Fu; line[256 + x] = 0x20000000u | 0x00010203u; line[512 + x] = 0x10000000u | 0x00030303u; }
            line[7] = 0x10000000u | 0x00112233u;   /* a sprite on top: stays */
            P3DS_BaCpuLine(100, line, 3);
            const u32 want = pic[(100 + 24) * 512 + 72 + 20], w666 = ((want >> 26) & 0x3F) | (((want >> 18) & 0x3F) << 8) | (((want >> 10) & 0x3F) << 16);
            if (line[20] != (0x08000000u | w666)) { fprintf(stderr, "CPU splice: BG3 pixel %08x, want %08x\n", line[20], 0x08000000u | w666); return 18; }
            if (line[7] != (0x10000000u | 0x00112233u) || line[256 + 20] != (0x20000000u | 0x00010203u)) { fputs("CPU splice touched another layer\n", stderr); return 19; }
            /* tile column 5 of tile row 12 (pixels x 40-47 on line 100) is the platform: tinted, not the picture */
            { const u32 pc = pic[(100 + 24) * 512 + 72 + 44], p666 = 0x08000000u | ((pc >> 26) & 0x3F) | (((pc >> 18) & 0x3F) << 8) | (((pc >> 10) & 0x3F) << 16);
              if (line[44] == p666) { fputs("CPU splice painted over a platform pixel\n", stderr); return 20; } }
            if ((line[44] >> 24) != 0x08) { fputs("CPU splice lost the platform's layer flag\n", stderr); return 21; }
            fprintf(stderr, "CPU splice ok: BG3 %08x, platform %08x\n", line[20], line[44]);
            /* no side strips: the sides mirror the picture's edge (no row repeating one pixel 32 times) */
            for (int y = 70; y < 190; y += 17) for (int j = 0; j < 32; j++)
                if (pic[(y + 24) * 512 + 72 - 1 - j] != pic[(y + 24) * 512 + 72 + j]) { fprintf(stderr, "side not mirrored at x %d y %d\n", -1 - j, y); return 25; }
            P3DS_BaCpuArm(0, 0, 0, 0, 0, 0, 0, 0);
        }
    }
    /* native wide (2026-12-22, "stop smearing the edges"): the picture keeps the whole 400x240 screen the field picture brought,
       so the margins outside the battle's 320x192 show the real place; the CPU path above never claims that */
    if (P3DS_BaPicFull) { fputs("CPU path picture claims the whole screen\n", stderr); return 28; }
    { static u32 rb[512 * 256];
      P3DS_BaBattleEnd(); PSPNative_GfxRegisters[0x6C] = 0x1F; PSPNative_GfxRegisters[0x6D] = 0x40; P3DS_BattleAreaNote(0, 2);
      int held = 0, p[8], grabs = 0;
      while (P3DS_BattleCamHold()) { if (++held > 12) { fputs("native: camera hold never ended\n", stderr); return 29; }
          if (P3DS_BattleCamDraw3(p)) P3DS_BattleCamDrew();
          if (P3DS_BaCamGrabNow()) { grabs++;
              /* DS (x, y) at rb[(y + 32) * 512 + x + 72]: sky above row 40 (empty), brown ground below; the screen's outer parts blue-grey */
              for (int sy = 0; sy < 256; sy++) for (int sx = 0; sx < 512; sx++) { const int x = sx - 72, y = sy - 32;
                  u32 c = 0; if (y >= 40) c = (x < -32 || x >= 288 || y >= 192) ? 0x5060A0FFu : 0x80603CFFu; rb[sy * 512 + sx] = c; }
              P3DS_BaCamTakeNative(rb); } }
      const u32 *pic = P3DS_BaBattleStart();
      if (!pic) { fputs("native: no picture\n", stderr); return 30; }
      if (!P3DS_BaPicFull) { fputs("native: picture does not claim the whole screen\n", stderr); return 31; }
      const int pts[4][2] = { { -70, 120 }, { 326, 150 }, { 100, 200 }, { -50, 214 } };
      for (int k = 0; k < 4; k++) { const u32 c = pic[(pts[k][1] + 24) * 512 + 72 + pts[k][0]];
          const int r = (int)(c >> 24), g = (int)((c >> 16) & 255), bl = (int)((c >> 8) & 255);
          if (!(bl > r && bl > g && r > 0x30)) { fprintf(stderr, "native: outer pixel %d,%d is %08x, not the field picture's\n", pts[k][0], pts[k][1], c); return 32; } }
      { const u32 c = pic[(-20 + 24) * 512 + 72 - 60]; if (((c >> 8) & 255) < (c >> 24)) { fprintf(stderr, "native: top corner %08x is not sky\n", c); return 33; } }
      fprintf(stderr, "native: whole screen kept (%d shots), outer %08x\n", grabs, pic[(120 + 24) * 512 + 2]);
      P3DS_BaBattleEnd();
      if (P3DS_BaPicFull) { fputs("native: whole-screen flag left after the battle\n", stderr); return 34; } }
    /* a transition that does not end black: the camera gives up after 2 frames, not kHoldMax */
    P3DS_BaBattleEnd(); PSPNative_GfxRegisters[0x6C] = 0; PSPNative_GfxRegisters[0x6D] = 0; P3DS_BattleAreaNote(0, 2);
    { int held = 0, p[8]; while (P3DS_BattleCamHold()) { if (++held > 12) break; P3DS_BattleCamDraw3(p); }
      fprintf(stderr, "not black: held %d frames\n", held);
      if (held > 2) { fprintf(stderr, "camera held %d frames with the screen not black\n", held); return 26; }
      if (P3DS_BaBattleStart()) { fputs("picture shown with the screen never black\n", stderr); return 27; } }
    /* hook 0344 aim: the foe's feet (picture row 96, or 120 with the battle 24 rows lower) must land inside the open tiles ahead */
    for (int oy = 0; oy <= 24; oy += 24) { tOy = oy;
        const int fov = 0x1000;   /* half the vertical field of view, as the WIDE pose */
        for (int ahead = 0; ahead <= 12; ahead++) {
            int p[8] = { 24, 40, 320, fov, 0, 0, 0, 0 };   /* back 24, up 40, look 320 out at height 0 */
            P3DS_BaAimForTest(p, ahead, p[2], 0);
            const float up = 40, L = 320, a1 = (float)P3DS_BaAimAtUpForTest(), th = atanf((up - a1) / L);
            const float al = atanf(((float)(96 + oy) - 96.0f) / 96.0f * tanf(fov * 6.2831853f / 65536.0f));
            const float d = up / tanf(th + al), dmax = 24 + 16.0f * ahead + 4, dmin = 24 + 20.0f;
            const float d0 = up / tanf(atanf(up / L) + al);
            if (ahead < 12 && d0 > dmax + 0.5f && d > (dmax > dmin ? dmax : dmin) + 1.5f) { fprintf(stderr, "aim: %d open tiles (oy %d): the foe stands %.1f away, past %.1f\n", ahead, oy, d, dmax); return 40; }
            if (d0 <= dmax && p[5] != 0) { fprintf(stderr, "aim: %d open tiles (oy %d): already on open ground, but the aim moved (%d)\n", ahead, oy, p[5]); return 41; }
            if (ahead == 12 && p[5] != 0) { fprintf(stderr, "aim: 12 open tiles moved the aim\n"); return 42; } }
        fprintf(stderr, "aim (battle %d rows lower): checked 0-12 open tiles\n", oy); }
    tOy = 0;
    P3DS_BaBattleEnd();   /* the first picture is saved here, after its battle (the save fails on a PC: no sdmc:, logged) */
    puts("ok"); free(b); return 0;
}
