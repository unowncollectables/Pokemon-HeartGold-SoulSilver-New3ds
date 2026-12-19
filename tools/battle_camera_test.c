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
void PSPNativeMemLog(const char *f, ...) { va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); fputc('\n', stderr); }
int P3DS_BattleAreaCfg(void) { return 1; }
int P3DS_BattleCameraCfg(void) { return 1; }
int P3DS_InField, P3DS_InBattle;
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
    puts("ok"); free(b); return 0;
}
