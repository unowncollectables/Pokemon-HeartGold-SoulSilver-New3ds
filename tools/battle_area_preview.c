/* PC preview of the Battle area ART painter (soulsilver3ds/platform/battlearea.c).
 *   gcc -O2 -o /tmp/bap tools/battle_area_preview.c soulsilver3ds/platform/battlearea.c -lm && /tmp/bap /tmp/bap_out
 * Writes one PPM per place and time of day (320x192: the 256x192 DS view plus the 32-pixel wide sides),
 * then every town and route scene on land and on water. */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdarg.h>
typedef uint32_t u32;
void P3DS_BaPaintForPreview(u32 *buf, int k, int tod);
const char *P3DS_BaKindName(int k);
int P3DS_BaKindCount(void);
void P3DS_BaPaintSceneForPreview(u32 *buf, int sc, int k, int tod);
int P3DS_BaSceneCount(void);
const char *P3DS_BaSceneName(int sc);
/* stubs for what battlearea.c uses on the 3DS */
void PSPNativeMemLog(const char *f, ...) { va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); fputc('\n', stderr); }
int P3DS_BattleAreaCfg(void) { return 2; }
int P3DS_InField, P3DS_InBattle;
unsigned char PSPNative_GfxRegisters[0x2000];
char P3DS_MmName[24];
volatile int P3DS_MmSec = -1;
int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : ".";
    static const char *tods[4] = { "morning", "day", "evening", "night" };
    u32 *buf = calloc(512 * 256, 4);
    for (int k = 0; k < P3DS_BaKindCount(); k++) for (int t = 0; t < 4; t++) {
        P3DS_BaPaintForPreview(buf, k, t);
        char path[512]; snprintf(path, sizeof path, "%s/art-%s-%s.ppm", dir, P3DS_BaKindName(k), tods[t]);
        FILE *f = fopen(path, "wb"); if (!f) return 1;
        fprintf(f, "P6\n320 192\n255\n");
        for (int y = 0; y < 192; y++) for (int x = 0; x < 320; x++) { const u32 c = buf[(y + 24) * 512 + 40 + x]; fputc(c >> 24, f); fputc(c >> 16, f); fputc(c >> 8, f); }
        fclose(f);
    }
    /* each town and route scene on dry land (grass, kind 0) and on water (kind 6), as scene-NN-<land|water>-<time>.ppm */
    for (int sc = 1; sc < P3DS_BaSceneCount(); sc++) for (int w = 0; w < 2; w++) for (int t = 0; t < 4; t++) {
        P3DS_BaPaintSceneForPreview(buf, sc, w ? 6 : 0, t);
        char path[512]; snprintf(path, sizeof path, "%s/scene-%02d-%s-%s.ppm", dir, sc, w ? "water" : "land", tods[t]);
        FILE *f = fopen(path, "wb"); if (!f) return 1;
        fprintf(f, "P6\n320 192\n255\n");
        for (int y = 0; y < 192; y++) for (int x = 0; x < 320; x++) { const u32 c = buf[(y + 24) * 512 + 40 + x]; fputc(c >> 24, f); fputc(c >> 16, f); fputc(c >> 8, f); }
        fclose(f);
    }
    return 0;
}
