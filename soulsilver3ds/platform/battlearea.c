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
static volatile int noteSec = -1;   /* map section (hook 0080's P3DS_MmSec) when the battle was noted */
static char noteName[24];   /* the map's name when the battle was noted (hook 0080 writes P3DS_MmName on the same game thread) */
extern char P3DS_MmName[24];
extern volatile int P3DS_MmSec;
static void artPrepare(void);
void P3DS_BattleAreaNote(int battleBg, int terrain) {
    noteBg = battleBg; noteTerrain = terrain; noteN++;
    memcpy(noteName, P3DS_MmName, sizeof noteName); noteName[sizeof noteName - 1] = 0; noteSec = P3DS_MmSec;
    static unsigned n; if (n++ < 40) PSPNativeMemLog("[BATTLEBG] place noted: battle bg %d, terrain %d, map '%s' (section %d)", battleBg, terrain, noteName, noteSec);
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
/* every write is clipped to the 512x256 buffer, so a tall landmark can never draw outside it */
static inline int inBuf(int x, int y) { return x >= -72 && x < 512 - 72 && y >= -24 && y < 256 - 24; }
static inline void put(int x, int y, RGB c) { if (inBuf(x, y)) *at(x, y) = pack(c); }
static inline RGB get(int x, int y) { return inBuf(x, y) ? unpack(*at(x, y)) : rgb(0, 0, 0); }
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
/* ---------------------------------------------------------------- Johto and Kanto places (2026-12-18, Nathan: "more pokemon and
   johto feeling instead of genaric ones ... more heavily inspired by the games locations"). When the battle is outdoors, the map
   section you are on (hook 0080's P3DS_MmSec, copied when the battle is noted) picks a scene drawn after that town or route:
   its landmark on the skyline (Sprout Tower, Radio Tower, Bell Tower, the Lighthouse, Moomoo Farm, Mt. Silver ...), its
   neighbours in the distance and its own ground. The battle's terrain still decides water, beach or puddles. Original drawings
   inspired by the places, nothing copied from the game's art. Map sections: pret/pokeheartgold include/constants/map_sections.h. */
enum { MS_NEW_BARK = 126, MS_CHERRYGROVE, MS_VIOLET, MS_AZALEA, MS_CIANWOOD, MS_GOLDENROD, MS_OLIVINE, MS_ECRUTEAK, MS_MAHOGANY,
       MS_LAKE_OF_RAGE, MS_BLACKTHORN, MS_MT_SILVER, MS_PALLET, MS_VIRIDIAN, MS_PEWTER, MS_CERULEAN, MS_LAVENDER, MS_VERMILION,
       MS_CELADON, MS_FUCHSIA, MS_CINNABAR, MS_INDIGO, MS_SAFFRON, MS_ROUTE_1 = 149, MS_SAFARI_ZONE = 202, MS_NATIONAL_PARK = 207,
       MS_RUINS_OF_ALPH = 209, MS_ILEX = 214, MS_VIRIDIAN_FOREST = 224, MS_BELLCHIME = 230, MS_CLIFF_EDGE_GATE = 234 };
#define MS_ROUTE(n) (MS_ROUTE_1 + (n) - 1)
static RGB lit(RGB c, const Tod *p, float haze) { return mulc(mixc(c, p->haze, haze), p->tint); }
static RGB lamp(int night, RGB day, const Tod *p, float haze) { return night ? rgb(255, 214, 120) : lit(day, p, haze); }
static void rectL(float x0, float y0, float x1, float y1, RGB c, const Tod *p, float hz) { fillRect(x0, y0, x1, y1, lit(c, p, hz), 1); }
/* a wall lit from the left: the right third darker */
static void wallL(float x0, float y0, float x1, float y1, RGB c, const Tod *p, float hz) {
    const float k = x0 + (x1 - x0) * 0.68f; rectL(x0, y0, k, y1, c, p, hz); rectL(k, y0, x1, y1, shade(c, 0.8f), p, hz);
}
/* a roof between y base-h and base, eaves out to halfw; curl lifts the tips (pagoda), 0 = straight gable */
static void roofL(float cx, float base, float halfw, float h, float curl, RGB c, const Tod *p, float hz) {
    for (int y = (int)floorf(base - h - 1); y <= (int)ceilf(base); y++) for (int x = (int)(cx - halfw - 1); x <= (int)(cx + halfw + 1); x++) {
        if (x < PX0 || x >= PX1 || y < 0 || y >= 192) continue;
        const float e = fabsf(x - cx) / halfw; if (e > 1) continue;
        const float top = base - h * (1 - powf(e, curl > 0 ? 1.6f : 1.0f)) - curl * powf(e, 6) * 0.6f, bot = base - curl * powf(e, 5);
        if (y + 1 < top || y > bot) continue;
        RGB s = shade(c, x < cx ? 1.0f : 0.78f); if (y >= bot - 1) s = shade(c, 0.6f);
        blend(x, y, lit(s, p, hz), clampf(y + 1 - top, 0, 1));
    }
}
/* windows in a grid; lit at night (some dark) */
static void windows(float x0, float y0, float x1, float y1, float sx, float sy, float ww, float wh, int night, const Tod *p, float hz, u32 seed) {
    for (float y = y0; y + wh <= y1; y += sy) for (float x = x0; x + ww <= x1; x += sx) {
        const int on = night && (hash2((int)x, (int)y, seed) & 3) != 0;
        fillRect(x, y, x + ww, y + wh, on ? rgb(255, 214, 120) : lit(night ? rgb(40, 46, 70) : rgb(130, 176, 220), p, hz), 1);
    }
}
static float gS = 1.45f;   /* town buildings are drawn this much bigger than their numbers say (near the camera, like the games' backdrops) */
static void lmHouse(float x0, float base, float w, float h, RGB wall, RGB roof, int night, const Tod *p, float hz) {
    w *= gS; h *= gS;
    wallL(x0, base - h, x0 + w, base, wall, p, hz);
    windows(x0 + 3, base - h + 3, x0 + w - 3, base - 5, 8, 7, 4, 3, night, p, hz, (u32)x0);
    rectL(x0 + w * 0.5f - 2, base - 6, x0 + w * 0.5f + 2, base, rgb(120, 84, 60), p, hz);
    roofL(x0 + w * 0.5f, base - h + 1, w * 0.5f + 3, h * 0.55f, 0, roof, p, hz);
}
/* the red-roofed healing centre and the blue-roofed shop every town has */
static void lmCentre(float x0, float base, int mart, int night, const Tod *p, float hz) {
    const float w = (mart ? 26 : 34) * gS, h = (mart ? 15 : 17) * gS;
    wallL(x0, base - h, x0 + w, base, rgb(244, 240, 230), p, hz);
    rectL(x0 - 2, base - h - 5, x0 + w + 2, base - h + 1, mart ? rgb(70, 110, 200) : rgb(214, 64, 56), p, hz);
    rectL(x0 - 2, base - h - 5, x0 + w + 2, base - h - 4, mart ? rgb(110, 150, 230) : rgb(240, 110, 96), p, hz);
    rectL(x0 + w * 0.5f - 4, base - 9, x0 + w * 0.5f + 4, base, night ? rgb(255, 222, 140) : rgb(150, 200, 230), p, night ? 0 : hz);
    rectL(x0 + 3, base - h + 4, x0 + w * 0.5f - 6, base - h + 8, night ? rgb(255, 214, 120) : rgb(150, 190, 224), p, hz);
    rectL(x0 + w * 0.5f + 6, base - h + 4, x0 + w - 3, base - h + 8, night ? rgb(255, 214, 120) : rgb(150, 190, 224), p, hz);
}
/* a tiered wooden tower: tiers, tier height, base half width, wall and roof colours; burned = blackened, top tiers gone */
static void lmPagoda(float cx, float base, int tiers, float th, float w0, RGB wall, RGB roof, int burned, int night, const Tod *p, float hz) {
    for (int i = 0; i < tiers; i++) {
        const float w = w0 * (1 - i * (0.5f / tiers)), y1 = base - i * th;
        wallL(cx - w * 0.62f, y1 - th, cx + w * 0.62f, y1, wall, p, hz);
        if (!burned || i < tiers - 1) {
            for (float lx = cx - w * 0.45f; lx < cx + w * 0.45f - 2; lx += 5) fillRect(lx, y1 - th * 0.7f, lx + 2, y1 - th * 0.35f, lamp(night && (i & 1), shade(wall, 0.55f), p, hz), 1);
            roofL(cx, y1 - th + 2, w + 3, th * 0.42f, burned ? 0.5f : 3.5f, roof, p, hz);
        }
    }
    if (burned) { for (int k = 0; k < 6; k++) fillRect(cx - w0 * 0.5f + k * w0 * 0.2f, base - tiers * th - 6 + (k & 1) * 5, cx - w0 * 0.5f + k * w0 * 0.2f + 2, base - tiers * th + 4, lit(rgb(40, 32, 28), p, hz), 1); return; }
    const float top = base - tiers * th;   /* the spire with its rings */
    rectL(cx - 1, top - th * 1.1f, cx + 1, top + 2, rgb(200, 170, 90), p, hz);
    for (int k = 0; k < 4; k++) rectL(cx - 2.5f, top - th * 0.2f - k * th * 0.22f, cx + 2.5f, top - th * 0.2f - k * th * 0.22f + 1, rgb(220, 190, 100), p, hz);
}
/* a tall radio tower: a block with a red and white lattice mast on top */
static void lmRadioTower(float cx, float base, float h, int night, const Tod *p, float hz) {
    const float bw = 16, bh = h * 0.45f;
    wallL(cx - bw, base - bh, cx + bw, base, rgb(214, 210, 200), p, hz);
    windows(cx - bw + 3, base - bh + 3, cx + bw - 3, base - 3, 6, 6, 3, 3, night, p, hz, 77);
    rectL(cx - bw - 1, base - bh - 3, cx + bw + 1, base - bh, rgb(150, 150, 160), p, hz);
    const float mb = base - bh, mt = base - h;
    for (int y = (int)mt; y < (int)mb; y++) {
        const float t = (y - mt) / (mb - mt), half = 1 + t * 7;
        const RGB c = ((int)(t * 8) & 1) ? rgb(240, 240, 236) : rgb(214, 60, 50);
        blend((int)(cx - half), y, lit(c, p, hz), 1); blend((int)(cx + half), y, lit(c, p, hz), 1);
        if (((y - (int)mt) % 6) == 0) fillRect(cx - half, (float)y, cx + half, (float)y + 1, lit(c, p, hz), 1);
        if ((((y - (int)mt) % 6) == 3)) for (int x = (int)(cx - half); x <= (int)(cx + half); x++) if (((x - (int)cx + y) & 3) == 0) blend(x, y, lit(c, p, hz), 1);
    }
    rectL(cx - 0.5f, mt - 8, cx + 0.5f, mt, rgb(220, 220, 220), p, hz);
    blob(cx, mt - 8, night ? 3.5f : 1.5f, night ? 3.5f : 1.5f, rgb(255, 60, 50), night ? 1 : 0.9f, 0);
}
static void lmTowerBlock(float x0, float base, float w, float h, RGB wall, RGB top, int night, const Tod *p, float hz, u32 seed) {
    wallL(x0, base - h, x0 + w, base, wall, p, hz);
    windows(x0 + 2, base - h + 4, x0 + w - 2, base - 4, 5, 5, 2, 2, night, p, hz, seed);
    rectL(x0 - 1, base - h - 2, x0 + w + 1, base - h + 1, top, p, hz);
}
static void lmLighthouse(float cx, float base, float h, int night, const Tod *p, float hz) {
    for (int y = (int)(base - h); y < (int)base; y++) {
        const float t = (y - (base - h)) / h, half = 4 + t * 5;
        fillRect(cx - half, (float)y, cx + half * 0.3f, (float)y + 1, lit(rgb(244, 240, 228), p, hz), 1);
        fillRect(cx + half * 0.3f, (float)y, cx + half, (float)y + 1, lit(rgb(196, 192, 184), p, hz), 1);
        if (((int)(t * 6) & 1) && t > 0.1f) fillRect(cx - 1, (float)y, cx + 1, (float)y + 1, lit(rgb(110, 140, 170), p, hz), 0.8f);
    }
    rectL(cx - 6, base - h - 2, cx + 6, base - h, rgb(120, 110, 100), p, hz);
    rectL(cx - 4, base - h - 9, cx + 4, base - h - 2, night ? rgb(255, 236, 160) : rgb(180, 220, 236), p, night ? 0 : hz);
    roofL(cx, base - h - 9, 5.5f, 5, 0, rgb(60, 90, 80), p, hz);
    if (night) for (int y = (int)(base - h - 14); y < (int)(base - h + 4); y++) for (int x = (int)cx - 90; x < (int)cx + 90; x++) {   /* the beam */
        const float dx = x - cx, dy = y - (base - h - 5), sp = fabsf(dy) / (fabsf(dx) + 1); if (sp > 0.12f || x < PX0 || x >= PX1 || y < 0) continue;
        blend(x, y, rgb(255, 244, 190), (0.12f - sp) * 2.5f * clampf(1 - fabsf(dx) / 90, 0, 1)); }
}
static void lmShip(float x0, float wl, float w, int night, const Tod *p, float hz) {
    for (int y = (int)(wl - 8); y < (int)wl; y++) { const float t = (y - (wl - 8)) / 8.0f, in = t * t * 6;
        fillRect(x0 + in, (float)y, x0 + w - in * 0.5f, (float)y + 1, lit(t < 0.3f ? rgb(240, 240, 236) : rgb(40, 70, 130), p, hz), 1); }
    wallL(x0 + w * 0.2f, wl - 14, x0 + w * 0.75f, wl - 8, rgb(246, 246, 240), p, hz);
    wallL(x0 + w * 0.3f, wl - 19, x0 + w * 0.62f, wl - 14, rgb(246, 246, 240), p, hz);
    windows(x0 + w * 0.22f, wl - 12.5f, x0 + w * 0.73f, wl - 9.5f, 4, 4, 2, 2, night, p, hz, 5);
    rectL(x0 + w * 0.45f, wl - 26, x0 + w * 0.53f, wl - 19, rgb(220, 70, 60), p, hz);
    rectL(x0 + w * 0.45f, wl - 26, x0 + w * 0.53f, wl - 24, rgb(40, 40, 50), p, hz);
}
static void smoke(float cx, float y0, int n, const Tod *p, u32 seed) {
    for (int i = 0; i < n; i++) { const float t = i / (float)n; blob(cx + t * 18 + rnd2(i, 1, seed) * 4, y0 - t * 40, 3 + t * 7, 2.5f + t * 5, lit(rgb(220, 220, 224), p, 0.2f), 0.5f * (1 - t), 0.2f); }
}
static void lmKiln(float cx, float base, int night, const Tod *p, float hz, u32 seed) {
    blob(cx, base, 16, 13, lit(rgb(150, 100, 70), p, hz), 1, 0.4f);
    fillRect(cx - 4, base - 7, cx + 4, base, night ? rgb(255, 150, 70) : lit(rgb(50, 30, 24), p, hz), 1);
    rectL(cx + 7, base - 20, cx + 10, base - 8, rgb(120, 84, 64), p, hz);
    smoke(cx + 8.5f, base - 22, 10, p, seed);
}
static void lmWellHut(float cx, float base, const Tod *p, float hz) {
    blob(cx, base - 2, 9, 4, lit(rgb(150, 146, 140), p, hz), 1, 0.4f);
    rectL(cx - 8, base - 14, cx - 6.5f, base - 3, rgb(120, 84, 60), p, hz); rectL(cx + 6.5f, base - 14, cx + 8, base - 3, rgb(120, 84, 60), p, hz);
    roofL(cx, base - 13, 11, 6, 0, rgb(90, 70, 60), p, hz);
}
static void lmFountain(float cx, float base, const Tod *p, float hz, u32 seed) {
    blob(cx, base, 26, 6, lit(rgb(200, 196, 186), p, hz), 1, 0.3f); blob(cx, base - 1, 22, 4, lit(rgb(110, 170, 220), p, hz), 1, 0.2f);
    rectL(cx - 2, base - 16, cx + 2, base - 1, rgb(210, 206, 196), p, hz);
    for (int i = 0; i < 18; i++) { const float a = rnd2(i, 1, seed) * 2 - 1; blob(cx + a * 12, base - 16 + fabsf(a) * 14, 2, 2, lit(rgb(230, 244, 255), p, hz), 0.7f, 0); }
}
static void lmBarn(float x0, float base, int night, const Tod *p, float hz) {
    const float w = 36, h = 18;
    wallL(x0, base - h, x0 + w, base, rgb(190, 60, 50), p, hz);
    for (int y = (int)(base - h - 12); y < (int)(base - h + 1); y++) for (int x = (int)x0 - 2; x <= (int)(x0 + w + 2); x++) {   /* gambrel roof */
        const float e = fabsf(x - (x0 + w * 0.5f)) / (w * 0.5f + 2), top = base - h - 12 + (e < 0.5f ? e * 6 : 3 + (e - 0.5f) * 18);
        if (y >= top && x >= PX0 && x < PX1 && y >= 0) put(x, y, lit(shade(rgb(90, 80, 76), x < x0 + w * 0.5f ? 1 : 0.8f), p, hz)); }
    rectL(x0 + w * 0.5f - 6, base - 12, x0 + w * 0.5f + 6, base, rgb(240, 236, 226), p, hz);
    rectL(x0 + w * 0.5f - 5, base - 11, x0 + w * 0.5f + 5, base, night ? rgb(255, 214, 120) : rgb(150, 50, 44), p, night ? 0 : hz);
    wallL(x0 + w + 3, base - 30, x0 + w + 13, base, rgb(200, 200, 196), p, hz);   /* silo */
    blob(x0 + w + 8, base - 30, 5, 4, lit(rgb(150, 150, 160), p, hz), 1, 0.4f);
}
static void fence(float y, float x0, float x1, RGB c, float post, const Tod *p, float hz) {
    for (float x = x0; x < x1; x += post) fillRect(x, y - 8, x + 2, y + 1, lit(c, p, hz), 1);
    fillRect(x0, y - 7, x1, y - 5.5f, lit(c, p, hz), 1); fillRect(x0, y - 3, x1, y - 1.5f, lit(c, p, hz), 1);
}
/* a round tree; fruit = apricorns in a few colours */
static void lmTree(float cx, float base, float r, RGB leaf, int fruit, const Tod *p, float hz, u32 seed) {
    rectL(cx - r * 0.15f, base - r * 1.2f, cx + r * 0.15f, base, rgb(110, 76, 50), p, hz);
    blob(cx, base - r * 1.6f, r, r * 0.9f, lit(leaf, p, hz), 1, 0.4f);
    blob(cx - r * 0.6f, base - r * 1.25f, r * 0.6f, r * 0.5f, lit(leaf, p, hz), 1, 0.4f); blob(cx + r * 0.6f, base - r * 1.25f, r * 0.6f, r * 0.5f, lit(shade(leaf, 0.85f), p, hz), 1, 0.4f);
    if (fruit) { static const int fc[5][3] = { { 220, 60, 50 }, { 240, 200, 60 }, { 70, 110, 210 }, { 90, 170, 80 }, { 250, 160, 190 } };
        for (int i = 0; i < 7; i++) { const int k = (fruit - 1 + i) % 5; blob(cx + (rnd2(i, 1, seed) - 0.5f) * r * 1.5f, base - r * (1.1f + rnd2(i, 2, seed) * 1.1f), 1.8f, 1.8f, lit(rgb(fc[k][0], fc[k][1], fc[k][2]), p, hz), 1, 0.5f); } }
}
static void lmPeak(float cx, float base, float h, float halfw, RGB col, int snow, const Tod *p, float hz, u32 seed) {
    for (int x = (int)(cx - halfw); x <= (int)(cx + halfw); x++) { if (x < PX0 || x >= PX1) continue;
        const float e = fabsf(x - cx) / halfw, top = base - h * (1 - e) * (0.85f + 0.3f * fbm(x * 0.08f, 2, seed, 3));
        for (int y = (int)top; y < (int)base; y++) { if (y < 0) continue;
            RGB c = shade(col, x < cx ? 1.0f : 0.8f);
            if (snow && y < base - h * 0.62f + 4 * fbm(x * 0.2f, 5, seed, 2)) c = shade(rgb(246, 248, 255), x < cx ? 1.0f : 0.85f);
            blend(x, y, lit(c, p, hz), clampf(y + 1 - top, 0, 1)); } }
}
static void caveMouth(float cx, float base, float r, const Tod *p, float hz) { blob(cx, base, r, r * 0.8f, lit(rgb(30, 24, 22), p, hz * 0.5f), 1, 0); fillRect(cx - r - 1, base, cx + r + 1, base + 2, lit(rgb(120, 104, 90), p, hz), 1); }
static void lmRuin(float cx, float base, float w, float h, int night, const Tod *p, float hz) {
    wallL(cx - w, base - h, cx + w, base, rgb(196, 180, 146), p, hz);
    rectL(cx - w - 2, base - h - 3, cx + w + 2, base - h, rgb(176, 160, 128), p, hz);
    rectL(cx - w * 0.5f, base - h - 6, cx + w * 0.5f, base - h - 3, rgb(176, 160, 128), p, hz);
    for (float lx = cx - w + 2; lx < cx + w - 2; lx += 4) fillRect(lx, base - h + 2, lx + 2, base - h + 4, lit(rgb(150, 132, 104), p, hz), 1);   /* carved band */
    fillRect(cx - 3, base - 9, cx + 3, base, night ? rgb(10, 10, 14) : lit(rgb(40, 34, 30), p, hz), 1);
    fillRect(cx - w - 2, base - h - 4, cx + w + 2, base - h - 3, lit(rgb(100, 160, 80), p, hz), 1);   /* grass on top */
}
static void lmBridge(float y, float x0, float x1, RGB c, const Tod *p, float hz) {
    fillRect(x0, y - 3, x1, y, lit(c, p, hz), 1); fillRect(x0, y - 6, x1, y - 5, lit(shade(c, 1.1f), p, hz), 1);
    for (float x = x0; x < x1; x += 22) fillRect(x, y, x + 3, y + 8, lit(shade(c, 0.75f), p, hz), 1);
    for (float x = x0; x < x1; x += 4) fillRect(x, y - 6, x + 1, y - 3, lit(shade(c, 1.1f), p, hz), 1);
}
static void lmVolcano(float cx, float base, float h, int night, const Tod *p, float hz, u32 seed) {
    for (int x = (int)(cx - h * 2.2f); x <= (int)(cx + h * 2.2f); x++) { if (x < PX0 || x >= PX1) continue;
        const float e = fabsf(x - cx) / (h * 2.2f), top = e < 0.18f ? base - h + 3 : base - h * (1 - e) / 0.82f;
        for (int y = (int)top; y < (int)base; y++) if (y >= 0) blend(x, y, lit(shade(rgb(110, 90, 80), x < cx ? 1.0f : 0.78f), p, hz), clampf(y + 1 - top, 0, 1)); }
    if (night) blob(cx, base - h + 3, h * 0.35f, 3, rgb(255, 120, 60), 0.6f, 0);
    smoke(cx - 2, base - h, 12, p, seed);
}
/* falling water down a cliff face */
static void lmFalls(float cx, float top, float base, float w, int tod, u32 seed) {
    for (int y = (int)top; y < (int)base; y++) for (int x = (int)(cx - w); x < (int)(cx + w); x++) { if (x < PX0 || x >= PX1 || y < 0) continue;
        const float s = 0.5f + 0.5f * sinf(x * 1.3f + fbm(x * 0.2f, y * 0.05f - tod, seed + 8, 2) * 6); blend(x, y, mixc(rgb(170, 210, 230), rgb(250, 252, 255), s), 0.9f); }
    for (int i = 0; i < 14; i++) blob(cx - w + rnd2(i, 1, seed) * w * 2, base + rnd2(i, 2, seed) * 4, 4 + rnd2(i, 3, seed) * 4, 2, rgb(240, 248, 255), 0.6f, 0);
}
static void rain(const Tod *p, u32 seed) {
    for (int y = 0; y < 192; y++) for (int x = PX0; x < PX1; x++) blend(x, y, rgb(70, 80, 96), 0.22f);
    for (int i = 0; i < 260; i++) { const float x0 = PX0 + rnd2(i, 1, seed) * PW, y0 = rnd2(i, 2, seed) * 192, l = 6 + rnd2(i, 3, seed) * 8;
        for (int k = 0; k < (int)l; k++) blend((int)(x0 - k * 0.35f), (int)(y0 + k), lit(rgb(210, 220, 236), p, 0), 0.5f); }
    (void)p;
}

/* scene parts */
enum { G_GRASS, G_PATH, G_PAVE, G_DIRT, G_SNOW, G_AUTUMN, G_SANDY };
static void placeGround(float H, int g, int kind, const Tod *p, u32 seed) {
    if (kind == K_WATER || kind == K_LAKE) { paintWater(H, p, seed + 3); return; }
    if (kind == K_SAND) {
        for (int y = (int)H; y < (int)H + 12; y++) for (int x = PX0; x < PX1; x++) { const float w = sinf(x * 0.3f + y * 1.7f) * 0.5f + 0.5f; put(x, y, mulc(shade(mixc(p->bot, rgb(60, 130, 200), 0.6f), 0.94f + 0.1f * w), p->tint)); }
        paintGround(H + 12, rgb(236, 214, 160), rgb(222, 206, 166), K_SAND, p, seed + 7);
        for (int x = PX0; x < PX1; x++) blend(x, (int)(H + 12 + 1.5f * sinf(x * 0.09f)), mulc(rgb(255, 255, 255), p->tint), 0.8f);
        return; }
    switch (g) {
    case G_PATH: paintGround(H, rgb(120, 180, 96), rgb(130, 176, 110), K_PLAIN, p, seed + 9); break;
    case G_PAVE: paintGround(H, rgb(206, 200, 188), rgb(192, 190, 184), K_CITY, p, seed + 9); break;
    case G_DIRT: paintGround(H, rgb(170, 140, 104), rgb(160, 140, 116), K_MOUNTAIN, p, seed + 9); groundDots(H, 30, rgb(120, 104, 90), rgb(170, 150, 126), 4, p, seed + 33); break;
    case G_SNOW: paintGround(H, rgb(240, 244, 252), rgb(218, 226, 240), K_SNOW, p, seed + 9); break;
    case G_AUTUMN: paintGround(H, rgb(150, 160, 90), rgb(150, 150, 100), K_PLAIN, p, seed + 9); groundDots(H, 140, rgb(220, 90, 40), rgb(240, 190, 70), 2.2f, p, seed + 32); break;
    case G_SANDY: paintGround(H, rgb(214, 196, 150), rgb(206, 192, 156), K_SAND, p, seed + 9); break;
    default: paintGround(H, rgb(118, 184, 94), rgb(132, 182, 112), K_GRASS, p, seed + 9); break;
    }
    if (kind == K_PUDDLE)
        for (int i = 0; i < 6; i++) { const float cx = PX0 + 20 + rnd2(i, 1, seed) * (PW - 40), cy = H + 30 + rnd2(i, 2, seed) * (192 - H - 40), d = (cy - H) / (192 - H); blob(cx, cy, 10 + 22 * d, 2 + 6 * d, mulc(mixc(p->bot, rgb(120, 150, 190), 0.4f), p->tint), 0.85f, 0); }
    if (g == G_GRASS) paintTufts(H, rgb(84, 150, 70), p, seed + 90, 22);
}
/* a ledge: a raised grass step across the field (Johto routes' one-way ledges) */
static void ledge(float y, const Tod *p, u32 seed) {
    for (int x = PX0; x < PX1; x++) { const float yy = y + 2 * fbm(x * 0.05f, 3, seed, 2);
        fillRect((float)x, yy - 3, (float)x + 1, yy, lit(rgb(140, 200, 110), p, 0.2f), 1); fillRect((float)x, yy, (float)x + 1, yy + 3, lit(rgb(110, 96, 70), p, 0.2f), 1); }
}
static void sea(float y0, float y1, const Tod *p) {
    for (int y = (int)y0; y < (int)y1; y++) for (int x = PX0; x < PX1; x++) { const float w = sinf(x * 0.3f + y * 1.7f) * 0.5f + 0.5f; put(x, y, mulc(shade(mixc(p->bot, rgb(56, 124, 196), 0.62f), 0.94f + 0.1f * w), p->tint)); }
}
static int outdoorKind(int k) {
    return k == K_GRASS || k == K_PLAIN || k == K_FOREST || k == K_CITY || k == K_MOUNTAIN || k == K_SNOW || k == K_WATER || k == K_SAND || k == K_PUDDLE ||
           k == K_RUINS || k == K_LAKE || k == K_PARK || k == K_SAFARI || k == K_BIGCITY || k == K_OLDTOWN || k == K_AUTUMN || k == K_CLIFF || k == K_SUMMIT || k == K_PORT;
}
/* scene number for a map section, 0 = none (the kind's own picture). Several routes share a scene. */
enum { S_NONE, S_NEWBARK, S_CHERRY, S_VIOLET, S_AZALEA, S_CIANWOOD, S_GOLDENROD, S_OLIVINE, S_ECRUTEAK, S_MAHOGANY, S_RAGE, S_BLACKTHORN,
       S_SILVER, S_PALLET, S_VIRIDIAN, S_PEWTER, S_CERULEAN, S_LAVENDER, S_VERMILION, S_CELADON, S_FUCHSIA, S_CINNABAR, S_INDIGO, S_SAFFRON,
       S_R29, S_R30, S_R32, S_R33, S_R34, S_R35, S_R36, S_R37, S_R38, S_R39, S_R40, S_R42, S_R43, S_R44, S_R45, S_R26, S_R28, S_PARK, S_ALPH,
       S_BELLCHIME, S_KANTO_GRASS, S_NUGGET, S_MTMOON, S_CYCLING, S_KANTO_SEA, S_SAFARI, S_R47, S_N };
static const char *const kSceneName[S_N] = { "", "New Bark Town", "Cherrygrove City", "Violet City", "Azalea Town", "Cianwood City", "Goldenrod City",
    "Olivine City", "Ecruteak City", "Mahogany Town", "Lake of Rage", "Blackthorn City", "Mt. Silver", "Pallet Town", "Viridian City", "Pewter City",
    "Cerulean City", "Lavender Town", "Vermilion City", "Celadon City", "Fuchsia City", "Cinnabar Island", "Indigo Plateau", "Saffron City",
    "Route 29", "Routes 30-31", "Route 32", "Route 33", "Route 34", "Route 35", "Route 36", "Route 37", "Route 38", "Route 39", "Routes 40-41",
    "Route 42", "Route 43", "Route 44", "Routes 45-46", "Routes 26-27", "Route 28", "National Park", "Ruins of Alph", "Bellchime Trail",
    "Kanto route", "Routes 24-25", "Routes 3-4", "Cycling Road", "Kanto sea route", "Safari Zone", "Routes 47-48" };
static int placeScene(int sec) {
    if (sec >= MS_NEW_BARK && sec <= MS_SAFFRON) return S_NEWBARK + (sec - MS_NEW_BARK);
    switch (sec) {
    case MS_ROUTE(29): return S_R29;
    case MS_ROUTE(30): case MS_ROUTE(31): return S_R30;
    case MS_ROUTE(32): return S_R32;
    case MS_ROUTE(33): return S_R33;
    case MS_ROUTE(34): return S_R34;
    case MS_ROUTE(35): return S_R35;
    case MS_ROUTE(36): return S_R36;
    case MS_ROUTE(37): return S_R37;
    case MS_ROUTE(38): return S_R38;
    case MS_ROUTE(39): return S_R39;
    case MS_ROUTE(40): case MS_ROUTE(41): return S_R40;
    case MS_ROUTE(42): return S_R42;
    case MS_ROUTE(43): return S_R43;
    case MS_ROUTE(44): return S_R44;
    case MS_ROUTE(45): case MS_ROUTE(46): return S_R45;
    case MS_ROUTE(26): case MS_ROUTE(27): return S_R26;
    case MS_ROUTE(28): return S_R28;
    case MS_ROUTE(47): case MS_ROUTE(48): case MS_CLIFF_EDGE_GATE: return S_R47;
    case MS_NATIONAL_PARK: return S_PARK;
    case MS_RUINS_OF_ALPH: return S_ALPH;
    case MS_BELLCHIME: return S_BELLCHIME;
    case MS_SAFARI_ZONE: return S_SAFARI;
    case MS_ROUTE(24): case MS_ROUTE(25): return S_NUGGET;
    case MS_ROUTE(3): case MS_ROUTE(4): return S_MTMOON;
    case MS_ROUTE(16): case MS_ROUTE(17): case MS_ROUTE(18): return S_CYCLING;
    case MS_ROUTE(19): case MS_ROUTE(20): case MS_ROUTE(21): return S_KANTO_SEA;
    default: break;
    }
    if (sec >= MS_ROUTE(1) && sec <= MS_ROUTE(23)) return S_KANTO_GRASS;
    return S_NONE;
}
/* the generic layers every outdoor scene starts with */
static void hillsBack(float H, float rise, RGB col, const Tod *p, u32 seed) { farRange(H, rise, col, p, seed); }
static void treeLine(float base, RGB col, const Tod *p, u32 seed, float haze) { paintTrees(base, 8, 15, 14, col, p, seed + 80, 0, haze); }
static void pines(float base, RGB col, const Tod *p, u32 seed, float haze) { paintTrees(base, 16, 30, 12, col, p, seed + 50, 1, haze); }

/* ---------------------------------------------------------------- detailed places (2026-12-18, Nathan: "if you just put more
   effort into each picture it would be good"). Each of these is drawn by hand for one place: layered depth, light from the upper
   left, textured wood, tile and plaster, soft shadows, reflections. Original drawings, no Pokemon or people, no game art. */
typedef RGB (*Shader)(int x, int y, const void *u);
static float covRow[PW + 2];
/* anti-aliased polygon: 4 sub-rows, exact span cover across x; sh gives the colour at each pixel */
static void polyFill(const float *v, int n, Shader sh, const void *u, float alpha) {
    float y0 = 1e9f, y1 = -1e9f, x0 = 1e9f, x1 = -1e9f;
    for (int i = 0; i < n; i++) { const float x = v[2 * i], y = v[2 * i + 1]; if (y < y0) y0 = y; if (y > y1) y1 = y; if (x < x0) x0 = x; if (x > x1) x1 = x; }
    int ya = (int)floorf(y0), yb = (int)ceilf(y1), xa = (int)floorf(x0), xb = (int)ceilf(x1);
    ya = ya < 0 ? 0 : ya; yb = yb > 192 ? 192 : yb; xa = xa < PX0 ? PX0 : xa; xb = xb > PX1 ? PX1 : xb;
    if (xa >= xb) return;
    for (int y = ya; y < yb; y++) {
        for (int x = xa; x < xb; x++) covRow[x - PX0] = 0;
        for (int s = 0; s < 4; s++) {
            const float sy = y + (s + 0.5f) * 0.25f; float xs[32]; int m = 0;
            for (int i = 0; i < n && m < 32; i++) {
                const float ax = v[2 * i], ay = v[2 * i + 1], bx = v[2 * ((i + 1) % n)], by = v[2 * ((i + 1) % n) + 1];
                if ((ay <= sy && sy < by) || (by <= sy && sy < ay)) xs[m++] = ax + (sy - ay) * (bx - ax) / (by - ay);
            }
            for (int i = 1; i < m; i++) for (int j = i; j > 0 && xs[j - 1] > xs[j]; j--) { const float t = xs[j]; xs[j] = xs[j - 1]; xs[j - 1] = t; }
            for (int i = 0; i + 1 < m; i += 2) {
                float a = xs[i], b = xs[i + 1]; if (a < xa) a = (float)xa; if (b > xb) b = (float)xb; if (b <= a) continue;
                for (int x = (int)floorf(a); x < (int)ceilf(b) && x < xb; x++) {
                    const float l = a > x ? a : (float)x, r = b < x + 1 ? b : (float)(x + 1);
                    if (r > l) covRow[x - PX0] += (r - l) * 0.25f;
                }
            }
        }
        for (int x = xa; x < xb; x++) { const float c = covRow[x - PX0]; if (c > 0.002f) blend(x, y, sh(x, y, u), clampf(c, 0, 1) * alpha); }
    }
}
typedef struct { RGB c; } Flat;
static RGB shFlat(int x, int y, const void *u) { (void)x; (void)y; return ((const Flat *)u)->c; }
static void polyC(const float *v, int n, RGB c, float a) { Flat f = { c }; polyFill(v, n, shFlat, &f, a); }
static void quadC(float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy, RGB c, float a) { const float v[8] = { ax, ay, bx, by, cx, cy, dx, dy }; polyC(v, 4, c, a); }
/* soft shadow: darkens what is there */
static void shadowEll(float cx, float cy, float rx, float ry, float a) {
    for (int y = (int)(cy - ry - 1); y <= (int)(cy + ry + 1); y++) for (int x = (int)(cx - rx - 1); x <= (int)(cx + rx + 1); x++) {
        if (x < PX0 || x >= PX1 || y < 0 || y >= 192) continue;
        const float dx = (x - cx) / rx, dy = (y - cy) / ry, r = dx * dx + dy * dy; if (r >= 1) continue;
        const RGB o = get(x, y); put(x, y, mixc(o, shade(o, 0.55f), a * (1 - r) * (1 - r)));
    }
}
static void lineAA(float ax, float ay, float bx, float by, float w, RGB c, float a) {
    const float dx = bx - ax, dy = by - ay, l = sqrtf(dx * dx + dy * dy); if (l < 0.01f) return;
    const float nx = -dy / l * w * 0.5f, ny = dx / l * w * 0.5f;
    quadC(ax + nx, ay + ny, bx + nx, by + ny, bx - nx, by - ny, ax - nx, ay - ny, c, a);
}

/* cumulus: puffs along a flat base, lit from above-left, grey-blue underside */
static void cloud(float cx, float base, float w, float h, const Tod *p, int tod, u32 seed) {
    if (tod == 3) return;
    const RGB hi = tod == 2 ? rgb(255, 214, 190) : tod == 0 ? rgb(255, 244, 232) : rgb(255, 255, 255);
    const RGB lo = tod == 2 ? rgb(170, 120, 150) : tod == 0 ? rgb(200, 196, 214) : rgb(186, 200, 222);
    const int np = 9; float px[9], py[9], pr[9];
    for (int i = 0; i < np; i++) { const float t = (i + 0.5f) / np, bulge = sinf(t * 3.14159f);
        pr[i] = h * (0.35f + 0.55f * bulge) * (0.8f + 0.4f * rnd2(i, 1, seed)); px[i] = cx - w * 0.5f + t * w + (rnd2(i, 2, seed) - 0.5f) * w * 0.08f; py[i] = base - pr[i] * 0.75f - bulge * h * 0.25f; }
    for (int y = (int)(base - h * 1.6f); y <= (int)base + 1; y++) for (int x = (int)(cx - w * 0.6f - h); x <= (int)(cx + w * 0.6f + h); x++) {
        if (x < PX0 || x >= PX1 || y < 0 || y >= 192) continue;
        float d = 0, ly = 0;
        for (int i = 0; i < np; i++) { const float dx = (x - px[i]) / pr[i], dy = (y - py[i]) / pr[i], r = dx * dx + dy * dy;
            const float k = clampf(1.0f - r, 0, 1); if (k > d) { d = k; ly = clampf(-dx * 0.45f - dy * 0.8f, -1, 1); } }
        const float edge = fbm(x * 0.12f, y * 0.12f, seed + 5, 3);
        float a = clampf((d - 0.08f + (edge - 0.5f) * 0.22f) * 6, 0, 1) * clampf((base + 1 - y) * 0.6f, 0, 1);
        if (a <= 0) continue;
        const float under = clampf((y - (base - h * 0.45f)) / (h * 0.45f), 0, 1);
        RGB c = mixc(hi, lo, clampf(0.55f - ly * 0.55f + under * 0.5f, 0, 1));
        c = mixc(c, p->bot, 0.12f);
        blend(x, y, c, a * 0.96f);
    }
}
/* one round tree crown: sphere light from the upper left, clumps of leaves, darker underside */
static void crown(float cx, float cy, float r, RGB leaf, const Tod *p, float hz, u32 seed) {
    for (int y = (int)(cy - r - 2); y <= (int)(cy + r + 2); y++) for (int x = (int)(cx - r - 2); x <= (int)(cx + r + 2); x++) {
        if (x < PX0 || x >= PX1 || y < 0 || y >= 192) continue;
        const float dx = (x - cx) / r, dy = (y - cy) / r, rr = dx * dx + dy * dy;
        const float n = fbm(x * 0.35f, y * 0.35f, seed, 2), edge = 1 - sqrtf(rr) + (n - 0.5f) * 0.35f;
        if (edge <= 0) continue;
        const float nz = sqrtf(clampf(1 - rr, 0, 1)), l = clampf(-dx * 0.5f - dy * 0.6f + nz * 0.6f, 0, 1.4f);
        const float clump = fbm(x * 0.55f + 9, y * 0.55f, seed + 3, 2);
        RGB c = shade(leaf, 0.55f + 0.55f * l + (clump - 0.5f) * 0.35f);
        if (clump > 0.68f && l > 0.6f) c = mixc(c, rgb(200, 230, 140), 0.25f);
        blend(x, y, lit(c, p, hz), clampf(edge * r * 0.9f, 0, 1));
    }
}
static void conifer(float cx, float base, float h, RGB leaf, const Tod *p, float hz, u32 seed) {
    const float w = h * 0.36f;
    for (int y = (int)(base - h); y < (int)base; y++) {
        const float t = (y - (base - h)) / h, tier = fmodf(t * 5.0f, 1.0f), half = w * (0.12f + 0.88f * t) * (0.7f + 0.3f * tier);
        for (int x = (int)(cx - half - 1); x <= (int)(cx + half + 1); x++) {
            if (x < PX0 || x >= PX1 || y < 0 || y >= 192) continue;
            const float e = half - fabsf(x - cx) + (rnd2(x, y, seed) - 0.5f) * 1.6f; if (e <= 0) continue;
            const float side = (x - cx) / (half + 0.01f);
            RGB c = shade(leaf, 0.95f - side * 0.3f - tier * 0.25f + rnd2(x, y, seed + 1) * 0.12f);
            blend(x, y, lit(c, p, hz), clampf(e, 0, 1));
        }
    }
    fillRect(cx - 1, base - 2, cx + 1, base + 2, lit(rgb(80, 56, 40), p, hz), 1);
}

typedef struct { RGB base; float x0, x1, y0, y1; u32 seed; int kind; const Tod *p; float hz; } Mat;
/* wood: vertical boards with grain, light from the left; kind 1 = plaster between dark timbers; kind 2 = stone blocks */
static RGB shMat(int x, int y, const void *u) {
    const Mat *m = (const Mat *)u; const float fx = (x - m->x0) / (m->x1 - m->x0 + 0.001f);
    RGB c = m->base;
    if (m->kind == 0) {
        const float board = fmodf((x - m->x0) / 3.0f, 1.0f), grain = fbm(x * 0.6f, y * 0.08f, m->seed, 2);
        c = shade(c, 0.88f + grain * 0.22f - (board < 0.2f ? 0.18f : 0));
    } else if (m->kind == 1) {
        c = shade(c, 0.95f + 0.06f * fbm(x * 0.3f, y * 0.3f, m->seed, 2));
    } else {
        const int row = (int)floorf((y - m->y0) / 3.0f), off = (row & 1) * 3;
        const float bx = fmodf((x - m->x0 + off) / 6.0f, 1.0f), by = fmodf((y - m->y0) / 3.0f, 1.0f);
        c = shade(c, 0.85f + 0.2f * rnd2((int)((x - m->x0 + off) / 6), row, m->seed) - ((bx < 0.15f || by < 0.3f) ? 0.2f : 0));
    }
    c = shade(c, 1.06f - fx * 0.22f);   /* light from the left */
    return lit(c, m->p, m->hz);
}
static void matRect(float x0, float y0, float x1, float y1, RGB c, int kind, const Tod *p, float hz, u32 seed) {
    Mat m = { c, x0, x1, y0, y1, seed, kind, p, hz }; const float v[8] = { x0, y0, x1, y0, x1, y1, x0, y1 }; polyFill(v, 4, shMat, &m, 1);
}
/* tile roof seen from the front: rows of round tiles running down to an eave that sweeps up at both ends */
typedef struct { RGB c; float cx, top, bot, half; const Tod *p; float hz; } Roof;
static RGB shRoof(int x, int y, const void *u) {
    const Roof *r = (const Roof *)u; const float fx = (x - r->cx) / r->half, t = clampf((y - r->top) / (r->bot - r->top + 0.01f), 0, 1);
    const float lane = fmodf((x - r->cx) / 2.6f + 100.0f, 1.0f);
    RGB c = shade(r->c, 0.85f + 0.3f * (1 - t) - (lane < 0.28f ? 0.2f : 0) + (lane > 0.5f && lane < 0.75f ? 0.08f : 0));
    c = shade(c, 1.08f - (fx + 1) * 0.14f);
    return lit(c, r->p, r->hz);
}
/* eave line y(x): flat in the middle, sweeping up at the tips */
static float eaveY(float x, float cx, float half, float y, float lift) { const float e = clampf(fabsf(x - cx) / half, 0, 1); return y - lift * powf(e, 3.2f); }
static void tileRoof(float cx, float ridge, float ridgeHalf, float eave, float half, float lift, RGB c, const Tod *p, float hz) {
    float v[2 * 44]; int n = 0;
    v[n++] = cx - ridgeHalf; v[n++] = ridge; v[n++] = cx + ridgeHalf; v[n++] = ridge;
    for (int i = 0; i <= 20; i++) { const float x = cx + half - i * (2 * half / 20); v[n++] = x; v[n++] = eaveY(x, cx, half, eave, lift); }
    Roof r = { c, cx, ridge, eave, half, p, hz }; polyFill(v, n / 2, shRoof, &r, 1);
    /* the eave's edge tiles and the dark gap under them */
    for (int i = 0; i < 40; i++) { const float x = cx - half + (i + 0.5f) * (2 * half / 40), ey = eaveY(x, cx, half, eave, lift);
        fillRect(x - 0.6f, ey - 1.2f, x + 0.6f, ey + 0.4f, lit(shade(c, 1.25f), p, hz), 0.8f); }
    for (int x = (int)(cx - half); x <= (int)(cx + half); x++) { const float ey = eaveY(x + 0.5f, cx, half, eave, lift);
        fillRect((float)x, ey, (float)x + 1, ey + 1.6f, lit(rgb(34, 28, 30), p, hz * 0.5f), 0.9f); }
    fillRect(cx - ridgeHalf - 1, ridge - 1.5f, cx + ridgeHalf + 1, ridge + 0.8f, lit(shade(c, 0.7f), p, hz), 1);   /* ridge cap */
}
/* stone lantern (toro): base, post, fire box (lit at night), cap */
static void toro(float cx, float base, float s, int night, const Tod *p, float hz) {
    const RGB st = rgb(170, 166, 156);
    matRect(cx - 3 * s, base - 2 * s, cx + 3 * s, base, st, 2, p, hz, 11);
    matRect(cx - 1.2f * s, base - 9 * s, cx + 1.2f * s, base - 2 * s, st, 1, p, hz, 12);
    matRect(cx - 3 * s, base - 10.5f * s, cx + 3 * s, base - 9 * s, st, 1, p, hz, 13);
    matRect(cx - 2.4f * s, base - 15 * s, cx + 2.4f * s, base - 10.5f * s, st, 1, p, hz, 14);
    fillRect(cx - 1.2f * s, base - 14 * s, cx + 1.2f * s, base - 11.5f * s, night ? rgb(255, 210, 120) : lit(rgb(50, 44, 40), p, hz), 1);
    quadC(cx - 5 * s, base - 15 * s, cx + 5 * s, base - 15 * s, cx + 2 * s, base - 18 * s, cx - 2 * s, base - 18 * s, lit(shade(st, 0.85f), p, hz), 1);
    blob(cx, base - 18.8f * s, 1.2f * s, 1.2f * s, lit(st, p, hz), 1, 0.4f);
    if (night) blob(cx, base - 12.7f * s, 9 * s, 7 * s, rgb(255, 196, 110), 0.18f, 0);
}

/* Violet City: Sprout Tower over its pond in the middle, old tile-roofed houses either side, woods all round, violets in the grass */
static void paintVioletHi(int kind, int tod, u32 seed) {
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3;
    const int wet = kind == K_WATER || kind == K_LAKE || kind == K_SAND;
    const float H = 100;   /* ground line behind the pond */
    paintSky(p, tod, H, (int)H + 2);
    for (int y = 0; y < (int)H + 2; y++) for (int x = PX0; x < PX1; x++) { RGB c = get(x, y);   /* clear the old noise clouds a little */
        c = mixc(c, mixc(p->top, p->bot, powf(clampf(y / H, 0, 1), 1.4f)), 0.5f); put(x, y, c); }
    cloud(28, 30, 120, 22, p, tod, seed + 1); cloud(226, 22, 96, 16, p, tod, seed + 2); cloud(150, 54, 60, 9, p, tod, seed + 3);

    /* far blue hills, then the woods around the town in three rows */
    for (int x = PX0; x < PX1; x++) yr[x - PX0] = 70 - 16 * fbm(x * 0.012f, 1, seed + 7, 3) - 6 * sinf(x * 0.02f + 1);
    ridge(yr, H, rgb(120, 146, 186), 0.1f, p, 0.55f);
    for (int x = PX0; x < PX1; x++) yr[x - PX0] = 80 - 9 * fbm(x * 0.02f, 2, seed + 8, 3);
    ridge(yr, H, rgb(96, 136, 128), 0.15f, p, 0.4f);
    for (int i = 0; i < 46; i++) { const float x = PX0 + i * 7.2f + rnd2(i, 1, seed) * 5; crown(x, 82 + rnd2(i, 2, seed) * 4, 7 + rnd2(i, 3, seed) * 4, rgb(88, 136, 104), p, 0.35f, seed + i); }
    for (int i = 0; i < 9; i++) { const float x = PX0 + 12 + i * 37 + rnd2(i, 4, seed) * 10; conifer(x, 96, 26 + rnd2(i, 5, seed) * 12, rgb(52, 98, 74), p, 0.25f, seed + 40 + i); }
    for (int i = 0; i < 34; i++) { const float x = PX0 + i * 9.6f + rnd2(i, 6, seed) * 6; crown(x, 92 + rnd2(i, 7, seed) * 4, 8 + rnd2(i, 8, seed) * 5, rgb(76, 140, 76), p, 0.18f, seed + 90 + i); }

    /* ---- Sprout Tower: stone base, three wooden storeys, curved tile roofs, the swaying pillar's spire on top */
    const float tx = 128; const RGB wood = rgb(120, 78, 50), post = rgb(70, 44, 30), roof = rgb(70, 76, 96);
    matRect(tx - 36, H - 6, tx + 36, H + 1, rgb(176, 170, 158), 2, p, 0.08f, 21);
    const float tierY[4] = { H - 6, H - 28, H - 46, H - 60 }, tierW[3] = { 30, 23, 17 }, roofH[3] = { 44, 35, 27 };
    for (int i = 0; i < 3; i++) {
        const float yb = tierY[i], yt = tierY[i + 1] + 4, w = tierW[i];
        matRect(tx - w, yt, tx + w, yb, wood, 0, p, 0.08f, 30 + i);
        for (int k = 0; k <= 4; k++) { const float x = tx - w + k * (2 * w / 4); fillRect(x - 1.2f, yt, x + 1.2f, yb, lit(shade(post, k > 2 ? 0.8f : 1), p, 0.08f), 1); }
        fillRect(tx - w, yt + 2, tx + w, yt + 3.5f, lit(post, p, 0.08f), 1);   /* rail */
        for (int k = 0; k < 4; k++) {   /* lattice windows in each bay */
            const float bx0 = tx - w + k * (2 * w / 4) + 3, bx1 = bx0 + 2 * w / 4 - 6, by0 = yt + 6, by1 = yb - 4;
            if (bx1 - bx0 < 3 || by1 - by0 < 3) continue;
            fillRect(bx0, by0, bx1, by1, night && ((k + i) & 1) ? rgb(255, 200, 110) : lit(rgb(40, 26, 20), p, 0.08f), 1);
            for (float lx = bx0 + 1.5f; lx < bx1; lx += 2.5f) fillRect(lx, by0, lx + 0.7f, by1, lit(rgb(150, 110, 70), p, 0.08f), 0.9f);
            for (float ly = by0 + 1.5f; ly < by1; ly += 2.5f) fillRect(bx0, ly, bx1, ly + 0.7f, lit(rgb(150, 110, 70), p, 0.08f), 0.9f);
        }
        for (int x = (int)(tx - w); x < (int)(tx + w); x++) for (int y = (int)yt; y < (int)yt + 5; y++) { const RGB o = get(x, y); put(x, y, shade(o, 0.6f + (y - yt) * 0.08f)); }   /* eave shadow */
        const float ridge = tierY[i + 1] - (i == 2 ? 10 : 6), eave = tierY[i + 1] + 4;
        tileRoof(tx, ridge, w * 0.55f, eave, roofH[i], 7 - i, roof, p, 0.08f);
        for (int k = 0; k < 2; k++) { const float sx = k ? tx + roofH[i] : tx - roofH[i];   /* bells at the roof tips */
            const float ey = eaveY(sx, tx, roofH[i], eave, 7 - i);
            lineAA(sx, ey, sx, ey + 3, 0.6f, lit(rgb(60, 50, 40), p, 0.08f), 1); blob(sx, ey + 4, 1.2f, 1.5f, lit(rgb(196, 160, 70), p, 0.05f), 1, 0.5f); }
    }
    {   /* spire: the swaying pillar's top, nine rings, a gold jewel */
        const float sb = tierY[3] - 10, st = sb - 24;
        fillRect(tx - 1.0f, st, tx + 1.0f, sb, lit(rgb(70, 60, 50), p, 0.06f), 1);
        for (int k = 0; k < 9; k++) { const float y = sb - 5 - k * 2.2f, hw = 3.0f - k * 0.14f;
            fillRect(tx - hw, y, tx + hw, y + 1.0f, lit(rgb(186, 150, 70), p, 0.05f), 1); fillRect(tx - hw, y, tx - hw + 1, y + 1.0f, lit(rgb(240, 210, 130), p, 0.05f), 1); }
        blob(tx, st - 2, 2.4f, 3, lit(rgb(230, 196, 90), p, 0.04f), 1, 0.7f);
        quadC(tx - 6, sb, tx + 6, sb, tx + 3, sb - 4, tx - 3, sb - 4, lit(shade(roof, 0.9f), p, 0.08f), 1);
    }

    /* ---- left: an old town house (white plaster, dark timbers, violet-grey tiles), a pine beside it */
    conifer(-14, H + 2, 52, rgb(46, 92, 66), p, 0.1f, seed + 300);
    {   const float x0 = -6, x1 = 66, yb = H + 2, yt = H - 20;
        matRect(x0, yt, x1, yb, rgb(236, 230, 214), 1, p, 0.06f, 41);
        for (int k = 0; k <= 5; k++) { const float x = x0 + k * (x1 - x0) / 5; fillRect(x - 1.2f, yt, x + 1.2f, yb, lit(rgb(70, 50, 40), p, 0.06f), 1); }
        fillRect(x0, yt + 8, x1, yt + 9.5f, lit(rgb(70, 50, 40), p, 0.06f), 1);
        fillRect(x0, yb - 6, x1, yb, lit(rgb(110, 76, 54), p, 0.06f), 1);   /* wooden skirting */
        for (int k = 0; k < 5; k++) { const float wx = x0 + 4 + k * (x1 - x0) / 5, wy = yt + 11;
            fillRect(wx, wy, wx + 7, wy + 5, night ? rgb(255, 208, 120) : lit(rgb(60, 50, 46), p, 0.06f), 1);
            for (float lx = wx + 1.5f; lx < wx + 7; lx += 2) fillRect(lx, wy, lx + 0.6f, wy + 5, lit(rgb(200, 180, 150), p, 0.06f), 0.8f); }
        for (int x = (int)x0; x < (int)x1; x++) for (int y = (int)yt; y < (int)yt + 4; y++) { const RGB o = get(x, y); put(x, y, shade(o, 0.6f + (y - yt) * 0.1f)); }
        tileRoof((x0 + x1) * 0.5f, yt - 16, 18, yt + 2, 44, 5, rgb(92, 82, 110), p, 0.06f);
        shadowEll(x1 + 10, yb + 2, 18, 3, 0.6f);
    }
    /* ---- right: the gym's long hall behind a hedge, a tall pine, a smaller house */
    {   const float x0 = 194, x1 = 296, yb = H + 2, yt = H - 16;
        matRect(x0, yt, x1, yb, rgb(130, 90, 62), 0, p, 0.08f, 51);
        for (int k = 0; k <= 8; k++) { const float x = x0 + k * (x1 - x0) / 8; fillRect(x - 1, yt, x + 1, yb, lit(rgb(66, 42, 30), p, 0.08f), 1); }
        for (int k = 0; k < 8; k++) { const float wx = x0 + 3 + k * (x1 - x0) / 8, wy = yt + 6;
            fillRect(wx, wy, wx + 7, wy + 6, night ? rgb(255, 206, 120) : lit(rgb(236, 226, 200), p, 0.08f), 1);
            for (float lx = wx + 1.6f; lx < wx + 7; lx += 2.2f) fillRect(lx, wy, lx + 0.6f, wy + 6, lit(rgb(90, 64, 44), p, 0.08f), 0.9f);
            fillRect(wx, wy + 2.8f, wx + 7, wy + 3.4f, lit(rgb(90, 64, 44), p, 0.08f), 0.9f); }
        for (int x = (int)x0; x < (int)x1; x++) for (int y = (int)yt; y < (int)yt + 4; y++) { const RGB o = get(x, y); put(x, y, shade(o, 0.6f + (y - yt) * 0.1f)); }
        tileRoof((x0 + x1) * 0.5f, yt - 14, 36, yt + 2, 58, 6, rgb(96, 70, 118), p, 0.08f);
    }
    conifer(176, H + 4, 58, rgb(44, 90, 64), p, 0.08f, seed + 301);
    for (int i = 0; i < 12; i++) { crown(70 + i * 1.6f + (i & 1) * 3, H - 6 - (i % 3) * 3, 7 + (i % 3), rgb(70, 128, 74), p, 0.1f, seed + 400 + i); }   /* trees between the house and the tower */
    for (int i = 0; i < 4; i++) crown(66 + i * 7, H - 2, 6, rgb(80, 140, 76), p, 0.06f, seed + 420 + i);
    for (int x = PX0; x < 74; x += 4) crown((float)x + 2, H + 1, 4.2f, rgb(64, 124, 66), p, 0.05f, seed + 440 + x);   /* clipped hedges */
    for (int x = 190; x < PX1; x += 4) crown((float)x + 2, H + 1, 4.2f, rgb(64, 124, 66), p, 0.05f, seed + 460 + x);

    /* ---- ground: the town's grass, a stone path to the pond, violets */
    for (int y = (int)H; y < 192; y++) {
        const float d = (y - H + 1) / (192 - H), z = 1.0f / (d + 0.06f);
        for (int x = PX0; x < PX1; x++) {
            const float wx = (x - 128) * z * 0.02f, wz = z * 1.3f;
            const float n = fbm(wx * 1.4f, wz * 1.4f, seed + 60, 3), fine = rnd2(x, y, seed + 61);
            RGB c = mixc(rgb(112, 168, 88), rgb(92, 160, 76), d);
            c = shade(c, 0.84f + 0.3f * n + (fine - 0.5f) * 0.08f * d);
            const float mow = sinf(wx * 1.3f + sinf(wz * 0.3f)) ; c = shade(c, 1 + 0.04f * mow * d);
            c = mixc(c, p->haze, (1 - d) * 0.3f);
            put(x, y, mulc(c, p->tint));
        }
    }
    /* the pond in front of the tower: sky and tower reflected, ripples, a stone rim */
    if (!wet) {
        const float py0 = H + 2, py1 = H + 16, pcx = 128, prx = 92;
        for (int y = (int)py0; y < (int)py1; y++) {
            const float t = (y - py0) / (py1 - py0), half = prx * sqrtf(clampf(1 - powf(t * 2 - 1, 2) * 0.55f - t * 0.2f, 0, 1));
            for (int x = (int)(pcx - half - 1); x <= (int)(pcx + half + 1); x++) {
                if (x < PX0 || x >= PX1) continue;
                const float e = half - fabsf(x - pcx); if (e <= 0) continue;
                const float rip = sinf(x * 0.25f + y * 2.1f) * 0.7f + (fbm(x * 0.2f, y * 0.8f, seed + 70, 2) - 0.5f) * 2;
                const int sy = (int)(2 * py0 - y - 2 + rip * 0.3f), sx = x + (int)(rip * 0.8f);
                RGB refl = get(sx, sy < 0 ? 0 : sy);
                RGB c = mixc(shade(refl, 0.78f), mulc(rgb(60, 110, 150), p->tint), 0.32f + t * 0.2f);
                if (((int)(x * 0.7f + y * 3) % 23) == 0 && rip > 0.6f) c = mixc(c, mulc(rgb(250, 250, 255), p->tint), 0.5f);
                blend(x, y, c, clampf(e, 0, 1));
            }
            for (int k = 0; k < 2; k++) { const float rx = k ? pcx + half : pcx - half;   /* rim stones */
                blob(rx, (float)y, 2.2f, 1.6f, lit(shade(rgb(160, 154, 144), 0.8f + rnd2(y, k, seed) * 0.3f), p, 0.05f), 1, 0.6f); }
        }
        for (int x = (int)(pcx - prx * 0.74f); x <= (int)(pcx + prx * 0.74f); x += 3)
            blob((float)x, py1 - 0.6f, 2.0f, 1.4f, lit(shade(rgb(170, 164, 152), 0.8f + rnd2(x, 9, seed) * 0.35f), p, 0.05f), 1, 0.6f);
        for (int i = 0; i < 6; i++) { const float lx = pcx - 70 + rnd2(i, 1, seed + 71) * 140, ly = py0 + 4 + rnd2(i, 2, seed + 71) * 8;   /* lily pads */
            blob(lx, ly, 3, 1.1f, lit(rgb(70, 140, 70), p, 0.05f), 0.95f, 0.5f); if (i & 1) blob(lx + 1, ly - 0.6f, 0.9f, 0.7f, lit(rgb(250, 200, 220), p, 0.05f), 1, 0.3f); }
    } else if (kind != K_SAND) paintWater(H + 2, p, seed + 3);
    if (!wet || kind == K_SAND) {
        /* stepping stones from the bottom up to the pond, a lantern either side */
        for (int i = 0; i < 9; i++) { const float t = i / 8.0f, y = H + 22 + t * t * 66, s = 0.35f + t * 1.1f, x = 128 + sinf(i * 1.3f) * 6 * s;
            shadowEll(x + 2 * s, y + 1.5f * s, 9 * s, 2.6f * s, 0.5f);
            blob(x, y, 8 * s, 2.4f * s, lit(rgb(178, 172, 160), p, 0.04f), 1, 0.8f); }
        toro(84, H + 24, 1.0f, night, p, 0.05f); toro(172, H + 24, 1.0f, night, p, 0.05f);
        shadowEll(90, H + 25, 7, 1.6f, 0.6f); shadowEll(178, H + 25, 7, 1.6f, 0.6f);
        /* violets: clumps of small purple flowers with dark leaves, bigger nearer */
        for (int i = 0; i < 1600; i++) {
            const float d = powf(rnd2(i, 1, seed + 80), 0.7f), y = H + 18 + d * (192 - H - 18), s = 0.6f + d * 1.8f;
            const float cx = PX0 + rnd2(i, 2, seed + 80) * PW; if (fabsf(cx - 128) < 14 + d * 30) continue;
            const float cl = fbm(cx * 0.03f, y * 0.06f, seed + 81, 2); if (cl < 0.47f) continue;
            blob(cx, y + s, 1.6f * s, 0.9f * s, lit(rgb(56, 110, 56), p, 0.05f), 0.9f, 0.4f);
            const RGB pet = (i % 5) == 0 ? rgb(246, 240, 250) : (i % 3) == 0 ? rgb(170, 120, 220) : rgb(128, 84, 196);
            blob(cx, y, 1.0f * s, 0.8f * s, lit(pet, p, 0.03f), 1, 0.6f);
            if (s > 1) blend((int)cx, (int)(y - 0.3f * s), lit(rgb(250, 230, 120), p, 0), 0.8f);
        }
        /* grass blades near the bottom */
        for (int i = 0; i < 260; i++) {
            const float d = 0.35f + 0.65f * rnd2(i, 1, seed + 90), y = H + d * (192 - H), x = PX0 + rnd2(i, 2, seed + 90) * PW, l = 3 + d * 7;
            const float lean = (rnd2(i, 3, seed + 90) - 0.5f) * 3;
            lineAA(x, y, x + lean, y - l, 0.5f + d * 0.6f, lit(shade(rgb(96, 168, 74), 0.8f + rnd2(i, 4, seed + 90) * 0.4f), p, 0), 0.9f);
        }
    }
    /* bushes framing both lower corners */
    for (int i = 0; i < 7; i++) { crown(PX0 + 6 + i * 9, 186 - (i % 3) * 5, 12 + (i % 2) * 4, rgb(70, 132, 70), p, 0, seed + 200 + i); crown(PX1 - 6 - i * 9, 188 - (i % 3) * 5, 12 + (i & 1) * 4, rgb(66, 128, 72), p, 0, seed + 220 + i); }
    if (night) for (int y = 0; y < 192; y++) for (int x = PX0; x < PX1; x++) { const RGB o = get(x, y); put(x, y, mixc(o, mulc(o, rgb(150, 160, 220)), 0.15f)); }
}

/* ---- kit for the detailed places (same hand as Violet City) */
static void hiSky(const Tod *p, int tod, float H, u32 seed, int clouds) {
    paintSky(p, tod, H, (int)H + 2);
    for (int y = 0; y < (int)H + 2; y++) for (int x = PX0; x < PX1; x++) { RGB c = get(x, y);
        c = mixc(c, mixc(p->top, p->bot, powf(clampf(y / H, 0, 1), 1.4f)), 0.5f); put(x, y, c); }
    if (clouds == 1) { cloud(28, 30, 120, 22, p, tod, seed + 1); cloud(226, 22, 96, 16, p, tod, seed + 2); cloud(150, 54, 60, 9, p, tod, seed + 3); }
    if (clouds == 2) { cloud(-4, 20, 90, 16, p, tod, seed + 4); cloud(250, 36, 110, 20, p, tod, seed + 5); }
    if (clouds == 3) { cloud(60, 46, 70, 10, p, tod, seed + 6); cloud(200, 40, 60, 8, p, tod, seed + 7); }
}
/* a ridge of hills or mountains: y = base line, amp = height of the bumps */
static void hiRidge(float H, float y, float amp, float freq, RGB col, float dk, float hz, const Tod *p, u32 seed) {
    for (int x = PX0; x < PX1; x++) yr[x - PX0] = y - amp * fbm(x * freq, 1.5f, seed, 4);
    ridge(yr, H + 2, col, dk, p, hz);
}
static void hiCrowns(float x0, float x1, float y, float jitY, float r0, float r1, float step, RGB leaf, float hz, const Tod *p, u32 seed) {
    int i = 0; for (float x = x0; x < x1; x += step, i++) crown(x + rnd2(i, 1, seed) * step * 0.6f, y + rnd2(i, 2, seed) * jitY, r0 + rnd2(i, 3, seed) * (r1 - r0), leaf, p, hz, seed + (u32)i * 7u);
}
static void hiPines(float x0, float x1, float base, float h0, float h1, float step, RGB leaf, float hz, const Tod *p, u32 seed) {
    int i = 0; for (float x = x0; x < x1; x += step, i++) conifer(x + rnd2(i, 4, seed) * step * 0.5f, base + rnd2(i, 6, seed) * 3, h0 + rnd2(i, 5, seed) * (h1 - h0), leaf, p, hz, seed + (u32)i * 13u);
}
/* ground: 0 meadow, 1 flagstones, 2 dirt and stones, 3 snow, 4 sand, 5 autumn grass */
static void hiGround(float H, int kind, const Tod *p, u32 seed) {
    for (int y = (int)H; y < 192; y++) {
        const float d = (y - H + 1) / (192 - H), z = 1.0f / (d + 0.06f);
        for (int x = PX0; x < PX1; x++) {
            const float wx = (x - 128) * z * 0.02f, wz = z * 1.3f;
            const float n = fbm(wx * 1.4f, wz * 1.4f, seed + 60, 3), fine = rnd2(x, y, seed + 61);
            RGB c;
            if (kind == 1) {
                const float gx = fmodf(wx * 2.2f + 50.0f + ((int)floorf(wz * 1.6f) & 1) * 0.5f, 1.0f), gz = fmodf(wz * 1.6f, 1.0f);
                c = shade(rgb(196, 190, 178), 0.9f + 0.16f * rnd2((int)floorf(wx * 2.2f + 50.0f + ((int)floorf(wz * 1.6f) & 1) * 0.5f), (int)floorf(wz * 1.6f), seed));
                if ((gx < 0.05f || gz < 0.08f) && d > 0.08f) c = shade(c, 0.78f);
                c = shade(c, 0.94f + 0.1f * n);
            } else if (kind == 2) { c = shade(mixc(rgb(170, 146, 112), rgb(150, 128, 98), d), 0.82f + 0.32f * n + (fine - 0.5f) * 0.1f * d); }
            else if (kind == 3) { c = shade(mixc(rgb(226, 232, 246), rgb(244, 248, 255), d), 0.9f + 0.12f * n); if (fine > 0.995f) c = rgb(255, 255, 255); }
            else if (kind == 4) { c = shade(mixc(rgb(222, 204, 160), rgb(236, 216, 168), d), 0.9f + 0.14f * n + 0.03f * sinf(wz * 5 + wx));
                if (fine > 0.992f) c = shade(c, 0.8f); }
            else { RGB g0 = kind == 5 ? rgb(150, 156, 86) : rgb(112, 168, 88), g1 = kind == 5 ? rgb(140, 150, 76) : rgb(92, 160, 76);
                c = shade(mixc(g0, g1, d), 0.84f + 0.3f * n + (fine - 0.5f) * 0.08f * d);
                c = shade(c, 1 + 0.04f * sinf(wx * 1.3f + sinf(wz * 0.3f)) * d); }
            c = mixc(c, p->haze, (1 - d) * 0.3f);
            put(x, y, mulc(c, p->tint));
        }
    }
}
/* a worn path from the horizon to the bottom: cx at the far end, bend, widths */
static void hiPath(float H, float cx, float bend, float w0, float w1, RGB c, const Tod *p, u32 seed) {
    for (int y = (int)H; y < 192; y++) {
        const float t = (y - H) / (192 - H), mid = cx + bend * t * t, half = w0 + (w1 - w0) * t;
        for (int x = (int)(mid - half - 3); x <= (int)(mid + half + 3); x++) {
            if (x < PX0 || x >= PX1) continue;
            const float e = half - fabsf(x - mid) + (fbm(x * 0.2f, y * 0.4f, seed, 2) - 0.5f) * (2 + 4 * t); if (e <= 0) continue;
            const float n = fbm(x * 0.15f / (0.3f + t), y * 0.3f, seed + 1, 2);
            RGB k = shade(c, 0.86f + 0.24f * n); if (rnd2(x, y, seed + 2) > 0.985f) k = shade(k, 0.75f);
            blend(x, y, mulc(mixc(k, p->haze, (1 - t) * 0.3f), p->tint), clampf(e * 0.5f, 0, 1));
        }
    }
}
/* the sea from y0 to y1: sky colour far, deeper blue near, wave lines and glints */
static void hiSea(float y0, float y1, const Tod *p, int tod, u32 seed) {
    for (int y = (int)y0; y < (int)y1; y++) {
        const float t = (y - y0) / (y1 - y0 + 0.01f), z = 1 / (t + 0.08f);
        for (int x = PX0; x < PX1; x++) {
            const float wx = (x - 128) * z * 0.02f;
            const float w = sinf(z * 4.0f + wx * 0.6f + 2 * fbm(wx * 0.4f, z * 0.6f, seed, 2)) * 0.5f + 0.5f;
            RGB c = mixc(mixc(p->bot, rgb(60, 130, 196), 0.45f), rgb(30, 96, 160), t);
            c = shade(c, 0.9f + 0.18f * w);
            if (w > 0.9f && rnd2(x, y, seed + 1) > 0.6f) c = mixc(c, rgb(240, 248, 255), 0.45f * (1 - t * 0.5f));
            if (tod != 3) { const float gd = fabsf((float)(x - (tod == 2 ? 230 : tod == 0 ? 40 : 150))) / (30 * (1 - t) + 8);   /* sun glitter, soft at its edges */
                if (gd < 1 && w > 0.7f && rnd2(x, y, seed + 2) > 0.35f + gd * 0.5f) c = mixc(c, tod == 2 ? rgb(255, 200, 140) : rgb(255, 250, 230), 0.45f * (1 - gd)); }
            put(x, y, mulc(c, p->tint));
        }
    }
    for (int x = PX0; x < PX1; x++) blend(x, (int)y0, mulc(mixc(p->bot, rgb(255, 255, 255), 0.3f), p->tint), 0.6f);
}
/* mirror what is above y0 into the band y0..y1 between x0 and x1 (lake, pond), tinted by water */
static void hiMirror(float y0, float y1, float x0, float x1, RGB water, float amt, const Tod *p, u32 seed) {
    for (int y = (int)y0; y < (int)y1; y++) {
        const float t = (y - y0) / (y1 - y0 + 0.01f);
        for (int x = (int)x0; x < (int)x1; x++) {
            if (x < PX0 || x >= PX1) continue;
            const float rip = sinf(x * 0.21f + y * 1.9f) * 0.6f + (fbm(x * 0.2f, y * 0.7f, seed, 2) - 0.5f) * 2;
            const int sy = (int)(2 * y0 - y - 1 + rip * 0.4f), sx = x + (int)(rip * (0.6f + t));
            RGB c = mixc(shade(sy < 2 ? mulc(p->top, p->tint) : get(sx, sy), 0.8f), mulc(water, p->tint), amt + t * 0.25f);
            if (rip > 1.0f && rnd2(x, y, seed + 3) > 0.7f) c = mixc(c, mulc(rgb(250, 252, 255), p->tint), 0.35f);
            put(x, y, c);
        }
    }
}
static void hiBlades(float H, int n, RGB col, const Tod *p, u32 seed) {
    for (int i = 0; i < n; i++) {
        const float d = 0.35f + 0.65f * rnd2(i, 1, seed), y = H + d * (192 - H), x = PX0 + rnd2(i, 2, seed) * PW, l = 3 + d * 7;
        const float lean = (rnd2(i, 3, seed) - 0.5f) * 3;
        lineAA(x, y, x + lean, y - l, 0.5f + d * 0.6f, lit(shade(col, 0.8f + rnd2(i, 4, seed) * 0.4f), p, 0), 0.9f);
    }
}
/* clumps of flowers: cols picked at random, gap = empty width round the middle (the platforms) */
static void hiFlowers(float H, int n, const RGB *cols, int nc, float gap, float thr, const Tod *p, u32 seed) {
    for (int i = 0; i < n; i++) {
        const float d = powf(rnd2(i, 1, seed), 0.7f), y = H + 14 + d * (192 - H - 14), s = 0.6f + d * 1.8f;
        const float cx = PX0 + rnd2(i, 2, seed) * PW; if (fabsf(cx - 128) < gap * (0.4f + d)) continue;
        if (fbm(cx * 0.03f, y * 0.06f, seed + 1, 2) < thr) continue;
        blob(cx, y + s, 1.6f * s, 0.9f * s, lit(rgb(56, 110, 56), p, 0.05f), 0.9f, 0.4f);
        blob(cx, y, 1.0f * s, 0.8f * s, lit(cols[i % nc], p, 0.03f), 1, 0.6f);
        if (s > 1) blend((int)cx, (int)(y - 0.3f * s), lit(rgb(250, 230, 120), p, 0), 0.8f);
    }
}
static void hiBushes(RGB col, const Tod *p, u32 seed) {
    for (int i = 0; i < 7; i++) { crown(PX0 + 6 + i * 9, 186 - (i % 3) * 5, 12 + (i % 2) * 4, col, p, 0, seed + 200 + i); crown(PX1 - 6 - i * 9, 188 - (i % 3) * 5, 12 + (i & 1) * 4, shade(col, 0.95f), p, 0, seed + 220 + i); }
}
static void hiNight(int night) { if (night) for (int y = 0; y < 192; y++) for (int x = PX0; x < PX1; x++) { const RGB o = get(x, y); put(x, y, mixc(o, mulc(o, rgb(150, 160, 220)), 0.15f)); } }
static void eaveShade(float x0, float x1, float yt, float depth) {
    for (int x = (int)x0; x < (int)x1; x++) for (int y = (int)yt; y < (int)(yt + depth); y++) { if (x < PX0 || x >= PX1 || y < 0 || y >= 192) continue; const RGB o = get(x, y); put(x, y, shade(o, 0.6f + (y - yt) / depth * 0.4f)); }
}
static RGB winC(int night, u32 h, const Tod *p, float hz, RGB day) { return night && (h & 3) ? rgb(255, 208, 120) : lit(night ? rgb(36, 40, 60) : day, p, hz); }
/* framed window: frame colour, glass with a sky glint, a cross bar */
static void hiWindow(float x, float y, float w, float h, RGB frame, int night, const Tod *p, float hz, u32 sd) {
    fillRect(x - 1, y - 1, x + w + 1, y + h + 1, lit(frame, p, hz), 1);
    const RGB g = winC(night, hash2((int)x, (int)y, sd), p, hz, rgb(120, 160, 196));
    for (int yy = (int)y; yy < (int)(y + h); yy++) for (int xx = (int)x; xx < (int)(x + w); xx++) {
        const float t = (yy - y) / h + (xx - x) / w * 0.3f; blend(xx, yy, night ? g : mixc(g, lit(rgb(220, 236, 250), p, hz), t < 0.35f ? 0.5f - t : 0), 1); }
    fillRect(x + w * 0.5f - 0.4f, y, x + w * 0.5f + 0.4f, y + h, lit(frame, p, hz), 0.9f);
    fillRect(x, y + h * 0.5f - 0.4f, x + w, y + h * 0.5f + 0.4f, lit(frame, p, hz), 0.9f);
    fillRect(x - 1.5f, y + h + 0.6f, x + w + 1.5f, y + h + 1.8f, lit(shade(frame, 1.15f), p, hz), 1);   /* sill */
}
/* western roof: shingle rows */
typedef struct { RGB c; float cx, top, bot, half; const Tod *p; float hz; } Shg;
static RGB shShingle(int x, int y, const void *u) {
    const Shg *r = (const Shg *)u; const float t = clampf((y - r->top) / (r->bot - r->top + 0.01f), 0, 1);
    const int row = (int)floorf((y - r->top) / 2.2f); const float bx = fmodf((x - r->cx + (row & 1) * 2.0f + 200.0f) / 4.0f, 1.0f);
    const float ry = fmodf((y - r->top) / 2.2f, 1.0f);
    RGB c = shade(r->c, 0.88f + 0.22f * (1 - t) + (rnd2((int)((x - r->cx + (row & 1) * 2.0f + 200.0f) / 4.0f), row, 7) - 0.5f) * 0.12f);
    if (ry > 0.72f) c = shade(c, 0.72f);
    if (bx < 0.12f) c = shade(c, 0.85f);
    c = shade(c, 1.06f - (x - (r->cx - r->half)) / (2 * r->half) * 0.2f);
    return lit(c, r->p, r->hz);
}
static void hiShingleRoof(float cx, float ridge, float ridgeHalf, float eave, float half, RGB c, const Tod *p, float hz) {
    const float v[8] = { cx - ridgeHalf, ridge, cx + ridgeHalf, ridge, cx + half, eave, cx - half, eave };
    Shg r = { c, cx, ridge, eave, half, p, hz }; polyFill(v, 4, shShingle, &r, 1);
    fillRect(cx - half, eave - 0.6f, cx + half, eave + 1.2f, lit(shade(c, 0.6f), p, hz), 1);
    fillRect(cx - ridgeHalf - 0.5f, ridge - 1.2f, cx + ridgeHalf + 0.5f, ridge + 0.6f, lit(shade(c, 0.75f), p, hz), 1);
}
/* a western house: plank or plaster wall, shingle roof, chimney, framed windows, door with a step */
static void hiHouse(float x0, float x1, float yb, float h, RGB wall, RGB roof, int night, const Tod *p, float hz, u32 sd) {
    const float w = x1 - x0, yt = yb - h, cx = (x0 + x1) * 0.5f;
    shadowEll(x1 + 6, yb + 1.5f, w * 0.35f, 3, 0.55f);
    matRect(x1 - w * 0.18f, yt - h * 0.75f, x1 - w * 0.08f, yt, rgb(170, 110, 90), 2, p, hz, sd + 1);   /* chimney */
    matRect(x0, yt, x1, yb, wall, 1, p, hz, sd);
    for (float y = yt + 2; y < yb; y += 2.6f) fillRect(x0, y, x1, y + 0.5f, lit(shade(wall, 0.9f), p, hz), 0.6f);   /* siding */
    fillRect(x0, yb - 2.5f, x1, yb, lit(rgb(150, 140, 128), p, hz), 1);   /* footing */
    const float dw = w * 0.14f, dh = h * 0.55f;
    fillRect(cx - dw * 0.5f - 1, yb - dh - 1, cx + dw * 0.5f + 1, yb, lit(rgb(250, 246, 236), p, hz), 1);
    matRect(cx - dw * 0.5f, yb - dh, cx + dw * 0.5f, yb, rgb(130, 84, 56), 0, p, hz, sd + 2);
    blend((int)(cx + dw * 0.3f), (int)(yb - dh * 0.45f), lit(rgb(240, 210, 120), p, 0), 1);
    fillRect(cx - dw * 0.8f, yb, cx + dw * 0.8f, yb + 1.5f, lit(rgb(190, 184, 172), p, hz), 1);
    const float ww = w * 0.13f, wh = h * 0.34f;
    hiWindow(x0 + w * 0.12f, yt + h * 0.28f, ww, wh, rgb(246, 244, 236), night, p, hz, sd + 3);
    hiWindow(x1 - w * 0.12f - ww, yt + h * 0.28f, ww, wh, rgb(246, 244, 236), night, p, hz, sd + 4);
    eaveShade(x0, x1, yt, 3);
    hiShingleRoof(cx, yt - h * 0.62f, w * 0.34f, yt + 1.5f, w * 0.5f + 4, roof, p, hz);
}
/* a Japanese town house: white plaster, dark timbers, latticed windows, tile roof */
static void hiTownHouse(float x0, float x1, float yb, float h, RGB roof, int night, const Tod *p, float hz, u32 sd) {
    const float yt = yb - h, w = x1 - x0;
    shadowEll(x1 + 8, yb + 1.5f, w * 0.3f, 3, 0.55f);
    matRect(x0, yt, x1, yb, rgb(236, 230, 214), 1, p, hz, sd);
    const int bays = (int)(w / 14) < 2 ? 2 : (int)(w / 14);
    for (int k = 0; k <= bays; k++) { const float x = x0 + k * w / bays; fillRect(x - 1.1f, yt, x + 1.1f, yb, lit(rgb(70, 50, 40), p, hz), 1); }
    fillRect(x0, yt + h * 0.38f, x1, yt + h * 0.38f + 1.4f, lit(rgb(70, 50, 40), p, hz), 1);
    fillRect(x0, yb - h * 0.28f, x1, yb, lit(rgb(110, 76, 54), p, hz), 1);
    for (int k = 0; k < bays; k++) { const float wx = x0 + k * w / bays + 3, wy = yt + h * 0.46f, ww = w / bays - 6, wh = h * 0.22f;
        fillRect(wx, wy, wx + ww, wy + wh, night && (hash2(k, (int)x0, sd) & 1) ? rgb(255, 208, 120) : lit(rgb(60, 50, 46), p, hz), 1);
        for (float lx = wx + 1.5f; lx < wx + ww; lx += 2) fillRect(lx, wy, lx + 0.6f, wy + wh, lit(rgb(200, 180, 150), p, hz), 0.8f); }
    eaveShade(x0, x1, yt, 4);
    tileRoof((x0 + x1) * 0.5f, yt - h * 0.8f, w * 0.26f, yt + 2, w * 0.5f + 8, 4, roof, p, hz);
}
/* the healing centre (red roof) or the shop (blue roof): glass doors, a sign band; no logo */
static void hiCentre(float x0, float x1, float yb, float h, int mart, int night, const Tod *p, float hz, u32 sd) {
    const float w = x1 - x0, yt = yb - h, cx = (x0 + x1) * 0.5f; const RGB rc = mart ? rgb(66, 110, 196) : rgb(214, 62, 54);
    shadowEll(x1 + 6, yb + 1.5f, w * 0.35f, 3, 0.55f);
    matRect(x0, yt, x1, yb, rgb(244, 240, 228), 1, p, hz, sd);
    fillRect(x0, yb - 3, x1, yb, lit(rgb(170, 166, 158), p, hz), 1);
    const float dw = w * 0.24f;
    fillRect(cx - dw * 0.5f - 1.5f, yb - h * 0.62f - 1.5f, cx + dw * 0.5f + 1.5f, yb, lit(rgb(150, 150, 156), p, hz), 1);
    for (int y = (int)(yb - h * 0.62f); y < (int)yb; y++) for (int x = (int)(cx - dw * 0.5f); x < (int)(cx + dw * 0.5f); x++) {
        const float t = (x - (cx - dw * 0.5f)) / dw + (y - yb) * 0.04f; RGB g = night ? rgb(255, 230, 160) : lit(mixc(rgb(110, 170, 210), rgb(220, 240, 250), clampf(0.6f - fabsf(t - 0.3f) * 2, 0, 1)), p, hz); blend(x, y, g, 1); }
    fillRect(cx - 0.4f, yb - h * 0.62f, cx + 0.4f, yb, lit(rgb(150, 150, 156), p, hz), 1);
    hiWindow(x0 + w * 0.08f, yt + h * 0.3f, w * 0.2f, h * 0.3f, rgb(230, 226, 220), night, p, hz, sd + 2);
    hiWindow(x1 - w * 0.08f - w * 0.2f, yt + h * 0.3f, w * 0.2f, h * 0.3f, rgb(230, 226, 220), night, p, hz, sd + 3);
    eaveShade(x0, x1, yt, 3);
    const float v[8] = { x0 + w * 0.12f, yt - h * 0.42f, x1 - w * 0.12f, yt - h * 0.42f, x1 + 4, yt + 2, x0 - 4, yt + 2 };
    Shg r = { rc, cx, yt - h * 0.42f, yt + 2, w * 0.5f + 4, p, hz }; polyFill(v, 4, shShingle, &r, 1);
    fillRect(x0 - 4, yt + 1, x1 + 4, yt + 3.5f, lit(shade(rc, 0.7f), p, hz), 1);
    fillRect(x0 - 4, yt + 1, x1 + 4, yt + 1.8f, lit(shade(rc, 1.25f), p, hz), 1);
    fillRect(cx - w * 0.22f, yt - h * 0.28f, cx + w * 0.22f, yt - h * 0.08f, lit(rgb(250, 250, 248), p, hz), 1);   /* sign board */
    fillRect(cx - w * 0.18f, yt - h * 0.22f, cx + w * 0.18f, yt - h * 0.14f, lit(rc, p, hz), 1);
}
/* a pagoda: n storeys, heights and half widths per storey, roof half widths; burned = charred, top storeys gone */
static void hiPagoda(float tx, float base, int n, const float *th, const float *tw, const float *rw, RGB wood, RGB roof, RGB trim, int burned, int night, const Tod *p, float hz, u32 sd) {
    float yb = base; const RGB post = shade(wood, 0.55f);
    matRect(tx - tw[0] - 6, base, tx + tw[0] + 6, base + 6, rgb(176, 170, 158), 2, p, hz, sd);
    for (int i = 0; i < n; i++) {
        const float w = tw[i], yt = yb - th[i];
        matRect(tx - w, yt, tx + w, yb, wood, 0, p, hz, sd + i);
        const int bays = w > 20 ? 4 : 3;
        for (int k = 0; k <= bays; k++) { const float x = tx - w + k * (2 * w / bays); fillRect(x - 1.1f, yt, x + 1.1f, yb, lit(shade(post, k > bays / 2 ? 0.8f : 1), p, hz), 1); }
        fillRect(tx - w, yt + 2, tx + w, yt + 3.4f, lit(post, p, hz), 1);
        for (int k = 0; k < bays; k++) {
            const float bx0 = tx - w + k * (2 * w / bays) + 2.5f, bx1 = bx0 + 2 * w / bays - 5, by0 = yt + 5.5f, by1 = yb - 3;
            if (bx1 - bx0 < 2 || by1 - by0 < 2) continue;
            fillRect(bx0, by0, bx1, by1, burned ? lit(rgb(20, 16, 14), p, hz) : night && ((k + i) & 1) ? rgb(255, 200, 110) : lit(rgb(40, 26, 20), p, hz), 1);
            if (!burned) { for (float lx = bx0 + 1.5f; lx < bx1; lx += 2.5f) fillRect(lx, by0, lx + 0.7f, by1, lit(shade(trim, 0.9f), p, hz), 0.9f);
                for (float ly = by0 + 1.5f; ly < by1; ly += 2.5f) fillRect(bx0, ly, bx1, ly + 0.7f, lit(shade(trim, 0.9f), p, hz), 0.9f); }
        }
        eaveShade(tx - w, tx + w, yt, 4);
        if (burned && i == n - 1) {   /* broken top: jagged charred posts, no roof */
            for (int k = 0; k < 9; k++) { const float x = tx - w + k * (2 * w / 8), hh = 4 + rnd2(k, 1, sd) * 12;
                quadC(x - 1.4f, yt, x + 1.4f, yt, x + 0.8f, yt - hh, x - 0.6f, yt - hh + 1.5f, lit(rgb(34, 26, 22), p, hz), 1); }
            for (int k = 0; k < 4; k++) lineAA(tx - w + 4 + k * 9, yt - 6 - k, tx - w + 14 + k * 9, yt + 2, 1.6f, lit(rgb(40, 30, 24), p, hz), 1);
            break;
        }
        const float lift = 7 - i * 0.6f;
        tileRoof(tx, yt - (i == n - 1 ? 9 : 5), w * 0.55f, yt + 3, rw[i], lift, roof, p, hz);
        for (int k = 0; k < 2; k++) { const float sx = k ? tx + rw[i] : tx - rw[i], ey = eaveY(sx, tx, rw[i], yt + 3, lift);
            lineAA(sx, ey, sx, ey + 3, 0.6f, lit(rgb(60, 50, 40), p, hz), 1); blob(sx, ey + 4, 1.2f, 1.5f, lit(trim, p, hz * 0.6f), 1, 0.5f); }
        yb = yt - (i == n - 1 ? 9 : 5) + 4;
    }
    if (!burned) { const float sb = yb - 3, st = sb - th[n - 1] * 1.3f;
        fillRect(tx - 1.0f, st, tx + 1.0f, sb, lit(rgb(70, 60, 50), p, hz), 1);
        for (int k = 0; k < 7; k++) { const float y = sb - 4 - k * 2.2f, hw = 2.8f - k * 0.15f; if (y < st + 2) break;
            fillRect(tx - hw, y, tx + hw, y + 1.0f, lit(trim, p, hz * 0.6f), 1); }
        blob(tx, st - 2, 2.2f, 2.8f, lit(trim, p, hz * 0.5f), 1, 0.7f); }
}
/* a mountain: profile from noise, sunlit left faces, gullies, snow above snowY */
static void hiMountain(float cx, float base, float h, float halfw, RGB rock, float snowY, float hz, const Tod *p, u32 sd) {
    /* ridges run down from the peak: the left faces catch the light, the right faces fall into shade */
    const float peakY = base - h;
    for (int x = (int)(cx - halfw - 4); x <= (int)(cx + halfw + 4); x++) {
        if (x < PX0 || x >= PX1) continue;
        const float u = (x - cx) / halfw; if (fabsf(u) > 1.05f) continue;
        const float prof = (1 - powf(fabsf(u), 1.3f)) * h + (fbm(x * 0.035f, 3, sd, 3) - 0.5f) * h * 0.22f, top = base - (prof < 0 ? 0 : prof);
        for (int y = (int)top; y < (int)base + 1; y++) {
            if (y < 0 || y >= 192) continue;
            const float dx = x - cx, dy = y - peakY + 4, ang = atan2f(dx, dy), dist = sqrtf(dx * dx + dy * dy);
            const float rib = fbm(ang * 9.0f + 40, dist * 0.025f, sd + 1, 3);          /* ribs and gullies down the slope */
            const float face = sinf(rib * 18.0f), rough = fbm(x * 0.15f, y * 0.15f, sd + 2, 2);
            float lightk = (dx < 0 ? 0.98f : 0.74f) + face * 0.13f + (rough - 0.5f) * 0.18f;
            lightk -= clampf((dy / (h + 1)) * 0.12f, 0, 0.12f);
            RGB c = shade(rock, lightk);
            const float sline = snowY + (rib - 0.5f) * 30 + (fbm(x * 0.05f, 7, sd + 3, 2) - 0.5f) * 10;
            if (y < sline) { const RGB sn = shade(rgb(246, 248, 255), (dx < 0 ? 1.0f : 0.8f) + face * 0.06f);
                c = mixc(c, sn, clampf((sline - y) * 0.35f, 0, 1) * (face > -0.6f ? 1 : 0.55f)); }
            const float depth = clampf((y - top) / (base - top + 1), 0, 1);
            c = mixc(c, p->haze, hz * (1 - depth * 0.4f) + depth * 0.12f);
            blend(x, y, mulc(c, p->tint), clampf(y + 1 - top, 0, 1));
        }
    }
}
/* a rock cliff wall between x0 and x1 with a ragged top at about top: strata, cracks, light from the left */
static void hiCliff(float x0, float x1, float top, float base, RGB rock, float hz, const Tod *p, u32 sd) {
    for (int x = (int)x0; x < (int)x1; x++) {
        if (x < PX0 || x >= PX1) continue;
        const float edge = clampf(fminf(x - x0, x1 - x) / 10, 0, 1);
        const float ty = top + (fbm(x * 0.07f, 1, sd, 3) - 0.5f) * 18 + (1 - edge) * (base - top) * 0.6f;
        for (int y = (int)ty; y < (int)base; y++) {
            if (y < 0 || y >= 192) continue;
            const float n = fbm(x * 0.12f, y * 0.12f, sd + 1, 3), strata = sinf(y * 0.7f + fbm(x * 0.05f, y * 0.02f, sd + 2, 2) * 6);
            const float fx = x * 0.07f + fbm(x * 0.02f, y * 0.03f, sd + 4, 2) * 3, fi = floorf(fx), fr = fx - fi;   /* vertical rock faces, lit on their left */
            const float facek = 0.86f + (rnd2((int)fi, 0, sd + 3) - 0.5f) * 0.25f + (fr < 0.25f ? 0.16f : fr > 0.85f ? -0.22f : 0);
            RGB c = shade(rock, facek + (n - 0.5f) * 0.3f + strata * 0.06f - clampf((y - ty) / (base - ty + 1), 0, 1) * 0.12f);
            if (fr > 0.86f && fr < 0.9f) c = shade(c, 0.84f);
            if (y < ty + 3) c = mixc(c, rgb(104, 150, 84), y < ty + 2 ? 0.75f : 0.35f);
            blend(x, y, lit(c, p, hz), clampf(y + 1 - ty, 0, 1));
        }
    }
}
static void hiFalls(float cx, float top, float base, float w, const Tod *p, u32 sd) {
    for (int y = (int)top; y < (int)base; y++) for (int x = (int)(cx - w); x < (int)(cx + w); x++) {
        if (x < PX0 || x >= PX1 || y < 0 || y >= 192) continue;
        const float e = w - fabsf(x - cx), streak = fbm(x * 0.6f, y * 0.05f - 0.0f, sd, 2);
        blend(x, y, lit(mixc(rgb(170, 210, 236), rgb(250, 252, 255), streak), p, 0.05f), clampf(e, 0, 1) * 0.92f);
    }
    for (int i = 0; i < 40; i++) blob(cx + (rnd2(i, 1, sd) - 0.5f) * w * 3, base - rnd2(i, 2, sd) * 6, 3 + rnd2(i, 3, sd) * 3, 2, lit(rgb(250, 252, 255), p, 0), 0.5f, 0);
}

/* foreground for a battle on water or a beach in a town (the town stays behind) */
static int hiFore(float H, int ground, int kind, const Tod *p, int tod, u32 seed) {
    if (kind == K_WATER || kind == K_LAKE) { hiSea(H, 192, p, tod, seed + 5); return 1; }
    if (kind == K_SAND) { hiSea(H, H + 14, p, tod, seed + 5); hiGround(H + 14, 4, p, seed);
        for (int x = PX0; x < PX1; x++) blend(x, (int)(H + 14 + 1.5f * sinf(x * 0.09f)), mulc(rgb(255, 255, 255), p->tint), 0.8f);
        return 1; }
    hiGround(H, ground, p, seed); return 0;
}
static void leavesWind(int n, RGB a, RGB b, const Tod *p, u32 sd) {
    for (int i = 0; i < n; i++) { const float x = PX0 + rnd2(i, 1, sd) * PW, y = 8 + rnd2(i, 2, sd) * 150, r = 0.8f + rnd2(i, 3, sd) * 1.4f;
        blob(x, y, r * 1.6f, r * 0.8f, lit(mixc(a, b, rnd2(i, 4, sd)), p, 0), 0.9f, 0.4f); }
}
static void fencePicket(float x0, float x1, float yb, float h, const Tod *p, float hz) {
    const RGB w = rgb(244, 242, 236);
    for (float x = x0; x < x1; x += 4) { quadC(x, yb, x + 2, yb, x + 2, yb - h + 1, x, yb - h + 1, lit(shade(w, 0.96f), p, hz), 1); quadC(x, yb - h + 1, x + 2, yb - h + 1, x + 1, yb - h - 0.5f, x + 1, yb - h - 0.5f, lit(w, p, hz), 1);
        shadowEll(x + 2.5f, yb + 0.5f, 1.6f, 0.6f, 0.5f); }
    fillRect(x0, yb - h * 0.75f, x1, yb - h * 0.62f, lit(shade(w, 0.85f), p, hz), 1); fillRect(x0, yb - h * 0.35f, x1, yb - h * 0.22f, lit(shade(w, 0.85f), p, hz), 1);
}
static void streetLamp(float x, float yb, float h, int night, const Tod *p, float hz) {
    fillRect(x - 0.8f, yb - h, x + 0.8f, yb, lit(rgb(60, 66, 76), p, hz), 1);
    blob(x, yb - h - 1.5f, 2.4f, 2.0f, night ? rgb(255, 230, 160) : lit(rgb(236, 236, 226), p, hz), 1, 0.4f);
    if (night) blob(x, yb - h, 10, 8, rgb(255, 210, 130), 0.16f, 0);
    shadowEll(x + 3, yb + 0.5f, 4, 1, 0.5f);
}

/* a big leafy tree close by, to frame a corner */
static void frameTree(float x, float yb, float r, RGB leaf, const Tod *p, u32 sd) {
    shadowEll(x + r * 0.5f, yb + 1, r * 1.1f, r * 0.18f, 0.5f);
    quadC(x - r * 0.16f, yb, x + r * 0.16f, yb, x + r * 0.09f, yb - r * 1.3f, x - r * 0.09f, yb - r * 1.3f, lit(rgb(104, 74, 54), p, 0), 1);
    fillRect(x - r * 0.16f, yb - r * 1.3f, x - r * 0.04f, yb, lit(rgb(130, 96, 70), p, 0), 0.6f);
    crown(x - r * 0.55f, yb - r * 1.45f, r * 0.8f, shade(leaf, 0.92f), p, 0, sd);
    crown(x + r * 0.5f, yb - r * 1.5f, r * 0.85f, shade(leaf, 0.86f), p, 0, sd + 1);
    crown(x, yb - r * 1.95f, r, leaf, p, 0, sd + 2);
}
static void bench(float x, float yb, const Tod *p, float hz) {
    shadowEll(x + 3, yb + 1, 12, 1.6f, 0.5f);
    for (int k = 0; k < 3; k++) fillRect(x - 10, yb - 7 + k * 1.6f, x + 10, yb - 6 + k * 1.6f, lit(shade(rgb(170, 112, 66), 1 - k * 0.08f), p, hz), 1);
    fillRect(x - 10, yb - 12, x + 10, yb - 10.8f, lit(rgb(176, 118, 70), p, hz), 1);
    fillRect(x - 9, yb - 7, x - 8, yb, lit(rgb(60, 64, 70), p, hz), 1); fillRect(x + 8, yb - 7, x + 9, yb, lit(rgb(60, 64, 70), p, hz), 1);
    fillRect(x - 9, yb - 12, x - 8, yb - 7, lit(rgb(60, 64, 70), p, hz), 1); fillRect(x + 8, yb - 12, x + 9, yb - 7, lit(rgb(60, 64, 70), p, hz), 1);
}
static void fountain(float cx, float yb, float r, const Tod *p, int tod, u32 sd) {
    shadowEll(cx + 3, yb + 1, r + 3, r * 0.28f + 1, 0.5f);
    for (int y = (int)(yb - r * 0.55f); y <= (int)yb; y++) for (int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++) {
        const float dx = (x - cx) / r, dy = (y - (yb - r * 0.25f)) / (r * 0.28f), rr = dx * dx + dy * dy;
        if (rr > 1) continue;
        RGB c = rr > 0.7f ? shade(rgb(214, 208, 196), 0.85f + 0.3f * (dy < 0 ? 1 : 0.4f) - dx * 0.1f) : mixc(rgb(90, 150, 196), p->top, 0.3f + dy * 0.2f);
        if (rr <= 0.7f && rnd2(x, y, sd) > 0.94f) c = rgb(236, 246, 255);
        blend(x, y, lit(c, p, 0), clampf((1 - rr) * r, 0, 1)); }
    matRect(cx - r - 0.5f, yb - r * 0.25f, cx + r + 0.5f, yb + 0.5f, rgb(206, 200, 188), 2, p, 0, sd);
    fillRect(cx - 1.6f, yb - r * 1.3f, cx + 1.6f, yb - r * 0.4f, lit(rgb(214, 208, 196), p, 0), 1);
    blob(cx, yb - r * 1.3f, r * 0.4f, r * 0.12f, lit(rgb(214, 208, 196), p, 0), 1, 0.5f);
    for (int i = 0; i < 30; i++) { const float a = rnd2(i, 1, sd) * 6.28f, t = rnd2(i, 2, sd);   /* the spray falling back */
        blob(cx + cosf(a) * r * 0.45f * t, yb - r * 1.4f - sinf(t * 3.14f) * r * 0.5f + t * r * 0.9f, 1.2f, 1.6f, lit(rgb(230, 244, 255), p, 0), 0.55f, 0); }
    (void)tod;
}
static void pondEll(float cx, float cy, float rx, float ry, float horizon, const Tod *p, u32 sd) {   /* a pond on the ground that mirrors the sky and what stands behind it */
    for (int y = (int)(cy - ry); y <= (int)(cy + ry); y++) for (int x = (int)(cx - rx); x <= (int)(cx + rx); x++) {
        const float dx = (x - cx) / rx, dy = (y - cy) / ry, r = dx * dx + dy * dy; if (r > 1) continue;
        const float rip = sinf(x * 0.25f + y * 1.7f) * 0.5f + (fbm(x * 0.2f, y * 0.6f, sd, 2) - 0.5f) * 1.5f;
        const int sy = (int)(horizon - 24 - (y - (cy - ry)) * 2.2f + rip), sx = x + (int)rip;
        RGB c = mixc(shade(sy < 2 ? mulc(p->top, p->tint) : get(sx, sy), 0.9f), mulc(mixc(p->top, rgb(70, 130, 180), 0.5f), p->tint), 0.45f + (dy + 1) * 0.1f);
        if (rip > 0.8f && rnd2(x, y, sd + 1) > 0.7f) c = mixc(c, mulc(rgb(250, 252, 255), p->tint), 0.35f);
        put(x, y, mixc(get(x, y), c, clampf((1 - r) * rx * 0.5f, 0, 1)));
    }
    for (int i = 0; i < 26; i++) { const float a = i * 6.28f / 26 + rnd2(i, 1, sd) * 0.2f, bx = cx + cosf(a) * rx, by = cy + sinf(a) * ry; if (sinf(a) < -0.2f) continue;   /* rim stones, front half */
        blob(bx, by + 0.5f, 2.4f + rnd2(i, 2, sd) * 1.5f, 1.4f, lit(rgb(170, 164, 154), p, 0.02f), 1, 0.8f); }
}
static void ropeCoil(float x, float y, const Tod *p) {
    shadowEll(x + 2, y + 1, 9, 2, 0.5f);
    for (int k = 0; k < 3; k++) blob(x, y - k * 1.1f, 8 - k * 0.4f, 2.8f - k * 0.1f, lit(shade(rgb(206, 176, 124), 0.9f + k * 0.06f), p, 0), 1, 0.6f);
    blob(x, y - 3.2f, 3.4f, 1.1f, lit(rgb(96, 80, 60), p, 0), 1, 0);
    for (int i = 0; i < 10; i++) { const float a = i * 0.63f; lineAA(x + cosf(a) * 7, y - 2 + sinf(a) * 2.4f, x + cosf(a + 0.3f) * 7.4f, y - 2 + sinf(a + 0.3f) * 2.6f, 0.4f, lit(rgb(150, 120, 80), p, 0), 0.7f); }
}
static void flowerBed(float cx, float cy, float rx, float ry, const RGB *rings, int nr, const Tod *p, u32 sd) {   /* an oval bed in coloured rings, dense with blooms */
    shadowEll(cx + 2, cy + ry * 0.4f, rx + 2, ry * 0.6f, 0.4f);
    for (int y = (int)(cy - ry); y <= (int)(cy + ry); y++) for (int x = (int)(cx - rx); x <= (int)(cx + rx); x++) {
        const float dx = (x - cx) / rx, dy = (y - cy) / ry, r = sqrtf(dx * dx + dy * dy); if (r > 1) continue;
        const int ring = (int)(r * nr); RGB c = rings[ring < nr ? ring : nr - 1];
        const float f = rnd2(x, y, sd);
        c = f > 0.55f ? shade(c, 0.9f + f * 0.3f) : mixc(shade(rgb(70, 130, 64), 0.8f + f * 0.4f), c, 0.25f);
        if (r > 0.93f) c = rgb(150, 140, 126);
        put(x, y, lit(c, p, 0)); }
}
static void paintNewBarkHi(int kind, int tod, u32 seed) {   /* quiet town where the wind blows: Elm's lab, homes, sea to the south-west */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 104;
    hiSky(p, tod, H, seed, 2);
    hiRidge(H, 82, 18, 0.012f, rgb(120, 146, 186), 0.1f, 0.55f, p, seed + 7);
    hiSea(88, H - 4, p, tod, seed + 9);
    for (int y = 88; y < (int)H; y++) for (int x = 70; x < PX1; x++) blend(x, y, mulc(rgb(110, 160, 110), p->tint), clampf((x - 70) / 30.0f, 0, 1));
    hiCrowns(60, PX1, 90, 4, 7, 11, 8, rgb(88, 140, 100), 0.3f, p, seed + 10);
    hiCrowns(PX0, 40, 96, 3, 6, 9, 9, rgb(82, 138, 96), 0.25f, p, seed + 11);
    /* Elm's lab: long white building, grey-blue roof, many windows, a satellite dish */
    {   const float x0 = 132, x1 = 262, yb = H + 2, yt = H - 28;
        shadowEll(x1 + 8, yb + 2, 30, 3, 0.55f);
        matRect(x0, yt, x1, yb, rgb(240, 240, 236), 1, p, 0.06f, 101);
        fillRect(x0, yb - 3, x1, yb, lit(rgb(160, 160, 166), p, 0.06f), 1);
        for (int k = 0; k < 7; k++) hiWindow(x0 + 6 + k * 18, yt + 8, 10, 8, rgb(200, 204, 212), night, p, 0.06f, 110 + k);
        fillRect(x0 + 52, yb - 14, x0 + 66, yb, lit(rgb(110, 150, 190), p, 0.06f), 1); fillRect(x0 + 58.6f, yb - 14, x0 + 59.4f, yb, lit(rgb(200, 204, 212), p, 0.06f), 1);
        eaveShade(x0, x1, yt, 3);
        hiShingleRoof((x0 + x1) * 0.5f, yt - 12, 52, yt + 1.5f, (x1 - x0) * 0.5f + 4, rgb(96, 112, 140), p, 0.06f);
        fillRect(x0 + 100, yt - 22, x0 + 101.2f, yt - 8, lit(rgb(150, 150, 160), p, 0.06f), 1); blob(x0 + 100.5f, yt - 23, 4.5f, 2.2f, lit(rgb(226, 228, 232), p, 0.06f), 1, 0.6f);
    }
    hiHouse(-20, 30, H + 3, 22, rgb(246, 238, 220), rgb(200, 82, 66), night, p, 0.06f, 120);
    hiHouse(50, 104, H + 4, 22, rgb(240, 234, 222), rgb(220, 140, 70), night, p, 0.06f, 130);
    hiCrowns(104, 132, H - 4, 3, 7, 9, 8, rgb(70, 132, 76), 0.08f, p, seed + 12);
    hiFore(H, 0, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE) {
        hiPath(H + 4, 80, 40, 6, 40, rgb(206, 184, 140), p, seed + 13);
        fencePicket(-32, 40, H + 12, 7, p, 0.04f); fencePicket(196, 288, H + 12, 7, p, 0.04f);
        static const RGB fl[3] = { { 1, 1, 1 }, { 0.98f, 0.84f, 0.3f }, { 0.94f, 0.42f, 0.4f } };
        hiFlowers(H, 1700, fl, 3, 26, 0.46f, p, seed + 14); hiBlades(H, 320, rgb(96, 168, 74), p, seed + 15);
        for (int i = 0; i < 4; i++) { const float bx = 220 + i * 12, by = H + 26 + i * 5; matRect(bx - 5, by - 3, bx + 5, by, rgb(150, 110, 76), 0, p, 0.02f, 140 + i);   /* the lab's garden boxes */
            for (int k = 0; k < 6; k++) blob(bx - 4 + k * 1.6f, by - 4.5f, 1.3f, 1.2f, lit(k & 1 ? rgb(250, 210, 70) : rgb(90, 160, 80), p, 0), 1, 0.6f); }
        frameTree(-8, 180, 26, rgb(72, 140, 78), p, seed + 17); hiBushes(rgb(70, 132, 70), p, seed);
    }
    if (!night) leavesWind(26, rgb(120, 190, 90), rgb(200, 220, 120), p, seed + 16);
    hiNight(night);
}

static void paintCherrygroveHi(int kind, int tod, u32 seed) {   /* seaside town: the bay to the left, blossom trees, the centre and the shop */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 102;
    hiSky(p, tod, H, seed, 1);
    hiRidge(H, 74, 14, 0.015f, rgb(126, 150, 190), 0.1f, 0.6f, p, seed + 7);
    hiSea(78, H, p, tod, seed + 9);
    for (int i = 0; i < 2; i++) { const float bx = -8 + i * 54, by = 84 + i * 3;   /* sail boats */
        quadC(bx - 6, by, bx + 6, by, bx + 4, by + 2.5f, bx - 4, by + 2.5f, lit(rgb(240, 236, 226), p, 0.3f), 1);
        quadC(bx, by - 0.5f, bx, by - 10, bx + 5, by - 1, bx + 5, by - 0.5f, lit(rgb(250, 250, 250), p, 0.3f), 1); }
    hiRidge(H, 92, 10, 0.03f, rgb(100, 150, 110), 0.15f, 0.2f, p, seed + 8);
    hiCentre(116, 176, H + 3, 26, 0, night, p, 0.06f, 201);
    hiCentre(190, 238, H + 3, 22, 1, night, p, 0.06f, 202);
    hiHouse(248, 300, H + 3, 22, rgb(246, 238, 222), rgb(70, 112, 190), night, p, 0.06f, 203);
    /* blossom trees */
    for (int i = 0; i < 4; i++) { const float x = 98 + i * 54 + rnd2(i, 1, seed) * 8, y = H + 3;
        quadC(x - 1.8f, y, x + 1.8f, y, x + 1, y - 12, x - 1, y - 12, lit(rgb(100, 70, 58), p, 0.05f), 1);
        crown(x - 5, y - 13, 8, rgb(236, 160, 188), p, 0.05f, seed + 220 + i); crown(x + 5, y - 14, 8, rgb(232, 150, 180), p, 0.05f, seed + 230 + i);
        crown(x, y - 19, 10, rgb(246, 180, 204), p, 0.05f, seed + 210 + i); shadowEll(x + 5, y + 1, 12, 1.6f, 0.5f); }
    hiFore(H + 6, 0, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE) {
        hiGround(H, 4, p, seed + 3);
        hiGround(H + 6, 0, p, seed);
        hiPath(H + 6, 150, -30, 8, 36, rgb(214, 196, 150), p, seed + 13);
        static const RGB fl[3] = { { 0.98f, 0.7f, 0.8f }, { 1, 1, 1 }, { 0.95f, 0.5f, 0.66f } };
        hiFlowers(H + 6, 1500, fl, 3, 26, 0.47f, p, seed + 14); hiBlades(H + 6, 260, rgb(96, 168, 74), p, seed + 15);
        groundDots(H + 8, 300, rgb(248, 190, 210), rgb(255, 226, 236), 1.6f, p, seed + 18);
        bench(60, H + 30, p, 0.02f); frameTree(-6, 182, 24, rgb(246, 178, 202), p, seed + 19); hiBushes(rgb(72, 136, 74), p, seed);
    }
    if (!night) leavesWind(40, rgb(250, 190, 210), rgb(255, 230, 240), p, seed + 16);
    hiNight(night);
}

static void wellShrine(float cx, float yb, const Tod *p, float hz) {   /* the old stone well under a little roof */
    shadowEll(cx + 6, yb + 1.5f, 16, 2.5f, 0.55f);
    matRect(cx - 12, yb - 9, cx + 12, yb, rgb(160, 154, 144), 2, p, hz, 301);
    fillRect(cx - 10, yb - 10, cx + 10, yb - 9, lit(rgb(40, 34, 30), p, hz), 1);
    fillRect(cx - 11, yb - 30, cx - 9, yb - 9, lit(rgb(100, 66, 44), p, hz), 1); fillRect(cx + 9, yb - 30, cx + 11, yb - 9, lit(rgb(84, 56, 38), p, hz), 1);
    fillRect(cx - 9, yb - 22, cx + 9, yb - 21, lit(rgb(110, 80, 56), p, hz), 1); fillRect(cx - 0.4f, yb - 21, cx + 0.4f, yb - 13, lit(rgb(170, 150, 110), p, hz), 1);
    blob(cx, yb - 12, 1.8f, 1.6f, lit(rgb(120, 86, 56), p, hz), 1, 0.5f);
    tileRoof(cx, yb - 40, 4, yb - 29, 18, 3, rgb(84, 70, 64), p, hz);
}
static void kiln(float cx, float yb, int night, const Tod *p, float hz, u32 sd) {   /* the charcoal kiln: clay dome, fire mouth, smoke */
    shadowEll(cx + 10, yb + 1.5f, 22, 3, 0.55f);
    for (int y = (int)(yb - 22); y < (int)yb; y++) for (int x = (int)(cx - 26); x <= (int)(cx + 26); x++) {
        const float dx = (x - cx) / 25, dy = (y - yb) / 22, r = dx * dx + dy * dy; if (r > 1) continue;
        const float nz = sqrtf(1 - r); RGB c = shade(rgb(176, 120, 86), 0.6f + 0.5f * clampf(-dx * 0.6f - dy * 0.3f + nz * 0.5f, 0, 1) + (fbm(x * 0.3f, y * 0.3f, sd, 2) - 0.5f) * 0.2f);
        blend(x, y, lit(c, p, hz), clampf((1 - sqrtf(r)) * 20, 0, 1)); }
    for (int y = (int)(yb - 9); y < (int)yb; y++) for (int x = (int)(cx - 6); x <= (int)(cx + 6); x++) {
        const float dx = (x - cx) / 6, dy = (y - yb) / 9; if (dx * dx + dy * dy > 1) continue;
        blend(x, y, night ? rgb(255, 150, 70) : lit(rgb(40, 24, 18), p, hz), 1); if (!night && dy > -0.4f) blend(x, y, rgb(240, 110, 50), 0.5f); }
    matRect(cx + 12, yb - 32, cx + 17, yb - 14, rgb(150, 100, 76), 2, p, hz, sd + 1);
    for (int i = 0; i < 9; i++) blob(cx + 14.5f + i * 2.2f + sinf(i) * 2, yb - 34 - i * 6, 3 + i * 0.9f, 2.6f + i * 0.7f, lit(rgb(200, 200, 204), p, 0.2f), 0.42f - i * 0.035f, 0.3f);
    if (night) blob(cx, yb - 4, 16, 8, rgb(255, 140, 70), 0.2f, 0);
}
static void apricornTree(float x, float yb, const Tod *p, float hz, u32 sd) {
    shadowEll(x + 5, yb + 0.5f, 13, 2, 0.5f);
    quadC(x - 2.2f, yb, x + 2.2f, yb, x + 1.3f, yb - 14, x - 1.3f, yb - 14, lit(rgb(110, 76, 54), p, hz), 1);
    crown(x - 6, yb - 16, 9, rgb(64, 132, 66), p, hz, sd + 1); crown(x + 6, yb - 17, 9, rgb(60, 126, 62), p, hz, sd + 2); crown(x, yb - 23, 11, rgb(72, 144, 72), p, hz, sd);
    static const RGB ac[5] = { { 0.9f, 0.2f, 0.2f }, { 0.25f, 0.4f, 0.9f }, { 0.95f, 0.85f, 0.2f }, { 0.3f, 0.7f, 0.35f }, { 0.95f, 0.6f, 0.75f } };
    const RGB a = ac[sd % 5];
    for (int i = 0; i < 7; i++) { const float ax = x - 12 + rnd2(i, 1, sd) * 24, ay = yb - 30 + rnd2(i, 2, sd) * 20; blob(ax, ay, 2.2f, 2.2f, lit(a, p, hz), 1, 0.8f); blob(ax - 0.6f, ay - 0.8f, 0.7f, 0.6f, lit(rgb(255, 255, 255), p, hz), 0.7f, 0); }
}
static void paintAzaleaHi(int kind, int tod, u32 seed) {   /* at the edge of Ilex Forest: dark woods, the well, the charcoal kiln, apricorn trees */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 104;
    hiSky(p, tod, H, seed, 3);
    hiRidge(H, 70, 14, 0.012f, rgb(110, 140, 150), 0.1f, 0.5f, p, seed + 7);
    hiPines(PX0, PX1, 92, 40, 58, 11, rgb(34, 74, 56), 0.3f, p, seed + 8);
    hiCrowns(PX0, PX1, 88, 6, 10, 15, 10, rgb(44, 96, 60), 0.2f, p, seed + 9);
    hiPines(PX0, PX1, 100, 30, 46, 15, rgb(30, 70, 50), 0.12f, p, seed + 10);
    for (int y = 60; y < (int)H; y++) for (int x = PX0; x < PX1; x++) blend(x, y, mulc(rgb(200, 214, 210), p->tint), 0.12f * (1 - fabsf((float)(y - 90)) / 30.0f));   /* forest mist */
    hiTownHouse(30, 102, H + 2, 26, rgb(62, 60, 72), night, p, 0.05f, 320);   /* Kurt's house */
    kiln(196, H + 2, night, p, 0.05f, 330);
    wellShrine(14, H + 26, p, 0.03f);
    hiTownHouse(232, 300, H + 2, 22, rgb(62, 60, 72), night, p, 0.05f, 340);
    hiFore(H, 0, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE) {
        hiPath(H, 128, 0, 10, 50, rgb(178, 150, 110), p, seed + 13);
        apricornTree(70, H + 36, p, 0.03f, 350); apricornTree(206, H + 40, p, 0.03f, 351); apricornTree(250, H + 22, p, 0.04f, 352);
        static const RGB fl[2] = { { 0.95f, 0.9f, 0.5f }, { 1, 1, 1 } };
        hiFlowers(H, 500, fl, 2, 30, 0.55f, p, seed + 14); hiBlades(H, 260, rgb(86, 156, 70), p, seed + 15); hiBushes(rgb(56, 116, 62), p, seed);
    }
    hiNight(night);
}

static void paintCianwoodHi(int kind, int tod, u32 seed) {   /* island town under cliffs, waves on the rocks */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 106;
    hiSky(p, tod, H, seed, 1);
    hiSea(62, H, p, tod, seed + 9);
    hiCliff(PX0, 70, 20, H + 2, rgb(150, 134, 116), 0.05f, p, seed + 20);
    hiCliff(214, PX1, 34, H + 2, rgb(146, 130, 112), 0.08f, p, seed + 21);
    hiCrowns(PX0, 60, 22, 4, 6, 9, 9, rgb(80, 140, 80), 0.06f, p, seed + 22);
    hiPines(220, PX1, 40, 18, 26, 12, rgb(46, 96, 66), 0.08f, p, seed + 23);
    hiHouse(74, 124, H, 22, rgb(246, 240, 228), rgb(70, 118, 196), night, p, 0.06f, 401);
    hiHouse(132, 176, H + 1, 20, rgb(240, 236, 226), rgb(76, 126, 176), night, p, 0.06f, 402);
    for (int i = 0; i < 12; i++) { const float rx = 60 + i * 18 + rnd2(i, 1, seed) * 8;   /* rocks in the surf with spray */
        blob(rx, H - 2, 6 + rnd2(i, 2, seed) * 5, 3.5f, lit(rgb(110, 100, 92), p, 0.08f), 1, 0.8f);
        for (int k = 0; k < 4; k++) blob(rx - 4 + k * 3, H - 5 - k, 2.5f, 1.6f, lit(rgb(250, 252, 255), p, 0.05f), 0.6f, 0); }
    hiFore(H, 4, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE && kind != K_SAND) {
        for (int x = PX0; x < PX1; x++) blend(x, (int)(H + 1.5f * sinf(x * 0.09f)), mulc(rgb(255, 255, 255), p->tint), 0.7f);
        for (int i = 0; i < 40; i++) { const float d = rnd2(i, 1, seed + 30), x = PX0 + rnd2(i, 2, seed + 30) * PW, y = H + 8 + d * 80; if (fabsf(x - 128) < 40) continue;
            blob(x, y, 1.5f + d * 4, 1 + d * 2, lit(rgb(140, 130, 120), p, 0.05f), 1, 0.7f); }
        for (int s2 = 0; s2 < 2; s2++) { const float bx = s2 ? 262 : -6, by = 186;   /* beach grass clumps */
            for (int i = 0; i < 40; i++) { const float x = bx + (rnd2(i, 1, seed + s2) - 0.5f) * 40, l = 10 + rnd2(i, 2, seed + s2) * 18;
                lineAA(x, by - rnd2(i, 3, seed + s2) * 8, x + (rnd2(i, 4, seed + s2) - 0.5f) * 14, by - l - 8, 0.8f, lit(mixc(rgb(150, 176, 90), rgb(196, 200, 120), rnd2(i, 5, seed + s2)), p, 0), 1); } }
        for (int i = 0; i < 3; i++) { const float tx = 60 + i * 80, ty = H + 30 + i * 12;   /* tide pools */
            blob(tx, ty, 14 + i * 3, 3 + i, lit(mixc(rgb(90, 150, 190), p->top, 0.4f), p, 0), 0.9f, 0);
            blob(tx - 3, ty - 1, 6, 1, lit(rgb(236, 246, 255), p, 0), 0.5f, 0); }
        hiBlades(H + 30, 90, rgb(130, 170, 80), p, seed + 15);
    }
    hiNight(night);
}

static void radioTower(float cx, float yb, int night, const Tod *p, float hz) {   /* the city's radio station: a tall block and its red and white mast */
    const float w = 26, h = 54, yt = yb - h;
    shadowEll(cx + w + 6, yb + 1.5f, 20, 3, 0.55f);
    matRect(cx - w, yt, cx + w, yb, rgb(226, 222, 212), 1, p, hz, 501);
    for (int r = 0; r < 6; r++) for (int c = 0; c < 6; c++) hiWindow(cx - w + 4 + c * 8.2f, yt + 5 + r * 8, 5, 4.5f, rgb(170, 170, 176), night, p, hz, 510 + r * 7 + c);
    fillRect(cx - 7, yb - 10, cx + 7, yb, lit(rgb(110, 160, 200), p, hz), 1);
    fillRect(cx - w - 1, yt - 3, cx + w + 1, yt, lit(rgb(150, 150, 160), p, hz), 1);
    fillRect(cx - w + 6, yt - 9, cx + w - 6, yt - 3, lit(rgb(200, 196, 188), p, hz), 1);
    const float mb = yt - 9, mt = 4;
    for (int y = (int)mt; y < (int)mb; y++) {
        const float t = (y - mt) / (mb - mt), half = 1.2f + t * 9;
        const RGB c = ((int)(t * 9) & 1) ? rgb(244, 244, 240) : rgb(214, 56, 48);
        fillRect(cx - half, (float)y, cx - half + 1.2f, (float)y + 1, lit(c, p, hz), 1); fillRect(cx + half - 1.2f, (float)y, cx + half, (float)y + 1, lit(shade(c, 0.85f), p, hz), 1);
        if (((y - (int)mt) % 7) == 0) fillRect(cx - half, (float)y, cx + half, (float)y + 0.9f, lit(c, p, hz), 1);
    }
    for (int k = 0; k < 6; k++) { const float y0 = mt + k * 7 + 1, y1 = y0 + 7, h0 = 1.2f + (y0 - mt) / (mb - mt) * 9, h1 = 1.2f + (y1 - mt) / (mb - mt) * 9;
        lineAA(cx - h0, y0, cx + h1, y1, 0.5f, lit(rgb(200, 200, 200), p, hz), 0.8f); lineAA(cx + h0, y0, cx - h1, y1, 0.5f, lit(rgb(200, 200, 200), p, hz), 0.8f); }
    for (int k = 0; k < 3; k++) { const float y = mt + 8 + k * 12; blob(cx - 5 - k, y, 2.2f, 2.8f, lit(rgb(236, 236, 236), p, hz), 1, 0.6f); }   /* dishes */
    fillRect(cx - 0.5f, 0, cx + 0.5f, mt, lit(rgb(220, 220, 220), p, hz), 1);
    blob(cx, 1, night ? 3 : 1.4f, night ? 3 : 1.4f, rgb(255, 60, 50), 1, 0);
}
static void tower(float x0, float x1, float yt, float yb, RGB wall, RGB glass, int night, const Tod *p, float hz, u32 sd) {
    matRect(x0, yt, x1, yb, wall, 1, p, hz, sd);
    for (float y = yt + 3; y < yb - 4; y += 6) for (float x = x0 + 3; x < x1 - 4; x += 6) {
        const RGB g = night && (hash2((int)x, (int)y, sd) & 3) ? rgb(255, 214, 140) : lit(mixc(glass, rgb(230, 240, 250), clampf(0.4f - (y - yt) / (yb - yt), 0, 0.4f)), p, hz);
        fillRect(x, y, x + 3.5f, y + 3.5f, g, 1); }
    fillRect(x0 - 1, yt - 2, x1 + 1, yt, lit(shade(wall, 0.8f), p, hz), 1);
}
static void paintGoldenrodHi(int kind, int tod, u32 seed) {   /* the big city: Radio Tower, the department store, the magnet train line, plazas */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 108;
    hiSky(p, tod, H, seed, 2);
    for (int i = 0; i < 12; i++) { const float x0 = PX0 + i * 28 + rnd2(i, 1, seed) * 8, w = 16 + rnd2(i, 2, seed) * 12, h = 30 + rnd2(i, 3, seed) * 40;   /* far skyline in haze */
        tower(x0, x0 + w, H - 10 - h, H - 6, mixc(rgb(196, 202, 214), p->haze, 0.5f), rgb(150, 170, 196), night, p, 0.45f, seed + 600 + i); }
    /* the magnet train line across the back with a train */
    for (int x = PX0; x < PX1; x++) { fillRect((float)x, H - 34, (float)x + 1, H - 30, lit(rgb(200, 200, 206), p, 0.2f), 1); fillRect((float)x, H - 30, (float)x + 1, H - 29, lit(rgb(140, 140, 150), p, 0.2f), 1); }
    for (int k = 0; k < 9; k++) { const float x = PX0 + 10 + k * 40; fillRect(x, H - 29, x + 4, H - 6, lit(rgb(186, 186, 194), p, 0.2f), 1); }
    {   const float t0 = 170, ty = H - 34;
        quadC(t0, ty, t0 + 120, ty, t0 + 120, ty - 9, t0 + 8, ty - 9, lit(rgb(246, 246, 246), p, 0.18f), 1);
        quadC(t0 - 10, ty, t0, ty, t0 + 8, ty - 9, t0 + 2, ty - 6, lit(rgb(236, 236, 236), p, 0.18f), 1);
        fillRect(t0 - 6, ty - 3.5f, t0 + 120, ty - 2.2f, lit(rgb(60, 110, 200), p, 0.18f), 1);
        for (int k = 0; k < 12; k++) fillRect(t0 + 12 + k * 9, ty - 7.5f, t0 + 17 + k * 9, ty - 4.5f, night ? rgb(255, 226, 160) : lit(rgb(90, 110, 140), p, 0.18f), 1); }
    /* department store */
    tower(-26, 64, H - 72, H + 2, rgb(238, 228, 206), rgb(110, 150, 190), night, p, 0.06f, 620);
    fillRect(-26, H - 76, 64, H - 70, lit(rgb(230, 120, 60), p, 0.06f), 1); fillRect(-20, H - 62, 58, H - 56, lit(rgb(250, 240, 220), p, 0.06f), 1);
    fillRect(-26, H - 10, 64, H - 8, lit(rgb(210, 70, 60), p, 0.06f), 1);
    for (int k = 0; k < 6; k++) quadC(-26 + k * 15, H - 8, -12 + k * 15, H - 8, -14 + k * 15, H - 4, -24 + k * 15, H - 4, lit(k & 1 ? rgb(250, 250, 250) : rgb(210, 70, 60), p, 0.06f), 1);   /* awning */
    radioTower(130, H + 2, night, p, 0.05f);
    tower(196, 300, H - 46, H + 2, rgb(214, 218, 226), rgb(90, 130, 180), night, p, 0.06f, 640);
    hiFore(H, 1, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE) {
        fountain(128, H + 30, 16, p, tod, seed + 670);
        bench(44, H + 22, p, 0.03f); bench(214, H + 22, p, 0.03f);
        for (int k = 0; k < 4; k++) streetLamp(20 + k * 72, H + 20 + (k & 1) * 4, 22, night, p, 0.04f);
        for (int s = 0; s < 2; s++) { const float px = s ? 230 : 26, py = 160;   /* planters with flowers */
            matRect(px - 22, py - 6, px + 22, py + 4, rgb(190, 180, 166), 2, p, 0, 650 + s);
            hiCrowns(px - 20, px + 20, py - 9, 2, 4, 5, 5, rgb(70, 136, 70), 0, p, seed + 660 + s);
            for (int i = 0; i < 22; i++) blob(px - 19 + rnd2(i, 1, seed + s) * 38, py - 12 + rnd2(i, 2, seed + s) * 6, 1.2f, 1.1f, lit(i % 3 ? rgb(250, 200, 60) : rgb(240, 90, 90), p, 0), 1, 0.6f); }
        frameTree(-10, 192, 24, rgb(70, 136, 76), p, seed + 680); frameTree(268, 192, 24, rgb(64, 128, 72), p, seed + 681);
    }
    hiNight(night);
}

static void lighthouse(float cx, float yb, float h, int night, int tod, const Tod *p, float hz) {
    const float yt = yb - h;
    for (int y = (int)yt; y < (int)yb; y++) {
        const float t = (y - yt) / h, half = 7 + t * 6;
        for (int x = (int)(cx - half - 1); x <= (int)(cx + half + 1); x++) {
            const float e = half - fabsf(x - cx); if (e <= 0) continue;
            const float u = (x - cx) / half; RGB c = shade(rgb(246, 242, 232), 1.02f - (u + 1) * 0.16f);
            if (((int)(t * 7) == 2 || (int)(t * 7) == 4) && fabsf(u) < 0.25f) c = lit(rgb(60, 90, 120), p, hz);
            blend(x, y, lit(c, p, hz), clampf(e, 0, 1)); }
    }
    fillRect(cx - 10, yt - 2, cx + 10, yt + 1, lit(rgb(70, 90, 80), p, hz), 1);   /* gallery */
    for (float x = cx - 10; x <= cx + 10; x += 2) fillRect(x, yt - 5, x + 0.5f, yt - 2, lit(rgb(60, 70, 70), p, hz), 1);
    fillRect(cx - 10, yt - 5.5f, cx + 10, yt - 4.8f, lit(rgb(60, 70, 70), p, hz), 1);
    fillRect(cx - 6, yt - 14, cx + 6, yt - 2, night ? rgb(255, 240, 170) : lit(rgb(170, 210, 230), p, hz), 1);
    for (float x = cx - 6; x <= cx + 6; x += 4) fillRect(x, yt - 14, x + 0.8f, yt - 2, lit(rgb(60, 70, 70), p, hz), 1);
    quadC(cx - 8, yt - 14, cx + 8, yt - 14, cx + 1, yt - 22, cx - 1, yt - 22, lit(rgb(70, 100, 86), p, hz), 1);
    blob(cx, yt - 23, 1.4f, 1.4f, lit(rgb(200, 170, 80), p, hz), 1, 0.5f);
    if (night || tod == 2) { for (int k = 0; k < 2; k++) { const float dir = k ? 1 : -1;
        for (int i = 0; i < 120; i++) { const float x = cx + dir * i, half = 2 + i * 0.12f;
            for (int y = (int)(yt - 8 - half); y <= (int)(yt - 8 + half); y++) blend((int)x, y, rgb(255, 240, 190), (night ? 0.22f : 0.1f) * (1 - i / 120.0f) * (1 - fabsf(y - (yt - 8)) / (half + 1))); } } }
}
static void ship(float x0, float wl, float w, int night, const Tod *p, float hz) {   /* a white passenger liner */
    const float h = w * 0.16f;
    quadC(x0, wl - h, x0 + w, wl - h, x0 + w - w * 0.06f, wl, x0 + w * 0.04f, wl, lit(rgb(244, 244, 244), p, hz), 1);
    quadC(x0 - 6, wl - h - 2, x0 + 2, wl - h - 2, x0 + w * 0.04f, wl, x0, wl, lit(rgb(236, 236, 236), p, hz), 1);
    fillRect(x0 + w * 0.04f, wl - 3, x0 + w - w * 0.06f, wl, lit(rgb(40, 70, 130), p, hz), 1);
    for (float x = x0 + 6; x < x0 + w - 8; x += 5) blob(x, wl - h * 0.55f, 1, 1, night ? rgb(255, 220, 140) : lit(rgb(60, 80, 110), p, hz), 1, 0);
    quadC(x0 + w * 0.18f, wl - h - 10, x0 + w * 0.78f, wl - h - 10, x0 + w * 0.82f, wl - h, x0 + w * 0.14f, wl - h, lit(rgb(250, 250, 250), p, hz), 1);
    for (float x = x0 + w * 0.2f; x < x0 + w * 0.76f; x += 4) fillRect(x, wl - h - 7, x + 2.4f, wl - h - 4.5f, night ? rgb(255, 220, 140) : lit(rgb(60, 80, 110), p, hz), 1);
    quadC(x0 + w * 0.42f, wl - h - 22, x0 + w * 0.54f, wl - h - 22, x0 + w * 0.56f, wl - h - 10, x0 + w * 0.4f, wl - h - 10, lit(rgb(230, 230, 232), p, hz), 1);
    fillRect(x0 + w * 0.42f, wl - h - 22, x0 + w * 0.54f, wl - h - 18, lit(rgb(40, 90, 170), p, hz), 1);
}
static void paintOlivineHi(int kind, int tod, u32 seed) {   /* the port: the Lighthouse on its point, the liner at the pier, the harbour front */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 110;
    hiSky(p, tod, H, seed, 1);
    hiSea(70, H - 14, p, tod, seed + 9);
    hiCliff(-40, 70, 60, H - 12, rgb(150, 136, 118), 0.1f, p, seed + 20);
    hiCrowns(-30, 56, 60, 3, 4, 6, 7, rgb(86, 140, 86), 0.1f, p, seed + 21);
    lighthouse(26, 62, 58, night, tod, p, 0.08f);
    ship(150, H - 16, 150, night, p, 0.1f);
    /* pier and harbour wall */
    matRect(PX0, H - 14, PX1, H - 8, rgb(170, 164, 152), 2, p, 0.05f, 701);
    for (int k = 0; k < 9; k++) { const float x = PX0 + 14 + k * 38; matRect(x - 2, H - 18, x + 2, H - 13, rgb(70, 70, 76), 1, p, 0.05f, 710 + k); }
    hiHouse(64, 116, H - 8, 22, rgb(246, 240, 228), rgb(210, 90, 70), night, p, 0.05f, 720);
    hiFore(H - 8, 1, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE && kind != K_SAND) {
        for (int k = 0; k < 3; k++) streetLamp(40 + k * 100, H + 6 + (k & 1) * 6, 22, night, p, 0.04f);
        for (int i = 0; i < 3; i++) { const float cx = 210 + i * 24, cy = H + 10;   /* crates */
            matRect(cx - 8, cy - 9, cx + 8, cy, rgb(176, 130, 86), 0, p, 0.03f, 730 + i); shadowEll(cx + 6, cy + 1, 9, 1.6f, 0.5f); }
        ropeCoil(70, H + 30, p); ropeCoil(190, H + 40, p);
        bench(150, H + 40, p, 0.02f);
        frameTree(-8, 192, 22, rgb(74, 138, 80), p, seed + 740); frameTree(266, 192, 22, rgb(66, 130, 74), p, seed + 741);
    }
    if (!night) for (int i = 0; i < 5; i++) { const float gx = 60 + rnd2(i, 1, seed) * 160, gy = 20 + rnd2(i, 2, seed) * 30, w = 3 + rnd2(i, 3, seed) * 2;   /* gulls */
        lineAA(gx - w, gy - 1, gx, gy + 0.6f, 0.6f, lit(rgb(250, 250, 250), p, 0.1f), 1); lineAA(gx, gy + 0.6f, gx + w, gy - 1, 0.6f, lit(rgb(230, 230, 236), p, 0.1f), 1); }
    hiNight(night);
}

static void maple(float x, float yb, float r, const Tod *p, float hz, u32 sd) {
    fillRect(x - 1.4f, yb - r, x + 1.4f, yb, lit(rgb(90, 60, 44), p, hz), 1);
    static const RGB m[3] = { { 0.86f, 0.3f, 0.18f }, { 0.94f, 0.55f, 0.2f }, { 0.92f, 0.76f, 0.26f } };
    crown(x, yb - r * 1.6f, r, m[sd % 3], p, hz, sd); crown(x - r * 0.6f, yb - r * 1.2f, r * 0.7f, m[(sd + 1) % 3], p, hz, sd + 1);
    shadowEll(x + r * 0.4f, yb + 0.5f, r * 0.9f, 1.6f, 0.5f);
}
static void paintEcruteakHi(int kind, int tod, u32 seed) {   /* the old town: Bell Tower on its hill, the Burned Tower, red maples, tile roofs */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 108;
    hiSky(p, tod, H, seed, 3);
    hiRidge(H, 78, 22, 0.012f, rgb(130, 140, 176), 0.1f, 0.55f, p, seed + 7);
    hiRidge(H, 88, 14, 0.02f, rgb(150, 110, 80), 0.15f, 0.35f, p, seed + 8);
    for (int i = 0; i < 40; i++) crown(PX0 + i * 8.4f + rnd2(i, 1, seed) * 5, 84 + rnd2(i, 2, seed) * 6, 6 + rnd2(i, 3, seed) * 4, i % 3 ? rgb(200, 90, 50) : rgb(220, 160, 60), p, 0.3f, seed + i);
    {   static const float th[5] = { 16, 13, 11, 9.5f, 8 }, tw[5] = { 20, 17, 14.5f, 12, 10 }, rw[5] = { 32, 28, 24, 20, 17 };   /* Bell Tower */
        hiPagoda(150, H - 18, 5, th, tw, rw, rgb(150, 70, 48), rgb(70, 86, 84), rgb(214, 176, 80), 0, night, p, 0.1f, 801); }
    {   static const float th[2] = { 18, 14 }, tw[2] = { 24, 20 }, rw[2] = { 36, 30 };   /* Burned Tower */
        hiPagoda(40, H - 2, 2, th, tw, rw, rgb(60, 44, 36), rgb(50, 50, 54), rgb(80, 60, 40), 1, night, p, 0.08f, 802);
        for (int i = 0; i < 6; i++) blob(40 + i * 3 + sinf(i) * 2, H - 40 - i * 7, 3 + i, 2.5f + i * 0.7f, lit(rgb(150, 146, 146), p, 0.3f), 0.3f - i * 0.04f, 0.2f); }
    hiTownHouse(196, 284, H + 2, 24, rgb(70, 72, 84), night, p, 0.05f, 803);
    hiTownHouse(72, 112, H + 4, 20, rgb(70, 72, 84), night, p, 0.05f, 804);
    maple(-18, H + 6, 12, p, 0.04f, 810); maple(124, H + 6, 9, p, 0.05f, 811); maple(186, H + 8, 10, p, 0.04f, 812);
    hiFore(H, 5, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE) {
        hiPath(H + 6, 128, 0, 8, 36, rgb(196, 176, 140), p, seed + 13);
        toro(96, H + 30, 1.0f, night, p, 0.04f); toro(160, H + 30, 1.0f, night, p, 0.04f);
        groundDots(H + 6, 260, rgb(220, 80, 40), rgb(240, 180, 60), 2.2f, p, seed + 32);
        hiBlades(H, 160, rgb(150, 160, 80), p, seed + 15);
        for (int i = 0; i < 7; i++) { crown(PX0 + 6 + i * 9, 186 - (i % 3) * 5, 12 + (i % 2) * 4, i & 1 ? rgb(200, 90, 50) : rgb(220, 150, 60), p, 0, seed + 200 + i); crown(PX1 - 6 - i * 9, 188 - (i % 3) * 5, 12 + (i & 1) * 4, i & 1 ? rgb(214, 120, 50) : rgb(190, 70, 46), p, 0, seed + 220 + i); }
    }
    if (!night) leavesWind(30, rgb(220, 80, 40), rgb(240, 170, 60), p, seed + 16);
    hiNight(night);
}

static void paintMahoganyHi(int kind, int tod, u32 seed) {   /* mountain town: snowy peaks, pine woods, dark roofs */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 106;
    hiSky(p, tod, H, seed, 3);
    hiMountain(40, H - 8, 80, 110, rgb(130, 130, 150), 58, 0.35f, p, seed + 7);
    hiMountain(230, H - 8, 92, 120, rgb(124, 124, 146), 52, 0.3f, p, seed + 8);
    hiMountain(128, H - 6, 50, 90, rgb(116, 120, 132), 70, 0.4f, p, seed + 9);
    hiPines(PX0, PX1, 98, 24, 40, 9, rgb(40, 80, 62), 0.25f, p, seed + 10);
    hiTownHouse(-24, 52, H + 2, 24, rgb(56, 56, 68), night, p, 0.05f, 901);
    hiTownHouse(170, 244, H + 2, 24, rgb(56, 56, 68), night, p, 0.05f, 902);
    hiCentre(78, 140, H + 4, 24, 0, night, p, 0.05f, 903);
    hiPines(244, PX1, H + 6, 34, 46, 14, rgb(36, 76, 58), 0.05f, p, seed + 11);
    hiFore(H, 0, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE) {
        hiPath(H + 4, 112, 20, 8, 40, rgb(190, 170, 130), p, seed + 13);
        static const RGB fl[3] = { { 1, 1, 1 }, { 0.7f, 0.6f, 0.95f }, { 0.98f, 0.9f, 0.4f } };
        hiFlowers(H, 1500, fl, 3, 28, 0.47f, p, seed + 14); hiBlades(H, 300, rgb(90, 156, 74), p, seed + 15);
        conifer(14, 186, 70, rgb(40, 84, 62), p, 0, seed + 18); conifer(250, 190, 64, rgb(38, 80, 60), p, 0, seed + 19);
        hiBushes(rgb(52, 110, 62), p, seed);
    }
    hiNight(night);
}

static void paintLakeOfRageHi(int kind, int tod, u32 seed) {   /* the great lake in the hills, pines all round */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 80;
    const int onLake = kind == K_WATER || kind == K_LAKE;
    hiSky(p, tod, H, seed, 2);
    hiMountain(60, H, 46, 120, rgb(120, 132, 150), 30, 0.45f, p, seed + 7);
    hiMountain(220, H, 40, 110, rgb(116, 128, 146), 36, 0.5f, p, seed + 8);
    hiPines(PX0, PX1, H + 2, 14, 24, 6, rgb(44, 86, 66), 0.35f, p, seed + 9);
    const float shore = onLake ? 192 : 140;
    for (int y = (int)H + 2; y < (int)shore; y++) for (int x = PX0; x < PX1; x++) put(x, y, mulc(rgb(60, 110, 150), p->tint));
    hiMirror(H + 2, shore, PX0, PX1, rgb(50, 100, 140), 0.25f, p, seed + 10);
    for (int y = (int)H + 2; y < (int)H + 6; y++) for (int x = PX0; x < PX1; x++) blend(x, y, mulc(rgb(230, 236, 240), p->tint), 0.25f);   /* mist on the water */
    if (!onLake) {
        hiGround(shore, 0, p, seed);
        for (int x = PX0; x < PX1; x++) blend(x, (int)(shore + 1.2f * sinf(x * 0.08f)), mulc(rgb(220, 230, 236), p->tint), 0.6f);
        for (int i = 0; i < 80; i++) { const float x = PX0 + rnd2(i, 1, seed + 20) * PW, y = shore + rnd2(i, 2, seed + 20) * 6, l = 8 + rnd2(i, 3, seed + 20) * 10;   /* reeds */
            lineAA(x, y, x + (rnd2(i, 4, seed + 20) - 0.5f) * 3, y - l, 0.7f, lit(rgb(110, 140, 70), p, 0.04f), 1);
            if (i % 4 == 0) blob(x + 0.5f, y - l, 0.9f, 2, lit(rgb(110, 76, 50), p, 0.04f), 1, 0.4f); }
        static const RGB fl[3] = { { 1, 1, 1 }, { 0.98f, 0.88f, 0.36f }, { 0.6f, 0.7f, 1.0f } };
        hiFlowers(shore + 4, 1200, fl, 3, 28, 0.48f, p, seed + 14);
        hiBlades(shore, 220, rgb(96, 164, 74), p, seed + 15); conifer(4, 190, 76, rgb(40, 84, 62), p, 0, seed + 18); hiBushes(rgb(60, 120, 66), p, seed);
    }
    hiNight(night);
}

static void paintBlackthornHi(int kind, int tod, u32 seed) {   /* the dragon city under grey cliffs: the gym hall, a waterfall, pines */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 106;
    hiSky(p, tod, H, seed, 3);
    hiMountain(128, H - 20, 70, 200, rgb(120, 120, 136), 40, 0.45f, p, seed + 6);
    hiPines(PX0, PX1, H - 2, 18, 28, 8, rgb(44, 84, 66), 0.3f, p, seed + 5);
    hiCliff(PX0, 70, 18, H, rgb(126, 122, 130), 0.06f, p, seed + 20);
    hiCliff(190, PX1, 10, H, rgb(122, 118, 128), 0.06f, p, seed + 21);
    hiFalls(40, 24, H - 4, 6, p, seed + 22);
    hiPines(PX0, 60, 30, 14, 22, 10, rgb(44, 86, 66), 0.06f, p, seed + 23); hiPines(196, PX1, 24, 14, 22, 10, rgb(44, 86, 66), 0.06f, p, seed + 24);
    {   const float x0 = 98, x1 = 224, yb = H + 2, yt = H - 30;   /* the gym: stone base, dark wooden hall, deep tile roof */
        shadowEll(x1 + 6, yb + 2, 26, 3, 0.55f);
        matRect(x0, yb - 10, x1, yb, rgb(150, 146, 140), 2, p, 0.05f, 1001);
        matRect(x0 + 4, yt, x1 - 4, yb - 10, rgb(110, 70, 50), 0, p, 0.05f, 1002);
        for (int k = 0; k <= 8; k++) fillRect(x0 + 4 + k * (x1 - x0 - 8) / 8 - 1, yt, x0 + 5 + k * (x1 - x0 - 8) / 8, yb - 10, lit(rgb(60, 36, 26), p, 0.05f), 1);
        fillRect(150, yb - 22, 172, yb - 10, lit(rgb(40, 28, 22), p, 0.05f), 1);
        eaveShade(x0 + 4, x1 - 4, yt, 4);
        tileRoof((x0 + x1) * 0.5f, yt - 22, 30, yt + 3, (x1 - x0) * 0.5f + 10, 6, rgb(50, 54, 70), p, 0.05f);
        toro(x0 - 4, yb, 1.0f, night, p, 0.05f); toro(x1 + 4, yb, 1.0f, night, p, 0.05f); }
    hiTownHouse(-24, 50, H + 3, 22, rgb(60, 62, 76), night, p, 0.05f, 1003);
    hiFore(H, 2, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE) {
        hiPath(H + 2, 162, -30, 10, 44, rgb(176, 166, 150), p, seed + 13);
        for (int i = 0; i < 26; i++) { const float d = rnd2(i, 1, seed + 30), x = PX0 + rnd2(i, 2, seed + 30) * PW, y = H + 8 + d * 80; if (fabsf(x - 128) < 40) continue;
            shadowEll(x + 2, y + 1, 2 + d * 5, 1 + d, 0.5f); blob(x, y, 1.5f + d * 5, 1 + d * 2.5f, lit(rgb(140, 136, 130), p, 0.04f), 1, 0.7f); }
        hiBlades(H, 200, rgb(100, 156, 80), p, seed + 15); hiBushes(rgb(58, 112, 64), p, seed);
    }
    hiNight(night);
}

static void paintMtSilverHi(int kind, int tod, u32 seed) {   /* the great mountain at the edge of Johto and Kanto */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 112;
    hiSky(p, tod, H, seed, 0);
    hiMountain(128, H - 10, 96, 200, rgb(118, 116, 128), 60, 0.2f, p, seed + 7);
    hiMountain(-10, H - 6, 52, 90, rgb(110, 110, 124), 70, 0.35f, p, seed + 8);
    hiMountain(270, H - 6, 58, 90, rgb(110, 110, 124), 66, 0.35f, p, seed + 9);
    for (int y = 50; y < (int)H; y++) for (int x = PX0; x < PX1; x++) { const float m = fbm(x * 0.02f, y * 0.08f, seed + 10, 3);   /* cloud bands across the slopes */
        blend(x, y, mulc(rgb(240, 244, 250), p->tint), clampf((m - 0.48f) * 2.2f, 0, 1) * 0.6f * (1 - fabsf((float)(y - 80)) / 34.0f)); }
    hiPines(PX0, PX1, H, 16, 26, 8, rgb(40, 76, 62), 0.3f, p, seed + 11);
    hiFore(H, 3, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE) {
        for (int i = 0; i < 18; i++) { const float d = rnd2(i, 1, seed + 30), x = PX0 + rnd2(i, 2, seed + 30) * PW, y = H + 6 + d * 80;   /* rock showing through */
            blob(x, y, 6 + d * 16, 1.5f + d * 3, lit(rgb(170, 166, 168), p, 0.05f), 0.3f, 0.2f); }
        for (int i = 0; i < 26; i++) { const float d = rnd2(i, 3, seed + 31), x = PX0 + rnd2(i, 4, seed + 31) * PW, y = H + 8 + d * 80; if (fabsf(x - 128) < 40) continue;
            shadowEll(x + 2, y + 1, 2 + d * 5, 1 + d, 0.5f); blob(x, y, 1.5f + d * 5, 1 + d * 2.5f, lit(rgb(120, 116, 120), p, 0.04f), 1, 0.7f); blob(x - d, y - 1.2f * d - 0.5f, 1 + d * 3, 0.6f + d, lit(rgb(246, 248, 255), p, 0), 1, 0.3f); }
    }
    for (int i = 0; i < 140; i++) { const int x = PX0 + (int)(rnd2(i, 1, seed + 40) * PW), y = (int)(rnd2(i, 2, seed + 40) * 192); blend(x, y, rgb(255, 255, 255), 0.75f); blend(x + 1, y, rgb(255, 255, 255), 0.4f); }   /* snow in the air */
    hiNight(night);
}

static void palm(float x, float yb, float h, float lean, const Tod *p, float hz, u32 sd) {
    for (int i = 0; i < (int)h; i++) { const float t = i / h, cx = x + lean * t * t * h * 0.3f, w = 2.2f - t * 0.8f;
        fillRect(cx - w, yb - i - 1, cx + w, yb - i, lit(shade(rgb(150, 116, 80), (i % 4 == 0) ? 0.8f : 1.0f - (cx - x) * 0.0f), p, hz), 1); }
    const float tx = x + lean * h * 0.3f, ty = yb - h;
    for (int k = 0; k < 7; k++) { const float a = -2.9f + k * 0.48f + (rnd2(k, 1, sd) - 0.5f) * 0.3f, L = h * (0.42f + rnd2(k, 2, sd) * 0.15f);
        for (int s = 0; s < 14; s++) { const float t = s / 13.0f, px = tx + cosf(a) * L * t, py = ty + sinf(a) * L * t + t * t * L * 0.45f;
            lineAA(px, py, px + cosf(a + 1.4f) * 3 * (1 - t * 0.6f), py + 3 * (1 - t * 0.4f), 0.7f, lit(k & 1 ? rgb(70, 140, 70) : rgb(56, 122, 60), p, hz), 1);
            lineAA(px, py, px + cosf(a - 1.4f) * 3 * (1 - t * 0.6f), py + 3 * (1 - t * 0.4f), 0.7f, lit(k & 1 ? rgb(60, 128, 62) : rgb(48, 108, 54), p, hz), 1); } }
    blob(tx, ty + 1, 2.4f, 2, lit(rgb(110, 80, 50), p, hz), 1, 0.5f);
    shadowEll(x + 6, yb + 0.5f, 10, 1.6f, 0.5f);
}
static void smokeHi(float x, float y, int n, float grow, const Tod *p, u32 sd) {
    for (int i = 0; i < n; i++) blob(x + i * 2.0f + sinf(i * 0.9f + sd) * 3, y - i * 5, 3 + i * grow, 2.5f + i * grow * 0.8f, lit(rgb(196, 192, 192), p, 0.2f), 0.5f - i * 0.4f / n, 0.3f);
}
static void bigBlock(float x0, float x1, float yt, float yb, RGB wall, RGB band, int night, const Tod *p, float hz, u32 sd) {   /* a big modern building with window rows and a top band */
    shadowEll(x1 + 6, yb + 1.5f, (x1 - x0) * 0.25f, 2.5f, 0.5f);
    matRect(x0, yt, x1, yb, wall, 1, p, hz, sd);
    for (float y = yt + 8; y < yb - 12; y += 8) for (float x = x0 + 4; x < x1 - 6; x += 7) hiWindow(x, y, 4.5f, 5, shade(wall, 0.8f), night, p, hz, sd + (int)(x * 7 + y));
    fillRect(x0 - 1, yt, x1 + 1, yt + 4, lit(band, p, hz), 1); fillRect(x0 - 2, yt - 1.5f, x1 + 2, yt, lit(shade(wall, 0.75f), p, hz), 1);
    const float dc = (x0 + x1) * 0.5f; fillRect(dc - 7, yb - 11, dc + 7, yb, lit(rgb(110, 160, 200), p, hz), 1); fillRect(dc - 0.4f, yb - 11, dc + 0.4f, yb, lit(rgb(220, 224, 230), p, hz), 1);
    fillRect(dc - 9, yb - 12.5f, dc + 9, yb - 11, lit(band, p, hz), 1);
}

static void paintPalletHi(int kind, int tod, u32 seed) {   /* a small quiet town: the professor's lab on its rise, two homes, the sea to the south */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 104;
    hiSky(p, tod, H, seed, 2);
    hiRidge(H, 84, 12, 0.014f, rgb(120, 146, 186), 0.1f, 0.55f, p, seed + 7);
    hiCrowns(PX0, PX1, 92, 4, 7, 11, 8, rgb(84, 140, 96), 0.3f, p, seed + 10);
    {   const float x0 = 120, x1 = 236, yb = H, yt = H - 26;   /* the lab: wide, white, a dark green roof, a weather vane */
        shadowEll(x1 + 8, yb + 2, 28, 3, 0.55f);
        matRect(x0, yt, x1, yb, rgb(246, 244, 238), 1, p, 0.06f, 1101);
        fillRect(x0, yb - 3, x1, yb, lit(rgb(170, 160, 150), p, 0.06f), 1);
        for (int k = 0; k < 6; k++) if (k != 3) hiWindow(x0 + 7 + k * 18, yt + 8, 10, 8, rgb(200, 204, 212), night, p, 0.06f, 1110 + k);
        fillRect(x0 + 58, yb - 14, x0 + 72, yb, lit(rgb(110, 150, 190), p, 0.06f), 1);
        eaveShade(x0, x1, yt, 3);
        hiShingleRoof((x0 + x1) * 0.5f, yt - 14, 46, yt + 1.5f, (x1 - x0) * 0.5f + 4, rgb(70, 120, 92), p, 0.06f);
        fillRect(x0 + 24, yt - 22, x0 + 25, yt - 10, lit(rgb(80, 80, 90), p, 0.06f), 1);
        lineAA(x0 + 20, yt - 20, x0 + 29, yt - 20, 0.6f, lit(rgb(80, 80, 90), p, 0.06f), 1); quadC(x0 + 25, yt - 24, x0 + 30, yt - 22, x0 + 25, yt - 21, x0 + 25, yt - 21, lit(rgb(200, 70, 60), p, 0.06f), 1); }
    hiHouse(-26, 30, H + 4, 22, rgb(246, 238, 220), rgb(200, 82, 66), night, p, 0.06f, 1120);
    hiHouse(36, 96, H + 4, 22, rgb(240, 236, 226), rgb(200, 82, 66), night, p, 0.06f, 1121);
    hiCrowns(98, 122, H - 2, 3, 6, 9, 8, rgb(70, 132, 76), 0.08f, p, seed + 12);
    hiFore(H, 0, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE) {
        hiPath(H + 4, 66, 50, 6, 40, rgb(206, 184, 140), p, seed + 13);
        fencePicket(-32, 30, H + 12, 7, p, 0.04f); fencePicket(110, 250, H + 8, 6, p, 0.06f);
        for (int r = 0; r < 3; r++) for (int i = 0; i < 9; i++) { const float fx = 180 + i * 9 + r * 4, fy = H + 24 + r * 7;   /* the garden rows by the lab */
            blob(fx, fy, 3, 1.6f, lit(rgb(74, 140, 70), p, 0), 1, 0.5f); blob(fx, fy - 1.4f, 1.3f, 1.2f, lit(r == 1 ? rgb(250, 210, 70) : rgb(240, 90, 110), p, 0), 1, 0.6f); }
        static const RGB fl[3] = { { 1, 1, 1 }, { 0.98f, 0.84f, 0.3f }, { 0.94f, 0.42f, 0.4f } };
        hiFlowers(H, 1500, fl, 3, 26, 0.47f, p, seed + 14); hiBlades(H, 300, rgb(96, 168, 74), p, seed + 15);
        frameTree(266, 186, 24, rgb(70, 136, 76), p, seed + 17); hiBushes(rgb(70, 132, 70), p, seed);
    }
    hiNight(night);
}

static void paintViridianHi(int kind, int tod, u32 seed) {   /* green town at the edge of the forest: the centre, the shop, the gym, tall trees */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 104;
    hiSky(p, tod, H, seed, 3);
    hiCrowns(PX0, PX1, 78, 6, 12, 18, 10, rgb(50, 110, 64), 0.25f, p, seed + 8);
    hiCrowns(PX0, PX1, 88, 5, 10, 14, 10, rgb(60, 124, 70), 0.15f, p, seed + 9);
    hiCentre(70, 130, H + 2, 24, 0, night, p, 0.05f, 1201);
    hiCentre(142, 188, H + 2, 20, 1, night, p, 0.05f, 1202);
    {   const float x0 = 200, x1 = 290, yb = H + 2, yt = H - 24;   /* the gym: plain big hall, green roof */
        shadowEll(x1, yb + 2, 20, 3, 0.5f); matRect(x0, yt, x1, yb, rgb(226, 220, 200), 2, p, 0.05f, 1203);
        fillRect(x0 + 18, yb - 13, x0 + 32, yb, lit(rgb(60, 60, 70), p, 0.05f), 1);
        eaveShade(x0, x1, yt, 3); tileRoof((x0 + x1) * 0.5f, yt - 14, 30, yt + 2, (x1 - x0) * 0.5f + 5, 3, rgb(70, 116, 80), p, 0.05f); }
    hiHouse(-24, 60, H + 3, 22, rgb(242, 236, 222), rgb(200, 90, 66), night, p, 0.05f, 1204);
    hiFore(H, 0, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE) {
        pondEll(62, H + 26, 40, 11, H, p, seed + 20);
        hiPath(H + 2, 112, 60, 8, 40, rgb(206, 184, 140), p, seed + 13);
        static const RGB fl[3] = { { 1, 1, 1 }, { 0.98f, 0.84f, 0.3f }, { 0.6f, 0.7f, 1.0f } };
        hiFlowers(H, 1300, fl, 3, 26, 0.48f, p, seed + 14); hiBlades(H, 320, rgb(92, 166, 74), p, seed + 15);
        frameTree(-8, 188, 28, rgb(56, 120, 66), p, seed + 17); frameTree(270, 190, 26, rgb(60, 124, 70), p, seed + 18); hiBushes(rgb(62, 124, 66), p, seed);
    }
    hiNight(night);
}

static void museum(float x0, float x1, float yb, float h, const Tod *p, float hz, u32 sd) {   /* stone hall with columns and a low dome */
    const float yt = yb - h, cx = (x0 + x1) * 0.5f;
    shadowEll(x1 + 6, yb + 2, (x1 - x0) * 0.3f, 3, 0.55f);
    matRect(x0, yt, x1, yb, rgb(200, 192, 176), 2, p, hz, sd);
    for (int k = 0; k < 4; k++) fillRect(x0, yb - k * 1.6f - 1.6f, x1 + k * 0.0f, yb - k * 1.6f, lit(shade(rgb(210, 204, 190), 1 - k * 0.04f), p, hz), 1);   /* steps */
    for (float x = x0 + 6; x < x1 - 4; x += 10) { fillRect(x, yt + 8, x + 4, yb - 6, lit(rgb(236, 232, 222), p, hz), 1); fillRect(x + 3, yt + 8, x + 4, yb - 6, lit(rgb(190, 184, 172), p, hz), 1); }
    fillRect(x0 - 2, yt + 4, x1 + 2, yt + 8, lit(rgb(220, 214, 202), p, hz), 1);
    quadC(x0 - 4, yt + 4, x1 + 4, yt + 4, cx + 10, yt - 8, cx - 10, yt - 8, lit(rgb(206, 200, 188), p, hz), 1);
    for (int y = (int)(yt - 22); y < (int)(yt - 6); y++) for (int x = (int)(cx - 18); x <= (int)(cx + 18); x++) {
        const float dx = (x - cx) / 18, dy = (y - (yt - 6)) / 16; if (dx * dx + dy * dy > 1) continue;
        blend(x, y, lit(shade(rgb(110, 140, 130), 0.75f + 0.4f * clampf(-dx * 0.7f - dy * 0.3f, 0, 1)), p, hz), 1); }
}
static void paintPewterHi(int kind, int tod, u32 seed) {   /* a stone-grey town under rocky mountains: the museum, boulders */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 106;
    hiSky(p, tod, H, seed, 1);
    hiMountain(40, H - 6, 70, 130, rgb(150, 140, 128), 0, 0.3f, p, seed + 7);
    hiMountain(220, H - 6, 80, 140, rgb(144, 134, 124), 0, 0.28f, p, seed + 8);
    hiPines(PX0, PX1, H - 2, 16, 26, 10, rgb(50, 90, 66), 0.25f, p, seed + 9);
    museum(100, 200, H + 4, 30, p, 0.05f, 1301);
    hiHouse(-24, 40, H + 3, 22, rgb(232, 226, 212), rgb(130, 120, 110), night, p, 0.05f, 1302);
    hiHouse(214, 290, H + 3, 22, rgb(232, 226, 212), rgb(150, 100, 80), night, p, 0.05f, 1303);
    hiFore(H, 2, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE) {
        hiPath(H + 4, 150, 0, 10, 46, rgb(196, 186, 170), p, seed + 13);
        for (int i = 0; i < 6; i++) { const float bx = i < 3 ? 10 + i * 26 : 190 + (i - 3) * 28, by = H + 24 + (i % 3) * 14, r = 6 + (i % 3) * 3;   /* boulders */
            shadowEll(bx + r * 0.6f, by + 1, r * 1.2f, r * 0.25f, 0.55f);
            blob(bx, by - r * 0.6f, r * 1.2f, r * 0.8f, lit(rgb(150, 142, 132), p, 0.02f), 1, 0.9f);
            blob(bx - r * 0.3f, by - r, r * 0.5f, r * 0.25f, lit(rgb(200, 194, 186), p, 0.02f), 0.6f, 0); }
        hiBlades(H, 220, rgb(110, 150, 84), p, seed + 15);
        conifer(-4, 190, 70, rgb(44, 86, 62), p, 0, seed + 17); hiBushes(rgb(64, 110, 66), p, seed);
    }
    hiNight(night);
}

static void bridge(float x0, float x1, float y, const Tod *p, float hz) {   /* a long wooden bridge seen from the side */
    fillRect(x0, y, x1, y + 3, lit(rgb(170, 120, 76), p, hz), 1); fillRect(x0, y + 3, x1, y + 4, lit(rgb(110, 76, 50), p, hz), 1);
    for (float x = x0 + 4; x < x1; x += 16) fillRect(x, y + 4, x + 2.5f, y + 18, lit(rgb(120, 86, 58), p, hz), 1);
    fillRect(x0, y - 5, x1, y - 4, lit(rgb(196, 150, 100), p, hz), 1);
    for (float x = x0; x < x1; x += 6) fillRect(x, y - 5, x + 1, y, lit(rgb(170, 124, 80), p, hz), 1);
}
static void paintCeruleanHi(int kind, int tod, u32 seed) {   /* a blue city by the river and the long bridge to the north */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 104;
    hiSky(p, tod, H, seed, 2);
    hiRidge(H, 74, 18, 0.012f, rgb(120, 146, 186), 0.1f, 0.55f, p, seed + 7);
    hiCrowns(PX0, PX1, 80, 5, 8, 12, 9, rgb(70, 130, 86), 0.3f, p, seed + 8);
    hiSea(84, H, p, tod, seed + 9);
    bridge(PX0, PX1, 84, p, 0.15f);
    hiHouse(-30, 22, H + 3, 22, rgb(240, 238, 230), rgb(60, 110, 196), night, p, 0.05f, 1401);
    hiCentre(26, 84, H + 2, 22, 0, night, p, 0.05f, 1402);
    {   const float x0 = 176, x1 = 262, yb = H + 2, yt = H - 22;   /* the gym: blue, a wave mark */
        shadowEll(x1 + 4, yb + 2, 20, 3, 0.5f); matRect(x0, yt, x1, yb, rgb(230, 236, 244), 1, p, 0.05f, 1403);
        for (int k = 0; k < 18; k++) { const float t = k / 17.0f; blob(x0 + 26 + t * 34, yt + 10 + sinf(t * 6.28f) * 2.5f, 1.4f, 1.4f, lit(rgb(60, 120, 200), p, 0.05f), 1, 0); }
        fillRect(x0 + 36, yb - 12, x0 + 50, yb, lit(rgb(110, 150, 200), p, 0.05f), 1);
        eaveShade(x0, x1, yt, 3); hiShingleRoof((x0 + x1) * 0.5f, yt - 12, 30, yt + 1.5f, (x1 - x0) * 0.5f + 4, rgb(60, 104, 180), p, 0.05f); }
    hiCrowns(86, 108, H - 2, 3, 6, 8, 8, rgb(66, 130, 74), 0.08f, p, seed + 11); hiCrowns(152, 176, H - 2, 3, 6, 8, 8, rgb(66, 130, 74), 0.08f, p, seed + 12);
    hiFore(H, 0, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE) {
        hiPath(H + 4, 130, 0, 8, 40, rgb(206, 184, 140), p, seed + 13);
        static const RGB fl[3] = { { 1, 1, 1 }, { 0.6f, 0.7f, 1.0f }, { 0.98f, 0.84f, 0.3f } };
        hiFlowers(H, 1200, fl, 3, 26, 0.48f, p, seed + 14); hiBlades(H, 260, rgb(92, 166, 74), p, seed + 15);
        frameTree(-8, 188, 24, rgb(64, 130, 72), p, seed + 17); hiBushes(rgb(64, 126, 68), p, seed);
    }
    hiNight(night);
}

static void paintLavenderHi(int kind, int tod, u32 seed) {   /* a quiet purple town in the hills: the radio tower, small homes, a hush */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 106;
    hiSky(p, tod, H, seed, 3);
    for (int y = 0; y < (int)H; y++) for (int x = PX0; x < PX1; x++) blend(x, y, mulc(rgb(190, 170, 220), p->tint), 0.14f);
    hiMountain(60, H - 4, 50, 120, rgb(130, 120, 150), 0, 0.4f, p, seed + 7);
    hiMountain(230, H - 4, 60, 120, rgb(124, 114, 146), 0, 0.4f, p, seed + 8);
    hiPines(PX0, PX1, H - 2, 16, 26, 9, rgb(56, 84, 76), 0.25f, p, seed + 9);
    {   const float cx = 150, yb = H + 2;   /* the town's radio tower: a slim block and a tall mast */
        matRect(cx - 16, yb - 50, cx + 16, yb, rgb(210, 206, 220), 1, p, 0.06f, 1501);
        for (int r = 0; r < 5; r++) for (int c = 0; c < 3; c++) hiWindow(cx - 12 + c * 9, yb - 44 + r * 8, 5, 4.5f, rgb(170, 166, 180), night, p, 0.06f, 1510 + r * 3 + c);
        fillRect(cx - 5, yb - 10, cx + 5, yb, lit(rgb(110, 120, 170), p, 0.06f), 1);
        fillRect(cx - 18, yb - 53, cx + 18, yb - 50, lit(rgb(140, 120, 170), p, 0.06f), 1);
        for (int y = 6; y < (int)(yb - 53); y++) { const float t = (y - 6) / (yb - 59), hw = 1 + t * 5; const RGB c = ((int)(t * 8) & 1) ? rgb(240, 240, 240) : rgb(200, 60, 60);
            fillRect(cx - hw, (float)y, cx - hw + 1, (float)y + 1, lit(c, p, 0.06f), 1); fillRect(cx + hw - 1, (float)y, cx + hw, (float)y + 1, lit(shade(c, 0.85f), p, 0.06f), 1);
            if (y % 6 == 0) fillRect(cx - hw, (float)y, cx + hw, (float)y + 0.8f, lit(c, p, 0.06f), 1); }
        blob(cx, 5, night ? 2.5f : 1.2f, night ? 2.5f : 1.2f, rgb(255, 70, 60), 1, 0); }
    hiHouse(-26, 40, H + 3, 22, rgb(236, 230, 240), rgb(130, 90, 160), night, p, 0.05f, 1520);
    hiCentre(48, 110, H + 3, 22, 0, night, p, 0.05f, 1521);
    hiHouse(190, 250, H + 3, 22, rgb(236, 230, 240), rgb(120, 86, 150), night, p, 0.05f, 1522);
    hiHouse(256, 310, H + 4, 20, rgb(232, 226, 236), rgb(140, 100, 170), night, p, 0.05f, 1523);
    hiFore(H, 0, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE) {
        hiPath(H + 4, 140, -10, 8, 40, rgb(200, 184, 160), p, seed + 13);
        static const RGB fl[3] = { { 0.75f, 0.6f, 0.95f }, { 0.9f, 0.86f, 1.0f }, { 0.6f, 0.5f, 0.85f } };
        hiFlowers(H, 1700, fl, 3, 26, 0.45f, p, seed + 14); hiBlades(H, 300, rgb(96, 156, 84), p, seed + 15);
        conifer(4, 190, 70, rgb(46, 80, 66), p, 0, seed + 17); conifer(262, 192, 66, rgb(44, 78, 64), p, 0, seed + 18); hiBushes(rgb(66, 112, 74), p, seed);
    }
    hiNight(night);
}

static void crane(float x, float yb, float h, const Tod *p, float hz) {   /* a harbour crane */
    const RGB c = lit(rgb(220, 120, 50), p, hz);
    fillRect(x - 2, yb - h, x + 2, yb, c, 1);
    for (float y = yb - h; y < yb; y += 6) { lineAA(x - 2, y, x + 2, y + 6, 0.5f, lit(rgb(180, 90, 40), p, hz), 1); }
    fillRect(x - 24, yb - h - 3, x + 12, yb - h, c, 1);
    lineAA(x, yb - h - 12, x - 24, yb - h - 3, 0.6f, lit(rgb(90, 90, 96), p, hz), 1); lineAA(x, yb - h - 12, x + 12, yb - h - 3, 0.6f, lit(rgb(90, 90, 96), p, hz), 1);
    fillRect(x - 1, yb - h - 12, x + 1, yb - h - 3, c, 1);
    fillRect(x - 20, yb - h, x - 19.4f, yb - h + 14, lit(rgb(60, 60, 66), p, hz), 1);
}
static void paintVermilionHi(int kind, int tod, u32 seed) {   /* the port city: the big ship at the dock, cranes, warehouses */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 110;
    hiSky(p, tod, H, seed, 2);
    hiSea(72, H - 14, p, tod, seed + 9);
    for (int i = 0; i < 3; i++) quadC(PX0 + 30 + i * 60, 74, PX0 + 70 + i * 60, 74, PX0 + 64 + i * 60, 70, PX0 + 38 + i * 60, 70, lit(rgb(140, 160, 190), p, 0.6f), 1);   /* islands far off */
    ship(110, H - 16, 170, night, p, 0.1f);
    crane(70, H - 14, 46, p, 0.1f); crane(270, H - 14, 40, p, 0.12f);
    matRect(PX0, H - 14, PX1, H - 8, rgb(170, 164, 152), 2, p, 0.05f, 1601);
    for (int k = 0; k < 9; k++) { const float x = PX0 + 14 + k * 38; matRect(x - 2, H - 18, x + 2, H - 13, rgb(70, 70, 76), 1, p, 0.05f, 1610 + k); }
    {   const float x0 = -26, x1 = 54, yb = H - 8, yt = yb - 30;   /* a warehouse */
        matRect(x0, yt, x1, yb, rgb(180, 160, 130), 0, p, 0.05f, 1620); fillRect(x0 + 20, yb - 18, x0 + 44, yb, lit(rgb(90, 80, 70), p, 0.05f), 1);
        for (float y = yb - 18; y < yb; y += 2) fillRect(x0 + 20, y, x0 + 44, y + 0.6f, lit(rgb(120, 108, 92), p, 0.05f), 1);
        quadC(x0 - 3, yt, x1 + 3, yt, x1 - 6, yt - 10, x0 + 6, yt - 10, lit(rgb(110, 120, 130), p, 0.05f), 1); }
    hiFore(H - 8, 1, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE && kind != K_SAND) {
        for (int k = 0; k < 3; k++) streetLamp(60 + k * 90, H + 8 + (k & 1) * 6, 22, night, p, 0.04f);
        for (int i = 0; i < 4; i++) { const float cx = 200 + (i & 1) * 18 + (i >> 1) * 9, cy = H + 14 - (i >> 1) * 9;   /* stacked crates */
            matRect(cx - 8, cy - 9, cx + 8, cy, rgb(176, 130, 86), 0, p, 0.03f, 1630 + i); }
        shadowEll(220, H + 15, 22, 2, 0.5f);
        ropeCoil(40, H + 36, p); ropeCoil(160, H + 46, p); bench(110, H + 30, p, 0.02f);
        frameTree(-8, 192, 22, rgb(74, 138, 80), p, seed + 740); frameTree(266, 192, 22, rgb(66, 130, 74), p, seed + 741);
    }
    if (!night) for (int i = 0; i < 5; i++) { const float gx = 40 + rnd2(i, 1, seed) * 180, gy = 18 + rnd2(i, 2, seed) * 30, w = 3 + rnd2(i, 3, seed) * 2;
        lineAA(gx - w, gy - 1, gx, gy + 0.6f, 0.6f, lit(rgb(250, 250, 250), p, 0.1f), 1); lineAA(gx, gy + 0.6f, gx + w, gy - 1, 0.6f, lit(rgb(230, 230, 236), p, 0.1f), 1); }
    hiNight(night);
}

static void paintCeladonHi(int kind, int tod, u32 seed) {   /* the city of rainbow colours: the department store, the grand mansion, gardens */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 108;
    hiSky(p, tod, H, seed, 2);
    for (int i = 0; i < 10; i++) { const float x0 = PX0 + i * 34 + rnd2(i, 1, seed) * 8, w = 18 + rnd2(i, 2, seed) * 12, h = 20 + rnd2(i, 3, seed) * 30;
        tower(x0, x0 + w, H - 10 - h, H - 6, mixc(rgb(200, 204, 214), p->haze, 0.5f), rgb(150, 170, 196), night, p, 0.45f, seed + 1700 + i); }
    bigBlock(8, 96, H - 64, H + 2, rgb(236, 232, 220), rgb(110, 170, 90), night, p, 0.06f, 1701);   /* department store */
    fillRect(18, H - 54, 86, H - 48, lit(rgb(250, 244, 230), p, 0.06f), 1);
    for (int k = 0; k < 6; k++) fillRect(22 + k * 10.5f, H - 53, 29 + k * 10.5f, H - 49, lit(rgb(240, 90 + k * 25, 60 + k * 20), p, 0.06f), 1);
    bigBlock(170, 278, H - 44, H + 2, rgb(240, 236, 228), rgb(200, 90, 90), night, p, 0.06f, 1702);   /* the mansion */
    hiCrowns(96, 170, H - 4, 4, 8, 11, 8, rgb(64, 132, 72), 0.08f, p, seed + 11);
    hiFore(H, 1, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE) {
        fountain(128, H + 28, 14, p, tod, seed + 1710);
        {   static const RGB rb[5] = { { 0.95f, 0.3f, 0.3f }, { 0.98f, 0.6f, 0.22f }, { 0.98f, 0.86f, 0.28f }, { 0.4f, 0.74f, 0.34f }, { 0.42f, 0.52f, 0.92f } };   /* rainbow flower beds */
            flowerBed(30, H + 48, 30, 9, rb, 5, p, seed + 1715); flowerBed(226, H + 48, 30, 9, rb, 5, p, seed + 1716); }
        for (int k = 0; k < 4; k++) streetLamp(20 + k * 72, H + 16 + (k & 1) * 4, 22, night, p, 0.04f);
        frameTree(-10, 192, 24, rgb(70, 136, 76), p, seed + 1720); frameTree(268, 192, 24, rgb(64, 128, 72), p, seed + 1721);
    }
    hiNight(night);
}

static void paintFuchsiaHi(int kind, int tod, u32 seed) {   /* a warm town of wood and palms by the Safari Zone gate */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 106;
    hiSky(p, tod, H, seed, 2);
    hiRidge(H, 80, 16, 0.014f, rgb(120, 150, 170), 0.1f, 0.5f, p, seed + 7);
    hiCrowns(PX0, PX1, 88, 6, 10, 15, 9, rgb(60, 130, 70), 0.25f, p, seed + 8);
    {   const float cx = 140, yb = H + 2;   /* the safari gate: a big wooden gateway with a thatch roof */
        shadowEll(cx + 30, yb + 2, 40, 3, 0.55f);
        matRect(cx - 50, yb - 28, cx + 50, yb, rgb(178, 132, 86), 0, p, 0.05f, 1801);
        fillRect(cx - 12, yb - 20, cx + 12, yb, lit(rgb(60, 44, 30), p, 0.05f), 1);
        for (int k = 0; k < 2; k++) { const float px = k ? cx + 16 : cx - 20; fillRect(px, yb - 34, px + 4, yb, lit(rgb(120, 84, 54), p, 0.05f), 1); }
        for (int y = (int)(yb - 46); y < (int)(yb - 26); y++) { const float t = (y - (yb - 46)) / 20.0f, hw = 30 + t * 30;
            for (int x = (int)(cx - hw); x <= (int)(cx + hw); x++) { const float e = hw - fabsf(x - cx); if (e <= 0) continue;
                RGB c = shade(rgb(200, 170, 100), 0.82f + 0.3f * fbm(x * 0.6f, y * 0.12f, 1805, 2) - (x > cx ? 0.12f : 0));
                blend(x, y, lit(c, p, 0.05f), clampf(e, 0, 1)); } }
        fillRect(cx - 60, yb - 27, cx + 60, yb - 25, lit(rgb(150, 116, 64), p, 0.05f), 1); }
    hiHouse(-26, 44, H + 3, 22, rgb(236, 220, 190), rgb(170, 110, 70), night, p, 0.05f, 1810);
    hiCentre(206, 266, H + 3, 22, 0, night, p, 0.05f, 1811);
    palm(56, H + 2, 40, 1.0f, p, 0.05f, 1820); palm(198, H + 4, 36, -1.0f, p, 0.05f, 1821);
    hiFore(H, 4, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE) {
        hiGround(H + 30, 0, p, seed);
        for (int x = PX0; x < PX1; x++) for (int y = (int)H + 26; y < (int)H + 34; y++) { const RGB o = get(x, y), s2 = mulc(rgb(226, 206, 160), p->tint); put(x, y, mixc(s2, o, (y - (H + 26)) / 8.0f)); }
        hiPath(H + 4, 140, 0, 10, 50, rgb(216, 196, 150), p, seed + 13);
        for (int k = 0; k < 2; k++) { const float fx0 = k ? 180 : -32, fx1 = k ? 288 : 90, fy = H + 32;   /* low wooden fences */
            for (float x = fx0; x < fx1; x += 10) { fillRect(x, fy - 7, x + 2, fy, lit(rgb(140, 100, 64), p, 0.02f), 1); shadowEll(x + 2, fy + 0.5f, 2, 0.6f, 0.5f); }
            fillRect(fx0, fy - 6, fx1, fy - 5, lit(rgb(170, 124, 80), p, 0.02f), 1); fillRect(fx0, fy - 3, fx1, fy - 2, lit(rgb(160, 116, 74), p, 0.02f), 1); }
        static const RGB fl[3] = { { 0.95f, 0.4f, 0.5f }, { 0.98f, 0.7f, 0.3f }, { 1, 1, 1 } };
        hiFlowers(H + 30, 1200, fl, 3, 26, 0.48f, p, seed + 14); hiBlades(H + 30, 240, rgb(96, 168, 74), p, seed + 15);
        palm(-4, 192, 70, 1.2f, p, 0, seed + 1830); palm(270, 192, 64, -1.2f, p, 0, seed + 1831);
    }
    hiNight(night);
}

static void paintCinnabarHi(int kind, int tod, u32 seed) {   /* the island after the eruption: the volcano smoking, the centre alone by the sea */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 108;
    hiSky(p, tod, H, seed, 1);
    hiSea(80, H, p, tod, seed + 9);
    hiMountain(150, H - 6, 70, 130, rgb(120, 96, 84), 0, 0.15f, p, seed + 7);
    for (int y = (int)(H - 76); y < (int)(H - 70); y++) for (int x = 136; x < 166; x++) blend(x, y, lit(rgb(70, 50, 44), p, 0.1f), 0.8f);   /* the crater */
    smokeHi(150, H - 80, 12, 1.4f, p, 1901);
    if (night || tod == 2) blob(150, H - 74, 14, 4, rgb(255, 120, 60), night ? 0.35f : 0.18f, 0);
    for (int i = 0; i < 5; i++) { const float lx = 120 + i * 14; for (int y = (int)(H - 64); y < (int)(H - 30 + i * 4); y++) blend((int)(lx + sinf(y * 0.2f + i) * 2), y, lit(rgb(90, 60, 50), p, 0.1f), 0.5f); }   /* old lava streaks */
    hiCentre(26, 86, H + 2, 22, 0, night, p, 0.05f, 1902);
    for (int i = 0; i < 12; i++) { const float rx = PX0 + i * 28 + rnd2(i, 1, seed) * 8;   /* black rocks at the water line */
        blob(rx, H - 1, 6 + rnd2(i, 2, seed) * 5, 3, lit(rgb(70, 64, 62), p, 0.08f), 1, 0.8f);
        for (int k = 0; k < 3; k++) blob(rx - 3 + k * 3, H - 4 - k, 2.4f, 1.4f, lit(rgb(250, 252, 255), p, 0.05f), 0.55f, 0); }
    hiFore(H, 4, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE && kind != K_SAND) {
        for (int x = PX0; x < PX1; x++) blend(x, (int)(H + 1.5f * sinf(x * 0.09f)), mulc(rgb(255, 255, 255), p->tint), 0.7f);
        for (int i = 0; i < 40; i++) { const float d = rnd2(i, 1, seed + 30), x = PX0 + rnd2(i, 2, seed + 30) * PW, y = H + 8 + d * 80; if (fabsf(x - 128) < 40) continue;
            blob(x, y, 1.5f + d * 4, 1 + d * 2, lit(rgb(80, 72, 70), p, 0.05f), 1, 0.7f); }
        palm(-6, 192, 66, 1.2f, p, 0, seed + 1910); palm(268, 192, 60, -1.2f, p, 0, seed + 1911);
    }
    hiNight(night);
}

static void paintIndigoHi(int kind, int tod, u32 seed) {   /* the League on its plateau: a grand hall with a red dome, mountains round it */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 108;
    hiSky(p, tod, H, seed, 2);
    hiMountain(10, H - 10, 76, 120, rgb(120, 120, 140), 46, 0.35f, p, seed + 7);
    hiMountain(250, H - 10, 84, 130, rgb(116, 116, 136), 40, 0.35f, p, seed + 8);
    hiPines(PX0, PX1, H - 4, 14, 22, 9, rgb(46, 84, 66), 0.25f, p, seed + 9);
    {   const float x0 = 64, x1 = 236, yb = H + 2, yt = H - 34, cx = 150;   /* the hall */
        shadowEll(x1 + 8, yb + 2, 40, 3, 0.55f);
        matRect(x0, yt, x1, yb, rgb(236, 230, 214), 2, p, 0.05f, 2001);
        for (float x = x0 + 8; x < x1 - 6; x += 12) { fillRect(x, yt + 6, x + 4, yb - 4, lit(rgb(250, 246, 236), p, 0.05f), 1); fillRect(x + 3, yt + 6, x + 4, yb - 4, lit(rgb(200, 194, 180), p, 0.05f), 1); }
        fillRect(cx - 10, yb - 18, cx + 10, yb, lit(rgb(120, 60, 50), p, 0.05f), 1);
        fillRect(x0 - 2, yt, x1 + 2, yt + 5, lit(rgb(200, 70, 60), p, 0.05f), 1);
        for (int y = (int)(yt - 34); y < (int)yt; y++) for (int x = (int)(cx - 30); x <= (int)(cx + 30); x++) {   /* the dome */
            const float dx = (x - cx) / 30, dy = (y - yt) / 34; if (dx * dx + dy * dy > 1) continue;
            RGB c = shade(rgb(206, 60, 54), 0.7f + 0.5f * clampf(-dx * 0.7f - dy * 0.3f, 0, 1)); if (((x - (int)cx) & 7) == 0) c = shade(c, 0.85f);
            blend(x, y, lit(c, p, 0.05f), 1); }
        fillRect(cx - 1, yt - 48, cx + 1, yt - 33, lit(rgb(220, 190, 90), p, 0.05f), 1); blob(cx, yt - 49, 2.5f, 2.5f, lit(rgb(240, 210, 100), p, 0.05f), 1, 0.6f);
        for (int k = 0; k < 2; k++) { const float fx = k ? x1 - 6 : x0 + 6; fillRect(fx, yt - 24, fx + 1, yt, lit(rgb(200, 200, 206), p, 0.05f), 1); quadC(fx + 1, yt - 24, fx + 12, yt - 21, fx + 1, yt - 18, fx + 1, yt - 18, lit(k ? rgb(60, 100, 200) : rgb(220, 70, 60), p, 0.05f), 1); } }
    hiFore(H, 1, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE) {
        for (int k = 0; k < 4; k++) { const float sx = 30 + k * 66; matRect(sx - 5, H + 30 - 22, sx + 5, H + 30, rgb(220, 214, 200), 2, p, 0.02f, 2010 + k);   /* stone pillars with flames */
            blob(sx, H + 6, 4, 5, rgb(255, 170, 70), 0.9f, 0); blob(sx, H + 5, 2, 3, rgb(255, 240, 180), 1, 0); if (night) blob(sx, H + 8, 16, 10, rgb(255, 170, 80), 0.15f, 0); }
        conifer(4, 192, 70, rgb(40, 84, 62), p, 0, seed + 17); conifer(266, 192, 66, rgb(38, 80, 60), p, 0, seed + 18);
    }
    hiNight(night);
}

static void paintSaffronHi(int kind, int tod, u32 seed) {   /* the great city: Silph's tower, offices, the train station */
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3; const float H = 110;
    hiSky(p, tod, H, seed, 1);
    for (int i = 0; i < 12; i++) { const float x0 = PX0 + i * 28 + rnd2(i, 1, seed) * 8, w = 16 + rnd2(i, 2, seed) * 12, h = 40 + rnd2(i, 3, seed) * 40;
        tower(x0, x0 + w, H - 10 - h, H - 6, mixc(rgb(196, 202, 214), p->haze, 0.5f), rgb(150, 170, 196), night, p, 0.45f, seed + 2100 + i); }
    {   const float cx = 138, yb = H + 2;   /* Silph's tower: tall, glass, a stepped crown */
        tower(cx - 26, cx + 26, yb - 96, yb, rgb(200, 212, 228), rgb(80, 120, 180), night, p, 0.06f, 2101);
        tower(cx - 18, cx + 18, yb - 106, yb - 96, rgb(200, 212, 228), rgb(80, 120, 180), night, p, 0.06f, 2102);
        tower(cx - 10, cx + 10, yb - 114, yb - 106, rgb(200, 212, 228), rgb(80, 120, 180), night, p, 0.06f, 2103);
        fillRect(cx - 0.6f, yb - 130, cx + 0.6f, yb - 114, lit(rgb(220, 220, 224), p, 0.06f), 1); blob(cx, yb - 130, night ? 2.4f : 1.2f, night ? 2.4f : 1.2f, rgb(255, 60, 50), 1, 0);
        fillRect(cx - 9, yb - 12, cx + 9, yb, lit(rgb(110, 160, 200), p, 0.06f), 1); }
    bigBlock(-26, 70, H - 58, H + 2, rgb(232, 226, 214), rgb(220, 160, 60), night, p, 0.06f, 2110);
    {   const float x0 = 186, x1 = 300, yb = H + 2, yt = H - 30;   /* the train station: wide, a curved roof */
        shadowEll(x1, yb + 2, 30, 3, 0.5f); matRect(x0, yt, x1, yb, rgb(236, 232, 224), 1, p, 0.05f, 2111);
        for (float x = x0 + 6; x < x1 - 6; x += 10) fillRect(x, yt + 8, x + 7, yb - 4, night ? rgb(255, 220, 150) : lit(rgb(140, 170, 200), p, 0.05f), 1);
        for (int y = (int)(yt - 10); y < (int)yt; y++) { const float t = (y - (yt - 10)) / 10.0f, hw = (x1 - x0) * 0.5f * sqrtf(t) + 2;
            for (int x = (int)((x0 + x1) * 0.5f - hw); x <= (int)((x0 + x1) * 0.5f + hw); x++) blend(x, y, lit(shade(rgb(120, 140, 160), 0.8f + t * 0.3f), p, 0.05f), 1); } }
    hiFore(H, 1, kind, p, tod, seed);
    if (kind != K_WATER && kind != K_LAKE) {
        for (int k = 0; k < 4; k++) streetLamp(20 + k * 72, H + 18 + (k & 1) * 4, 22, night, p, 0.04f);
        bench(60, H + 34, p, 0.02f); bench(200, H + 34, p, 0.02f);
        for (int s2 = 0; s2 < 2; s2++) { const float px = s2 ? 230 : 26, py = 160;
            matRect(px - 22, py - 6, px + 22, py + 4, rgb(190, 180, 166), 2, p, 0, 2120 + s2);
            hiCrowns(px - 20, px + 20, py - 9, 2, 4, 5, 5, rgb(70, 136, 70), 0, p, seed + 2130 + s2);
            for (int i = 0; i < 22; i++) blob(px - 19 + rnd2(i, 1, seed + s2) * 38, py - 12 + rnd2(i, 2, seed + s2) * 6, 1.2f, 1.1f, lit(i % 3 ? rgb(250, 200, 60) : rgb(240, 90, 160), p, 0), 1, 0.6f); }
        frameTree(-10, 192, 24, rgb(70, 136, 76), p, seed + 2140); frameTree(268, 192, 24, rgb(64, 128, 72), p, seed + 2141);
    }
    hiNight(night);
}

/* tall wild grass in a patch: dense dark blades with lighter tips */
static int tgIn(float x, float y, float cx, float cy, float rx, float ry, u32 sd) {   /* inside the patch's ragged outline */
    const float dx = (x - cx) / rx, dy = (y - cy) / ry;
    return dx * dx + dy * dy < 0.82f + 0.3f * fbm(atan2f(dy, dx) * 2.5f + 9, 1, sd + 9, 2);
}
static void tallGrass(float x0, float x1, float y0, float y1, const Tod *p, u32 sd) {
    const float cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f, rx = (x1 - x0) * 0.5f, ry = (y1 - y0) * 0.5f;
    for (int y = (int)y0; y < (int)y1; y++) for (int x = (int)x0; x < (int)x1; x++) if (tgIn((float)x, (float)y, cx, cy, rx, ry, sd)) {   /* the dark body of the patch */
        const float d = (y - 100) / 92.0f; blend(x, y, lit(shade(rgb(52, 120, 56), 0.8f + 0.3f * fbm(x * 0.3f, y * 0.3f, sd + 4, 2)), p, (1 - d) * 0.1f), 0.85f); }
    const int n = (int)((x1 - x0) * (y1 - y0) * 0.7f);
    for (int i = 0; i < n; i++) {
        const float t = rnd2(i, 1, sd), y = y0 + t * (y1 - y0), x = x0 + rnd2(i, 2, sd) * (x1 - x0);
        if (!tgIn(x, y, cx, cy, rx, ry, sd)) continue;
        const float d = (y - 100) / 92.0f, l = 3 + d * 9 + rnd2(i, 3, sd) * 4, bend = (rnd2(i, 4, sd) - 0.4f) * l * 0.6f;
        RGB c = mixc(rgb(46, 116, 54), rgb(110, 184, 74), rnd2(i, 5, sd) * 0.7f + 0.15f);
        lineAA(x, y, x + bend, y - l, 0.45f + d * 0.6f, lit(c, p, (1 - d) * 0.1f), 1);
        if (rnd2(i, 6, sd) > 0.75f) blend((int)(x + bend), (int)(y - l), lit(rgb(180, 220, 120), p, 0), 0.8f);
    }
}
/* a grass ledge you jump down: a lit lip and a shaded drop */
static void ledgeHi(float y, float x0, float x1, const Tod *p, u32 sd) {
    for (int x = (int)x0; x < (int)x1; x++) { const float yy = y + sinf(x * 0.05f + sd) * 1.2f;
        fillRect((float)x, yy - 1, (float)x + 1, yy + 1.5f, lit(rgb(156, 206, 112), p, 0), 1);
        for (int k = 0; k < 6; k++) blend(x, (int)(yy + 2 + k), lit(rgb(70, 110, 56), p, 0), 0.8f - k * 0.12f); }
}
static void signpost(float x, float yb, const Tod *p, float hz) {
    shadowEll(x + 4, yb + 0.5f, 6, 1.2f, 0.5f);
    fillRect(x - 1, yb - 12, x + 1, yb, lit(rgb(120, 86, 56), p, hz), 1);
    matRect(x - 7, yb - 18, x + 7, yb - 10, rgb(196, 150, 96), 0, p, hz, 77);
    fillRect(x - 7, yb - 18, x + 7, yb - 17, lit(rgb(220, 180, 120), p, hz), 1);
}
static void barn(float x0, float x1, float yb, float h, int night, const Tod *p, float hz) {
    const float yt = yb - h, cx = (x0 + x1) * 0.5f;
    shadowEll(x1 + 6, yb + 2, (x1 - x0) * 0.3f, 3, 0.55f);
    matRect(x0, yt, x1, yb, rgb(190, 66, 52), 0, p, hz, 2201);
    fillRect(cx - 9, yb - 16, cx + 9, yb, lit(rgb(240, 236, 226), p, hz), 1); fillRect(cx - 7.5f, yb - 14.5f, cx + 7.5f, yb, lit(rgb(150, 50, 40), p, hz), 1);
    lineAA(cx - 7.5f, yb - 14.5f, cx + 7.5f, yb, 1, lit(rgb(240, 236, 226), p, hz), 1); lineAA(cx + 7.5f, yb - 14.5f, cx - 7.5f, yb, 1, lit(rgb(240, 236, 226), p, hz), 1);
    hiWindow(cx - 4, yt - 9, 8, 6, rgb(240, 236, 226), night, p, hz, 2202);
    const float v[10] = { x0 - 3, yt, cx - (x1 - x0) * 0.3f, yt - h * 0.35f, cx, yt - h * 0.55f, cx + (x1 - x0) * 0.3f, yt - h * 0.35f, x1 + 3, yt };
    polyC(v, 5, lit(rgb(90, 84, 80), p, hz), 1);
    for (int k = 0; k < 2; k++) { const float sx = k ? x1 + 8 : x1 + 18; fillRect(sx - 5, yt - 14, sx + 5, yb, lit(k ? rgb(170, 170, 176) : rgb(186, 186, 190), p, hz), 1); blob(sx, yt - 14, 5, 2.5f, lit(rgb(200, 70, 60), p, hz), 1, 0.5f); }   /* silos */
}
static void hayBale(float x, float y, float r, const Tod *p) {
    shadowEll(x + r * 0.6f, y + 1, r * 1.2f, r * 0.25f, 0.55f);
    blob(x, y - r * 0.8f, r * 1.1f, r * 0.85f, lit(rgb(220, 186, 100), p, 0), 1, 0.8f);
    for (int k = 0; k < 3; k++) lineAA(x - r + k * r * 0.2f, y - r * 1.4f, x - r + k * r * 0.2f, y - r * 0.2f, 0.5f, lit(rgb(170, 140, 70), p, 0), 0.6f);
}
static void caveHi(float cx, float yb, float r, const Tod *p, float hz) {   /* a dark cave mouth with a rock rim */
    for (int y = (int)(yb - r * 1.2f); y < (int)yb; y++) for (int x = (int)(cx - r - 3); x <= (int)(cx + r + 3); x++) {
        const float dx = (x - cx) / r, dy = (y - yb) / (r * 1.2f), rr = dx * dx + dy * dy;
        if (rr < 1) blend(x, y, lit(rgb(24, 20, 22), p, hz), clampf((1 - rr) * r, 0, 1));
        else if (rr < 1.35f) blend(x, y, lit(shade(rgb(110, 100, 92), 0.7f + 0.4f * clampf(-dx, 0, 1)), p, hz), clampf((1.35f - rr) * 6, 0, 1) * 0.8f); }
}
static void ruinsBlock(float x0, float x1, float yb, float h, const Tod *p, float hz, u32 sd) {   /* an old stone chamber, carved, mossy */
    const float yt = yb - h;
    shadowEll(x1 + 6, yb + 2, (x1 - x0) * 0.35f, 3, 0.55f);
    matRect(x0, yt, x1, yb, rgb(176, 160, 130), 2, p, hz, sd);
    fillRect(x1 - (x1 - x0) * 0.18f, yt, x1, yb, lit(rgb(120, 108, 88), p, hz), 0.45f);
    quadC(x0 - 2, yt, x1 + 2, yt, x1 - 4, yt - 4, x0 + 4, yt - 4, lit(rgb(196, 180, 150), p, hz), 1);
    const float cx = (x0 + x1) * 0.5f; fillRect(cx - 5, yb - 12, cx + 5, yb, lit(rgb(30, 26, 24), p, hz), 1);
    for (int k = 0; k < 5; k++) { const float mx = x0 + 4 + k * (x1 - x0 - 8) / 4.0f; blob(mx, yt + 6, 1.6f, 1.6f, lit(rgb(110, 96, 76), p, hz), 0.8f, 0); fillRect(mx - 0.4f, yt + 8, mx + 0.4f, yt + 12, lit(rgb(110, 96, 76), p, hz), 0.8f); }   /* carved marks */
    for (int i = 0; i < 30; i++) blob(x0 + rnd2(i, 1, sd) * (x1 - x0), yt + rnd2(i, 2, sd) * h * 0.4f, 1.6f, 1, lit(rgb(90, 130, 70), p, hz), 0.7f, 0);   /* moss */
}
static void rainHi(int n, const Tod *p, u32 sd) {
    for (int y = 0; y < 192; y++) for (int x = PX0; x < PX1; x++) { const RGB o = get(x, y); put(x, y, mixc(o, mulc(rgb(120, 130, 150), p->tint), 0.18f)); }
    for (int i = 0; i < n; i++) { const float x = PX0 + rnd2(i, 1, sd) * PW, y = rnd2(i, 2, sd) * 200, l = 5 + rnd2(i, 3, sd) * 7;
        lineAA(x, y, x - l * 0.25f, y + l, 0.4f, rgb(220, 230, 245), 0.45f); }
}
static void puddle(float cx, float cy, float rx, const Tod *p, u32 sd) {
    for (int y = (int)(cy - rx * 0.22f); y <= (int)(cy + rx * 0.22f); y++) for (int x = (int)(cx - rx); x <= (int)(cx + rx); x++) {
        const float dx = (x - cx) / rx, dy = (y - cy) / (rx * 0.22f), r = dx * dx + dy * dy; if (r > 1) continue;
        RGB c = mixc(get(x, y), mulc(mixc(p->top, rgb(150, 160, 180), 0.4f), p->tint), 0.7f);
        if (rnd2(x, y, sd) > 0.93f) c = mixc(c, rgb(240, 246, 255), 0.5f);
        put(x, y, c); }
    for (int k = 0; k < 3; k++) { const float a = rnd2(k, 1, sd) * 6.28f; for (int j = 0; j < 20; j++) { const float t = j * 0.314f; blend((int)(cx + cosf(a) * rx * 0.4f + cosf(t) * 3), (int)(cy + sinf(a) * rx * 0.08f + sinf(t) * 0.8f), rgb(230, 240, 255), 0.5f); } }
}
static void fenceWood(float x0, float x1, float yb, float h, const Tod *p) {
    for (float x = x0; x < x1; x += 12) { fillRect(x, yb - h, x + 2, yb, lit(rgb(150, 108, 70), p, 0.02f), 1); fillRect(x, yb - h, x + 0.8f, yb, lit(rgb(190, 146, 100), p, 0.02f), 1); shadowEll(x + 2, yb + 0.5f, 2.5f, 0.6f, 0.5f); }
    fillRect(x0, yb - h + 1, x1, yb - h + 2.4f, lit(rgb(180, 132, 86), p, 0.02f), 1); fillRect(x0, yb - h * 0.45f, x1, yb - h * 0.45f + 1.4f, lit(rgb(170, 124, 80), p, 0.02f), 1);
}

static void paintRouteHi(int scene, int kind, int tod, u32 seed) {
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3;
    const int wet = kind == K_WATER || kind == K_LAKE;
    float H = 104; const RGB fr = rgb(68, 134, 74);
    static const RGB flw[3] = { { 1, 1, 1 }, { 0.98f, 0.84f, 0.3f }, { 0.94f, 0.42f, 0.4f } };
    switch (scene) {
    case S_R29: case S_R30:   /* the first gentle routes: rolling hills, round trees, ledges, apricorns */
        hiSky(p, tod, H, seed, 3);
        hiRidge(H, 80, 14, 0.012f, rgb(120, 146, 186), 0.1f, 0.55f, p, seed + 7);
        hiRidge(H, 90, 10, 0.02f, rgb(110, 160, 110), 0.15f, 0.25f, p, seed + 8);
        hiCrowns(PX0, PX1, 94, 4, 8, 12, 9, rgb(72, 138, 82), 0.15f, p, seed + 9);
        if (scene == S_R30) hiHouse(196, 250, H, 18, rgb(242, 236, 222), rgb(200, 90, 66), night, p, 0.08f, 2301);
        hiFore(H, 0, kind, p, tod, seed);
        if (!wet) {
            hiPath(H, 110, -50, 6, 40, rgb(206, 184, 140), p, seed + 13);
            tallGrass(150, 288, H + 30, H + 70, p, seed + 20); tallGrass(-32, 50, H + 14, H + 40, p, seed + 21);
            ledgeHi(H + 48, -32, 120, p, seed);
            apricornTree(scene == S_R29 ? 70 : 210, H + 24, p, 0.03f, 2310 + scene);
            signpost(170, H + 18, p, 0.03f);
            hiFlowers(H, 1300, flw, 3, 26, 0.48f, p, seed + 14); hiBlades(H, 260, rgb(96, 168, 74), p, seed + 15);
            frameTree(-10, 190, 26, fr, p, seed + 17); hiBushes(rgb(66, 130, 70), p, seed);
        }
        break;
    case S_R32:   /* the long route south: the mountain with Union Cave ahead, the pier on the left */
        hiSky(p, tod, H, seed, 2);
        hiSea(86, H, p, tod, seed + 9);
        hiMountain(196, H - 2, 56, 110, rgb(140, 128, 116), 0, 0.3f, p, seed + 7);
        caveHi(200, H - 2, 7, p, 0.25f);
        hiCrowns(80, PX1, 96, 4, 7, 11, 9, rgb(72, 136, 80), 0.15f, p, seed + 9);
        for (int x = PX0; x < 70; x++) { fillRect((float)x, 92, (float)x + 1, 95, lit(rgb(170, 124, 80), p, 0.15f), 1); }
        for (int k = 0; k < 7; k++) fillRect(PX0 + 6 + k * 14, 95, PX0 + 8 + k * 14, 104, lit(rgb(120, 86, 58), p, 0.15f), 1);
        hiFore(H, 0, kind, p, tod, seed);
        if (!wet) { hiPath(H, 196, 20, 6, 40, rgb(206, 184, 140), p, seed + 13); tallGrass(-32, 90, H + 26, H + 74, p, seed + 20);
            hiFlowers(H, 1000, flw, 3, 26, 0.5f, p, seed + 14); hiBlades(H, 260, rgb(96, 168, 74), p, seed + 15); frameTree(272, 190, 24, fr, p, seed + 17); hiBushes(rgb(66, 130, 70), p, seed); }
        break;
    case S_R33:   /* the route where it always rains */
        hiSky(p, tod, H, seed, 3);
        for (int y = 0; y < (int)H; y++) for (int x = PX0; x < PX1; x++) { const RGB o = get(x, y); put(x, y, mixc(o, mulc(rgb(140, 146, 160), p->tint), 0.5f)); }
        for (int i = 0; i < 6; i++) blob(PX0 + i * 60, 20 + rnd2(i, 1, seed) * 20, 50, 14, lit(rgb(120, 124, 136), p, 0), 0.7f, 0.2f);
        hiMountain(70, H - 2, 60, 120, rgb(110, 110, 120), 0, 0.4f, p, seed + 7);
        hiPines(PX0, PX1, H, 18, 30, 9, rgb(48, 90, 66), 0.25f, p, seed + 9);
        hiFore(H, 2, kind, p, tod, seed);
        if (!wet) { for (int i = 0; i < 6; i++) puddle(20 + i * 48 + rnd2(i, 1, seed) * 20, H + 20 + rnd2(i, 2, seed) * 60, 10 + rnd2(i, 3, seed) * 12, p, seed + i);
            tallGrass(-32, 80, H + 30, H + 80, p, seed + 20); tallGrass(190, 288, H + 20, H + 70, p, seed + 21); frameTree(-8, 190, 24, rgb(56, 116, 66), p, seed + 17); }
        rainHi(700, p, seed + 30);
        hiNight(night); return;
    case S_R34:   /* the day-care's fence and house, Goldenrod's towers far to the north */
        hiSky(p, tod, H, seed, 2);
        for (int i = 0; i < 8; i++) { const float x0 = 120 + i * 18, h = 14 + rnd2(i, 3, seed) * 24; tower(x0, x0 + 12, H - 12 - h, H - 6, mixc(rgb(196, 202, 214), p->haze, 0.6f), rgb(150, 170, 196), night, p, 0.55f, seed + 2400 + i); }
        hiRidge(H, 96, 6, 0.02f, rgb(110, 160, 110), 0.15f, 0.25f, p, seed + 8);
        hiHouse(-26, 44, H + 4, 22, rgb(246, 238, 220), rgb(220, 140, 70), night, p, 0.05f, 2401);
        hiCrowns(44, 110, H - 2, 4, 7, 10, 8, rgb(70, 136, 78), 0.1f, p, seed + 9);
        hiFore(H, 0, kind, p, tod, seed);
        if (!wet) { fenceWood(-32, 140, H + 20, 9, p); hiPath(H + 2, 160, 20, 6, 40, rgb(206, 184, 140), p, seed + 13);
            tallGrass(190, 288, H + 30, H + 76, p, seed + 20);
            hiFlowers(H + 20, 1300, flw, 3, 26, 0.48f, p, seed + 14); hiBlades(H, 260, rgb(96, 168, 74), p, seed + 15); frameTree(-10, 192, 24, fr, p, seed + 17); hiBushes(rgb(66, 130, 70), p, seed); }
        break;
    case S_R35: case S_R36:   /* grass, a pond, the gatehouse to the park, the woods */
        hiSky(p, tod, H, seed, 2);
        hiRidge(H, 82, 14, 0.012f, rgb(120, 146, 186), 0.1f, 0.55f, p, seed + 7);
        hiCrowns(PX0, PX1, 88, 6, 10, 14, 10, rgb(58, 124, 70), 0.2f, p, seed + 8);
        {   const float x0 = scene == S_R35 ? 140 : 20, x1 = x0 + 74, yb = H + 2, yt = H - 20;   /* the gatehouse */
            shadowEll(x1 + 4, yb + 2, 18, 3, 0.5f); matRect(x0, yt, x1, yb, rgb(236, 232, 222), 1, p, 0.05f, 2501);
            fillRect((x0 + x1) * 0.5f - 7, yb - 12, (x0 + x1) * 0.5f + 7, yb, lit(rgb(110, 150, 190), p, 0.05f), 1);
            hiWindow(x0 + 6, yt + 6, 10, 7, rgb(200, 204, 212), night, p, 0.05f, 2502); hiWindow(x1 - 16, yt + 6, 10, 7, rgb(200, 204, 212), night, p, 0.05f, 2503);
            eaveShade(x0, x1, yt, 3); tileRoof((x0 + x1) * 0.5f, yt - 12, 18, yt + 2, (x1 - x0) * 0.5f + 5, 3, rgb(70, 110, 90), p, 0.05f); }
        hiFore(H, 0, kind, p, tod, seed);
        if (!wet) { if (scene == S_R35) pondEll(60, H + 28, 44, 12, H, p, seed + 20); else pondEll(200, H + 30, 46, 12, H, p, seed + 20);
            hiPath(H + 2, scene == S_R35 ? 176 : 56, 0, 8, 40, rgb(206, 184, 140), p, seed + 13);
            tallGrass(scene == S_R35 ? 200 : -32, scene == S_R35 ? 288 : 60, H + 46, H + 84, p, seed + 21);
            hiFlowers(H, 1300, flw, 3, 26, 0.48f, p, seed + 14); hiBlades(H, 260, rgb(96, 168, 74), p, seed + 15);
            frameTree(scene == S_R35 ? -10 : 270, 190, 26, fr, p, seed + 17); hiBushes(rgb(66, 130, 70), p, seed); }
        break;
    case S_R37:   /* three apricorn trees, Ecruteak's tower ahead */
        hiSky(p, tod, H, seed, 2);
        hiRidge(H, 80, 14, 0.012f, rgb(130, 140, 176), 0.1f, 0.55f, p, seed + 7);
        {   static const float th[5] = { 12, 10, 8.5f, 7.5f, 6.5f }, tw[5] = { 14, 12, 10, 8.5f, 7 }, rw[5] = { 22, 19, 16, 14, 12 };
            hiPagoda(150, 92, 5, th, tw, rw, rgb(150, 70, 48), rgb(70, 86, 84), rgb(214, 176, 80), 0, night, p, 0.4f, 2601); }
        hiCrowns(PX0, PX1, 94, 5, 8, 12, 9, rgb(80, 136, 76), 0.15f, p, seed + 8);
        hiFore(H, 0, kind, p, tod, seed);
        if (!wet) { hiPath(H, 150, -30, 6, 40, rgb(206, 184, 140), p, seed + 13);
            apricornTree(46, H + 30, p, 0.02f, 2610); apricornTree(96, H + 20, p, 0.03f, 2611); apricornTree(220, H + 34, p, 0.02f, 2612);
            tallGrass(-32, 40, H + 56, H + 86, p, seed + 21);
            hiFlowers(H, 1200, flw, 3, 26, 0.48f, p, seed + 14); hiBlades(H, 260, rgb(96, 168, 74), p, seed + 15); hiBushes(rgb(66, 130, 70), p, seed); }
        break;
    case S_R38: case S_R39:   /* farm country: the red barn, fences, hay, the sea to the west */
        hiSky(p, tod, H, seed, 2);
        hiSea(84, 96, p, tod, seed + 9);
        hiRidge(H, 94, 8, 0.02f, rgb(120, 170, 110), 0.15f, 0.2f, p, seed + 8);
        if (scene == S_R39) barn(150, 220, H + 2, 28, night, p, 0.05f); else barn(176, 240, H, 24, night, p, 0.08f);
        hiCrowns(PX0, 120, H - 4, 4, 7, 10, 9, rgb(76, 136, 80), 0.1f, p, seed + 9);
        hiFore(H, 0, kind, p, tod, seed);
        if (!wet) { fenceWood(-32, 288, H + 22, 9, p);
            hayBale(40, H + 44, 8, p); hayBale(62, H + 40, 7, p); hayBale(240, H + 60, 10, p);
            hiPath(H + 22, 120, 30, 8, 44, rgb(206, 184, 140), p, seed + 13);
            static const RGB fy[2] = { { 1, 1, 1 }, { 0.98f, 0.9f, 0.4f } };
            hiFlowers(H + 22, 1300, fy, 2, 26, 0.48f, p, seed + 14); hiBlades(H, 300, rgb(110, 170, 74), p, seed + 15); hiBushes(rgb(70, 132, 70), p, seed); }
        break;
    case S_R40: case S_KANTO_SEA:   /* open sea: rocks, islands, the city behind */
        H = 92; hiSky(p, tod, H, seed, 2);
        hiSea(H - 20, 192, p, tod, seed + 9);
        if (scene == S_R40) { hiCliff(-40, 40, 40, H - 18, rgb(150, 136, 118), 0.3f, p, seed + 20); lighthouse(10, 44, 34, night, tod, p, 0.3f); }
        else for (int i = 0; i < 3; i++) hiMountain(40 + i * 110, H - 20, 14 + i * 4, 40, rgb(110, 140, 110), 0, 0.45f, p, seed + 30 + i);
        for (int i = 0; i < 9; i++) { const float d = rnd2(i, 1, seed), rx = PX0 + rnd2(i, 2, seed) * PW, ry = H - 10 + d * 90, r = 3 + d * 12; if (fabsf(rx - 128) < 50 && ry > 120) continue;   /* rocks in the sea with foam */
            blob(rx, ry, r * 1.4f, r * 0.7f, lit(rgb(110, 104, 98), p, 0.1f * (1 - d)), 1, 0.85f);
            for (int k = 0; k < 6; k++) blob(rx - r * 1.4f + k * r * 0.56f, ry + r * 0.5f, r * 0.4f, r * 0.18f, lit(rgb(250, 252, 255), p, 0), 0.6f, 0); }
        if (kind == K_SAND) { hiGround(150, 4, p, seed); for (int x = PX0; x < PX1; x++) blend(x, (int)(150 + 1.5f * sinf(x * 0.09f)), mulc(rgb(255, 255, 255), p->tint), 0.8f); }
        if (!night) for (int i = 0; i < 5; i++) { const float gx = 60 + rnd2(i, 1, seed) * 160, gy = 18 + rnd2(i, 2, seed) * 30, w = 3 + rnd2(i, 3, seed) * 2;
            lineAA(gx - w, gy - 1, gx, gy + 0.6f, 0.6f, lit(rgb(250, 250, 250), p, 0.1f), 1); lineAA(gx, gy + 0.6f, gx + w, gy - 1, 0.6f, lit(rgb(230, 230, 236), p, 0.1f), 1); }
        hiNight(night); return;
    case S_R42: case S_MTMOON:   /* between rocky peaks: cave mouths in the rock, a pond */
        hiSky(p, tod, H, seed, 2);
        hiMountain(50, H - 2, 74, 110, rgb(140, 128, 118), 0, 0.3f, p, seed + 7);
        hiMountain(220, H - 2, 66, 110, rgb(134, 124, 114), 0, 0.3f, p, seed + 8);
        caveHi(scene == S_R42 ? 50 : 210, H - 2, 8, p, 0.2f); if (scene == S_R42) caveHi(220, H - 2, 7, p, 0.2f);
        hiPines(PX0, PX1, H, 12, 20, 10, rgb(52, 92, 66), 0.25f, p, seed + 9);
        hiFore(H, scene == S_MTMOON ? 2 : 0, kind, p, tod, seed);
        if (!wet) { if (scene == S_R42) pondEll(150, H + 26, 50, 12, H, p, seed + 20);
            for (int i = 0; i < 6; i++) { const float bx = i < 3 ? 10 + i * 26 : 190 + (i - 3) * 28, by = H + 30 + (i % 3) * 16, r = 5 + (i % 3) * 3;
                shadowEll(bx + r * 0.6f, by + 1, r * 1.2f, r * 0.25f, 0.55f); blob(bx, by - r * 0.5f, r * 1.3f, r * 0.7f, lit(rgb(146, 136, 126), p, 0.02f), 1, 0.9f); }
            hiPath(H, 128, 0, 6, 40, rgb(196, 176, 140), p, seed + 13);
            hiBlades(H, 260, rgb(100, 160, 80), p, seed + 15); if (scene == S_R42) tallGrass(-32, 60, H + 60, H + 88, p, seed + 21); hiBushes(rgb(66, 120, 70), p, seed); }
        break;
    case S_R43: case S_R28:   /* tall grass among pines (the lake road, or the road to Mt. Silver) */
        hiSky(p, tod, H, seed, 2);
        if (scene == S_R28) hiMountain(150, H - 4, 90, 170, rgb(118, 116, 128), 60, 0.35f, p, seed + 6);
        else hiMountain(128, H - 4, 40, 150, rgb(120, 132, 150), 30, 0.45f, p, seed + 6);
        hiPines(PX0, PX1, H - 4, 22, 34, 8, rgb(44, 86, 66), 0.25f, p, seed + 7);
        hiPines(PX0, PX1, H + 2, 26, 40, 13, rgb(40, 80, 60), 0.1f, p, seed + 8);
        hiFore(H, 0, kind, p, tod, seed);
        if (!wet) { hiPath(H, 128, 30, 6, 40, rgb(196, 176, 140), p, seed + 13);
            tallGrass(-32, 100, H + 20, H + 86, p, seed + 20); tallGrass(170, 288, H + 16, H + 80, p, seed + 21);
            conifer(-6, 192, 80, rgb(40, 82, 60), p, 0, seed + 17); conifer(268, 192, 76, rgb(38, 78, 58), p, 0, seed + 18); }
        break;
    case S_R44:   /* the cold road under the icy mountain, a pond */
        hiSky(p, tod, H, seed, 3);
        hiMountain(180, H - 4, 84, 150, rgb(130, 136, 156), 70, 0.3f, p, seed + 6);
        caveHi(200, H - 4, 7, p, 0.2f);
        hiPines(PX0, PX1, H, 18, 28, 9, rgb(44, 86, 70), 0.25f, p, seed + 7);
        hiFore(H, 0, kind, p, tod, seed);
        if (!wet) { pondEll(80, H + 24, 56, 12, H, p, seed + 20);
            for (int i = 0; i < 20; i++) blob(PX0 + rnd2(i, 1, seed) * PW, H + 6 + rnd2(i, 2, seed) * 80, 6 + rnd2(i, 3, seed) * 10, 2 + rnd2(i, 4, seed) * 3, lit(rgb(240, 244, 252), p, 0), 0.55f, 0.2f);   /* snow patches */
            tallGrass(170, 288, H + 40, H + 84, p, seed + 21); hiBlades(H, 200, rgb(96, 150, 84), p, seed + 15);
            conifer(-6, 192, 76, rgb(40, 84, 66), p, 0, seed + 17); hiBushes(rgb(62, 116, 72), p, seed); }
        break;
    case S_R45: case S_R47:   /* steep mountainside: ledges, rocks (or sea cliffs) */
        if (scene == S_R47) { hiSky(p, tod, H, seed, 2); hiSea(70, 192, p, tod, seed + 9);
            hiCliff(PX0, 90, 30, 140, rgb(150, 136, 118), 0.05f, p, seed + 20); hiCliff(180, PX1, 20, 150, rgb(146, 132, 114), 0.05f, p, seed + 21);
            caveHi(220, 150, 10, p, 0.05f);
            for (int i = 0; i < 16; i++) { const float x = 90 + rnd2(i, 1, seed) * 90, y = 100 + rnd2(i, 2, seed) * 60; blob(x, y, 8, 1.6f, lit(rgb(250, 252, 255), p, 0), 0.5f, 0); }
            if (!wet) { hiGround(160, 2, p, seed); hiBlades(160, 120, rgb(110, 150, 84), p, seed + 15); }
            hiNight(night); return; }
        H = 96; hiSky(p, tod, H, seed, 1);
        hiMountain(60, H + 4, 80, 140, rgb(146, 134, 120), 0, 0.3f, p, seed + 6); hiMountain(240, H + 4, 70, 120, rgb(140, 128, 116), 0, 0.3f, p, seed + 7);
        hiPines(PX0, PX1, H + 2, 12, 22, 9, rgb(50, 90, 66), 0.25f, p, seed + 8);
        hiFore(H, 2, kind, p, tod, seed);
        if (!wet) { for (int k = 0; k < 3; k++) { const float ly = H + 18 + k * 22; for (int x = PX0; x < PX1; x++) { const float yy = ly + sinf(x * 0.04f + k) * 2;   /* rock ledges */
                    fillRect((float)x, yy, (float)x + 1, yy + 1.4f, lit(rgb(196, 182, 160), p, 0), 1); for (int j = 0; j < 4; j++) blend(x, (int)(yy + 2 + j), lit(rgb(110, 96, 80), p, 0), 0.7f - j * 0.15f); } }
            for (int i = 0; i < 8; i++) { const float bx = PX0 + rnd2(i, 1, seed) * PW, by = H + 10 + rnd2(i, 2, seed) * 80, r = 3 + (by - H) * 0.08f; if (fabsf(bx - 128) < 40) continue;
                shadowEll(bx + r * 0.6f, by + 1, r * 1.2f, r * 0.25f, 0.55f); blob(bx, by - r * 0.5f, r * 1.3f, r * 0.7f, lit(rgb(150, 140, 128), p, 0.02f), 1, 0.9f); }
            hiBlades(H, 200, rgb(110, 156, 84), p, seed + 15); conifer(-6, 192, 70, rgb(44, 84, 62), p, 0, seed + 17); }
        break;
    case S_R26:   /* the coast road to the League: cliffs, the falls, the sea */
        hiSky(p, tod, H, seed, 2);
        hiSea(70, H, p, tod, seed + 9);
        hiCliff(120, PX1, 16, H + 2, rgb(146, 134, 120), 0.05f, p, seed + 20);
        hiFalls(200, 26, H, 7, p, seed + 22);
        hiPines(130, PX1, 22, 10, 18, 9, rgb(46, 90, 66), 0.06f, p, seed + 23);
        hiFore(H, 0, kind, p, tod, seed);
        if (!wet) { for (int x = PX0; x < 120; x++) blend(x, (int)(H + 1.5f * sinf(x * 0.1f)), mulc(rgb(255, 255, 255), p->tint), 0.7f);
            hiPath(H, 100, 40, 6, 40, rgb(206, 184, 140), p, seed + 13); tallGrass(-32, 70, H + 30, H + 80, p, seed + 20);
            hiFlowers(H, 1000, flw, 3, 26, 0.5f, p, seed + 14); hiBlades(H, 240, rgb(96, 168, 74), p, seed + 15); hiBushes(rgb(66, 130, 70), p, seed); }
        break;
    case S_PARK:   /* the National Park: the fountain, lawns, benches, hedges */
        hiSky(p, tod, H, seed, 2);
        hiCrowns(PX0, PX1, 80, 6, 12, 18, 10, rgb(56, 120, 66), 0.25f, p, seed + 8);
        hiCrowns(PX0, PX1, 92, 5, 9, 13, 9, rgb(66, 132, 72), 0.12f, p, seed + 9);
        hiFore(H, 0, kind, p, tod, seed);
        if (!wet) { for (int y = (int)H; y < 192; y++) { const float t = (y - H) / (192 - H), hw = 14 + t * 110;   /* the wide paved walk */
                for (int x = (int)(128 - hw); x <= (int)(128 + hw); x++) { const float e = hw - fabsf(x - 128.0f); const RGB c = shade(rgb(210, 200, 180), 0.9f + 0.1f * rnd2(x / 6, (int)(t * 20), seed));
                    blend(x, y, lit(c, p, (1 - t) * 0.1f), clampf(e, 0, 1)); } }
            fountain(128, H + 30, 22, p, tod, seed + 30);
            for (int k = 0; k < 2; k++) { const float hx = k ? 210 : -10; matRect(hx - 30, H + 34, hx + 30, H + 44, rgb(70, 130, 70), 1, p, 0, 2701 + k);   /* clipped hedges */
                for (int i = 0; i < 20; i++) blob(hx - 28 + i * 3, H + 34, 2.4f, 1.6f, lit(rgb(90, 150, 80), p, 0), 1, 0.6f); }
            bench(40, H + 26, p, 0.02f); bench(216, H + 26, p, 0.02f);
            for (int k = 0; k < 2; k++) streetLamp(k ? 180 : 76, H + 14, 22, night, p, 0.03f);
            frameTree(-10, 192, 26, fr, p, seed + 17); frameTree(268, 192, 26, rgb(62, 128, 70), p, seed + 18); }
        break;
    case S_ALPH:   /* the ruins' stone chambers on the grassy plateau */
        hiSky(p, tod, H, seed, 1);
        hiRidge(H, 84, 10, 0.012f, rgb(130, 150, 176), 0.1f, 0.55f, p, seed + 7);
        hiRidge(H, 92, 6, 0.02f, rgb(140, 160, 110), 0.15f, 0.25f, p, seed + 8);
        ruinsBlock(10, 70, H - 2, 18, p, 0.15f, 2801); ruinsBlock(96, 132, H - 4, 12, p, 0.25f, 2804); ruinsBlock(160, 250, H + 4, 34, p, 0.05f, 2802);
        hiFore(H, 0, kind, p, tod, seed);
        if (!wet) { ruinsBlock(-40, 36, H + 46, 30, p, 0, 2803);
            hiFlowers(H, 1100, flw, 3, 26, 0.5f, p, seed + 14);
            for (int i = 0; i < 6; i++) { const float bx = 70 + i * 30, by = H + 20 + (i & 1) * 8; matRect(bx - 4, by - 6, bx + 4, by, rgb(170, 154, 126), 2, p, 0.02f, 2810 + i); shadowEll(bx + 3, by + 0.5f, 5, 1, 0.5f); }   /* fallen stones */
            hiPath(H, 200, -20, 6, 36, rgb(196, 180, 150), p, seed + 13);
            tallGrass(140, 288, H + 46, H + 86, p, seed + 20); hiBlades(H, 260, rgb(100, 164, 76), p, seed + 15); hiBushes(rgb(70, 124, 66), p, seed); }
        break;
    case S_BELLCHIME:   /* the autumn path right under the Bell Tower */
        hiSky(p, tod, H, seed, 1);
        {   static const float th[5] = { 24, 20, 17, 14, 12 }, tw[5] = { 30, 25, 21, 18, 15 }, rw[5] = { 46, 40, 34, 29, 25 };
            hiPagoda(150, H + 2, 5, th, tw, rw, rgb(150, 70, 48), rgb(70, 86, 84), rgb(214, 176, 80), 0, night, p, 0.05f, 2901); }
        maple(20, H + 6, 14, p, 0.05f, 2910); maple(70, H + 2, 10, p, 0.08f, 2911); maple(240, H + 4, 14, p, 0.05f, 2912);
        hiFore(H, 5, kind, p, tod, seed);
        if (!wet) { hiPath(H + 2, 150, -10, 14, 60, rgb(196, 176, 140), p, seed + 13);
            for (int k = 0; k < 4; k++) toro(k < 2 ? 100 - k * 30 : 200 + (k - 2) * 30, H + 22 + (k & 1) * 22, 1.1f, night, p, 0.02f);
            groundDots(H + 2, 500, rgb(220, 80, 40), rgb(240, 180, 60), 2.4f, p, seed + 32);
            for (int i = 0; i < 7; i++) { crown(PX0 + 6 + i * 9, 186 - (i % 3) * 5, 12 + (i % 2) * 4, i & 1 ? rgb(200, 90, 50) : rgb(220, 150, 60), p, 0, seed + 200 + i); crown(PX1 - 6 - i * 9, 188 - (i % 3) * 5, 12 + (i & 1) * 4, i & 1 ? rgb(214, 120, 50) : rgb(190, 70, 46), p, 0, seed + 220 + i); } }
        if (!night) leavesWind(40, rgb(220, 80, 40), rgb(240, 170, 60), p, seed + 16);
        break;
    case S_KANTO_GRASS:   /* an open Kanto route: fences, ledges, flowers, round trees */
        hiSky(p, tod, H, seed, 3);
        hiRidge(H, 84, 12, 0.012f, rgb(120, 146, 186), 0.1f, 0.55f, p, seed + 7);
        hiCrowns(PX0, PX1, 92, 4, 8, 12, 9, rgb(74, 140, 84), 0.15f, p, seed + 9);
        hiFore(H, 0, kind, p, tod, seed);
        if (!wet) { fenceWood(-32, 90, H + 16, 8, p); fenceWood(180, 288, H + 16, 8, p);
            hiPath(H, 130, 0, 8, 44, rgb(206, 184, 140), p, seed + 13);
            ledgeHi(H + 50, 150, 288, p, seed); tallGrass(-32, 90, H + 34, H + 80, p, seed + 20);
            signpost(170, H + 28, p, 0.03f);
            hiFlowers(H, 1300, flw, 3, 26, 0.48f, p, seed + 14); hiBlades(H, 260, rgb(96, 168, 74), p, seed + 15);
            frameTree(270, 190, 26, fr, p, seed + 17); hiBushes(rgb(66, 130, 70), p, seed); }
        break;
    case S_NUGGET: case S_CYCLING:   /* the long bridges: over the river to the cape, or the cycling road over the sea */
        H = scene == S_CYCLING ? 90 : 100; hiSky(p, tod, H, seed, 2);
        hiSea(H - 18, 192, p, tod, seed + 9);
        if (scene == S_NUGGET) { hiRidge(H - 18, 78, 8, 0.02f, rgb(110, 160, 110), 0.15f, 0.3f, p, seed + 8); hiCrowns(PX0, PX1, 80, 3, 5, 8, 8, rgb(70, 136, 80), 0.25f, p, seed + 9); }
        if (!wet) { for (int y = (int)H - 18; y < 192; y++) {   /* the deck running away from us */
                const float t = (y - (H - 18)) / (192 - H + 18), cx = 128 + (1 - t) * 10, hw = 8 + t * 150;
                for (int x = (int)(cx - hw); x <= (int)(cx + hw); x++) { const float e = hw - fabsf(x - cx), u = (x - cx) / hw;
                    RGB c = scene == S_CYCLING ? shade(rgb(150, 150, 156), 0.9f + 0.1f * rnd2(x, y, seed)) : shade(rgb(176, 128, 84), 0.9f + 0.12f * ((int)((y - H) / (1 + t * 6)) & 1));
                    if (scene == S_CYCLING && fabsf(u) < 0.02f && ((int)(t * 30) & 1)) c = rgb(240, 236, 220);
                    blend(x, y, lit(c, p, (1 - t) * 0.2f), clampf(e, 0, 1)); }
                for (int s2 = -1; s2 <= 1; s2 += 2) { const float rx = cx + s2 * hw, rh = 2 + t * 22;   /* railings */
                    fillRect(rx - 0.5f, y - rh, rx + 0.5f + t, (float)y, lit(scene == S_CYCLING ? rgb(220, 220, 226) : rgb(150, 104, 66), p, (1 - t) * 0.2f), y % (int)(3 + t * 14) == 0 ? 1 : 0.0f);
                    blend((int)rx, (int)(y - rh), lit(scene == S_CYCLING ? rgb(230, 230, 236) : rgb(190, 140, 90), p, 0), 1); } } }
        hiNight(night); return;
    case S_SAFARI:   /* wild grassland with rest houses */
        hiSky(p, tod, H, seed, 2);
        hiRidge(H, 82, 14, 0.012f, rgb(140, 150, 170), 0.1f, 0.5f, p, seed + 7);
        hiCrowns(PX0, PX1, 90, 6, 9, 14, 11, rgb(80, 130, 70), 0.2f, p, seed + 8);
        {   const float x0 = 170, x1 = 230, yb = H + 2, yt = H - 16;   /* a rest house with a thatch roof */
            shadowEll(x1 + 4, yb + 2, 16, 2.5f, 0.5f); matRect(x0, yt, x1, yb, rgb(190, 150, 100), 0, p, 0.05f, 3001);
            fillRect((x0 + x1) * 0.5f - 5, yb - 10, (x0 + x1) * 0.5f + 5, yb, lit(rgb(60, 44, 30), p, 0.05f), 1);
            for (int y = (int)(yt - 14); y < (int)yt + 1; y++) { const float t = (y - (yt - 14)) / 14.0f, hw = 6 + t * 30; for (int x = (int)(200 - hw); x <= (int)(200 + hw); x++) {
                const float e = hw - fabsf(x - 200.0f); if (e > 0) blend(x, y, lit(shade(rgb(200, 170, 100), 0.8f + 0.3f * fbm(x * 0.6f, y * 0.12f, 3005, 2) - (x > 200 ? 0.12f : 0)), p, 0.05f), clampf(e, 0, 1)); } } }
        palm(60, H + 2, 34, 1.0f, p, 0.06f, 3010);
        hiFore(H, 5, kind, p, tod, seed);
        if (!wet) { hiPath(H, 200, -40, 6, 40, rgb(206, 184, 140), p, seed + 13);
            tallGrass(-32, 150, H + 16, H + 86, p, seed + 20); tallGrass(220, 288, H + 30, H + 86, p, seed + 21);
            for (int i = 0; i < 4; i++) { const float bx = 40 + i * 60, by = H + 14 + (i & 1) * 6; blob(bx, by, 10, 4, lit(rgb(110, 100, 90), p, 0.05f), 1, 0.8f); }
            palm(-4, 192, 70, 1.2f, p, 0, seed + 3020); }
        break;
    default: return;
    }
    hiNight(night);
}

static void paintPlace(int scene, int kind, int tod, u32 seed) {
    switch (scene) {   /* the detailed painters (Dec 18) */
    case S_NEWBARK: paintNewBarkHi(kind, tod, seed); return;
    case S_CHERRY: paintCherrygroveHi(kind, tod, seed); return;
    case S_VIOLET: paintVioletHi(kind, tod, seed); return;
    case S_AZALEA: paintAzaleaHi(kind, tod, seed); return;
    case S_CIANWOOD: paintCianwoodHi(kind, tod, seed); return;
    case S_GOLDENROD: paintGoldenrodHi(kind, tod, seed); return;
    case S_OLIVINE: paintOlivineHi(kind, tod, seed); return;
    case S_ECRUTEAK: paintEcruteakHi(kind, tod, seed); return;
    case S_MAHOGANY: paintMahoganyHi(kind, tod, seed); return;
    case S_RAGE: paintLakeOfRageHi(kind, tod, seed); return;
    case S_BLACKTHORN: paintBlackthornHi(kind, tod, seed); return;
    case S_SILVER: paintMtSilverHi(kind, tod, seed); return;
    case S_PALLET: paintPalletHi(kind, tod, seed); return;
    case S_VIRIDIAN: paintViridianHi(kind, tod, seed); return;
    case S_PEWTER: paintPewterHi(kind, tod, seed); return;
    case S_CERULEAN: paintCeruleanHi(kind, tod, seed); return;
    case S_LAVENDER: paintLavenderHi(kind, tod, seed); return;
    case S_VERMILION: paintVermilionHi(kind, tod, seed); return;
    case S_CELADON: paintCeladonHi(kind, tod, seed); return;
    case S_FUCHSIA: paintFuchsiaHi(kind, tod, seed); return;
    case S_CINNABAR: paintCinnabarHi(kind, tod, seed); return;
    case S_INDIGO: paintIndigoHi(kind, tod, seed); return;
    case S_SAFFRON: paintSaffronHi(kind, tod, seed); return;
    default: if (scene >= S_R29 && scene < S_N) { paintRouteHi(scene, kind, tod, seed); return; } break;
    }
    const Tod pt = todPal(tod); const Tod *p = &pt; const int night = tod == 3;
    const int wet = kind == K_WATER || kind == K_LAKE || kind == K_SAND;
    const RGB hill = rgb(112, 136, 176), green = rgb(104, 164, 104), leaf = rgb(70, 140, 80), roofs[5] = { rgb(200, 78, 66), rgb(70, 112, 190), rgb(222, 142, 70), rgb(96, 150, 96), rgb(150, 90, 160) };
    const RGB wall = rgb(240, 232, 214);
    float H = wet ? 72 : 78;
    int g = G_GRASS;
    paintSky(p, tod, H, (int)H + 2);
    switch (scene) {
    case S_NEWBARK:   /* small quiet town, the lab, trees, the sea to the south-west */
        hillsBack(H, 14, hill, p, seed); nearRange(H, 6, green, p, seed); treeLine(H - 2, leaf, p, seed, 0.25f);
        wallL(140, H - 26, 222, H + 2, rgb(236, 236, 230), p, 0.1f); roofL(181, H - 25, 45, 11, 0, rgb(120, 130, 150), p, 0.1f);   /* the lab */
        windows(146, H - 20, 218, H - 4, 9, 8, 5, 4, night, p, 0.1f, 3);
        lmHouse(-24, H + 2, 30, 16, wall, roofs[0], night, p, 0.12f); lmHouse(32, H + 2, 28, 15, wall, roofs[2], night, p, 0.12f); lmHouse(86, H + 2, 28, 15, wall, roofs[1], night, p, 0.12f); lmHouse(236, H + 2, 28, 15, wall, roofs[3], night, p, 0.12f);
        for (int i = 0; i < 18; i++) blob(PX0 + rnd2(i, 1, seed) * PW, 10 + rnd2(i, 2, seed) * 60, 2, 1, lit(rgb(120, 190, 90), p, 0), 0.8f, 0.3f);   /* leaves in the wind */
        break;
    case S_CHERRY:    /* seaside town: the sea at the left, the centre and the shop, flowers */
        hillsBack(H, 16, hill, p, seed); sea(H - 6, H + 2, p); nearRange(H, 5, green, p, seed + 3);
        lmHouse(-22, H + 2, 28, 15, wall, roofs[1], night, p, 0.12f); lmCentre(30, H + 2, 0, night, p, 0.12f); lmCentre(88, H + 2, 1, night, p, 0.12f);
        lmHouse(140, H + 2, 30, 16, wall, roofs[4], night, p, 0.12f); lmHouse(196, H + 2, 28, 15, wall, roofs[0], night, p, 0.12f); lmHouse(250, H + 2, 28, 15, wall, roofs[2], night, p, 0.12f);
        break;
    case S_VIOLET:    /* Sprout Tower over its pond, old houses, the gym */
        hillsBack(H, 18, hill, p, seed); nearRange(H, 8, green, p, seed); treeLine(H - 3, leaf, p, seed, 0.3f);
        lmPagoda(200, H - 2, 3, 19, 28, rgb(150, 110, 76), rgb(80, 84, 100), 0, night, p, 0.15f);
        fillRect(160, H - 3, 244, H + 2, lit(rgb(80, 140, 190), p, 0.2f), 1);
        lmHouse(-10, H + 2, 32, 16, rgb(214, 190, 150), rgb(80, 84, 100), night, p, 0.12f); lmCentre(46, H + 2, 0, night, p, 0.12f); lmHouse(102, H + 2, 34, 17, rgb(214, 190, 150), rgb(110, 80, 70), night, p, 0.12f);
        g = G_PATH; break;
    case S_AZALEA:    /* at the edge of Ilex Forest: dark trees, the charcoal kiln, the old well */
        hillsBack(H, 10, hill, p, seed); pines(H + 2, rgb(40, 90, 60), p, seed, 0.2f);
        lmKiln(200, H + 2, night, p, 0.1f, seed); lmWellHut(30, H + 4, p, 0.1f);
        lmHouse(52, H + 3, 32, 15, rgb(214, 190, 150), rgb(70, 74, 92), night, p, 0.1f); lmHouse(110, H + 3, 30, 15, rgb(214, 190, 150), rgb(70, 74, 92), night, p, 0.1f); lmHouse(232, H + 3, 30, 15, rgb(214, 190, 150), rgb(70, 74, 92), night, p, 0.1f);
        g = G_PATH; break;
    case S_CIANWOOD:  /* cliffs over the sea, a few houses */
        sea(H - 4, H + 2, p); hillsBack(H - 4, 6, hill, p, seed);
        lmPeak(-10, H + 2, 60, 60, rgb(150, 130, 110), 0, p, 0.15f, seed); lmPeak(270, H + 2, 50, 50, rgb(150, 130, 110), 0, p, 0.15f, seed + 1);
        lmHouse(50, H + 2, 30, 15, wall, roofs[1], night, p, 0.12f); lmCentre(104, H + 2, 0, night, p, 0.12f); lmHouse(164, H + 2, 32, 16, wall, roofs[2], night, p, 0.12f);
        g = G_SANDY; break;
    case S_GOLDENROD: /* the big city: Radio Tower, the department store, the train line */
        farRange(H, 10, rgb(130, 150, 180), p, seed);
        for (int i = 0; i < 7; i++) {   /* hazy office blocks far back, so the Radio Tower stands out */
            const float x0 = PX0 + 8 + i * 46 + rnd2(i, 1, seed) * 10, h = 22 + rnd2(i, 2, seed) * 20;
            lmTowerBlock(x0, H - 4, 22 + rnd2(i, 3, seed) * 10, h, rgb(190, 196, 210), rgb(160, 168, 184), night, p, 0.5f, seed + (u32)i);
        }
        lmTowerBlock(36, H, 40, 60, rgb(236, 226, 200), rgb(200, 90, 60), night, p, 0.08f, 9);   /* department store */
        lmRadioTower(196, H, 70, night, p, 0.04f);
        lmBridge(H - 12, PX0, PX1, rgb(170, 170, 176), p, 0.15f);   /* the train line */
        g = G_PAVE; break;
    case S_OLIVINE:   /* the Lighthouse on its point, the harbour, the ship */
        hillsBack(H, 12, hill, p, seed); sea(H - 6, H + 2, p);
        lmShip(20, H - 2, 70, night, p, 0.2f);
        lmPeak(214, H + 2, 18, 40, rgb(150, 130, 110), 0, p, 0.1f, seed); lmLighthouse(214, H - 12, 62, night, p, 0.08f);
        lmHouse(96, H + 2, 30, 15, wall, roofs[1], night, p, 0.12f); lmCentre(146, H + 2, 0, night, p, 0.12f);
        g = G_PAVE; break;
    case S_ECRUTEAK:  /* old town: Bell Tower on the hill, the Burned Tower, red trees */
        hillsBack(H, 22, hill, p, seed); nearRange(H, 12, green, p, seed);
        paintTrees(H - 6, 10, 16, 20, rgb(196, 90, 56), p, seed + 60, 0, 0.3f);
        lmPagoda(214, H - 12, 9, 10, 18, rgb(170, 70, 50), rgb(90, 70, 60), 0, night, p, 0.2f);
        lmPagoda(40, H, 2, 14, 24, rgb(70, 56, 48), rgb(50, 44, 42), 1, night, p, 0.12f);
        paintOldTown(H + 4, p, seed + 61, night);
        g = G_PATH; break;
    case S_MAHOGANY:  /* little mountain town among pines */
        lmPeak(40, H, 50, 70, rgb(120, 130, 160), 1, p, 0.4f, seed); lmPeak(200, H, 64, 80, rgb(120, 130, 160), 1, p, 0.4f, seed + 2);
        pines(H + 2, rgb(44, 96, 70), p, seed, 0.2f);
        lmHouse(40, H + 3, 30, 15, rgb(214, 190, 150), rgb(90, 70, 70), night, p, 0.1f); lmCentre(96, H + 3, 1, night, p, 0.1f); lmHouse(144, H + 3, 32, 15, rgb(214, 190, 150), rgb(70, 74, 92), night, p, 0.1f);
        g = G_PATH; break;
    case S_RAGE:      /* the wide lake in a ring of forest and mountains */
        lmPeak(60, H - 6, 34, 90, rgb(110, 120, 160), 0, p, 0.45f, seed); lmPeak(220, H - 6, 40, 90, rgb(110, 120, 160), 0, p, 0.45f, seed + 1);
        pines(H - 4, rgb(50, 96, 72), p, seed, 0.35f);
        if (!wet) { paintWater(H - 2, p, seed + 3); paintGround(150, rgb(110, 170, 90), rgb(160, 170, 120), K_GRASS, p, seed + 9); paintTufts(150, rgb(84, 150, 70), p, seed + 90, 14); return; }
        break;
    case S_BLACKTHORN: /* a town walled in by dark cliffs */
        for (int s = 0; s < 3; s++) lmPeak(20 + s * 110, H + 2, 70 + s * 8, 70, rgb(96, 92, 110), 0, p, 0.15f, seed + s);
        lmHouse(10, H + 3, 32, 16, rgb(200, 190, 180), rgb(60, 70, 110), night, p, 0.1f); lmCentre(70, H + 3, 0, night, p, 0.1f);
        wallL(150, H - 30, 240, H + 3, rgb(150, 140, 150), p, 0.1f); roofL(195, H - 29, 50, 14, 2, rgb(60, 70, 110), p, 0.1f);   /* the gym */
        g = G_PATH; break;
    case S_SILVER:    /* the mountain itself fills the sky */
        lmPeak(128, H + 2, 74, 170, rgb(110, 116, 140), 1, p, 0.2f, seed);
        pines(H + 2, rgb(40, 80, 64), p, seed, 0.2f);
        g = G_DIRT; break;
    case S_PALLET:    /* two houses and the professor's lab, the sea to the south */
        hillsBack(H, 10, hill, p, seed); treeLine(H - 1, leaf, p, seed, 0.25f);
        lmHouse(10, H + 2, 30, 16, wall, roofs[0], night, p, 0.12f); lmHouse(70, H + 2, 30, 16, wall, roofs[0], night, p, 0.12f);
        wallL(150, H - 24, 246, H + 2, rgb(236, 236, 230), p, 0.1f); roofL(198, H - 23, 52, 11, 0, rgb(170, 160, 150), p, 0.1f); windows(156, H - 18, 242, H - 4, 10, 8, 5, 4, night, p, 0.1f, 4);
        break;
    case S_VIRIDIAN:  /* green town at the edge of the forest */
        pines(H, rgb(40, 96, 60), p, seed, 0.3f);
        lmCentre(0, H + 2, 0, night, p, 0.1f); lmCentre(58, H + 2, 1, night, p, 0.1f); lmHouse(106, H + 2, 32, 16, wall, roofs[3], night, p, 0.1f); lmHouse(166, H + 2, 32, 16, wall, roofs[3], night, p, 0.1f); lmHouse(226, H + 2, 32, 16, wall, roofs[1], night, p, 0.1f);
        g = G_PATH; break;
    case S_PEWTER:    /* grey stone town under the mountains, the museum */
        lmPeak(60, H, 50, 90, rgb(130, 120, 110), 0, p, 0.35f, seed); lmPeak(210, H, 60, 90, rgb(130, 120, 110), 0, p, 0.35f, seed + 1);
        wallL(110, H - 20, 190, H + 2, rgb(206, 196, 180), p, 0.1f); roofL(150, H - 19, 44, 12, 0, rgb(120, 110, 100), p, 0.1f);   /* museum */
        for (float cx = 118; cx < 186; cx += 12) rectL(cx, H - 18, cx + 3, H + 2, rgb(230, 224, 210), p, 0.1f);
        lmHouse(-8, H + 2, 30, 15, rgb(200, 196, 190), roofs[1], night, p, 0.1f); lmHouse(212, H + 2, 30, 15, rgb(200, 196, 190), roofs[0], night, p, 0.1f);
        g = G_DIRT; break;
    case S_CERULEAN:  /* the river and its bridge, houses, the cape behind */
        hillsBack(H, 16, hill, p, seed); nearRange(H, 6, green, p, seed);
        lmHouse(-16, H + 2, 30, 16, wall, roofs[1], night, p, 0.12f); lmCentre(40, H + 2, 0, night, p, 0.12f); lmHouse(168, H + 2, 32, 16, wall, roofs[1], night, p, 0.12f); lmHouse(226, H + 2, 30, 15, wall, roofs[4], night, p, 0.12f);
        fillRect(106, H - 2, 160, H + 3, lit(rgb(80, 140, 200), p, 0.2f), 1); lmBridge(H - 2, 104, 166, rgb(200, 190, 170), p, 0.15f);
        break;
    case S_LAVENDER:  /* small purple town, the radio tower, a quiet dusk */
        hillsBack(H, 20, rgb(120, 110, 160), p, seed);
        lmRadioTower(196, H + 2, 80, night, p, 0.12f);
        lmHouse(0, H + 3, 30, 15, wall, rgb(130, 90, 170), night, p, 0.1f); lmCentre(54, H + 3, 0, night, p, 0.1f); lmHouse(112, H + 3, 30, 15, wall, rgb(130, 90, 170), night, p, 0.1f);
        for (int y = 0; y < 192; y++) for (int x = PX0; x < PX1; x++) blend(x, y, rgb(150, 110, 190), 0.08f);
        g = G_PATH; break;
    case S_VERMILION: /* the port: the ship at the dock, warehouses */
        hillsBack(H, 10, hill, p, seed); sea(H - 6, H + 2, p);
        lmShip(150, H - 1, 100, night, p, 0.15f);
        for (int i = 0; i < 3; i++) wallL(10 + i * 38, H - 14, 44 + i * 38, H + 2, rgb(190, 176, 150), p, 0.1f);
        lmCentre(-20, H + 2, 0, night, p, 0.1f);
        g = G_PAVE; break;
    case S_CELADON:   /* the tall department store, the condominiums, many trees */
        farRange(H, 8, rgb(130, 150, 180), p, seed);
        lmTowerBlock(30, H, 44, 70, rgb(230, 224, 210), rgb(90, 150, 100), night, p, 0.1f, 11);
        lmTowerBlock(170, H, 50, 54, rgb(210, 206, 200), rgb(150, 150, 160), night, p, 0.1f, 12);
        treeLine(H + 1, rgb(70, 140, 80), p, seed + 3, 0.15f);
        g = G_PAVE; break;
    case S_SAFFRON:   /* the tall company tower in the middle of the city */
        paintTowers(H, p, seed + 61, night);
        lmTowerBlock(100, H, 56, 110, rgb(170, 180, 196), rgb(120, 130, 150), night, p, 0.05f, 13);
        lmBridge(H - 16, PX0, PX1, rgb(170, 170, 176), p, 0.15f);   /* the magnet train */
        g = G_PAVE; break;
    case S_FUCHSIA:   /* the safari's gate and its trees, ponds */
        hillsBack(H, 16, hill, p, seed); paintTrees(H - 1, 12, 22, 16, rgb(60, 130, 70), p, seed + 80, 0, 0.25f);
        wallL(80, H - 30, 180, H + 2, rgb(220, 200, 150), p, 0.1f); roofL(130, H - 29, 56, 14, 0, rgb(150, 100, 60), p, 0.1f);   /* the safari's gate */
        rectL(118, H - 12, 142, H + 2, rgb(60, 44, 34), p, 0.1f);
        lmCentre(4, H + 2, 0, night, p, 0.1f); lmHouse(196, H + 2, 30, 15, wall, roofs[2], night, p, 0.1f);
        g = G_PATH; break;
    case S_CINNABAR:  /* the island after the eruption: the volcano, the sea all round */
        sea(H - 8, H + 2, p);
        lmVolcano(170, H + 2, 46, night, p, 0.1f, seed);
        lmCentre(50, H + 2, 0, night, p, 0.1f);
        g = G_DIRT; break;
    case S_INDIGO:    /* the league building on its plateau */
        for (int s = 0; s < 3; s++) lmPeak(-20 + s * 140, H + 2, 50, 80, rgb(110, 116, 140), 1, p, 0.35f, seed + s);
        wallL(70, H - 26, 186, H + 2, rgb(236, 220, 190), p, 0.08f); roofL(128, H - 25, 64, 18, 2.5f, rgb(200, 90, 50), p, 0.08f);
        windows(76, H - 20, 180, H - 4, 9, 8, 5, 4, night, p, 0.08f, 6);
        g = G_PAVE; break;
    case S_R29: case S_R30:   /* gentle grass routes: ledges, round trees, apricorns */
        hillsBack(H, 14, hill, p, seed); nearRange(H, 7, green, p, seed); treeLine(H - 1, leaf, p, seed, 0.25f);
        placeGround(H, g, kind, p, seed);
        if (!wet) { ledge(H + 22, p, seed); lmTree(-6, H + 14, 12, leaf, scene == S_R29 ? 0 : 1, p, 0.05f, seed); lmTree(262, H + 16, 14, leaf, scene == S_R29 ? 2 : 0, p, 0.05f, seed + 1); }
        return;
    case S_R32:       /* the long route south: the pier, Union Cave's mountain ahead */
        lmPeak(200, H, 46, 80, rgb(140, 130, 120), 0, p, 0.35f, seed); hillsBack(H, 10, hill, p, seed); nearRange(H, 6, green, p, seed);
        caveMouth(200, H - 2, 6, p, 0.3f);
        fillRect(-30, H - 4, 60, H + 2, lit(rgb(70, 140, 200), p, 0.2f), 1); lmBridge(H - 4, -30, 50, rgb(160, 120, 80), p, 0.15f);
        treeLine(H, leaf, p, seed + 7, 0.2f);
        break;
    case S_R33:       /* the route where it always rains */
        lmPeak(80, H, 40, 90, rgb(110, 110, 120), 0, p, 0.4f, seed); nearRange(H, 8, rgb(90, 130, 96), p, seed); treeLine(H, rgb(60, 110, 74), p, seed, 0.3f);
        placeGround(H, G_PATH, kind == K_PLAIN || kind == K_GRASS ? K_PUDDLE : kind, p, seed);
        rain(p, seed); return;
    case S_R34:       /* the day-care's fence, Goldenrod's skyline far away */
        for (int i = 0; i < 10; i++) { const float x0 = 120 + i * 14, h = 18 + rnd2(i, 1, seed) * 26; rectL(x0, H - h, x0 + 11, H, rgb(170, 180, 200), p, 0.5f); }
        lmRadioTower(214, H, 56, night, p, 0.45f);
        nearRange(H, 4, green, p, seed); treeLine(H, leaf, p, seed, 0.2f);
        lmHouse(20, H + 6, 32, 16, wall, roofs[2], night, p, 0.05f);
        placeGround(H, g, kind, p, seed);
        if (!wet) fence(H + 18, PX0, PX1, rgb(240, 236, 226), 12, p, 0.05f);
        return;
    case S_R35: case S_R36:   /* grass, ponds, the park and the gate, Goldenrod or the ruins far away */
        hillsBack(H, 14, hill, p, seed); nearRange(H, 7, green, p, seed);
        if (scene == S_R35) { for (int i = 0; i < 6; i++) { const float x0 = 20 + i * 12, h = 16 + rnd2(i, 1, seed) * 22; rectL(x0, H - h, x0 + 9, H, rgb(170, 180, 200), p, 0.5f); } lmRadioTower(44, H, 48, night, p, 0.5f); }
        else lmPagoda(60, H - 2, 3, 10, 14, rgb(150, 110, 76), rgb(80, 84, 100), 0, night, p, 0.5f);
        treeLine(H, leaf, p, seed, 0.2f);
        wallL(170, H - 12, 220, H + 2, rgb(220, 214, 196), p, 0.1f); roofL(195, H - 11, 28, 7, 0, rgb(120, 130, 150), p, 0.1f);   /* the gate house */
        break;
    case S_R37:       /* three apricorn trees, Ecruteak's tower ahead */
        hillsBack(H, 18, hill, p, seed); lmPagoda(200, H - 6, 9, 7, 13, rgb(170, 70, 50), rgb(90, 70, 60), 0, night, p, 0.45f);
        nearRange(H, 6, green, p, seed); treeLine(H, leaf, p, seed, 0.25f);
        placeGround(H, g, kind, p, seed);
        if (!wet) { lmTree(-4, H + 20, 13, leaf, 1, p, 0.05f, seed); lmTree(40, H + 12, 10, leaf, 2, p, 0.1f, seed + 1); lmTree(262, H + 20, 13, leaf, 3, p, 0.05f, seed + 2); }
        return;
    case S_R38: case S_R39:   /* farm country: fences, Moomoo Farm's barn, the sea at the west */
        hillsBack(H, 12, hill, p, seed);
        if (scene == S_R39) sea(H - 5, H + 2, p);
        nearRange(H, 5, green, p, seed + 2);
        lmBarn(150, H + 2, night, p, 0.1f); lmHouse(60, H + 2, 30, 15, wall, roofs[0], night, p, 0.12f);
        placeGround(H, g, kind, p, seed);
        if (!wet) fence(H + 16, PX0, PX1, rgb(240, 236, 226), 12, p, 0.05f);
        return;
    case S_R40:       /* open sea, the city and its Lighthouse behind, rocks of the Whirl Islands */
        sea(H - 4, H + 2, p);
        lmLighthouse(40, H - 2, 50, night, p, 0.3f); lmHouse(60, H - 1, 22, 10, wall, roofs[1], night, p, 0.35f);
        for (int i = 0; i < 4; i++) lmPeak(150 + i * 32, H + 1, 10 + rnd2(i, 1, seed) * 10, 14, rgb(130, 120, 110), 0, p, 0.3f, seed + i);
        if (!wet) g = G_SANDY;
        break;
    case S_R42:       /* between Mt. Mortar's peaks: caves in the rock, ponds */
        for (int s = 0; s < 3; s++) lmPeak(10 + s * 120, H + 2, 54 + s * 6, 70, rgb(140, 120, 104), 0, p, 0.2f, seed + s);
        caveMouth(10, H - 6, 6, p, 0.2f); caveMouth(130, H - 4, 7, p, 0.2f); caveMouth(250, H - 6, 6, p, 0.2f);
        treeLine(H + 2, leaf, p, seed, 0.15f);
        break;
    case S_R43:       /* tall grass among pines on the way to the lake */
        hillsBack(H, 22, hill, p, seed); pines(H, rgb(46, 100, 70), p, seed, 0.25f);
        wallL(110, H - 12, 150, H + 2, rgb(220, 214, 196), p, 0.1f); roofL(130, H - 11, 22, 7, 0, rgb(120, 130, 150), p, 0.1f);
        placeGround(H, g, kind, p, seed);
        if (!wet) paintTufts(H, rgb(70, 140, 64), p, seed + 91, 40);
        return;
    case S_R44:       /* cold road under the icy mountain */
        lmPeak(150, H, 80, 120, rgb(150, 170, 200), 1, p, 0.3f, seed); caveMouth(150, H - 4, 8, p, 0.2f);
        pines(H + 2, rgb(50, 96, 84), p, seed, 0.2f);
        placeGround(H, G_DIRT, kind, p, seed);
        if (!wet) for (int i = 0; i < 5; i++) blob(PX0 + rnd2(i, 4, seed) * PW, H + 20 + rnd2(i, 5, seed) * 60, 24, 6, lit(rgb(240, 244, 252), p, 0), 0.9f, 0.1f);
        return;
    case S_R45:       /* steep rocky mountainside, one-way ledges */
        for (int s = 0; s < 3; s++) lmPeak(-10 + s * 130, H + 4, 70, 80, rgb(140, 124, 110), 0, p, 0.15f, seed + s);
        pines(H + 2, rgb(56, 100, 74), p, seed, 0.15f);
        placeGround(H, G_DIRT, kind, p, seed);
        if (!wet) { ledge(H + 18, p, seed); ledge(H + 44, p, seed + 1); }
        return;
    case S_R26:       /* the coast road to the League: rocks, the falls in the cliff */
        sea(H - 4, H + 2, p);
        lmPeak(200, H + 2, 70, 80, rgb(130, 120, 110), 0, p, 0.15f, seed); lmFalls(200, H - 50, H + 2, 6, tod, seed);
        lmPeak(30, H + 2, 40, 60, rgb(130, 120, 110), 0, p, 0.2f, seed + 1);
        g = G_PATH; break;
    case S_R28:       /* pines and Mt. Silver beyond */
        lmPeak(140, H - 2, 90, 150, rgb(120, 126, 150), 1, p, 0.35f, seed); pines(H + 2, rgb(40, 86, 64), p, seed, 0.2f);
        g = G_DIRT; break;
    case S_PARK:      /* the fountain, lawns, benches and hedges */
        hillsBack(H, 12, hill, p, seed); paintTrees(H - 1, 12, 22, 18, rgb(64, 126, 78), p, seed + 80, 0, 0.25f);
        placeGround(H, g, kind, p, seed);
        if (!wet) { for (int i = 0; i < 9; i++) blob(PX0 + 8 + i * 38, H + 6, 18, 7, lit(rgb(56, 120, 64), p, 0), 1, 0.4f);
            lmFountain(128, H + 14, p, 0.05f, seed); for (int i = 0; i < 2; i++) { const float bx = i ? 210 : 20; rectL(bx, H + 16, bx + 26, H + 19, rgb(170, 120, 80), p, 0); rectL(bx, H + 11, bx + 26, H + 13, rgb(170, 120, 80), p, 0); }
            groundDots(H + 22, 60, rgb(240, 90, 110), rgb(250, 220, 90), 2.5f, p, seed + 31); }
        return;
    case S_ALPH:      /* the ruins' stone chambers on the grassy plateau */
        hillsBack(H, 18, hill, p, seed); nearRange(H, 8, green, p, seed);
        lmRuin(40, H + 2, 18, 16, night, p, 0.15f); lmRuin(196, H + 2, 22, 18, night, p, 0.15f); lmRuin(120, H - 2, 12, 10, night, p, 0.35f);
        placeGround(H, g, kind, p, seed);
        if (!wet) groundDots(H, 24, rgb(176, 160, 128), rgb(150, 136, 110), 5, p, seed + 30);
        return;
    case S_BELLCHIME: /* the autumn path right under the Bell Tower */
        hillsBack(H, 22, rgb(130, 136, 170), p, seed);
        lmPagoda(150, H - 2, 9, 12, 22, rgb(170, 70, 50), rgb(90, 70, 60), 0, night, p, 0.1f);
        paintTrees(H + 2, 18, 30, 16, rgb(214, 110, 50), p, seed + 50, 0, 0.2f);
        g = G_AUTUMN; break;
    case S_KANTO_GRASS:
        hillsBack(H, 16, hill, p, seed); nearRange(H, 7, green, p, seed); treeLine(H - 1, leaf, p, seed, 0.25f);
        placeGround(H, g, kind, p, seed);
        if (!wet) { lmTree(-4, H + 16, 12, leaf, 0, p, 0.05f, seed); fence(H + 30, 150, PX1, rgb(240, 236, 226), 12, p, 0.05f); }
        return;
    case S_NUGGET:    /* the long bridge north of Cerulean, the cape */
        hillsBack(H, 14, hill, p, seed); fillRect(PX0, H - 4, PX1, H + 2, lit(rgb(80, 140, 200), p, 0.2f), 1);
        lmBridge(H - 3, 60, 200, rgb(170, 130, 90), p, 0.15f); treeLine(H - 1, leaf, p, seed, 0.2f);
        break;
    case S_MTMOON:    /* the rocky mountain range with its cave */
        for (int s = 0; s < 3; s++) lmPeak(20 + s * 110, H + 2, 56, 80, rgb(120, 112, 120), 0, p, 0.2f, seed + s);
        caveMouth(130, H - 2, 8, p, 0.2f);
        g = G_DIRT; break;
    case S_CYCLING:   /* the long bridge over the sea */
        sea(H - 6, H + 2, p);
        lmBridge(H - 20, PX0, PX1, rgb(200, 200, 206), p, 0.15f);
        g = G_PAVE; break;
    case S_KANTO_SEA:
        sea(H - 6, H + 2, p);
        lmPeak(60, H + 2, 18, 40, rgb(150, 150, 170), 1, p, 0.4f, seed); lmVolcano(220, H + 2, 14, night, p, 0.45f, seed + 2);
        if (!wet) g = G_SANDY;
        break;
    case S_SAFARI:    /* rest houses and wild grassland */
        hillsBack(H, 22, rgb(150, 136, 120), p, seed);
        for (int i = 0; i < 7; i++) { const float x0 = PX0 + 20 + i * 50 + rnd2(i, 1, seed) * 20, by = H + 2, h = 14 + rnd2(i, 3, seed) * 8;
            rectL(x0 - 1, by - h, x0 + 1, by, rgb(96, 70, 50), p, 0.1f); blob(x0, by - h, 16, 4, lit(rgb(96, 128, 64), p, 0.1f), 1, 0.3f); }
        lmHouse(110, H + 2, 32, 14, rgb(220, 200, 150), rgb(150, 100, 60), night, p, 0.1f);
        g = G_SANDY; break;
    case S_R47:       /* sea cliffs */
        sea(H - 6, H + 2, p);
        lmPeak(-10, H + 2, 90, 60, rgb(140, 126, 110), 0, p, 0.1f, seed); lmPeak(266, H + 2, 80, 60, rgb(140, 126, 110), 0, p, 0.1f, seed + 1);
        lmFalls(28, H - 60, H + 2, 4, tod, seed);
        g = G_DIRT; break;
    default: break;
    }
    placeGround(H, g, kind, p, seed);
}
static void edgeCopy(void) {   /* one more texel around the picture for the GPU's band edges */
    for (int y = 0; y < 192; y++) { u32 *row = gBuf + (y + 24) * 512; row[72 + PX0 - 1] = row[72 + PX0]; row[72 + PX1] = row[72 + PX1 - 1]; }
    memcpy(gBuf + 23 * 512, gBuf + 24 * 512, 512 * 4); memcpy(gBuf + 216 * 512, gBuf + 215 * 512, 512 * 4);
}
/* used by tools/battle_area_preview.c on a PC: paint kind k at time of day tod into buf (512x256) */
/* the scene for this battle: the map section's own picture when outdoors, else 0 */
static int sceneFor(int k) { const int sc = placeScene(noteSec); return sc && outdoorKind(k) ? sc : 0; }
static void paintFor(int k, int sc, int tod) { if (sc) paintPlace(sc, k, tod, 0x5EED1234u + (u32)sc * 131u); else paintArt(k, tod, 0x5EED1234u + (u32)k * 77u); edgeCopy(); }
void P3DS_BaPaintSceneForPreview(u32 *buf, int sc, int k, int tod) { gBuf = buf; paintFor(k, sc % S_N, tod & 3); }
int P3DS_BaSceneCount(void) { return S_N; }
const char *P3DS_BaSceneName(int sc) { return kSceneName[sc % S_N]; }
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
static int artKind = -1, artTod = -1, artScene = -1;
static void artPrepare(void) {
    const int k = placeKindFull(noteBg, noteTerrain); if (k < 0) return;
    const int tod = todNow(), sc = sceneFor(k); if (artPic && k == artKind && tod == artTod && sc == artScene) return;
    if (!picAlloc(&artPic)) { PSPNativeMemLog("[BATTLEBG] art: no memory to paint"); return; }
    const unsigned t0 = msNow(); gBuf = artPic; paintFor(k, sc, tod); artKind = k; artTod = tod; artScene = sc;
    static unsigned n; if (n++ < 40) PSPNativeMemLog("[BATTLEBG] art painted: %s%s%s, %s in %u ms", sc ? kSceneName[sc] : kKindName[k], sc ? " on " : "", sc ? kKindName[k] : "", kTodName[tod], msNow() - t0);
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
        if (artKind != k || artTod < 0 || artScene != sceneFor(k)) artPrepare();   /* the menu was switched to ART after the battle was set up */
        if (artKind == k && artPic) { PSPNativeMemLog("[BATTLEBG] art shown: %s%s%s, %s (battle bg %d, terrain %d, map '%s', section %d)", artScene > 0 ? kSceneName[artScene] : kKindName[k], artScene > 0 ? " on " : "", artScene > 0 ? kKindName[k] : "", kTodName[artTod], noteBg, noteTerrain, noteName, noteSec); return artPic; }
    }
    return NULL;
}
/* gpucomp.c, the battle ended: the next battle starts clean */
void P3DS_BaBattleEnd(void) { noteBg = noteTerrain = noteSec = -1; noteName[0] = 0; camHold = camFail = camGrabbed = 0; camDrawn = 0; camKind = -1; }
