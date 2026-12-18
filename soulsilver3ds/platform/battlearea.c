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
enum { K_GRASS, K_PLAIN, K_FOREST, K_CITY, K_MOUNTAIN, K_SNOW, K_WATER, K_SAND, K_PUDDLE, K_CAVE, K_INDOOR,
       /* by the map's name (placeKindFull) */
       K_DEEPFOREST, K_ICECAVE, K_DARKCAVE, K_SEACAVE, K_WATERFALL, K_DEN, K_WELL, K_RUINS, K_CHAMBER, K_TOWER, K_BURNED,
       K_LAKE, K_PARK, K_SAFARI, K_BIGCITY, K_OLDTOWN, K_AUTUMN, K_CLIFF, K_SUMMIT, K_PORT, K_N };
static const char *const kKindName[K_N] = { "grass", "path", "forest", "town", "mountain", "snow", "water", "beach", "puddles", "cave", "indoors",
       "deep-forest", "ice-cave", "dark-cave", "sea-cave", "waterfall", "dragons-den", "well", "ruins", "ruins-chamber", "tower", "burned-tower",
       "lake", "park", "safari", "city", "old-town", "autumn", "cliffs", "summit", "harbor-town" };
static const char *const kTodName[4] = { "morning", "day", "evening", "night" };

/* ---------------------------------------------------------------- place type (hook 0340, battle_setup.c) */
static volatile int noteBg = -1, noteTerrain = -1, noteN;
static char noteName[24];   /* the map's name when the battle was noted (hook 0080 writes P3DS_MmName on the same game thread) */
extern char P3DS_MmName[24];
static void artPrepare(void);
void P3DS_BattleAreaNote(int battleBg, int terrain) {
    noteBg = battleBg; noteTerrain = terrain; noteN++;
    memcpy(noteName, P3DS_MmName, sizeof noteName); noteName[sizeof noteName - 1] = 0;
    static unsigned n; if (n++ < 40) PSPNativeMemLog("[BATTLEBG] place noted: battle bg %d, terrain %d, map '%s'", battleBg, terrain, noteName);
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
/* name match, case blind; a pattern ending in a digit must not run on into another digit ("Route 4" is not "Route 47") */
static int nameHas(const char *pat) {
    for (int i = 0; noteName[i]; i++) { int j = 0;
        while (pat[j] && noteName[i + j] && (noteName[i + j] | 0x20) == (pat[j] | 0x20)) j++;
        if (pat[j]) continue;
        if (j && pat[j - 1] >= '0' && pat[j - 1] <= '9' && noteName[i + j] >= '0' && noteName[i + j] <= '9') continue;
        return 1; }
    return 0;
}
/* ART: the game's kind, made finer by the map's name. HG/SS names (0080 turns an apostrophe into a space). */
static int placeKindFull(int bg, int t) {
    const int k = placeKind(bg, t); if (k < 0) return k;
    const int inside = k == K_INDOOR || k == K_CAVE, wet = k == K_WATER || k == K_SAND || k == K_PUDDLE;
    if (nameHas("Dragon")) return K_DEN;
    if (nameHas("Tohjo Falls")) return K_WATERFALL;
    if (nameHas("Slowpoke Well")) return K_WELL;
    if (nameHas("Whirl Island")) return K_SEACAVE;
    if (nameHas("Ice Path") || nameHas("Seafoam")) return K_ICECAVE;
    if (k == K_CAVE && t == T_ICE) return K_ICECAVE;
    if ((bg >= BG_CAVE_1 && bg <= BG_CAVE_3) && t == T_WATER) return K_SEACAVE;   /* any cave water battle: no sky */
    if (k == K_CAVE && (nameHas("Dark Cave") || nameHas("Rock Tunnel") || nameHas("Cerulean Cave") || nameHas("Mt. Silver"))) return K_DARKCAVE;
    if (nameHas("Ruins of Alph") || nameHas("Sinjoh") || nameHas("Embedded Tower")) return inside ? K_CHAMBER : wet ? k : K_RUINS;
    if (nameHas("Burned Tower")) return K_BURNED;
    if (nameHas("Sprout Tower") || nameHas("Bell Tower") || nameHas("Tin Tower") || nameHas("Lighthouse")) return K_TOWER;
    if (inside) return k;
    if (nameHas("Ilex Forest") || nameHas("Viridian Forest")) return k == K_WATER ? k : K_DEEPFOREST;
    if (nameHas("Lake of Rage")) return K_LAKE;
    if (nameHas("National Park")) return wet ? k : K_PARK;
    if (nameHas("Safari Zone")) return k == K_WATER || k == K_PUDDLE ? k : K_SAFARI;
    if (nameHas("Mt. Silver")) return wet ? k : K_SUMMIT;
    if (nameHas("Bellchime")) return K_AUTUMN;
    if (nameHas("Route 47") || nameHas("Route 48") || nameHas("Cliff Edge")) return k == K_WATER ? k : K_CLIFF;
    if (wet) return k;
    if (nameHas("Goldenrod") || nameHas("Saffron") || nameHas("Celadon")) return K_BIGCITY;
    if (nameHas("Ecruteak")) return K_OLDTOWN;
    if (nameHas("Olivine") || nameHas("Vermilion") || nameHas("Cianwood") || nameHas("Cherrygrove")) return K_PORT;
    return k;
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
static void paintMore(int kind, int tod, u32 seed);
static void paintArt(int kind, int tod, u32 seed) {
    if (kind >= K_DEEPFOREST) { paintMore(kind, tod, seed); return; }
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
/* ---------------------------------------------------------------- more places (2026-12-18, Nathan: "i feel like there is way more
   kinds of places"). The game only sorts battles into the 11 kinds above (battle bg + terrain). placeKindFull() also looks at the
   name of the map you are on (hook 0080's P3DS_MmName, copied when the battle is noted) and picks one of these. */
static void fillRect(float x0, float y0, float x1, float y1, RGB c, float a) {
    for (int y = (int)floorf(y0); y < (int)ceilf(y1); y++) { if (y < 0 || y >= 192) continue;
        for (int x = (int)floorf(x0); x < (int)ceilf(x1); x++) { if (x < PX0 || x >= PX1) continue; blend(x, y, c, a); } }
}
static void blob(float cx, float cy, float rx, float ry, RGB c, float a, float lit) {   /* soft ellipse, lit from the upper left */
    for (int y = (int)(cy - ry - 1); y <= (int)(cy + ry + 1); y++) for (int x = (int)(cx - rx - 1); x <= (int)(cx + rx + 1); x++) {
        if (x < PX0 || x >= PX1 || y < 0 || y >= 192) continue;
        const float dx = (x - cx) / rx, dy = (y - cy) / ry, r = sqrtf(dx * dx + dy * dy);
        const float cov = clampf((1 - r) * (rx < ry ? rx : ry), 0, 1); if (cov <= 0) continue;
        blend(x, y, shade(c, 1 + lit * clampf(-dx * 0.5f - dy * 0.7f, -1, 1)), cov * a); }
}
/* cave family: rock walls, a floor from fy down (or water), hanging rock (stal), a soft light in the middle */
typedef struct { RGB rock, dark, floor, glow, stal; float glowA, fy; int water, icy, noRocks; } CaveLook;
static void paintCaveLook(const CaveLook *L, u32 seed) {
    for (int y = 0; y < 192; y++) for (int x = PX0; x < PX1; x++) {
        const float n = fbm(x * 0.04f, y * 0.06f, seed, 3), t = y / 192.0f;
        RGB c = mixc(L->dark, L->rock, clampf(0.35f + 0.9f * n - fabsf(t - 0.55f), 0, 1));
        if (y > L->fy) { const float d = (y - L->fy) / (192 - L->fy), z = 1.0f / (d + 0.05f), wx = (x - 128) * z * 0.02f;
            if (L->water) { const float w = sinf(z * 3.2f + wx * 0.8f + 2 * noise1(wx * 0.5f + z, seed)) * 0.5f + 0.5f;
                c = mixc(shade(L->floor, 0.85f + 0.2f * w), L->dark, (1 - d) * 0.5f);
                if ((hash2(x, y, seed) & 255) < 2 && w > 0.85f) c = mixc(c, L->glow, 0.6f); }
            else { c = mixc(shade(L->floor, 0.8f + 0.35f * fbm(x * 0.08f / (1.2f - d), y * 0.2f, seed + 3, 2)), L->dark, (1 - d) * 0.45f);
                if (L->icy) c = mixc(c, L->glow, 0.25f * clampf(sinf(wx * 3 + z) * 0.5f + 0.5f, 0, 1) * d); } }
        const float glow = clampf(1 - sqrtf((x - 128) * (x - 128) * 0.3f + (y - 96) * (y - 96)) / 120.0f, 0, 1);
        put(x, y, mixc(c, L->glow, glow * L->glowA));
    }
    for (int i = 0; i < 14; i++) {   /* hanging rock or icicles */
        const float x0 = PX0 + 8 + i * 23 + rnd2(i, 1, seed) * 10, len = 10 + rnd2(i, 2, seed) * (L->icy ? 34 : 26), w = (L->icy ? 3 : 4) + rnd2(i, 3, seed) * 5;
        for (int y = 0; y < (int)len + 1; y++) for (int x = (int)(x0 - w - 1); x <= (int)(x0 + w + 1); x++) {
            if (x < PX0 || x >= PX1) continue;
            const float half = w * (1 - y / len); const float cov = clampf(half - fabsf(x - x0) + 0.5f, 0, 1);
            blend(x, y, shade(L->stal, 0.8f + 0.3f * ((x0 - x) / (w + 1))), cov * (L->icy ? 0.85f : 1)); }
    }
    if (L->icy)   /* ice crystals along the back and a few glints */
        for (int i = 0; i < 9; i++) { const float x0 = PX0 + 12 + i * 37 + rnd2(i, 6, seed) * 14, h = 14 + rnd2(i, 7, seed) * 22, w = 4 + rnd2(i, 8, seed) * 4, by = L->fy + 4;
            for (int y = (int)(by - h); y <= (int)by; y++) for (int x = (int)(x0 - w - 1); x <= (int)(x0 + w + 1); x++) {
                if (x < PX0 || x >= PX1 || y < 0) continue;
                const float t = (by - y) / h, half = w * (t < 0.8f ? 1 : (1 - t) * 5); const float cov = clampf(half - fabsf(x - x0) + 0.5f, 0, 1);
                blend(x, y, shade(rgb(190, 226, 250), x < x0 ? 1.05f : 0.8f), cov * 0.85f); } }
    else if (!L->water && !L->noRocks)
        for (int i = 0; i < 6; i++) { const float x0 = PX0 + 20 + i * 56 + rnd2(i, 4, seed) * 20, r = 10 + rnd2(i, 5, seed) * 9; blob(x0, L->fy + 4, r * 1.4f, r, shade(L->rock, 1.1f), 1, 0.35f); }
    if (L->icy) for (int i = 0; i < 60; i++) { const int x = PX0 + (int)(rnd2(i, 9, seed) * PW), y = (int)(rnd2(i, 10, seed) * 192); blend(x, y, rgb(255, 255, 255), 0.6f); }
}
/* one more horizon of buildings: tall city blocks */
static void paintTowers(float base, const Tod *p, u32 seed, int night) {
    int i = 0;
    for (float x0 = PX0 - 6; x0 < PX1; x0 += 18 + rnd2(i, 4, seed) * 16, i++) {
        const float w = 16 + rnd2(i, 1, seed) * 16, h = 26 + rnd2(i, 2, seed) * 48, k = 0.7f + 0.3f * rnd2(i, 3, seed);
        const RGB wall = mixc(rgb(150, 160, 178), rgb(196, 190, 176), rnd2(i, 5, seed));
        for (int y = (int)(base - h); y < (int)base; y++) for (int x = (int)x0; x < (int)(x0 + w); x++) {
            if (x < PX0 || x >= PX1 || y < 0) continue;
            RGB c = shade(wall, (x > x0 + w * 0.65f ? 0.82f : 1.0f) * k);
            const int wx = (int)(x - x0) % 5, wy = (int)(y - base + h) % 6;
            const int win = wx >= 1 && wx <= 2 && wy >= 2 && wy <= 3 && x > x0 + 1 && x < x0 + w - 2;
            if (win) c = night ? ((hash2(x / 5, y / 6, seed) & 3) ? rgb(255, 216, 128) : rgb(40, 46, 70)) : mixc(rgb(120, 160, 210), c, 0.3f);
            put(x, y, night && win ? c : mulc(mixc(c, p->haze, 0.25f), p->tint)); }
    }
}
/* old town: low wooden houses with dark tiled roofs and a five-roof pagoda */
static void paintOldTown(float base, const Tod *p, u32 seed, int night) {
    for (int lvl = 0; lvl < 5; lvl++) {   /* pagoda at the right */
        const float cx = 214, y1 = base - 10 - lvl * 14, w = 30 - lvl * 4;
        fillRect(cx - w * 0.45f, y1, cx + w * 0.45f, y1 + 14, mulc(rgb(150, 96, 70), p->tint), 1);
        for (int y = (int)(y1 - 5); y <= (int)y1 + 1; y++) for (int x = (int)(cx - w); x <= (int)(cx + w); x++) {
            const float edge = fabsf(x - cx) / w, top = y1 - 6 + 4 * edge - 6 * clampf(edge - 0.8f, 0, 1);
            if (y >= top && x >= PX0 && x < PX1 && y >= 0) put(x, y, mulc(shade(rgb(66, 70, 86), x < cx ? 1.0f : 0.8f), p->tint)); }
    }
    fillRect(213, base - 90, 215, base - 74, mulc(rgb(150, 130, 70), p->tint), 1);
    int i = 0;
    for (float x0 = PX0 + 2; x0 < PX1; x0 += 44 + rnd2(i, 4, seed) * 20, i++) {
        if (x0 > 180 && x0 < 250) continue;
        const float w = 30 + rnd2(i, 1, seed) * 10, h = 14 + rnd2(i, 2, seed) * 5, by = base + 2 + rnd2(i, 3, seed) * 4;
        fillRect(x0, by - h, x0 + w, by, mulc(rgb(176, 132, 96), p->tint), 1);
        for (float lx = x0 + 3; lx < x0 + w - 3; lx += 7) fillRect(lx, by - h + 3, lx + 4, by - 3, night ? rgb(250, 210, 140) : mulc(rgb(232, 222, 196), p->tint), 1);   /* paper screens */
        for (int y = (int)(by - h - 9); y <= (int)(by - h + 1); y++) for (int x = (int)(x0 - 5); x <= (int)(x0 + w + 5); x++) {
            const float e = fabsf(x - (x0 + w * 0.5f)) / (w * 0.5f + 5), top = by - h - 9 + 9 * e * e * 0.9f;
            if (y >= top && x >= PX0 && x < PX1 && y >= 0) put(x, y, mulc(shade(rgb(70, 74, 92), x < x0 + w * 0.5f ? 1.0f : 0.82f), p->tint)); }
    }
}
/* wooden tower inside (Sprout, Bell, Lighthouse) or the burned one */
static void paintTowerInside(int burned, int tod, u32 seed) {
    const RGB wood = burned ? rgb(58, 46, 40) : rgb(150, 104, 66), dark = burned ? rgb(18, 14, 14) : rgb(70, 46, 30), floor = burned ? rgb(96, 88, 82) : rgb(170, 124, 80);
    for (int y = 0; y < 192; y++) for (int x = PX0; x < PX1; x++) {
        RGB c;
        if (y < 96) { const float pl = fmodf(x + 400.0f, 12.0f); c = shade(wood, (pl < 1 ? 0.7f : 0.92f) + 0.12f * fbm(x * 0.05f, y * 0.4f, seed, 2));
            c = mixc(c, dark, clampf((26 - y) / 26.0f, 0, 1) * 0.7f);
            if (burned) c = mixc(c, rgb(10, 8, 8), clampf(fbm(x * 0.03f, y * 0.05f, seed + 4, 3) * 1.6f - 0.6f, 0, 1)); }
        else { const float d = (y - 96 + 1) / 96.0f, z = 1.0f / (d + 0.05f), wx = (x - 128) * z * 0.02f;
            const float plank = fabsf(fmodf(wx * 3 + 100.0f, 1.0f) - 0.5f);
            c = shade(floor, (plank > 0.46f ? 0.78f : 1.0f) * (0.92f + 0.12f * fbm(wx * 4, z * 0.5f, seed + 2, 2)));
            if (burned) c = mixc(c, rgb(150, 146, 140), 0.3f * fbm(wx * 2, z, seed + 6, 2));
            c = mixc(c, dark, (1 - d) * 0.35f); }
        put(x, y, c);
    }
    for (int i = 0; i < 5; i++) {   /* pillars */
        const float x0 = PX0 + 14 + i * 76, w = 14;
        for (int y = 0; y < 104; y++) for (int x = (int)x0; x < (int)(x0 + w); x++) if (x >= PX0 && x < PX1) put(x, y, shade(wood, 0.6f + 0.5f * (x - x0 < w * 0.4f ? 1 : 0.4f)));
    }
    fillRect(PX0, 14, PX1, 22, shade(wood, 0.55f), 1);   /* beam */
    if (burned) {   /* holes in the roof: daylight or night sky and light shafts */
        const RGB sky = tod == 3 ? rgb(30, 40, 80) : rgb(200, 220, 240);
        for (int i = 0; i < 3; i++) { const float cx = 40 + i * 90 + rnd2(i, 1, seed) * 30; blob(cx, 6, 16, 10, sky, 1, 0);
            for (int y = 0; y < 150; y++) for (int x = (int)(cx - 14 + y * 0.25f); x < (int)(cx + 14 + y * 0.25f); x++) if (x >= PX0 && x < PX1) blend(x, y, sky, 0.10f * (1 - y / 150.0f)); }
        for (int i = 0; i < 8; i++) { const float x0 = PX0 + rnd2(i, 2, seed) * PW, y0 = 130 + rnd2(i, 3, seed) * 50; fillRect(x0 - 20, y0, x0 + 20, y0 + 3 + (y0 - 130) * 0.08f, rgb(34, 28, 26), 1); }   /* fallen beams */
    } else {   /* lanterns */
        for (int i = 0; i < 4; i++) { const float cx = PX0 + 52 + i * 76; blob(cx, 44, 22, 22, rgb(255, 200, 120), tod == 3 ? 0.25f : 0.12f, 0); blob(cx, 44, 5, 7, rgb(250, 214, 150), 1, 0.3f); }
    }
}
/* inside the ruins: carved stone blocks */
static void paintChamber(int tod, u32 seed) {
    const RGB stone = rgb(182, 156, 114), dark = rgb(70, 58, 44);
    for (int y = 0; y < 192; y++) for (int x = PX0; x < PX1; x++) {
        RGB c;
        if (y < 94) { const int row = y / 16, off = (row & 1) * 16; const float bx = fmodf(x + 400.0f + off, 32.0f), by = (float)(y % 16);
            c = shade(stone, 0.86f + 0.2f * fbm(x * 0.1f, y * 0.1f, seed, 2)); if (bx < 1 || by < 1) c = shade(stone, 0.6f);
            const u32 h = hash2((int)((x + 400 + off) / 32), row, seed);   /* a carved mark on some blocks */
            if ((h & 3) == 0 && y > 20) { const float cx = (x + 400.0f + off) - floorf((x + 400.0f + off) / 32) * 32 - 16, cy = by - 8; const int m = (h >> 2) & 3;
                const float r = sqrtf(cx * cx + cy * cy); int on = 0;
                if (m == 0) on = fabsf(r - 4) < 0.8f; else if (m == 1) on = fabsf(cx) < 0.8f && fabsf(cy) < 5; else if (m == 2) on = fabsf(r - 4) < 0.8f && cy < 1; else on = fabsf(cy - cx * 0.6f) < 0.8f && fabsf(cx) < 5;
                if (on) c = shade(stone, 0.55f); }
            c = mixc(c, dark, clampf((30 - y) / 30.0f, 0, 1) * 0.5f); }
        else { const float d = (y - 94 + 1) / 98.0f, z = 1.0f / (d + 0.05f), wx = (x - 128) * z * 0.02f, wz = z;
            const float gx = fabsf(fmodf(wx * 1.5f + 100.0f, 1.0f) - 0.5f), gz = fabsf(fmodf(wz * 1.5f, 1.0f) - 0.5f);
            c = shade(rgb(160, 136, 100), (gx > 0.46f || gz > 0.45f ? 0.75f : 1.0f) * (0.92f + 0.12f * fbm(wx * 3, wz * 3, seed + 2, 2)));
            c = mixc(c, dark, (1 - d) * 0.35f); }
        const float glow = clampf(1 - sqrtf((x - 128) * (x - 128) * 0.25f + (y - 70) * (y - 70)) / 130.0f, 0, 1);
        put(x, y, mixc(shade(c, tod == 3 ? 0.85f : 1), rgb(255, 226, 170), glow * 0.15f));
    }
}
/* outdoor scaffolding shared by the new outdoor places */
static void farRange(float H, float rise, RGB col, const Tod *p, u32 seed) {
    for (int x = PX0; x < PX1; x++) yr[x - PX0] = H - 8 - rise * fbm(x * 0.012f, 1.7f, seed + 11, 3);
    ridge(yr, H + 1, col, 0.15f, p, 0.45f);
}
static void nearRange(float H, float rise, RGB col, const Tod *p, u32 seed) {
    for (int x = PX0; x < PX1; x++) yr2[x - PX0] = H - 3 - rise * fbm(x * 0.02f + 7, 3.1f, seed + 21, 2);
    ridge(yr2, H + 1, col, 0.2f, p, 0.3f);
}
static void groundDots(float H, int n, RGB a, RGB b, float size, const Tod *p, u32 seed) {   /* leaves, flowers, pebbles */
    for (int i = 0; i < n; i++) { const float y0 = H + 4 + rnd2(i, 2, seed) * (188 - H), d = (y0 - H) / (192 - H), x0 = PX0 + rnd2(i, 1, seed) * PW;
        blob(x0, y0, size * (0.4f + d), size * 0.5f * (0.4f + d), mulc(mixc(a, b, rnd2(i, 3, seed)), p->tint), 0.95f, 0.2f); }
}
static void paintMore(int kind, int tod, u32 seed) {
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3;
    CaveLook L; memset(&L, 0, sizeof L); L.fy = 104; L.glowA = 0.25f;
    switch (kind) {
    case K_ICECAVE: L.rock = rgb(118, 156, 196); L.dark = rgb(28, 46, 80); L.floor = rgb(200, 224, 244); L.glow = rgb(210, 236, 255); L.stal = rgb(176, 214, 242); L.icy = 1; paintCaveLook(&L, seed); return;
    case K_DARKCAVE: L.rock = rgb(64, 56, 50); L.dark = rgb(10, 9, 9); L.floor = rgb(74, 64, 54); L.glow = rgb(120, 104, 84); L.stal = rgb(48, 42, 38); L.glowA = 0.18f; paintCaveLook(&L, seed); return;
    case K_SEACAVE: L.rock = rgb(84, 92, 102); L.dark = rgb(18, 26, 36); L.floor = rgb(48, 96, 128); L.glow = rgb(150, 200, 220); L.stal = rgb(70, 78, 88); L.water = 1; L.fy = 100; paintCaveLook(&L, seed); return;
    case K_WATERFALL:
        L.rock = rgb(86, 94, 100); L.dark = rgb(20, 28, 36); L.floor = rgb(56, 110, 140); L.glow = rgb(180, 220, 240); L.stal = rgb(72, 80, 88); L.water = 1; L.fy = 106; paintCaveLook(&L, seed);
        for (int y = 0; y < 112; y++) for (int x = 92; x < 164; x++) {   /* the falls */
            const float e = clampf(1 - fabsf(x - 128.0f) / 36.0f, 0, 1) * 3, s = 0.5f + 0.5f * sinf(x * 1.3f + fbm(x * 0.2f, y * 0.05f - tod, seed + 8, 2) * 6);
            blend(x, y, mixc(rgb(170, 210, 230), rgb(250, 252, 255), s), clampf(e, 0, 1) * 0.9f); }
        for (int i = 0; i < 40; i++) blob(92 + rnd2(i, 1, seed) * 72, 104 + rnd2(i, 2, seed) * 12, 6 + rnd2(i, 3, seed) * 8, 3, rgb(240, 248, 255), 0.6f, 0);
        return;
    case K_DEN:
        L.rock = rgb(56, 82, 88); L.dark = rgb(8, 20, 26); L.floor = rgb(30, 74, 90); L.glow = rgb(120, 190, 200); L.stal = rgb(44, 66, 72); L.water = 1; L.fy = 106; paintCaveLook(&L, seed);
        fillRect(110, 78, 146, 106, rgb(120, 84, 60), 1); fillRect(114, 84, 142, 106, rgb(70, 46, 36), 1);   /* the shrine on its island */
        for (int y = 64; y <= 80; y++) for (int x = 100; x <= 156; x++) { const float e = fabsf(x - 128.0f) / 28.0f, top = 64 + 10 * e - 6 * clampf(e - 0.8f, 0, 1); if (y >= top) put(x, y, shade(rgb(60, 70, 90), x < 128 ? 1 : 0.8f)); }
        blob(128, 108, 40, 5, rgb(90, 80, 66), 1, 0.2f); blob(118, 92, 5, 7, rgb(255, 214, 140), 0.25f, 0);
        return;
    case K_WELL: {
        L.rock = rgb(110, 104, 96); L.dark = rgb(24, 22, 22); L.floor = rgb(80, 86, 86); L.glow = rgb(170, 180, 170); L.stal = rgb(84, 80, 74); L.fy = 102; L.glowA = 0.2f; L.noRocks = 1; paintCaveLook(&L, seed);
        for (int y = 10; y < 102; y++) for (int x = PX0; x < PX1; x++) {   /* stone blocks of the well */
            const int row = y / 10, off = (row & 1) * 11; const float bx = fmodf(x + 400.0f + off, 22.0f), by = (float)(y % 10);
            if (bx < 1 || by < 1) blend(x, y, rgb(40, 38, 36), 0.6f); }
        for (int i = 0; i < 6; i++) { const float cx = PX0 + 30 + rnd2(i, 1, seed) * (PW - 60), cy = 120 + rnd2(i, 2, seed) * 60, d = (cy - 102) / 90.0f; blob(cx, cy, 10 + 24 * d, 2 + 6 * d, rgb(70, 110, 120), 0.7f, 0); }
        return; }
    case K_CHAMBER: paintChamber(tod, seed); return;
    case K_TOWER: paintTowerInside(0, tod, seed); return;
    case K_BURNED: paintTowerInside(1, tod, seed); return;
    default: break;
    }
    float H = 76;
    if (kind == K_LAKE || kind == K_CLIFF || kind == K_PORT) H = 72;
    if (kind == K_SUMMIT) H = 88;
    if (kind == K_DEEPFOREST) {   /* under the canopy: no sky, trunks and shafts of light */
        const RGB leaf = night ? rgb(18, 34, 30) : rgb(40, 82, 52), gap = tod == 2 ? rgb(250, 170, 110) : night ? rgb(40, 56, 100) : rgb(220, 236, 200);
        for (int y = 0; y < 120; y++) for (int x = PX0; x < PX1; x++) {
            const float n = fbm(x * 0.05f, y * 0.07f, seed, 4), t = y / 120.0f;
            RGB c = shade(leaf, 0.55f + 0.7f * n);
            if (y < 50 && n > 0.66f) c = mixc(c, gap, clampf((n - 0.66f) * 8, 0, 1) * (1 - y / 50.0f));
            put(x, y, mixc(c, shade(leaf, 0.35f), t * 0.5f));
        }
        paintGround(96, night ? rgb(36, 62, 40) : rgb(72, 120, 60), night ? rgb(24, 40, 30) : rgb(46, 80, 44), K_FOREST, p, seed + 9);
        for (int i = 0; i < 16; i++) {   /* trunks: far ones thin and hazy, near ones wide */
            const float d = rnd2(i, 1, seed), x0 = PX0 + rnd2(i, 2, seed) * PW, w = 3 + d * 14, by = 96 + d * 30;
            const RGB bark = mixc(rgb(44, 54, 44), rgb(96, 70, 50), d);
            for (int y = 0; y < (int)by; y++) for (int x = (int)(x0 - w); x <= (int)(x0 + w); x++) { if (x < PX0 || x >= PX1) continue;
                blend(x, y, mulc(shade(bark, 0.75f + 0.45f * clampf((x0 - x) / w * 0.5f + 0.5f, 0, 1) + 0.1f * (fbm(x * 0.3f, y * 0.05f, seed + i, 2) - 0.5f)), p->tint), clampf(w - fabsf(x - x0) + 0.5f, 0, 1)); } }
        if (!night) for (int i = 0; i < 4; i++) { const float x0 = 10 + i * 70 + rnd2(i, 5, seed) * 30;   /* light shafts */
            for (int y = 0; y < 170; y++) for (int x = (int)(x0 + y * 0.4f); x < (int)(x0 + 10 + y * 0.45f); x++) if (x >= PX0 && x < PX1) blend(x, y, gap, 0.08f); }
        paintTufts(96, night ? rgb(40, 70, 50) : rgb(60, 110, 60), p, seed + 90, 30);
        if (night) for (int i = 0; i < 24; i++) blob(PX0 + rnd2(i, 7, seed) * PW, 40 + rnd2(i, 8, seed) * 120, 1.5f, 1.5f, rgb(230, 255, 150), 0.9f, 0);   /* fireflies */
        return;
    }
    paintSky(p, tod, H, (int)H + 2);
    switch (kind) {
    case K_RUINS: {
        farRange(H, 20, rgb(112, 136, 176), p, seed); nearRange(H, 8, rgb(104, 164, 104), p, seed);
        paintGround(H, rgb(118, 176, 94), rgb(132, 176, 112), K_GRASS, p, seed + 9);
        for (int i = 0; i < 9; i++) {   /* standing stones and broken walls */
            const float x0 = PX0 + 10 + i * 36 + rnd2(i, 1, seed) * 14, h = 18 + rnd2(i, 2, seed) * 30, w = 5 + rnd2(i, 3, seed) * 4, by = H + 4 + rnd2(i, 4, seed) * 6;
            const float broken = rnd2(i, 5, seed) < 0.4f ? h * 0.5f : h;
            for (int y = (int)(by - broken); y < (int)by; y++) for (int x = (int)(x0 - w); x < (int)(x0 + w); x++) { if (x < PX0 || x >= PX1 || y < 0) continue;
                const float top = by - broken + (broken < h ? 3 * fbm(x * 0.4f, 1, seed + i, 2) : 0); if (y < top) continue;
                put(x, y, mulc(mixc(shade(rgb(184, 166, 132), x < x0 ? 1.0f : 0.8f), p->haze, 0.15f), p->tint)); }
            fillRect(x0 - w - 1, by - broken - 2, x0 + w + 1, by - broken, mulc(rgb(160, 144, 114), p->tint), broken < h ? 0 : 1); }
        groundDots(H, 30, rgb(170, 156, 126), rgb(140, 128, 104), 5, p, seed + 30);
        paintTufts(H, rgb(84, 150, 70), p, seed + 90, 20);
        return; }
    case K_LAKE: {
        farRange(H, 30, rgb(104, 128, 170), p, seed);
        for (int x = PX0; x < PX1; x++) yr2[x - PX0] = H - 2 - 3 * fbm(x * 0.03f, 4.0f, seed + 5, 2);
        ridge(yr2, H + 1, rgb(80, 130, 90), 0.2f, p, 0.4f);
        paintTrees(H, 4, 8, 6, rgb(60, 110, 74), p, seed + 40, 1, 0.4f);
        paintWater(H, p, seed + 3);
        paintGround(150, rgb(110, 170, 90), rgb(160, 170, 120), K_GRASS, p, seed + 9);
        for (int x = PX0; x < PX1; x++) { const float y = 150 + 1.2f * sinf(x * 0.07f); blend(x, (int)y, mulc(rgb(220, 230, 240), p->tint), 0.5f); }
        for (int i = 0; i < 30; i++) { const float x0 = PX0 + rnd2(i, 1, seed) * PW, h = 10 + rnd2(i, 2, seed) * 16;   /* reeds */
            for (int k = 0; k < (int)h; k++) blend((int)(x0 + k * 0.1f), 156 - k + (int)(rnd2(i, 3, seed) * 6), mulc(rgb(90, 130, 60), p->tint), 0.9f); }
        return; }
    case K_PARK: case K_SAFARI: {
        const int saf = kind == K_SAFARI;
        farRange(H, 22, saf ? rgb(150, 136, 120) : rgb(112, 136, 176), p, seed); nearRange(H, 8, saf ? rgb(170, 160, 100) : rgb(104, 164, 104), p, seed);
        paintGround(H, saf ? rgb(210, 188, 112) : rgb(118, 184, 94), saf ? rgb(200, 184, 128) : rgb(132, 182, 112), saf ? K_PLAIN : K_GRASS, p, seed + 9);
        if (saf) for (int i = 0; i < 7; i++) { const float x0 = PX0 + 20 + i * 50 + rnd2(i, 1, seed) * 20, by = H + 2 + rnd2(i, 2, seed) * 4, h = 14 + rnd2(i, 3, seed) * 8;   /* flat-topped trees */
            fillRect(x0 - 1, by - h, x0 + 1, by, mulc(rgb(96, 70, 50), p->tint), 1); blob(x0, by - h, 16, 4, mulc(rgb(96, 128, 64), p->tint), 1, 0.3f); }
        else { paintTrees(H - 1, 12, 22, 20, rgb(64, 126, 78), p, seed + 80, 0, 0.25f);
            for (int i = 0; i < 9; i++) { const float x0 = PX0 + 8 + i * 38; blob(x0, H + 6, 18, 7, mulc(rgb(56, 120, 64), p->tint), 1, 0.4f); } }   /* hedges */
        for (float x = PX0; x < PX1; x += 14) fillRect(x, H + 9, x + 2, H + 19, mulc(saf ? rgb(130, 96, 64) : rgb(240, 240, 236), p->tint), 1);   /* fence */
        fillRect(PX0, H + 11, PX1, H + 13, mulc(saf ? rgb(130, 96, 64) : rgb(240, 240, 236), p->tint), 1);
        if (saf) for (int i = 0; i < 6; i++) blob(PX0 + 20 + rnd2(i, 4, seed) * (PW - 40), H + 40 + rnd2(i, 5, seed) * 70, 10, 6, mulc(rgb(150, 136, 110), p->tint), 1, 0.4f);
        else groundDots(H + 20, 70, rgb(240, 90, 110), rgb(250, 220, 90), 2.5f, p, seed + 31);   /* flower beds */
        paintTufts(H, saf ? rgb(180, 160, 90) : rgb(84, 150, 70), p, seed + 90, saf ? 34 : 14);
        return; }
    case K_BIGCITY:
        farRange(H, 12, rgb(130, 150, 180), p, seed);
        paintTowers(H + 4, p, seed + 61, night);
        paintGround(H + 4, rgb(196, 192, 184), rgb(176, 176, 174), K_CITY, p, seed + 9);
        return;
    case K_OLDTOWN:
        farRange(H, 26, rgb(112, 136, 176), p, seed); nearRange(H, 10, rgb(96, 150, 96), p, seed);
        paintTrees(H - 2, 10, 16, 22, rgb(180, 90, 60), p, seed + 60, 0, 0.3f);
        paintGround(H + 6, rgb(206, 180, 136), rgb(196, 176, 140), K_PLAIN, p, seed + 9);
        paintOldTown(H + 4, p, seed + 61, night);
        return;
    case K_AUTUMN:
        farRange(H, 22, rgb(130, 136, 170), p, seed); nearRange(H, 10, rgb(170, 120, 70), p, seed);
        paintTrees(H + 2, 18, 30, 12, rgb(214, 110, 50), p, seed + 50, 0, 0.25f);
        paintTrees(H + 6, 24, 40, 18, rgb(220, 160, 60), p, seed + 51, 0, 0.08f);
        paintGround(H, rgb(150, 160, 90), rgb(150, 150, 100), K_PLAIN, p, seed + 9);
        groundDots(H, 160, rgb(220, 90, 40), rgb(240, 190, 70), 2.2f, p, seed + 32);
        return;
    case K_CLIFF: {
        for (int y = (int)H; y < (int)H + 16; y++) for (int x = PX0; x < PX1; x++) { const float w = sinf(x * 0.3f + y * 1.7f) * 0.5f + 0.5f; put(x, y, mulc(shade(mixc(p->bot, rgb(50, 110, 190), 0.65f), 0.94f + 0.1f * w), p->tint)); }
        paintGround(H + 16, rgb(160, 146, 126), rgb(150, 140, 126), K_MOUNTAIN, p, seed + 9);
        groundDots(H + 16, 40, rgb(120, 110, 100), rgb(170, 160, 146), 4, p, seed + 33);
        for (int s = 0; s < 2; s++) { const float cx = s ? 262 : -8;   /* rock spires at the sides */
            for (int x = (int)cx - 34; x < (int)cx + 34; x++) { if (x < PX0 || x >= PX1) continue; const float e = fabsf(x - cx) / 34.0f, top = 58 + 60 * e * e + 22 * fbm(x * 0.12f, 1, seed + s, 3);
                for (int y = (int)top; y < 192; y++) put(x, y, mulc(shade(rgb(130, 118, 104), (x < cx ? 1.05f : 0.78f) * (0.85f + 0.3f * fbm(x * 0.15f, y * 0.1f, seed + 2, 2))), p->tint)); } }
        return; }
    case K_SUMMIT: {
        for (int x = PX0; x < PX1; x++) { const float f = x * 0.02f, tw = f + fbm(f * 0.3f, 2, seed, 2), a = 1 - fabsf(2 * (tw - floorf(tw)) - 1); yr[x - PX0] = H - 6 - 26 * a * a; }
        ridge(yr, H + 1, rgb(170, 186, 214), 0.1f, p, 0.35f);
        for (int y = (int)H - 12; y < (int)H + 10; y++) for (int x = PX0; x < PX1; x++) {   /* a sea of clouds below the peaks */
            const float n = fbm(x * 0.03f, y * 0.12f, seed + 5, 3), a = clampf((n - 0.35f) * 3, 0, 1) * clampf((y - (H - 12)) / 8.0f, 0, 1);
            blend(x, y, mulc(rgb(250, 250, 255), p->tint), a); }
        paintGround(H + 8, rgb(236, 240, 248), rgb(200, 206, 220), K_SNOW, p, seed + 9);
        groundDots(H + 10, 30, rgb(110, 104, 100), rgb(150, 146, 140), 6, p, seed + 34);
        for (int i = 0; i < 220; i++) blend(PX0 + (int)(rnd2(i, 1, seed) * PW), (int)(rnd2(i, 2, seed) * 192), rgb(255, 255, 255), 0.8f);
        return; }
    case K_PORT: {
        for (int y = (int)H; y < (int)H + 14; y++) for (int x = PX0; x < PX1; x++) { const float w = sinf(x * 0.3f + y * 1.7f) * 0.5f + 0.5f; put(x, y, mulc(shade(mixc(p->bot, rgb(60, 130, 200), 0.6f), 0.94f + 0.1f * w), p->tint)); }
        fillRect(40, H - 30, 46, H + 4, mulc(rgb(240, 240, 236), p->tint), 1); fillRect(39, H - 34, 47, H - 30, mulc(rgb(200, 70, 60), p->tint), 1);   /* lighthouse */
        if (night) blob(43, H - 32, 10, 6, rgb(255, 240, 170), 0.5f, 0);
        paintGround(H + 14, rgb(206, 200, 188), rgb(192, 190, 184), K_CITY, p, seed + 9);
        paintHouses(H + 22, p, seed + 61, night);
        return; }
    default: break;
    }
}
static void edgeCopy(void) {   /* one more texel around the picture for the GPU's band edges */
    for (int y = 0; y < 192; y++) { u32 *row = gBuf + (y + 24) * 512; row[72 + PX0 - 1] = row[72 + PX0]; row[72 + PX1] = row[72 + PX1 - 1]; }
    memcpy(gBuf + 23 * 512, gBuf + 24 * 512, 512 * 4); memcpy(gBuf + 216 * 512, gBuf + 215 * 512, 512 * 4);
}
/* used by tools/battle_area_preview.c on a PC: paint kind k at time of day tod into buf (512x256) */
void P3DS_BaPaintForPreview(u32 *buf, int k, int tod) { gBuf = buf; paintArt(k % K_N, tod & 3, 0x5EED1234u + (u32)k * 77u); edgeCopy(); }
const char *P3DS_BaKindName(int k) { return k >= 0 && k < K_N ? kKindName[k] : "?"; }
int P3DS_BaKindCount(void) { return K_N; }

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
    const int k = placeKindFull(noteBg, noteTerrain); if (k < 0) return;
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
        const int k = placeKindFull(noteBg, noteTerrain);
        if (k < 0) { PSPNativeMemLog("[BATTLEBG] art: the game's own background here (battle bg %d, terrain %d%s)", noteBg, noteTerrain, noteBg < 0 ? ", no place noted: hook 0340 missing?" : ""); return NULL; }
        if (artKind != k || artTod < 0) artPrepare();   /* the menu was switched to ART after the battle was set up */
        if (artKind == k && artPic) { PSPNativeMemLog("[BATTLEBG] art shown: %s, %s (battle bg %d, terrain %d, map '%s')", kKindName[k], kTodName[artTod], noteBg, noteTerrain, noteName); return artPic; }
    }
    return NULL;
}
/* gpucomp.c, the battle ended: the next battle starts clean */
void P3DS_BaBattleEnd(void) { noteBg = noteTerrain = -1; noteName[0] = 0; camHold = camFail = camGrabbed = 0; camDrawn = 0; camKind = -1; }
