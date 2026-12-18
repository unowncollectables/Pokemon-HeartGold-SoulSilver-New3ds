/* Battle area (L+R+Y > BATTLE > Battle area, key battle_area: 0 OFF (default), 1 CAMERA, 2 ART). Nathan, 2026-12-18:
 * "lets just try both it wont hurt if they are toggles".
 *
 * Both looks replace only the backdrop of the game's battle background (BG3). The game paints the two platforms into the
 * same BG3 tiles after the intro (pret BattleSystem_SetBackground: platform pixels are palette index 0x71..0x7F in tiles
 * 608 and up); gpucomp.c draws those pixels again on top of the new backdrop, so the platforms never go away.
 *
 *   CAMERA: the real place, seen from a low camera behind you looking north. Hook 0340 notes the place type when the
 *           battle is set up (battle_setup.c), holds the overworld for a few black frames after the encounter wipe
 *           (encounter.c, case 1 of each encounter task, at most kHoldMax frames) and, on those frames only, draws the
 *           field's map and buildings from that camera, with no player, partner, NPCs, visible wild Pokemon or effects
 *           (fieldmap_native.c ov01_021E6220). render3ds.cpp takes that 3D picture; empty pixels (past the loaded map)
 *           get this file's sky. The picture is also saved to sdmc:/3ds/soulsilver3ds/battle_area_camera.bmp so it can
 *           be checked on a PC. No picture (screen never black, no hook, a battle that does not start from the
 *           overworld) = the game's own background, logged.
 *   ART:    a backdrop painted here at the start of the battle from the place type and the 3DS clock's time of day
 *           (morning 4-9, day 10-16, evening 17-19, night 20-3, as the game counts them).
 *
 * Gym leaders' and Elite Four rooms and the Battle Frontier keep the game's art in both looks. Frames the CPU composes
 * keep the game's own background (counted in the "[BATTLEBG] battle over" line). Never touches the save.
 * Plain C (no 3DS headers): the painter can be built on a PC to look at its pictures (tools/battle_area_preview.c). */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <time.h>
#ifdef SS3DS   /* 3DS build (Makefile DEFS); a PC build of the painter uses clock() */
extern unsigned long long osGetTime(void);
static unsigned msNow(void) { return (unsigned)osGetTime(); }
#else
static unsigned msNow(void) { return (unsigned)(clock() * 1000ull / CLOCKS_PER_SEC); }
#endif

typedef uint32_t u32;
typedef uint8_t u8;

extern void PSPNativeMemLog(const char *, ...);
extern int P3DS_BattleAreaCfg(void);   /* render3ds.cpp: 0 OFF, 1 CAMERA, 2 ART */
extern int P3DS_InField, P3DS_InBattle;
extern unsigned char PSPNative_GfxRegisters[];

/* pret include/constants/battle.h */
enum { BG_GENERAL, BG_OCEAN, BG_CITY, BG_FOREST, BG_MOUNTAIN, BG_SNOW, BG_BUILDING_1, BG_BUILDING_2, BG_BUILDING_3,
       BG_CAVE_1, BG_CAVE_2, BG_CAVE_3, BG_WILL };
enum { T_PLAIN, T_SAND, T_GRASS, T_PUDDLE, T_MOUNTAIN, T_CAVE, T_SNOW, T_WATER, T_ICE, T_BUILDING, T_GREAT_MARSH, T_UNKNOWN, T_WILL };
/* the painter's place kinds */
enum { K_GRASS, K_PLAIN, K_FOREST, K_CITY, K_MOUNTAIN, K_SNOW, K_WATER, K_SAND, K_PUDDLE, K_CAVE, K_INDOOR, K_N };
static const char *const kKindName[K_N] = { "grass", "path", "forest", "town", "mountain", "snow", "water", "beach", "puddles", "cave", "indoors" };
static const char *const kTodName[4] = { "morning", "day", "evening", "night" };

/* ---------------------------------------------------------------- place type (hook 0340, battle_setup.c) */
static volatile int noteBg = -1, noteTerrain = -1, noteN;
static void artPrepare(void);
void P3DS_BattleAreaNote(int battleBg, int terrain) {
    noteBg = battleBg; noteTerrain = terrain; noteN++;
    static unsigned n; if (n++ < 40) PSPNativeMemLog("[BATTLEBG] place noted: battle bg %d, terrain %d", battleBg, terrain);
    if (P3DS_BattleAreaCfg() == 2) artPrepare();
}
/* -1 = the game's own art (special rooms, Frontier, no note) */
static int placeKind(int bg, int t) {
    if (bg < 0 || t < 0 || bg >= BG_WILL || t >= T_WILL) return -1;
    if (t == T_WATER || bg == BG_OCEAN) return t == T_SAND ? K_SAND : K_WATER;
    if (bg >= BG_CAVE_1 && bg <= BG_CAVE_3) return K_CAVE;
    if (t == T_CAVE) return K_CAVE;
    if ((bg >= BG_BUILDING_1 && bg <= BG_BUILDING_3) || t == T_BUILDING) return K_INDOOR;
    if (bg == BG_SNOW || t == T_SNOW || t == T_ICE) return K_SNOW;
    if (bg == BG_MOUNTAIN || t == T_MOUNTAIN) return K_MOUNTAIN;
    if (t == T_SAND) return K_SAND;
    if (bg == BG_CITY) return K_CITY;
    if (bg == BG_FOREST) return K_FOREST;
    if (t == T_PUDDLE) return K_PUDDLE;
    if (t == T_PLAIN) return K_PLAIN;
    return K_GRASS;
}
static int todNow(void) {
    const time_t now = time(NULL); const struct tm *lt = localtime(&now); const int h = lt ? lt->tm_hour : 12;
    return (h >= 4 && h < 10) ? 0 : (h >= 10 && h < 17) ? 1 : (h >= 17 && h < 20) ? 2 : 3;
}

/* ---------------------------------------------------------------- painter */
typedef struct { float r, g, b; } RGB;
static RGB rgb(int r, int g, int b) { RGB c = { r / 255.0f, g / 255.0f, b / 255.0f }; return c; }
static RGB mixc(RGB a, RGB b, float t) { if (t < 0) t = 0; if (t > 1) t = 1; RGB c = { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t }; return c; }
static RGB mulc(RGB a, RGB m) { RGB c = { a.r * m.r, a.g * m.g, a.b * m.b }; return c; }
static RGB shade(RGB a, float k) { RGB c = { a.r * k, a.g * k, a.b * k }; return c; }
static u32 pack(RGB c) {
    int r = (int)(c.r * 255.0f + 0.5f), g = (int)(c.g * 255.0f + 0.5f), b = (int)(c.b * 255.0f + 0.5f);
    r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
    return ((u32)r << 24) | ((u32)g << 16) | ((u32)b << 8) | 0xFFu;
}
static RGB unpack(u32 p) { RGB c = { (p >> 24) / 255.0f, ((p >> 16) & 255) / 255.0f, ((p >> 8) & 255) / 255.0f }; return c; }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float smooth(float t) { return t * t * (3 - 2 * t); }
static u32 hash2(int x, int y, u32 s) { u32 h = (u32)x * 374761393u + (u32)y * 668265263u + s * 2246822519u; h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16); }
static float rnd2(int x, int y, u32 s) { return (hash2(x, y, s) & 0xFFFFFF) / 16777216.0f; }
static float vnoise(float x, float y, u32 s) {
    const int xi = (int)floorf(x), yi = (int)floorf(y); const float fx = smooth(x - xi), fy = smooth(y - yi);
    const float a = rnd2(xi, yi, s), b = rnd2(xi + 1, yi, s), c = rnd2(xi, yi + 1, s), d = rnd2(xi + 1, yi + 1, s);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}
static float fbm(float x, float y, u32 s, int oct) { float v = 0, a = 0.5f, f = 1; for (int o = 0; o < oct; o++) { v += a * vnoise(x * f, y * f, s + o * 101u); f *= 2.03f; a *= 0.5f; } return v; }
static float noise1(float x, u32 s) { return vnoise(x, 0.5f, s); }

#define PX0 (-32)
#define PX1 288
#define PW (PX1 - PX0)
static u32 *gBuf;
static inline u32 *at(int x, int y) { return gBuf + (y + 24) * 512 + 72 + x; }
static inline void put(int x, int y, RGB c) { *at(x, y) = pack(c); }
static inline RGB get(int x, int y) { return unpack(*at(x, y)); }
static inline void blend(int x, int y, RGB c, float a) { if (a <= 0) return; if (a >= 1) { put(x, y, c); return; } put(x, y, mixc(get(x, y), c, a)); }

typedef struct { RGB top, bot, tint, haze; } Tod;
static Tod todPal(int tod) {
    Tod t;
    switch (tod) {
    case 0: t.top = rgb(112, 164, 232); t.bot = rgb(250, 212, 172); t.tint = rgb(255, 246, 228); t.haze = rgb(236, 210, 190); break;
    case 2: t.top = rgb(74, 68, 140); t.bot = rgb(250, 150, 92); t.tint = rgb(255, 214, 186); t.haze = rgb(220, 150, 130); break;
    case 3: t.top = rgb(10, 16, 44); t.bot = rgb(38, 58, 108); t.tint = rgb(118, 130, 196); t.haze = rgb(46, 62, 108); break;
    default: t.top = rgb(84, 148, 230); t.bot = rgb(204, 228, 252); t.tint = rgb(255, 255, 255); t.haze = rgb(206, 224, 244); break;
    }
    return t;
}

/* sky from y 0 to the horizon H (and below it, so holes in a camera picture read as distance) */
static void paintSky(const Tod *p, int tod, float H, int y1) {
    for (int y = 0; y < y1; y++) {
        const float t = clampf(y / (H > 1 ? H : 1), 0, 1);
        const RGB base = mixc(p->top, p->bot, powf(t, 1.6f));
        for (int x = PX0; x < PX1; x++) {
            RGB c = base;
            if (tod != 3) {   /* soft clouds, thinner near the horizon */
                const float n = fbm(x * 0.018f, y * 0.055f + 3.0f, 7, 3);
                const float a = clampf((n - 0.55f) * 3.2f, 0, 1) * clampf(1.2f - t, 0, 1) * 0.85f;
                const RGB cl = tod == 2 ? rgb(255, 196, 170) : tod == 0 ? rgb(255, 238, 226) : rgb(255, 255, 255);
                c = mixc(c, mixc(cl, shade(cl, 0.82f), clampf((n - 0.6f) * 4, 0, 1)), a);
            } else {          /* stars, brighter higher up */
                const u32 h = hash2(x, y, 99);
                if ((h & 1023) < 3 && t < 0.85f) c = mixc(c, rgb(255, 250, 230), 0.5f + ((h >> 10) & 255) / 512.0f);
            }
            put(x, y, c);
        }
    }
    if (tod == 3) {   /* moon */
        const float mx = 220, my = 22, r = 9;
        for (int y = (int)(my - r - 6); y <= (int)(my + r + 6); y++) for (int x = (int)(mx - r - 6); x <= (int)(mx + r + 6); x++) {
            if (y < 0 || y >= y1) continue;
            const float d = sqrtf((x - mx) * (x - mx) + (y - my) * (y - my));
            blend(x, y, rgb(140, 160, 210), clampf((r + 6 - d) / 6, 0, 1) * 0.25f);
            blend(x, y, rgb(246, 244, 226), clampf(r + 0.5f - d, 0, 1));
        }
    } else if (tod == 0 || tod == 2) {   /* low sun glow at the horizon */
        const float sx = tod == 0 ? 40.0f : 230.0f;
        for (int y = 0; y < y1; y++) for (int x = PX0; x < PX1; x++) {
            const float d = sqrtf((x - sx) * (x - sx) * 0.25f + (y - H) * (y - H));
            blend(x, y, tod == 0 ? rgb(255, 236, 190) : rgb(255, 176, 110), clampf(1 - d / 70.0f, 0, 1) * 0.55f);
        }
    }
}
/* a ridge line ytop(x): everything below it down to ybot gets col, darker toward the bottom by dk; 1 px soft top edge */
static void ridge(const float *ytop, float ybot, RGB col, float dk, const Tod *p, float hazeA) {
    for (int x = PX0; x < PX1; x++) {
        const float yt = ytop[x - PX0];
        for (int y = (int)floorf(yt); y < (int)ceilf(ybot); y++) {
            if (y < 0 || y >= 192) continue;
            const float cov = clampf(y + 1 - yt, 0, 1);
            const float t = clampf((y - yt) / (ybot - yt + 1), 0, 1);
            RGB c = shade(col, 1 - dk * t);
            c = mixc(c, p->haze, hazeA * (1 - t * 0.5f));
            blend(x, y, mulc(c, p->tint), cov);
        }
    }
}
static float yr[PW], yr2[PW];

/* ground from H to the bottom: base colour with perspective-stretched texture */
static void paintGround(float H, RGB near, RGB far, int kind, const Tod *p, u32 seed) {
    for (int y = (int)H; y < 192; y++) {
        const float d = (y - H + 1) / (192 - H);   /* 0 far .. 1 near */
        const float z = 1.0f / (d + 0.05f);          /* depth */
        RGB base = mixc(far, near, powf(d, 0.7f));
        for (int x = PX0; x < PX1; x++) {
            const float wx = (x - 128) * z * 0.02f, wz = z * 1.2f;
            float n = fbm(wx * 1.2f, wz * 1.2f, seed, 2);
            RGB c = shade(base, 0.86f + 0.26f * n);
            if (kind == K_GRASS || kind == K_FOREST || kind == K_PUDDLE) {   /* mown stripes, far ones fade */
                const float s = sinf(wz * 2.2f + noise1(wx * 0.6f, seed) * 2.0f);
                c = shade(c, 1.0f + 0.05f * s * clampf(d * 2, 0, 1));
            } else if (kind == K_PLAIN) {   /* a worn path down the middle */
                const float path = clampf(1 - fabsf(wx + 0.6f * sinf(wz * 0.4f)) / 1.4f, 0, 1);
                c = mixc(c, shade(rgb(196, 170, 120), 0.9f + 0.2f * n), smooth(path));
            } else if (kind == K_CITY) {    /* paving */
                const float gx = fabsf(fmodf(wx * 2.0f + 100.0f, 1.0f) - 0.5f), gz = fabsf(fmodf(wz * 2.0f, 1.0f) - 0.5f);
                if ((gx > 0.47f || gz > 0.46f) && d > 0.12f) c = shade(c, 0.86f);
            } else if (kind == K_SAND) {    /* wet sand line far away, ripples near */
                c = shade(c, 1.0f + 0.04f * sinf(wz * 5.0f + wx * 0.8f));
            } else if (kind == K_SNOW) {
                c = mixc(c, rgb(255, 255, 255), 0.15f * n);
            }
            c = mixc(c, p->haze, (1 - d) * 0.35f);
            put(x, y, mulc(c, p->tint));
        }
    }
}
/* tufts of tall grass in the foreground (left and right, away from the platforms' centres) */
static void paintTufts(float H, RGB col, const Tod *p, u32 seed, int count) {
    for (int i = 0; i < count; i++) {
        const float x0 = PX0 + rnd2(i, 1, seed) * PW, y0 = H + 18 + rnd2(i, 2, seed) * (192 - H - 18);
        const float sc = 0.4f + (y0 - H) / (192 - H);
        const int blades = 5 + (int)(rnd2(i, 3, seed) * 4);
        for (int b = 0; b < blades; b++) {
            const float bx = x0 + (b - blades / 2) * 2.2f * sc, h = (7 + rnd2(i, b + 10, seed) * 9) * sc, lean = (rnd2(i, b + 30, seed) - 0.5f) * 6 * sc;
            for (int k = 0; k < (int)h; k++) {
                const float t = k / h; const int yy = (int)(y0 - k), xx = (int)(bx + lean * t * t);
                if (yy < 0 || yy >= 192 || xx < PX0 || xx >= PX1) continue;
                blend(xx, yy, mulc(shade(col, 0.75f + 0.4f * t), p->tint), 1.0f - t * 0.3f);
            }
        }
    }
}
static void paintTrees(float base, float hmin, float hmax, float gap, RGB col, const Tod *p, u32 seed, int conifer, float haze) {
    for (float x0 = PX0 - 10 + rnd2(0, 0, seed) * gap; x0 < PX1 + 10; x0 += gap * (0.6f + rnd2((int)x0, 5, seed) * 0.8f)) {
        const float h = hmin + rnd2((int)x0, 7, seed) * (hmax - hmin), w = h * (conifer ? 0.45f : 0.6f);
        const float by = base + rnd2((int)x0, 9, seed) * 3;
        for (int y = (int)(by - h - 1); y <= (int)by; y++) for (int x = (int)(x0 - w - 1); x <= (int)(x0 + w + 1); x++) {
            if (x < PX0 || x >= PX1 || y < 0 || y >= 192) continue;
            float cov, lit;
            if (conifer) { const float t = (by - y) / h; const float half = w * (1 - t) * (0.75f + 0.25f * sinf(t * 18)); cov = clampf(half - fabsf(x - x0) + 0.5f, 0, 1) * (t >= 0 && t <= 1); lit = 0.8f + 0.35f * ((x0 - x) / (w + 1)); }
            else { const float cy = by - h * 0.55f, dx = (x - x0) / w, dy = (y - cy) / (h * 0.5f); const float r = sqrtf(dx * dx + dy * dy) - 0.15f * fbm(x * 0.3f, y * 0.3f, seed, 2);
                   cov = clampf((0.9f - r) * w * 0.8f, 0, 1); lit = 0.75f + 0.4f * clampf(-dx * 0.5f - dy * 0.6f + 0.3f, 0, 1); }
            if (cov <= 0) continue;
            RGB c = mixc(shade(col, lit), p->haze, haze);
            blend(x, y, mulc(c, p->tint), cov);
        }
    }
}
static void paintHouses(float base, const Tod *p, u32 seed, int night) {
    static const int roofs[5][3] = { { 200, 78, 66 }, { 70, 112, 190 }, { 222, 142, 70 }, { 96, 150, 96 }, { 150, 90, 160 } };
    int i = 0;
    for (float x0 = PX0 + 4; x0 < PX1; x0 += 40 + rnd2(i, 4, seed) * 30, i++) {
        const float w = 26 + rnd2(i, 1, seed) * 14, h = 16 + rnd2(i, 2, seed) * 8, by = base + rnd2(i, 3, seed) * 4;
        const RGB wall = rgb(236, 226, 206), roof = rgb(roofs[i % 5][0], roofs[i % 5][1], roofs[i % 5][2]);
        for (int y = (int)(by - h - w * 0.35f - 1); y <= (int)by; y++) for (int x = (int)x0 - 3; x <= (int)(x0 + w + 3); x++) {
            if (x < PX0 || x >= PX1 || y < 0 || y >= 192) continue;
            const float ry = by - h;   /* roof base */
            if (y >= ry) { if (x < x0 || x > x0 + w) continue;
                RGB c = shade(wall, x > x0 + w * 0.7f ? 0.85f : 1.0f);
                const float wx = fmodf(x - x0, 9.0f), wy = y - ry;
                if (wx > 3 && wx < 7 && wy > 3 && wy < 8 && x < x0 + w - 3) c = night ? rgb(255, 214, 120) : rgb(120, 160, 200);
                if (fabsf(x - (x0 + w * 0.5f)) < 2.5f && y > by - 7) c = rgb(110, 80, 60);
                put(x, y, night && wx > 3 && wx < 7 && wy > 3 && wy < 8 && x < x0 + w - 3 ? c : mulc(mixc(c, p->haze, 0.1f), p->tint)); }
            else { const float peak = x0 + w * 0.5f, rh = w * 0.35f; const float top = ry - rh * (1 - fabsf(x - peak) / (w * 0.5f + 3));
                if (y + 1 < top) continue;
                const float cov = clampf(y + 1 - top, 0, 1);
                blend(x, y, mulc(mixc(shade(roof, x < peak ? 1.0f : 0.8f), p->haze, 0.1f), p->tint), cov); }
        }
    }
}
static void paintWater(float H, const Tod *p, u32 seed) {
    const RGB deep = rgb(46, 112, 186), shallow = rgb(96, 168, 220);
    for (int y = (int)H; y < 192; y++) {
        const float d = (y - H + 1) / (192 - H), z = 1.0f / (d + 0.04f);
        for (int x = PX0; x < PX1; x++) {
            const float wx = (x - 128) * z * 0.02f;
            const float w = sinf(z * 3.0f + wx * 0.9f + 2 * noise1(wx * 0.5f + z, seed)) * 0.5f + 0.5f;
            RGB c = mixc(mixc(p->bot, deep, 0.55f), shallow, d);   /* far water reflects the sky */
            c = shade(c, 0.92f + 0.14f * w);
            const u32 h = hash2(x, y, seed);
            if ((h & 255) < 3 && w > 0.8f) c = mixc(c, rgb(255, 255, 255), 0.7f);   /* glints */
            put(x, y, mulc(c, p->tint));
        }
    }
}

/* paints the whole picture; H = horizon row. 0 = painted */
static void paintArt(int kind, int tod, u32 seed) {
    const Tod pt = todPal(tod); const Tod *p = &pt;
    const int night = tod == 3;
    if (kind == K_CAVE) {
        const RGB rock = rgb(92, 76, 62), dark = rgb(38, 30, 26);
        for (int y = 0; y < 192; y++) for (int x = PX0; x < PX1; x++) {
            const float n = fbm(x * 0.04f, y * 0.06f, seed, 3), t = y / 192.0f;
            RGB c = mixc(dark, rock, clampf(0.35f + 0.9f * n - fabsf(t - 0.55f), 0, 1));
            if (y > 104) { const float d = (y - 104) / 88.0f; c = mixc(shade(rgb(118, 98, 78), 0.8f + 0.35f * fbm(x * 0.08f / (1.2f - d), y * 0.2f, seed + 3, 2)), dark, (1 - d) * 0.45f); }
            const float glow = clampf(1 - sqrtf((x - 128) * (x - 128) * 0.3f + (y - 96) * (y - 96)) / 120.0f, 0, 1);
            put(x, y, mixc(c, rgb(150, 126, 96), glow * 0.25f));
        }
        for (int i = 0; i < 14; i++) {   /* stalactites */
            const float x0 = PX0 + 8 + i * 23 + rnd2(i, 1, seed) * 10, len = 10 + rnd2(i, 2, seed) * 26, w = 4 + rnd2(i, 3, seed) * 5;
            for (int y = 0; y < (int)len + 1; y++) for (int x = (int)(x0 - w - 1); x <= (int)(x0 + w + 1); x++) {
                if (x < PX0 || x >= PX1) continue;
                const float half = w * (1 - y / len); const float cov = clampf(half - fabsf(x - x0) + 0.5f, 0, 1);
                blend(x, y, shade(rgb(70, 58, 48), 0.8f + 0.3f * ((x0 - x) / (w + 1))), cov); }
        }
        for (int i = 0; i < 6; i++) {   /* rocks along the back of the floor */
            const float x0 = PX0 + 20 + i * 56 + rnd2(i, 4, seed) * 20, r = 10 + rnd2(i, 5, seed) * 9, by = 108;
            for (int y = (int)(by - r); y <= (int)by + 2; y++) for (int x = (int)(x0 - r * 1.4f); x <= (int)(x0 + r * 1.4f); x++) {
                if (x < PX0 || x >= PX1) continue;
                const float dx = (x - x0) / (r * 1.4f), dy = (y - by) / r; const float cov = clampf((1 - sqrtf(dx * dx + dy * dy)) * r, 0, 1);
                blend(x, y, shade(rgb(104, 88, 72), 0.7f + 0.4f * clampf(-dx - dy * 0.5f, 0, 1)), cov); }
        }
        return;
    }
    if (kind == K_INDOOR) {
        const RGB wall = night ? rgb(214, 204, 186) : rgb(236, 228, 210), trim = rgb(150, 116, 84), floor = rgb(196, 164, 120);
        for (int y = 0; y < 192; y++) for (int x = PX0; x < PX1; x++) {
            RGB c;
            if (y < 92) { c = shade(wall, 0.92f + 0.08f * (y / 92.0f)); if (y > 70) c = shade(rgb(184, 150, 112), 0.95f + 0.05f * sinf(x * 0.8f)); if (y > 88 || (y > 68 && y < 71)) c = trim;
                const float wx = fmodf(x + 400.0f, 96.0f); if (y > 14 && y < 54 && wx > 30 && wx < 66) { c = night ? rgb(40, 52, 96) : rgb(160, 200, 236); if (fabsf(wx - 48) < 1 || fabsf(y - 34.0f) < 1 || wx < 32 || wx > 64 || y < 16 || y > 52) c = rgb(240, 236, 226); } }
            else { const float d = (y - 92 + 1) / 100.0f, z = 1.0f / (d + 0.05f), wx = (x - 128) * z * 0.02f, wz = z;
                const int chk = ((int)floorf(wx * 1.5f) + (int)floorf(wz * 1.5f)) & 1;
                c = shade(floor, (chk ? 0.92f : 1.0f) * (0.95f + 0.1f * fbm(wx * 3, wz * 3, seed, 2)));
                c = mixc(c, wall, (1 - d) * 0.15f); }
            put(x, y, c);
        }
        return;
    }
    float H = 76;
    if (kind == K_WATER || kind == K_SAND) H = 72;
    paintSky(p, tod, H, (int)H + 2);
    /* far range: mountains (blue with haze), snowy for snow/mountain */
    for (int x = PX0; x < PX1; x++) { const float f = x * 0.012f;
        float peak = 0;   /* sharp peaks for mountains and snow: |triangle wave| roughened by noise */
        if (kind == K_MOUNTAIN || kind == K_SNOW) { const float tw = f * 0.9f + 1.6f * fbm(f * 0.35f, 9.0f, seed + 12, 2), tw2 = f * 2.3f + 0.4f;
            const float a = 1 - fabsf(2 * (tw - floorf(tw)) - 1), b = 1 - fabsf(2 * (tw2 - floorf(tw2)) - 1);
            peak = (a * a * (0.5f + fbm(f * 0.6f, 4.0f, seed + 14, 2)) + 0.25f * b * b) * (kind == K_MOUNTAIN ? 30 : 16); }
        yr[x - PX0] = H - 10 - 20 * fbm(f, 1.7f, seed + 11, 3) - peak; }
    if (kind != K_WATER) {
        const RGB far = kind == K_SNOW ? rgb(190, 206, 232) : rgb(112, 136, 176);
        ridge(yr, H + 1, far, 0.15f, p, 0.45f);
        if (kind == K_SNOW || kind == K_MOUNTAIN)   /* snow caps on the highest parts */
            for (int x = PX0; x < PX1; x++) { const float yt = yr[x - PX0], line = H - (kind == K_SNOW ? 14 : 30);
                if (yt >= line) continue;   /* only the higher parts, down a ragged line that follows the slope */
                const float bot = yt + (line - yt) * 0.75f + 3 * (fbm(x * 0.15f, 2.0f, seed + 13, 2) - 0.5f);
                for (int y = (int)yt; y < (int)ceilf(bot); y++) if (y >= 0) blend(x, y, mulc(shade(rgb(246, 248, 255), 0.92f + 0.1f * clampf((yr[x - PX0 > 0 ? x - PX0 - 1 : 0] - yt) * 0.6f + 0.5f, 0, 1)), p->tint), clampf(y + 1 - yt, 0, 1) * clampf(bot - y, 0, 1) * 0.92f); }
    }
    /* near hills / shore */
    for (int x = PX0; x < PX1; x++) { const float f = x * 0.02f; yr2[x - PX0] = H - 4 - 12 * fbm(f + 7, 3.1f, seed + 21, 2); }
    switch (kind) {
    case K_WATER: {
        for (int x = PX0; x < PX1; x++) yr2[x - PX0] = H - 2 - 4 * fbm(x * 0.03f, 4.0f, seed + 5, 2);
        ridge(yr2, H + 1, rgb(96, 150, 104), 0.2f, p, 0.35f);
        paintTrees(H - 1, 5, 9, 7, rgb(70, 124, 80), p, seed + 40, 0, 0.35f);
        paintWater(H, p, seed + 3);
        return; }
    case K_SAND: {
        for (int y = (int)H; y < (int)H + 12; y++) for (int x = PX0; x < PX1; x++) {   /* sea strip */
            const float w = sinf(x * 0.3f + y * 1.7f) * 0.5f + 0.5f; put(x, y, mulc(shade(mixc(p->bot, rgb(60, 130, 200), 0.6f), 0.94f + 0.1f * w), p->tint)); }
        paintGround(H + 12, rgb(236, 214, 160), rgb(222, 206, 166), kind, p, seed + 7);
        for (int x = PX0; x < PX1; x++) { const float y = H + 12 + 1.5f * sinf(x * 0.09f); blend(x, (int)y, mulc(rgb(255, 255, 255), p->tint), 0.8f); }
        return; }
    case K_FOREST:
        ridge(yr2, H + 1, rgb(84, 138, 88), 0.2f, p, 0.3f);
        paintTrees(H + 2, 22, 40, 11, rgb(52, 104, 66), p, seed + 50, 1, 0.25f);
        paintTrees(H + 6, 30, 52, 16, rgb(44, 92, 58), p, seed + 51, 1, 0.08f);
        break;
    case K_CITY:
        ridge(yr2, H + 1, rgb(110, 160, 110), 0.2f, p, 0.35f);
        paintTrees(H - 2, 8, 14, 21, rgb(76, 132, 84), p, seed + 60, 0, 0.3f);
        paintHouses(H + 3, p, seed + 61, night);
        break;
    case K_SNOW:
        ridge(yr2, H + 1, rgb(226, 234, 246), 0.12f, p, 0.15f);
        paintTrees(H + 3, 16, 28, 19, rgb(60, 100, 90), p, seed + 70, 1, 0.2f);
        break;
    case K_MOUNTAIN:
        ridge(yr2, H + 1, rgb(150, 126, 100), 0.3f, p, 0.25f);
        break;
    default:
        ridge(yr2, H + 1, rgb(104, 164, 104), 0.2f, p, 0.3f);
        paintTrees(H - 1, 10, 18, 24, rgb(70, 130, 80), p, seed + 80, 0, 0.3f);
        break;
    }
    RGB gn, gf;
    switch (kind) {
    case K_CITY: gn = rgb(204, 198, 186); gf = rgb(190, 188, 182); break;
    case K_SNOW: gn = rgb(240, 244, 252); gf = rgb(218, 226, 240); break;
    case K_MOUNTAIN: gn = rgb(170, 140, 104); gf = rgb(160, 140, 116); break;
    case K_PLAIN: gn = rgb(120, 180, 96); gf = rgb(130, 176, 110); break;
    case K_FOREST: gn = rgb(92, 150, 78); gf = rgb(104, 150, 92); break;
    default: gn = rgb(118, 184, 94); gf = rgb(132, 182, 112); break;
    }
    paintGround(H, gn, gf, kind, p, seed + 9);
    if (kind == K_PUDDLE)   /* puddles reflect the sky */
        for (int i = 0; i < 7; i++) { const float cx = PX0 + 20 + rnd2(i, 1, seed) * (PW - 40), cy = H + 30 + rnd2(i, 2, seed) * (192 - H - 40), d = (cy - H) / (192 - H), rx = 10 + 22 * d, ry = 2 + 6 * d;
            for (int y = (int)(cy - ry); y <= (int)(cy + ry); y++) for (int x = (int)(cx - rx); x <= (int)(cx + rx); x++) {
                if (x < PX0 || x >= PX1 || y >= 192) continue;
                const float dx = (x - cx) / rx, dy = (y - cy) / ry; const float cov = clampf((1 - sqrtf(dx * dx + dy * dy)) * ry * 1.5f, 0, 1);
                blend(x, y, mulc(mixc(p->bot, rgb(120, 150, 190), 0.4f), p->tint), cov * 0.85f); } }
    if (kind == K_GRASS || kind == K_PUDDLE || kind == K_FOREST) paintTufts(H, kind == K_FOREST ? rgb(70, 130, 64) : rgb(84, 150, 70), p, seed + 90, 26);
    if (kind == K_SNOW)   /* a few flakes */
        for (int i = 0; i < 160; i++) { const int x = PX0 + (int)(rnd2(i, 1, seed) * PW), y = (int)(rnd2(i, 2, seed) * 192); blend(x, y, rgb(255, 255, 255), 0.7f); }
}
static void edgeCopy(void) {   /* one more texel around the picture for the GPU's band edges */
    for (int y = 0; y < 192; y++) { u32 *row = gBuf + (y + 24) * 512; row[72 + PX0 - 1] = row[72 + PX0]; row[72 + PX1] = row[72 + PX1 - 1]; }
    memcpy(gBuf + 23 * 512, gBuf + 24 * 512, 512 * 4); memcpy(gBuf + 216 * 512, gBuf + 215 * 512, 512 * 4);
}
/* used by tools/battle_area_preview.c on a PC: paint kind k at time of day tod into buf (512x256) */
void P3DS_BaPaintForPreview(u32 *buf, int k, int tod) { gBuf = buf; paintArt(k % K_N, tod & 3, 0x5EED1234u + (u32)k * 77u); edgeCopy(); }
const char *P3DS_BaKindName(int k) { return k >= 0 && k < K_N ? kKindName[k] : "?"; }

/* ---------------------------------------------------------------- CAMERA (hook 0340 game side) */
enum { kHoldMax = 8, kCamFrames = 3 };
/* camera pose per place, in field units (16 per tile): back = how far south of you, up = height, look = ground distance ahead
   of the camera it looks at, fov = half the vertical view in 1/65536 turns, far = far plane. Horizon about a third down. */
static const struct { int back, up, look, fov, far; } kPose[2] = {
    { 96, 24, 270, 2731, 1024 },   /* outdoors: 6 tiles back, 1.5 tiles up, 15 degrees half view */
    { 40, 14, 150, 2731, 512 },    /* caves and indoors: 2.5 tiles back, under a tile up */
};
static volatile int camHold, camDrawn, camGrabbed, camBattleNote, camFail;
static int camKind = -1;
static unsigned camHoldFrames, camBlackSeen, camNotBlack;
static int blackNow(void) {
    const unsigned mb = *(const unsigned short *)(PSPNative_GfxRegisters + 0x6C), m = mb >> 14;
    return (m == 1 || m == 2) && (mb & 0x1F) >= 16;
}
/* encounter.c, case 1 of an encounter task (the wipe has finished): 1 = stay in the overworld one more frame */
int P3DS_BattleCamHold(void) {
    if (P3DS_BattleAreaCfg() != 1 || !P3DS_InField) return 0;
    if (!camHold) {   /* first call for this encounter */
        if (camGrabbed || camFail) return 0;   /* already done (the task calls it again only if something else held it) */
        camKind = placeKind(noteBg, noteTerrain); camBattleNote = noteN;
        if (camKind < 0) { camFail = 1; PSPNativeMemLog("[BATTLEBG] camera: no picture for this battle (battle bg %d, terrain %d: the game's own art)", noteBg, noteTerrain); return 0; }
        camHold = 1; camHoldFrames = camDrawn = camGrabbed = 0; camBlackSeen = camNotBlack = 0;
    }
    if (camGrabbed) { camHold = 0; return 0; }
    if (++camHoldFrames > kHoldMax) {
        camHold = 0; camFail = 1;
        PSPNativeMemLog("[BATTLEBG] camera: no picture after %u frames (black %u, not black %u, drawn %d, MASTER_BRIGHT %04x): the game's own background",
                        camHoldFrames - 1, camBlackSeen, camNotBlack, camDrawn, *(const unsigned short *)(PSPNative_GfxRegisters + 0x6C));
        return 0;
    }
    return 1;
}
/* fieldmap_native.c ov01_021E6220: 1 = draw this frame from the battle camera, pose in p[5] */
int P3DS_BattleCamDraw(int *p) {
    if (!camHold || camGrabbed) return 0;
    if (!blackNow()) { camNotBlack++; return 0; }   /* never on a frame anyone could see */
    camBlackSeen++;
    const int k = camKind == K_CAVE || camKind == K_INDOOR;
    p[0] = kPose[k].back; p[1] = kPose[k].up; p[2] = kPose[k].look; p[3] = kPose[k].fov; p[4] = kPose[k].far;
    return 1;
}
void P3DS_BattleCamDrew(void) { camDrawn++; }

/* ---------------------------------------------------------------- CAMERA (platform side, render3ds.cpp) */
/* the pictures live in normal heap buffers (512x256 RGBA8, texel (x+72, y+24) = DS pixel (x, y)); gpucomp.c uploads the one this
   battle uses at its first composed frame */
static u32 *camPic, *artPic;
static int picAlloc(u32 **p) { if (!*p) *p = (u32 *)malloc(512 * 256 * 4); return *p != NULL; }
/* 1 = the 3D layer of the frame being presented is a battle camera picture (kCamFrames drawn: covers up to 2 frames of 3D delay) */
int P3DS_BaCamGrabNow(void) { return camHold && !camGrabbed && camDrawn >= kCamFrames; }
static void writeBmp(const u32 *buf) {
    FILE *f = fopen("sdmc:/3ds/soulsilver3ds/battle_area_camera.bmp", "wb"); if (!f) return;
    static u8 row[PW * 3]; u8 h[54] = { 'B', 'M' }; const u32 sz = 54 + PW * 3 * 192;
    h[2] = (u8)sz; h[3] = (u8)(sz >> 8); h[4] = (u8)(sz >> 16); h[10] = 54; h[14] = 40; h[18] = PW & 255; h[19] = PW >> 8; h[22] = 192; h[26] = 1; h[28] = 24;
    fwrite(h, 1, 54, f);
    for (int y = 191; y >= 0; y--) { const u32 *s = buf + (y + 24) * 512 + 72 + PX0;
        for (int x = 0; x < PW; x++) { row[x * 3] = (u8)(s[x] >> 8); row[x * 3 + 1] = (u8)(s[x] >> 16); row[x * 3 + 2] = (u8)(s[x] >> 24); }
        fwrite(row, 1, PW * 3, f); }
    fclose(f);
}
static int camIndoor(void) { return camKind == K_CAVE || camKind == K_INDOOR; }
static float camHorizon(void) { const int k = camIndoor(); return 96.0f - 96.0f * ((float)kPose[k].up / kPose[k].look) / tanf(kPose[k].fov * 6.2831853f / 65536.0f); }
/* what shows where the 3D layer is empty (past the loaded map): sky outdoors, dark rock or wall inside */
static void camBack(void) {
    if (camIndoor()) { for (int y = 0; y < 192; y++) for (int x = PX0; x < PX1; x++) put(x, y, camKind == K_CAVE ? rgb(30, 24, 20) : rgb(40, 36, 32)); return; }
    const int tod = todNow(); const Tod pt = todPal(tod); paintSky(&pt, tod, camHorizon(), 192);
}
static void camDone(const char *how, unsigned px3d) {
    edgeCopy(); writeBmp(gBuf); camGrabbed = 1;
    PSPNativeMemLog("[BATTLEBG] camera picture taken (%s, %s, %u of %d pixels drawn, horizon y %d, %u frames held, %u black): saved to battle_area_camera.bmp",
                    kKindName[camKind], how, px3d, PW * 192, (int)camHorizon(), camHoldFrames, camBlackSeen);
    if (px3d == 0) PSPNativeMemLog("[BATTLEBG] camera: the picture is empty (no 3D drawn): sky only");
    else if (px3d >= (unsigned)(PW * 192)) PSPNativeMemLog("[BATTLEBG] camera: every pixel came back drawn (no sky): the 3D layer may not keep empty pixels empty");
}
static int camStart(void) {
    if (!picAlloc(&camPic)) { camFail = 1; camHold = 0; PSPNativeMemLog("[BATTLEBG] camera: no memory for the picture"); return 0; }
    gBuf = camPic; camBack(); return 1;
}
/* CPU 3D layer: nf = GPU3D::NativeFrame (256x192, 6-bit 0xAA_BB_GG_RR, alpha 0 = empty); strip = wide side strips (64x192 PICA RGBA8, alpha 0 = empty) or NULL */
void P3DS_BaCamGrabCpu(const u32 *nf, const u32 *strip) {
    if (!camStart()) return;
    unsigned n = 0;
    for (int y = 0; y < 192; y++) {
        for (int x = 0; x < 256; x++) { const u32 c = nf[y * 256 + x]; if (!(c >> 24)) continue; n++;
            const u32 v = c & 0x3F3F3Fu, e = (v << 2) | ((v >> 4) & 0x030303u);   /* 6 -> 8 bit like melonDS */
            *at(x, y) = ((e & 0xFF) << 24) | (((e >> 8) & 0xFF) << 16) | (((e >> 16) & 0xFF) << 8) | 0xFF; }
        for (int j = 0; j < 32; j++) {
            if (strip) { const u32 l = strip[y * 64 + j], r = strip[y * 64 + 32 + j]; if (l & 0xFF) { *at(-32 + j, y) = l | 0xFF; n++; } if (r & 0xFF) { *at(256 + j, y) = r | 0xFF; n++; } }
            else { *at(-32 + j, y) = *at(0, y); *at(256 + j, y) = *at(255, y); } }
    }
    camDone(strip ? "3D layer and wide strips" : "3D layer, sides copied", n);
}
/* native wide: rb = gpucomp.c's readback of the 400x240 field picture (512x256 RGBA8, DS pixel (x, y) at rb[(y + 32) * 512 + x + 72], alpha 0 = empty) */
void P3DS_BaCamTakeNative(const u32 *rb) {
    if (!camStart()) return;
    unsigned n = 0;
    for (int y = 0; y < 192; y++) for (int x = PX0; x < PX1; x++) { const u32 c = rb[(y + 32) * 512 + x + 72]; if (c & 0xFF) { *at(x, y) = c | 0xFF; n++; } }
    camDone("native wide field picture", n);
}

/* ART is painted on the game thread when the battle is set up (the encounter wipe hides a short pause), kept in a normal
   heap buffer and only copied to the GPU at battle start. Same place and time of day as last battle = no repaint. */
static int artKind = -1, artTod = -1;
static void artPrepare(void) {
    const int k = placeKind(noteBg, noteTerrain); if (k < 0) return;
    const int tod = todNow(); if (artPic && k == artKind && tod == artTod) return;
    if (!picAlloc(&artPic)) { PSPNativeMemLog("[BATTLEBG] art: no memory to paint"); return; }
    const unsigned t0 = msNow(); gBuf = artPic; paintArt(k, tod, 0x5EED1234u + (u32)k * 77u); edgeCopy(); artKind = k; artTod = tod;
    static unsigned n; if (n++ < 40) PSPNativeMemLog("[BATTLEBG] art painted: %s, %s in %u ms", kKindName[k], kTodName[tod], msNow() - t0);
}

/* ---------------------------------------------------------------- battle start / end (gpucomp.c, first compose of a battle) */
/* gpucomp.c, first composed frame of a battle: this battle's picture (uploaded there), or NULL = the game's own background */
const u32 *P3DS_BaBattleStart(void) {
    const int cfg = P3DS_BattleAreaCfg();
    if (cfg == 1) {
        if (camGrabbed && camBattleNote == noteN) { PSPNativeMemLog("[BATTLEBG] camera picture shown for this battle (%s)", kKindName[camKind]); return camPic; }
        if (!camFail) PSPNativeMemLog("[BATTLEBG] camera: no picture for this battle (it did not start from the overworld, or hook 0340 is missing): the game's own background");
    } else if (cfg == 2) {
        const int k = placeKind(noteBg, noteTerrain);
        if (k < 0) { PSPNativeMemLog("[BATTLEBG] art: the game's own background here (battle bg %d, terrain %d%s)", noteBg, noteTerrain, noteBg < 0 ? ", no place noted: hook 0340 missing?" : ""); return NULL; }
        if (artKind != k || artTod < 0) artPrepare();   /* the menu was switched to ART after the battle was set up */
        if (artKind == k && artPic) { PSPNativeMemLog("[BATTLEBG] art shown: %s, %s (battle bg %d, terrain %d)", kKindName[k], kTodName[artTod], noteBg, noteTerrain); return artPic; }
    }
    return NULL;
}
/* gpucomp.c, the battle ended: the next battle starts clean */
void P3DS_BaBattleEnd(void) { noteBg = noteTerrain = -1; camHold = camFail = camGrabbed = 0; camDrawn = 0; camKind = -1; }
