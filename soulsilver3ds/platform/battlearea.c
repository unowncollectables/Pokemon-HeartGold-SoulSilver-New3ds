/* Battle area (L+R+Y > DEBUG > Battle area, key battle_area: 0 OFF (default), 1 CAMERA; L+R+Y > DEBUG > Battle camera, key
 * battle_camera: 0 CLOSE, 1 WIDE (default), 2 HIGH). Nathan, 2026-12-18: "lets just try both it wont hurt if they are toggles";
 * 2026-12-19, after testing: "the art section all looks like shit scrap it, but the camera ... if we improved this alot could
 * actually be awesome". ART (the painted backdrops) is gone; a saved battle_area=2 reads as CAMERA (render3ds.cpp).
 *
 * CAMERA replaces only the backdrop of the game's battle background (BG3). The game paints the two platforms into the same BG3
 * tiles after the intro (pret BattleSystem_SetBackground: platform pixels are palette index 0x71..0x7F in tiles 608 and up);
 * gpucomp.c draws those pixels again on top of the picture, so the platforms never go away.
 *
 * Hook 0340 notes the place type when the battle is set up (battle_setup.c), holds the overworld for a few black frames after
 * the encounter wipe (encounter.c, case 1 of each encounter task, at most kHoldMax frames) and, on those frames only, draws the
 * field's map and buildings from the battle camera, with no player, partner, NPCs, visible wild Pokemon or effects
 * (fieldmap_native.c ov01_021E6220). Hook 0341 (2026-12-19) points that camera the way the player faces (a trainer battle
 * starts with you facing the trainer) and takes the look target's height; it also stops the camera short of a wall, tree or
 * cliff right behind you (the first tile you could not walk onto) and raises it a little. Without 0341 the camera faces north.
 * render3ds.cpp takes the 3D picture; here the empty pixels (past the loaded map) get a time-of-day sky, the far part of the
 * picture gets a little haze and softening (it hides the map's edge and the DS textures' stripes at a low angle), and the
 * first picture since start-up is saved to sdmc:/3ds/soulsilver3ds/battle_area_camera.bmp so it can be checked on a PC. No picture
 * (screen never black, no hook, a battle that does not start from the overworld) or an empty one (under 1 in 50 pixels drawn)
 * = the game's own background, logged.
 *
 * Gym leaders' and Elite Four rooms and the Battle Frontier keep the game's art. Frames the CPU composes keep the game's own
 * background (counted in the "[BATTLEBG] battle over" line). Never touches the save. Plain C, no 3DS headers. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <time.h>
#ifdef SS3DS
extern unsigned long long osGetTime(void);
static unsigned msNow(void) { return (unsigned)osGetTime(); }
#else
static unsigned msNow(void) { return (unsigned)(clock() * 1000ull / CLOCKS_PER_SEC); }
#endif

typedef uint32_t u32;
typedef uint8_t u8;
typedef uint16_t u16;

extern void PSPNativeMemLog(const char *, ...);
extern void P3DS_LogPin(int slot, const char *line);   /* logring.c: written again at the top of a new log.txt when the log rolls over */
extern void P3DS_LogPinBattle(const char *line);       /* logring.c: one line per battle, the last 6 kept the same way (2026-12-27) */
/* soulsilver3ds/full/build/ss3ds_sbc.o (sbc_bby_port.py, 2026-12-27): +1 each time a model's upright flat piece (NNS Y-billboard
   node) is turned to face the camera. The port used to drop that turn: the field camera always looks north, where it changes
   nothing, but the battle camera looking east, west or south saw those pieces edge on or from behind (Nathan: "the render 2d and
   like are not pointing the right way"). Counted over the camera's shots for the log. */
unsigned SS3DS_BbyCount; static unsigned bbyAtHold;
extern unsigned G3G_LiveEdge[4];   /* g3gpu.c: the kept scene's triangles past each DS edge */
/* Stand up trees (2027-01-02, Nathan with a CAMERA photo: "not turning the trees towards us"; he picked "Stand them up"). The map draws
   a tree as a picture on a panel that leans back towards the field camera, which always looks north from above; the battle camera saw
   those panels from the side or squashed. g3soft.cpp / treestand.c stand each leaning see-through panel up on its bottom edge and turn
   it to the battle camera, on the camera frames only. L+R+Y > DEBUG > Stand up trees (key battle_trees, default ON); OFF still counts. */
extern void G3S_TreeStandFrame(int mode);                 /* g3soft.cpp: 2 stand up, 1 count only, 0 the frame's end */
extern void G3S_TreeStandStats(unsigned *o, int reset);   /* g3soft.cpp: found, stood, split, joined, opaque, capped, frames */
extern int P3DS_BattleTreesCfg(void);                     /* render3ds.cpp: 1 = Stand up trees ON */
static unsigned treesPic[7];                              /* the counts at the last picture, for the battle's summary line */
#include <stdarg.h>
/* a log line that also stays in the rolled-over log (slot: 1 setting, 2 last camera picture, 3 last battle) */
static void logPin(int slot, const char *fmt, ...) {
    char b[400]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    PSPNativeMemLog("%s", b); P3DS_LogPin(slot, b);
}
extern int P3DS_BattleAreaCfg(void);     /* render3ds.cpp: 0 OFF, 1 CAMERA */
extern int P3DS_BattleCameraCfg(void);   /* render3ds.cpp: 0 CLOSE, 1 WIDE, 2 HIGH */
extern int P3DS_BattleLiveCfg(void);     /* render3ds.cpp: 1 = Battle area LIVE (CAMERA plus the scene drawn again in battle) */
/* render3ds.cpp, Battle layout NATIVE (2026-12-24): the battle's 256x192 sits this many rows lower on the Native wide screen (0 or 24).
   P3DS_BattleOy: this battle, now (0 outside battle, in the summary or the settings); P3DS_BattleOyCfg: what the next battle will use.
   The place picture stays where the camera put it on the screen, so the battle's DS row y shows the picture's row y + that offset. */
extern int P3DS_BattleOy(void); extern int P3DS_BattleOyCfg(void);
/* g3gpu.c (battle_area LIVE) */
extern void G3G_LiveRecord(int on); extern int G3G_LiveLatch(float A, float B, float *sOut, char *why, int whyN);
extern void G3G_LiveFree(void); extern int G3G_LiveKept(void); extern void *G3G_LiveRender(void *base, const float *p);
extern int P3DS_InField, P3DS_InBattle;
extern unsigned char PSPNative_GfxRegisters[];

/* pret include/constants/battle.h */
enum { BG_GENERAL, BG_OCEAN, BG_CITY, BG_FOREST, BG_MOUNTAIN, BG_SNOW, BG_BUILDING_1, BG_BUILDING_2, BG_BUILDING_3,
       BG_CAVE_1, BG_CAVE_2, BG_CAVE_3, BG_WILL };
enum { T_PLAIN, T_SAND, T_GRASS, T_PUDDLE, T_MOUNTAIN, T_CAVE, T_SNOW, T_WATER, T_ICE, T_BUILDING, T_GREAT_MARSH, T_UNKNOWN, T_WILL };
/* the place kinds: only for the log, caves and indoors (their own camera pose) and the special rooms (no picture) */
enum { K_GRASS, K_PLAIN, K_FOREST, K_CITY, K_MOUNTAIN, K_SNOW, K_WATER, K_SAND, K_PUDDLE, K_CAVE, K_INDOOR, K_N };
static const char *const kKindName[K_N] = { "grass", "path", "forest", "town", "mountain", "snow", "water", "beach", "puddles", "cave", "indoors" };
static const char *const kFrameName[3] = { "CLOSE", "WIDE", "HIGH" };
static const char *const kDirName[4] = { "north", "south", "west", "east" };

/* ---------------------------------------------------------------- place type (hook 0340, battle_setup.c) */
static volatile int noteBg = -1, noteTerrain = -1, noteN;
void P3DS_BattleAreaNote(int battleBg, int terrain) {
    noteBg = battleBg; noteTerrain = terrain; noteN++;
    static unsigned n; const int cfg = P3DS_BattleAreaCfg();
    if (n++ < 40) logPin(1, "[BATTLEBG] place noted: battle bg %d, terrain %d (Battle area %s, Battle camera %s)", battleBg, terrain,
                         cfg == 1 ? "CAMERA" : "OFF", kFrameName[(unsigned)P3DS_BattleCameraCfg() <= 2 ? P3DS_BattleCameraCfg() : 1]);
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

/* ---------------------------------------------------------------- picture helpers (512x256 RGBA8, texel (x+72, y+24) = DS pixel (x, y)) */
typedef struct { float r, g, b; } RGB;
static RGB rgb(int r, int g, int b) { RGB c = { r / 255.0f, g / 255.0f, b / 255.0f }; return c; }
static RGB mixc(RGB a, RGB b, float t) { if (t < 0) t = 0; if (t > 1) t = 1; RGB c = { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t }; return c; }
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

/* the picture covers the whole 400x240 top screen of Native wide (2026-12-22, Nathan: "if you can make the wide view stop smearing the
   edges"): DS x -72..327, rows -24..215. The battle draws DS -32..287 x 0..191 (picture and side strips); gpuscale.c draws the rest of
   the screen around it from the picture too, where the native wide field picture brought those pixels (P3DS_BaPicFull) */
#define PX0 (-72)
#define PX1 328
#define PW (PX1 - PX0)
#define PY0 (-24)
#define PY1 216
#define PH (PY1 - PY0)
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

/* 2026-12-22: skyNeed (PW x PH, NULL = all) marks the pixels the camera picture will show sky in (not drawn by every shot);
   the rest are covered by the 3D picture, so the clouds and glow are worked out only where they show (about a third of a WIDE
   picture outdoors). This sky was most of the time spent putting the picture together in the black frames before a battle. */
static const u8 *skyNeed;
#define SKY_SKIP(x, y) (skyNeed && (unsigned)((x) - PX0) < (unsigned)PW && (unsigned)((y) - PY0) < (unsigned)PH && !skyNeed[((y) - PY0) * PW + ((x) - PX0)])
/* sky from y 0 to the horizon H (and below it, so holes in a camera picture read as distance) */
static void paintSky(const Tod *p, int tod, float H, int y1) {
    for (int y = PY0; y < y1; y++) {
        const float t = clampf(y / (H > 1 ? H : 1), 0, 1);
        const RGB base = mixc(p->top, p->bot, powf(t, 1.6f));
        for (int x = PX0; x < PX1; x++) {
            if (SKY_SKIP(x, y)) continue;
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
            if (y < PY0 || y >= y1 || SKY_SKIP(x, y)) continue;
            const float d = sqrtf((x - mx) * (x - mx) + (y - my) * (y - my));
            blend(x, y, rgb(140, 160, 210), clampf((r + 6 - d) / 6, 0, 1) * 0.25f);
            blend(x, y, rgb(246, 244, 226), clampf(r + 0.5f - d, 0, 1));
        }
    } else if (tod == 0 || tod == 2) {   /* low sun glow at the horizon */
        const float sx = tod == 0 ? 40.0f : 230.0f;
        for (int y = PY0; y < y1; y++) for (int x = PX0; x < PX1; x++) {
            if (SKY_SKIP(x, y)) continue;
            const float d = sqrtf((x - sx) * (x - sx) * 0.25f + (y - H) * (y - H));
            blend(x, y, tod == 0 ? rgb(255, 236, 190) : rgb(255, 176, 110), clampf(1 - d / 70.0f, 0, 1) * 0.55f);
        }
    }
}

static void edgeCopy(void) {   /* one more texel around the picture for the GPU's band edges (the texture's left and top edges clamp by themselves) */
    for (int y = PY0; y < PY1; y++) { u32 *row = gBuf + (y + 24) * 512; if (72 + PX0 > 0) row[72 + PX0 - 1] = row[72 + PX0]; row[72 + PX1] = row[72 + PX1 - 1]; }
    if (PY0 + 24 > 0) memcpy(gBuf + (PY0 + 23) * 512, gBuf + (PY0 + 24) * 512, 512 * 4);
    memcpy(gBuf + (PY1 + 24) * 512, gBuf + (PY1 + 23) * 512, 512 * 4);
}

/* ---------------------------------------------------------------- CAMERA (hook 0340/0341 game side) */
/* kShots camera frames are put together into one picture (2026-12-20, Nathan: "if the edges didnt smear that would lok pretty
   good"): at the trainer's eye level the DS textures are sampled very coarsely far away (no mipmaps), so a single frame shows
   rows that smear sideways. Each frame looks a quarter pixel row higher or lower (kJit) and the frames are averaged: 4x vertical
   supersampling, which takes the streaks out and smooths the outline against the sky. kHoldMax leaves room for kCamFrames +
   kShots black frames and the frames of the normal view dropped on the way (shotCheck).
   2026-12-20, Nathan: "Keep improving this please as much as possible with the shortest delay on battle start": shots start on
   the first camera frame (kCamFrames 1, was 3, which waited out up to 2 frames of 3D delay blind). A shot whose picture is clearly
   not the one before it (a frame of the normal view still in the 3D layer) drops the shots so far, so the hold is the real delay
   plus kShots frames instead of always 7. */
enum { kHoldMax = 14, kCamFrames = 1, kShots = 4, kLookMul = 16 };
/* camera pose, in field units (16 per tile): back = how far behind you, up = height above your feet, look = ground distance
   from the camera to the point it looks at, atUp = that point's height, fov = half the vertical view in 1/65536 turns, far =
   far plane. [outdoors / caves and indoors][CLOSE, WIDE, HIGH]. The horizon sits at y = 96 - 96 * ((up - atUp) / look) / tan(fov):
   about y 70 for CLOSE and WIDE (the foe's platform stands on ground) and y 38 for HIGH. */
typedef struct { int back, up, look, atUp, fov, far; } Pose;
/* far: at most kFarMax. NitroSDK MTX_PerspectiveW (libntr fx_mtx44.c) works out FX_Mul(n << 1, f) in fx32, which wraps past 2^19
   units: with the field camera's near plane of 150 (all 17 field camera types, pret ov01_02206478) far must stay under 1748, or
   the depth row of the projection flips sign and nothing is drawn. Run 1137 (2026-12-19): far 2048 drew 0 pixels, sky only.
   The game's own field cameras go up to 1735. */
enum { kFarMax = 1700 };
static const Pose kPose[2][3] = {
    { {  72, 24, 220, 8, 2731, 1536 },     /* CLOSE: 4.5 tiles back, 1.5 up, 15 degrees half view */
      { 112, 40, 320, 8, 3641, 1700 },     /* WIDE: 7 tiles back, 2.5 up, 20 degrees half view */
      { 144, 88, 320, 16, 3641, 1700 } },  /* HIGH: 9 tiles back, 5.5 up, looking down */
    { {  40, 14, 150, 6, 2731, 512 },
      {  56, 22, 180, 6, 3641, 768 },
      {  64, 40, 180, 8, 3641, 768 } },
};
static volatile int camHold, camDrawn, camGrabbed, camBattleNote, camFail, camEmpty;   /* camEmpty: the picture came back (almost) empty: the game's own background */
static int camKind = -1, camFrame = 1, camDir = -1, camHook;   /* camHook: 1 = hook 0340 only (north), 2 = hook 0341 (facing), 3 = hook 0342 (near plane, eye-level WIDE) */
static int camBackUsed = -1, camUpUsed = -1, camClear = -1;   /* hook 0341: distance and height after the wall check, tiles clear behind you */
static unsigned camHoldFrames, camBlackSeen, camNotBlack;
static int lookEff, atUpEff;                 /* the pose last handed to hook 0341/0342, look point moved kLookMul times further out */
static int aimAhead = -1, aimHook; static float aimFrom, aimTo;   /* hook 0344: open tiles in front of you, the foe's ground distance before and after the aim */
static volatile int camWantFinal;           /* the hold ran out with some shots taken: the render thread puts them together */
static int shots; static unsigned camGrabDrawn; static u16 *accC; static u8 *accN; static const char *shotHow;
static int shotDropped, shotFirst, sideShots, fullShots;   /* sideShots: shots that brought real side strips (x -32..-1, 256..287); fullShots: shots that brought the whole 400x240 screen (native wide) */
int P3DS_BaPicFull;   /* gpuscale.c: 1 = this battle's picture holds the real place over the whole 400x240 screen */   /* frames of the normal view dropped this battle; camera frame of the first shot kept */
static int bmpPending;               /* the first picture since start-up waits in camPic to be saved at the battle's end */
/* LIVE: liveOn = recording this hold; liveReady = a scene was kept for this battle; the camera move runs kLiveMs from the first
   battle frame that is not fully black */
static int liveOn, liveReady, liveDone, liveFrames; static unsigned liveT0; static float liveS, liveCot, liveA, liveB;
static int liveWanted, liveTris; static char liveWhy[160];   /* for the battle's summary line (P3DS_BaBattleEnd) */
static void liveStop(void) { if (liveOn && !liveReady) G3G_LiveRecord(0); liveOn = 0; }   /* no picture after all: stop recording */
static int blackNow(void) {
    const unsigned mb = *(const unsigned short *)(PSPNative_GfxRegisters + 0x6C), m = mb >> 14;
    return (m == 1 || m == 2) && (mb & 0x1F) >= 16;
}
static int camIndoor(void) { return camKind == K_CAVE || camKind == K_INDOOR; }
/* hook 0342 in (camHook 3): WIDE stands at the trainer's eye level (Nathan, 2026-12-19: "it should be more accurate to what the
   character would be seeing from their eyes from a battle"): a tile and a half behind the player, eye height, looking a little down
   the way the player faces so the horizon sits near y 52 and the ground fills the lower part. 0342 also lowers the near plane
   (kNearEye / kNear), which the eye pose needs: with the field's 150 most of the ground in front of it would be clipped. */
static const Pose kEyeWide[2] = {
    { 24, 22, 320, -31, 3641, 1700 },   /* outdoors: 1.5 tiles back, eye 1.4 tiles up, 20 degrees half view */
    { 16, 18, 180, -12, 3641, 768 },    /* caves and indoors */
};
enum { kNearEye = 8, kNear = 16 };
static const Pose *camPose(void) { return camHook == 3 && camFrame == 1 ? &kEyeWide[camIndoor()] : &kPose[camIndoor()][camFrame]; }
static int camNear(void) { return camHook == 3 ? (camFrame == 1 ? kNearEye : kNear) : 150; }
/* encounter.c, case 1 of an encounter task (the wipe has finished): 1 = stay in the overworld one more frame */
int P3DS_BattleCamHold(void) {
    if (P3DS_BattleAreaCfg() != 1) return 0;   /* OFF: the place line already said so (P3DS_BattleAreaNote) */
    if (!P3DS_InField) {
        if (!camHold && !camGrabbed && !camFail) { camFail = 1; static unsigned nf; if (nf++ < 20) PSPNativeMemLog("[BATTLEBG] camera: no picture for this battle (the overworld is not on screen when it starts): the game's own background"); }
        camHold = 0; return 0; }
    if (!camHold) {   /* first call for this encounter */
        if ((camGrabbed || camFail) && camBattleNote != noteN) {   /* left from an encounter that never reached a battle: start clean */
            PSPNativeMemLog("[BATTLEBG] camera: state from an earlier encounter cleared"); camGrabbed = camFail = camEmpty = 0; }
        if (camGrabbed || camFail) return 0;   /* already done (the task calls it again only if something else held it) */
        camKind = placeKind(noteBg, noteTerrain); camBattleNote = noteN;
        if (camKind < 0) { camFail = 1; PSPNativeMemLog("[BATTLEBG] camera: no picture for this battle (battle bg %d, terrain %d: the game's own art)", noteBg, noteTerrain); return 0; }
        { const int f = P3DS_BattleCameraCfg(); camFrame = f >= 0 && f <= 2 ? f : 1; }
        free(accC); free(accN); accC = NULL; accN = NULL; shots = 0; camGrabDrawn = 0; camWantFinal = 0; lookEff = atUpEff = 0; shotDropped = 0; shotFirst = -1; bmpPending = 0; P3DS_BaPicFull = 0;
        liveOn = P3DS_BattleLiveCfg(); liveReady = 0; if (liveOn) G3G_LiveRecord(1);
        liveWanted = liveOn; liveTris = 0; liveWhy[0] = 0; bbyAtHold = SS3DS_BbyCount; G3S_TreeStandStats(NULL, 1); memset(treesPic, 0, sizeof treesPic);
        aimAhead = -1; aimHook = 0; aimFrom = aimTo = 0;
        camHold = 1; camHoldFrames = camDrawn = camGrabbed = camEmpty = 0; camBlackSeen = camNotBlack = 0; camDir = -1; camHook = 0; camBackUsed = camUpUsed = camClear = -1;
    }
    if (camGrabbed) { camHold = 0; return 0; }
    /* the encounter's transition did not end on a black screen (no camera frame can be drawn unseen): stop after 2 frames, not
       kHoldMax (2026-12-22: it used to hold the overworld up to 14 frames for nothing) */
    if (camHoldFrames >= 2 && camBlackSeen == 0 && camNotBlack >= 2 && !shots) {
        camHold = 0; camFail = 1; liveStop();
        PSPNativeMemLog("[BATTLEBG] camera: the screen was not black after the transition (MASTER_BRIGHT %04x, %u frames): the game's own background",
                        *(const unsigned short *)(PSPNative_GfxRegisters + 0x6C), camHoldFrames);
        return 0; }
    if (camHoldFrames >= 3 && camBlackSeen == 0 && camNotBlack == 0) {   /* the field's 3D pass never asked for a camera frame */
        camHold = 0; camFail = 1; liveStop();
        PSPNativeMemLog("[BATTLEBG] camera: the field never drew a camera frame (hook 0340's fieldmap_native.c part missing?): the game's own background");
        return 0; }
    if (++camHoldFrames > kHoldMax) {
        if (shots > 0 && camHoldFrames <= kHoldMax + 3) { camWantFinal = 1; return 1; }   /* finish with the shots taken (render thread) */
        camHold = 0; camFail = 1; liveStop();
        PSPNativeMemLog("[BATTLEBG] camera: no picture after %u frames (black %u, not black %u, drawn %d, MASTER_BRIGHT %04x): the game's own background",
                        camHoldFrames - 1, camBlackSeen, camNotBlack, camDrawn, *(const unsigned short *)(PSPNative_GfxRegisters + 0x6C));
        return 0;
    }
    return 1;
}
static int camDrawOk(void) {
    if (!camHold || camGrabbed) return 0;
    if (!blackNow()) { camNotBlack++; return 0; }   /* never on a frame anyone could see */
    camBlackSeen++;
    G3S_TreeStandFrame(P3DS_BattleTreesCfg() ? 2 : 1);   /* the hook draws this frame now; P3DS_BattleCamDrew ends it */
    return 1;
}
/* fieldmap_native.c ov01_021E6220 with hook 0340 only: 1 = draw this frame from the battle camera, pose in p[5] (north) */
int P3DS_BattleCamDraw(int *p) {
    if (!camDrawOk()) return 0;
    const Pose *q = camPose(); camHook = 1;
    p[0] = q->back; p[1] = q->up; p[2] = q->look; p[3] = q->fov; p[4] = q->far < kFarMax ? q->far : kFarMax;
    return 1;
}
/* hooks 0341/0342 put the look point at (look, atUp) in front of the camera: it is handed kLookMul times further out on the same
   line, so a quarter of a pixel row is a whole field unit or more there and each shot can look a little higher or lower (kJit) */
static void poseOut(const Pose *q, int *p) {
    static const float kJit[kShots] = { -0.375f, -0.125f, 0.125f, 0.375f };   /* pixel rows, centred */
    const int L = q->look * kLookMul, a = q->up - (q->up - q->atUp) * kLookMul;
    const float row = 2.0f * (float)L * tanf(q->fov * 6.2831853f / 65536.0f) / 192.0f;   /* field units per pixel row at L */
    const float j = kJit[(unsigned)camDrawn % kShots] * row;
    p[0] = q->back; p[1] = q->up; p[2] = L; p[3] = q->fov; p[4] = q->far < kFarMax ? q->far : kFarMax; p[5] = a + (int)(j < 0 ? j - 0.5f : j + 0.5f);
    lookEff = L; atUpEff = a;
}
/* the same with hook 0341: p[8], p[5] = the look target's height; the hook then calls P3DS_BattleCamFacing */
int P3DS_BattleCamDraw2(int *p) {
    if (!camDrawOk()) return 0;
    const Pose *q = camPose(); camHook = 2;
    poseOut(q, p);
    return 1;
}
/* the same with hook 0342: also p[6] = the near plane (field units), and WIDE stands at eye level */
int P3DS_BattleCamDraw3(int *p) {
    if (!camDrawOk()) return 0;
    camHook = 3; const Pose *q = camPose();
    poseOut(q, p); p[6] = camNear();
    return 1;
}
/* hook 0341: the way the player faces (pret DIR_NORTH 0, DIR_SOUTH 1, DIR_WEST 2, DIR_EAST 3) */
void P3DS_BattleCamFacing(int dir) { camDir = dir >= 0 && dir <= 3 ? dir : -1; }
/* hook 0341: where the camera ended up after the wall check (field units) and how many tiles behind you were walkable */
void P3DS_BattleCamPlaced(int back, int up, int clearTiles) { camBackUsed = back; camUpUsed = up; camClear = clearTiles; }
/* hook 0344 (2026-12-24, Look A, Nathan: "just them on the ground"): run 1162's LIVE photo had the foe's feet on a rock wall a few
   tiles ahead. The hook walks forward from your tile the way you face with the game's own collision check (sub_020548C0) and hands
   over how many tiles are open (at most kAheadMax). If the ground under the foe's feet (picture row kFoeRow, plus the Battle boxes
   offset: the battle sits lower on the place) lies past the last open tile, the camera tips down just enough that it lands inside the
   open tiles; the look point's height p[5] changes, nothing else. p as from P3DS_BattleCamDraw3, after the wall check behind you. */
enum { kAheadMax = 12, kFoeRow = 96 };
void P3DS_BattleCamAim(int *p, int ahead) {
    if (!camHold || camGrabbed || !p) return;
    aimHook = 1;
    const float up = (float)p[1], L = (float)p[2], tf = tanf(p[3] * 6.2831853f / 65536.0f);
    if (L < 1.0f || up < 1.0f || lookEff <= 0) return;
    const float a0 = (float)atUpEff, th = atanf((up - a0) / L);
    const float al = atanf(((float)(kFoeRow + P3DS_BattleOyCfg()) - 96.0f) / 96.0f * tf);
    const float d = th + al > 0.005f ? up / tanf(th + al) : 1e6f;   /* camera to the ground under the foe's feet, along the ground */
    aimAhead = ahead < 0 ? 0 : ahead > kAheadMax ? kAheadMax : ahead; aimFrom = aimTo = d;
    const float dmax = (float)p[0] + 16.0f * aimAhead + 4.0f, dmin = (float)p[0] + 20.0f;   /* inside the last open tile; never on top of you */
    if (aimAhead >= kAheadMax || d <= dmax) return;
    const float dt = dmax > dmin ? dmax : dmin, th2 = atanf(up / dt) - al;
    if (!(th2 > th) || th2 > 1.2f) return;
    const float a1 = up - L * tanf(th2);
    p[5] += (int)(a1 - a0 + (a1 >= a0 ? 0.5f : -0.5f)); atUpEff = (int)(a1 + (a1 >= 0 ? 0.5f : -0.5f)); aimTo = dt;
}
void P3DS_BattleCamDrew(void) { camDrawn++; G3S_TreeStandFrame(0); }
/* render3ds.cpp: 1 while the camera frames are being drawn and shot (it asks the 3D pass for the wide side strips then) */
int P3DS_BaCamHolding(void) { return camHold && !camGrabbed; }

/* ---------------------------------------------------------------- CAMERA (platform side, render3ds.cpp) */
/* the picture lives in a normal heap buffer (512x256 RGBA8); gpucomp.c uploads it at the battle's first composed frame */
static u32 *camPic;
static int picAlloc(u32 **p) { if (!*p) *p = (u32 *)malloc(512 * 256 * 4); return *p != NULL; }
/* 1 = take a shot of the 3D layer of the frame being presented: once per new camera frame. The first ones can still show the
   normal view (3D delay): shotCheck drops those. */
int P3DS_BaCamGrabNow(void) { return camHold && !camGrabbed && (camWantFinal || (camDrawn >= kCamFrames && (unsigned)camDrawn != camGrabDrawn)); }
static int writeBmp(const u32 *buf) {   /* the whole file is put together in memory and written with one fwrite; 1 = written */
    const u32 sz = 54 + PW * 3 * PH; u8 *m = (u8 *)malloc(sz); if (!m) return 0;
    memset(m, 0, 54); u8 *h = m; h[0] = 'B'; h[1] = 'M';
    h[2] = (u8)sz; h[3] = (u8)(sz >> 8); h[4] = (u8)(sz >> 16); h[10] = 54; h[14] = 40; h[18] = PW & 255; h[19] = PW >> 8; h[22] = PH & 255; h[23] = PH >> 8; h[26] = 1; h[28] = 24;
    u8 *row = m + 54;
    for (int y = PY1 - 1; y >= PY0; y--, row += PW * 3) { const u32 *s = buf + (y + 24) * 512 + 72 + PX0;
        for (int x = 0; x < PW; x++) { row[x * 3] = (u8)(s[x] >> 8); row[x * 3 + 1] = (u8)(s[x] >> 16); row[x * 3 + 2] = (u8)(s[x] >> 24); } }
    FILE *f = fopen("sdmc:/3ds/soulsilver3ds/battle_area_camera.bmp", "wb");
    const int ok = f && fwrite(m, 1, sz, f) == sz; if (f) fclose(f);
    free(m); return ok;
}
static float camHorizon(void) {
    const Pose *q = camPose(); const int up = camUpUsed >= 0 ? camUpUsed : q->up;
    const float look = lookEff > 0 ? (float)lookEff : (float)q->look, atUp = lookEff > 0 ? (float)atUpEff : (float)q->atUp;
    return 96.0f - 96.0f * (((float)up - atUp) / look) / tanf(q->fov * 6.2831853f / 65536.0f);
}
/* what shows where the 3D layer is empty (past the loaded map): sky outdoors, dark rock or wall inside */
static void camBack(void) {
    if (camIndoor()) { for (int y = PY0; y < PY1; y++) for (int x = PX0; x < PX1; x++) put(x, y, camKind == K_CAVE ? rgb(30, 24, 20) : rgb(40, 36, 32)); return; }
    const int tod = todNow(); const Tod pt = todPal(tod); paintSky(&pt, tod, camHorizon(), PY1);
}
/* 3D pixels are marked with alpha 0xFE while the picture is put together, the sky keeps 0xFF */
#define DRAWN(px) (((px) & 0xFF) == 0xFE)
/* outdoors: soften and haze the far part (near the horizon the DS textures stripe at a low angle and the loaded map ends),
   and feather the map's top edge into the sky so it does not cut off. Indoors and caves: only the marks are cleared.
   LIVE (2026-12-25, Nathan: "for the live why does it have like a gray fog/border to it ?", "Edge of the screen"): none of this either.
   In LIVE the sharp moving scene is drawn over this picture, but wherever the scene has nothing (past the triangles the camera frame
   recorded, which mostly ends near the screen's edges, and where the opening move and the sway look past them) the picture shows
   through, and the gpuscale.c margins and render3ds.cpp side strips take it too. Hazed and softened, it read as a pale grey fog at
   the screen's edges next to the crisp scene (run 1162's LIVE photo: the cliff wall paler at both sides). Unhazed, it matches the
   scene. CAMERA keeps the haze. */
static void camFinish(void) {
    if (!camIndoor() && !liveOn) {
        const int tod = todNow(); const Tod pt = todPal(tod);
        const float hz = camHorizon(), amt = tod == 3 ? 0.08f : 0.12f;   /* light: run 1137 photos looked washed out at 0.3 */
        const int y0 = (int)hz - 48 < PY0 + 1 ? PY0 + 1 : (int)hz - 48, y1 = (int)hz + 30 > PY1 - 2 ? PY1 - 2 : (int)hz + 30;
        /* soften (depth blur): far ground and outlines near the horizon are blurred, more the nearer to it (rows y0..y1), with a 5x3
           kernel (5 rows: the DS textures streak along rows far away). 2026-12-22: it reads the rows as they were before this pass
           (it used to read the row above after blurring it, so the blur ran down the picture), and reaches a little further. */
        const int r0 = y0 - 2 < PY0 ? PY0 : y0 - 2, r1 = y1 + 2 > PY1 - 1 ? PY1 - 1 : y1 + 2, nr = r1 - r0 + 1;
        u32 *orig = (u32 *)malloc((size_t)PW * 4 * nr);
        if (orig) {
            for (int y = r0; y <= r1; y++) memcpy(orig + (y - r0) * PW, at(PX0, y), PW * 4);
            static const int kv[5] = { 1, 4, 6, 4, 1 }, kh[3] = { 1, 2, 1 };
            for (int y = y0; y <= y1; y++) {
                const float w = clampf(1.0f - fabsf((float)y - hz) / 44.0f, 0, 1) * 0.55f; if (w <= 0) continue;
                for (int x = PX0 + 1; x < PX1 - 1; x++) {
                    const u32 c = orig[(y - r0) * PW + x - PX0]; if (!DRAWN(c)) continue;
                    unsigned r = 0, g = 0, b = 0, n = 0;
                    for (int dy = -2; dy <= 2; dy++) { const int yy = y + dy; if (yy < r0 || yy > r1) continue;
                        const u32 *row = orig + (yy - r0) * PW + x - PX0;
                        for (int dx = -1; dx <= 1; dx++) { const u32 sp = row[dx]; const unsigned k = (unsigned)(kv[dy + 2] * kh[dx + 1]);
                            r += k * (sp >> 24); g += k * ((sp >> 16) & 255); b += k * ((sp >> 8) & 255); n += k; } }
                    const RGB o = unpack(c), m = { r / (255.0f * n), g / (255.0f * n), b / (255.0f * n) };
                    *at(x, y) = (pack(mixc(o, m, w)) & ~0xFFu) | 0xFE; }
            }
            free(orig);
        }
        /* haze toward the horizon (far things), and the top 3 pixels of the map's outline into the sky */
        for (int x = PX0; x < PX1; x++) {
            int edge = 0;
            for (int y = PY0; y < PY1; y++) {
                const u32 c = *at(x, y); if (!DRAWN(c)) { edge = 0; continue; }
                float a = clampf(((hz + 26.0f) - y) / 44.0f, 0, 1) * amt;
                if (edge < 3 && y > hz - 24 && y < hz + 30) { const float e = (3 - edge) * 0.15f; a = a > e ? a : e; }   /* far outline only */
                edge++;
                if (a > 0) *at(x, y) = (pack(mixc(unpack(c), mixc(pt.haze, pt.bot, 0.5f), a)) & ~0xFFu) | 0xFE; }
        }
    }
    for (int y = PY0; y < PY1; y++) for (int x = PX0; x < PX1; x++) *at(x, y) |= 0xFF;
}
/* ---------------------------------------------------------------- platforms in the ground's colour
   Nathan, 2026-12-19: "With proper ground colors and matches for whatever is on screen ... i want it to look like the battle is
   happening right there in that spot". The game's grass platforms (BG3 palette 0x71-0x7F, redrawn by gpucomp.c on top of the
   picture) are recoloured to the ground the camera saw where they stand: each platform colour keeps its own brightness (rim,
   shading, highlights) and takes the ground's hue. The ground colour is the average of the 3D pixels in the two boxes where the
   platforms sit (DS pixels: foe x 140-250 y 60-110, player x 0-120 y 130-191), taken before the finishing pass. */
static u32 platGround, platGen; static int platReady, platOn; static volatile int picShown, cpuArmed;   /* picShown: camPic is this battle's backdrop; cpuArmed: see P3DS_BaCpuLine */
static void platSample(void) {
    static const short box[2][4] = { { 140, 60, 250, 110 }, { 0, 130, 120, 191 } };
    float r = 0, g = 0, b = 0; unsigned n = 0;
    for (int k = 0; k < 2; k++) for (int y = box[k][1]; y <= box[k][3]; y += 2) for (int x = box[k][0]; x <= box[k][2]; x += 2) {
        const u32 c = *at(x, y + P3DS_BattleOyCfg()); if (!DRAWN(c)) continue; r += c >> 24; g += (c >> 16) & 255; b += (c >> 8) & 255; n++; }
    platReady = n >= 200;   /* about 3% of the boxes: less = the platforms stand on sky or nothing, keep the game's colours */
    if (platReady) { platGround = ((u32)(r / n) << 24) | ((u32)(g / n) << 16) | ((u32)(b / n) << 8) | 0xFF; platGen++; }
}
/* gpucomp.c: 1 = recolour BG3's platform pixels this battle; the generation goes into its tile cache key */
int P3DS_BaPlatTintOn(void) { return platOn; }
unsigned P3DS_BaPlatGen(void) { return platGen * 2654435761u; }
/* gpucomp.c: a platform colour (R<<24|G<<16|B<<8|A) in the ground's colour, same brightness */
u32 P3DS_BaPlatColor(u32 c) {
    if (!platOn) return c;
    const float lc = 0.30f * (c >> 24) + 0.59f * ((c >> 16) & 255) + 0.11f * ((c >> 8) & 255);
    const u32 gr = platGround; const float gR = gr >> 24, gG = (gr >> 16) & 255, gB = (gr >> 8) & 255;
    const float lg = 0.30f * gR + 0.59f * gG + 0.11f * gB;
    const float k = lg > 1.0f ? lc / lg : 1.0f;   /* this colour's brightness over the ground's */
    const float m = 0.85f;                        /* how much of the ground's hue: a trace of the game's colour stays */
    float o[3] = { gR * k, gG * k, gB * k }; const float in[3] = { (float)(c >> 24), (float)((c >> 16) & 255), (float)((c >> 8) & 255) };
    u32 out = c & 0xFF;
    for (int i = 0; i < 3; i++) { float v = in[i] + (o[i] - in[i]) * m; v = v < 0 ? 0 : v > 255 ? 255 : v; out |= (u32)(v + 0.5f) << (24 - 8 * i); }
    return out;
}

/* ---------------------------------------------------------------- Look A: the Pokemon stand on the place (2026-12-24)
   Nathan, after the mock-ups: "no grass clump just them on the ground". While this battle shows the place picture, the game's grass
   platforms are not drawn over it (gpucomp.c skips its platform pass; frames the CPU draws give the platform pixels the picture too)
   and the foe's hard shadow becomes a soft one (hook 0345 in pokepic.c draws it from g3soft.cpp's soft shadow texture). */
static unsigned groundShadows;
int P3DS_BaGroundOn(void) { return picShown && P3DS_InBattle; }
/* hook 0373 (battle_022378C0.c Battle_Run, game thread, every battle frame): 1 = hide the two platform sprites of the battle intro.
   Run 1178's photo at "A wild IGGLYBUFF appeared!" showed the game's tan platforms on the place picture: until the intro ends they
   are two sliding sprites (BattleSystem unk17C), not BG3 tiles, so gpucomp.c's platform skip never saw them. The game itself hides
   them the same way once it has copied them into BG3 (BattleSystem_SetBackground), which gpucomp.c then skips as before. */
static unsigned introPlatHid;
int SS3DS_IntroPlatformsOff(void) {
    if (!(picShown && P3DS_InBattle)) return 0;
    if (!introPlatHid++) PSPNativeMemLog("[BATTLEBG] ground: the intro's sliding platforms hidden (hook 0373)");
    return 1;
}
int SS3DS_SoftShadowOn(void) {   /* pokepic.c (hook 0345), game thread, for each shadow the game would draw */
    if (!(picShown && P3DS_InBattle)) return 0;
    if (!groundShadows++) PSPNativeMemLog("[BATTLEBG] ground: soft shadow under the foe (hook 0345)");
    return 1;
}

/* fewer drawn pixels than this (1 in 50) = nothing of the place came back: show the game's own background, never a sky alone */
enum { kMinDrawnDiv = 50 };
static unsigned camT0;   /* when shotFinish started: "finished in" covers the sky, the shots' average and the finishing pass */
static void camDone(const char *how, unsigned px3d) {
    const unsigned t0 = camT0 ? camT0 : msNow(); const Pose *q = camPose();
    const int empty = px3d < (unsigned)(PW * PH / kMinDrawnDiv);
    platReady = 0; if (!empty) { platSample(); camFinish(); }   /* LIVE (liveOn): camFinish leaves out the haze, see there */
    edgeCopy();
    const unsigned t1 = msNow();
    static int saved;   /* the BMP is written once per start-up, at the end of that battle (P3DS_BaBattleEnd): never at its start */
    const int save = !empty && !saved; if (save) { saved = 1; bmpPending = 1; }
    camEmpty = empty; camGrabbed = 1;
    char aim[120];
    if (!aimHook) snprintf(aim, sizeof aim, ", ground ahead not checked (hook 0344 missing)");
    else if (aimAhead < 0) snprintf(aim, sizeof aim, ", ground ahead not checked");
    else if (aimTo < aimFrom - 0.5f) snprintf(aim, sizeof aim, ", %d tiles open ahead: tipped down so the foe stands %d units away (was %d, on a wall)", aimAhead, (int)aimTo, (int)aimFrom);
    else snprintf(aim, sizeof aim, ", %d tiles open ahead, the foe stands %d units away", aimAhead, (int)(aimFrom < 9999 ? aimFrom : 9999));
    logPin(2, "[BATTLEBG] camera picture taken (%s, %s, %s %s, back %d up %d look %d far %d near %d%s, %d tiles clear behind you%s, %u of %d pixels drawn, horizon y %d, %u frames held, %u black, finished in %u ms%s)",
                    kKindName[camKind], how, kFrameName[camFrame], camHook >= 2 ? (camDir >= 0 ? kDirName[camDir] : "facing unknown") : "north (hook 0341 missing)",
                    camBackUsed >= 0 ? camBackUsed : q->back, camUpUsed >= 0 ? camUpUsed : q->up, q->look, q->far < kFarMax ? q->far : kFarMax, camNear(), camHook == 3 ? "" : " (hook 0342 missing)", camClear, aim,
                    px3d, PW * PH, (int)camHorizon(), camHoldFrames, camBlackSeen, t1 - t0, save ? ", saved at the battle's end" : ", not saved");
    { const unsigned nb = SS3DS_BbyCount - bbyAtHold;
      PSPNativeMemLog("[BATTLEBG] camera: %u upright flat pieces (Y-billboards: trees, signs and the like) turned to face the camera while the shots were drawn%s",
                      nb, nb ? "" : " (none in view, or build/ss3ds_sbc.o was built from an unexpected sbc.c: see the build log)"); }
    { unsigned *t = treesPic; G3S_TreeStandStats(t, 0);
      if (!t[6]) PSPNativeMemLog("[BATTLEBG] camera: trees: no camera frame was counted");
      else PSPNativeMemLog("[BATTLEBG] camera: trees (Stand up trees %s): %u leaning see-through panels, %u %s (%u cut into tree-sized parts), %u left alone "
                           "(joined to a wall or other steep shape), %u leaning triangles with no see-through texture left alone%s, in the busiest of %u frames",
                           P3DS_BattleTreesCfg() ? "ON" : "OFF", t[0], t[1], P3DS_BattleTreesCfg() ? "stood up facing the camera" : "would be stood up", t[2], t[3], t[4],
                           t[5] ? " (some batches had more leaning triangles than the limit)" : "", t[6]); }
    if (liveOn) {   /* LIVE: keep the frame this picture came from */
        if (empty) liveStop();
        else { const float n = (float)camNear(), f = (float)(q->far < kFarMax ? q->far : kFarMax); char why[160];
            liveA = (f + n) / (n - f); liveCot = 1.0f / tanf(q->fov * 6.2831853f / 65536.0f);
            liveB = 2.0f * f * n / (n - f);
            const int tris = G3G_LiveLatch(liveA, liveB, &liveS, why, sizeof why);
            liveReady = tris > 0; liveOn = 0; liveTris = tris; snprintf(liveWhy, sizeof liveWhy, "%s", why);
            if (!liveReady) PSPNativeMemLog("[BATTLEBG] live: not kept (%s): the still picture for this battle", why);
            else if (!camIndoor()) PSPNativeMemLog("[BATTLEBG] live: the picture under the scene, at the screen's edges and in the side strips has no haze or softening (camera only), so it matches the scene"); } }
    if (empty) PSPNativeMemLog("[BATTLEBG] camera: the picture is empty (%u pixels drawn): the game's own background for this battle", px3d);
    else if (px3d >= (unsigned)(PW * PH)) PSPNativeMemLog("[BATTLEBG] camera: every pixel came back drawn (no sky): the 3D layer may not keep empty pixels empty");
}
static int camStart(void) {
    if (!picAlloc(&camPic)) { camFail = 1; camHold = 0; liveStop(); PSPNativeMemLog("[BATTLEBG] camera: no memory for the picture"); return 0; }
    gBuf = camPic; camBack(); return 1;
}
/* the shots: summed per pixel (u16 R, G, B) with a count of how many shots drew it; the last one puts the picture together.
   The side columns (outside the DS's 256) count only the shots that brought real side strips; with none they are mirrored
   from the picture's own edge (2026-12-22: they used to repeat the edge pixel 32 times, which streaked sideways: "if the edges
   didnt smear"). Pixels every shot drew take the plain average in integers (the same result the float mix gave). */
static int sideDenom(int x, int y) { return y < 0 || y >= 192 || x < -32 || x >= 288 ? fullShots : x < 0 || x >= 256 ? sideShots : shots; }   /* the rest of the 400x240 screen: native wide shots only */
static void shotFinish(void) {
    camWantFinal = 0; camT0 = msNow(); if (!camT0) camT0 = 1;
    if (!accC || !shots) { free(accC); free(accN); accC = NULL; accN = NULL; shots = 0; if (!camGrabbed) { camGrabbed = 1; camEmpty = 1; } return; }
    u8 *need = (u8 *)malloc((size_t)PW * PH);   /* where the sky shows: not drawn by every shot that counts there (or by none: never shown, but not left unpainted) */
    if (need) for (int y = PY0; y < PY1; y++) for (int x = PX0; x < PX1; x++) { const unsigned i = (unsigned)((y - PY0) * PW + (x - PX0)); const int d = sideDenom(x, y); need[i] = d <= 0 || accN[i] < d; }
    skyNeed = need; const int ok = camStart(); skyNeed = NULL; free(need);
    if (!ok) { free(accC); free(accN); accC = NULL; accN = NULL; shots = 0; if (!camGrabbed) { camGrabbed = 1; camEmpty = 1; } return; }
    unsigned n = 0;
    for (int y = PY0; y < PY1; y++) for (int x = PX0; x < PX1; x++) {
        const unsigned i = (unsigned)((y - PY0) * PW + (x - PX0)), k = accN[i]; const int d = sideDenom(x, y); if (!k || !d) continue;
        const int drawn = k * 2 >= (unsigned)d; n += drawn && x >= 0 && x < 256 && y >= 0 && y < 192 ? 1 : 0;
        if ((int)k >= d) {   /* every shot drew it */
            const u16 *a = accC + i * 3; const u32 r = (a[0] + k / 2) / k, g = (a[1] + k / 2) / k, b = (a[2] + k / 2) / k;
            *at(x, y) = (r << 24) | (g << 16) | (b << 8) | 0xFE; continue; }
        const float cov = (float)k / (float)d;   /* how many shots drew this pixel: outlines against the sky blend into it */
        const RGB sky = unpack(*at(x, y)), m = { accC[i * 3] / (255.0f * k), accC[i * 3 + 1] / (255.0f * k), accC[i * 3 + 2] / (255.0f * k) };
        *at(x, y) = (pack(mixc(sky, m, cov)) & ~0xFFu) | (drawn ? 0xFE : 0xFF); }
    if (!sideShots) for (int y = 0; y < 192; y++) for (int j = 0; j < 32; j++) { *at(-1 - j, y) = *at(j, y); *at(256 + j, y) = *at(255 - j, y); }
    if (!fullShots) {   /* the rest of the 400x240 screen came with no shot (CPU 3D layer): mirrored too, so the finishing pass's blur
                           sees no seam at the picture's edges (never shown: gpuscale.c draws it only with P3DS_BaPicFull) */
        for (int y = 0; y < 192; y++) for (int j = 0; j < 40; j++) { *at(-33 - j, y) = *at(-32 + j, y); *at(288 + j, y) = *at(287 - j, y); }
        for (int j = 0; j < 24; j++) { memcpy(at(PX0, -1 - j), at(PX0, j), PW * 4); memcpy(at(PX0, 192 + j), at(PX0, 191 - j), PW * 4); } }
    n = (unsigned)((unsigned long long)n * (PW * PH) / (256u * 192u));   /* drawn pixels, counted on the DS's 256x192 and scaled to the whole picture */
    const int took = shots, sides = sideShots; P3DS_BaPicFull = fullShots > 0 && fullShots == shots; free(accC); free(accN); accC = NULL; accN = NULL; shots = 0;
    char how[208]; snprintf(how, sizeof how, "%s, %d shot%s from camera frame %d, %d early frame%s dropped, sides %s%s", shotHow ? shotHow : "?", took, took == 1 ? "" : "s",
                            shotFirst, shotDropped, shotDropped == 1 ? "" : "s", sides == took ? "from every shot" : sides ? "from some shots" : "mirrored (no side strips)",
                            P3DS_BaPicFull ? ", the whole 400x240 screen" : "");
    camDone(how, n);
}
/* each shot's look in small: 16x12 boxes of 16x16 DS pixels, the mean colour of 16 points in each and whether most were drawn */
typedef struct { u8 r[192], g[192], b[192], d[192]; } Sig;
static Sig sigLast, sigNow;
static void sigPut(int bx, int by, int n, unsigned r, unsigned g, unsigned b) {
    const int i = by * 16 + bx; sigNow.d[i] = n >= 8;
    sigNow.r[i] = n ? (u8)(r / n) : 0; sigNow.g[i] = n ? (u8)(g / n) : 0; sigNow.b[i] = n ? (u8)(b / n) : 0;
}
/* get(x, y) = R<<24|G<<16|B<<8 with the low byte non-zero when drawn, for DS pixel (x, y), 0..255 x 0..191 */
#define SIG_BUILD(GET) do { for (int by = 0; by < 12; by++) for (int bx = 0; bx < 16; bx++) { unsigned r = 0, g = 0, b = 0; int n = 0; \
        for (int sy = 2; sy < 16; sy += 4) for (int sx = 2; sx < 16; sx += 4) { const int x = bx * 16 + sx, y = by * 16 + sy; const u32 c = GET; \
            if (c & 0xFF) { r += c >> 24; g += (c >> 16) & 255; b += (c >> 8) & 255; n++; } } \
        sigPut(bx, by, n, r, g, b); } } while (0)
/* 1 = this shot is a different picture from the shot before it: more than an eighth of the boxes changed between drawn and empty,
   or the boxes drawn in both moved by more than kSigColour (R+G+B, mean). The quarter-row steps between shots change far less. */
enum { kSigFlip = 24, kSigColour = 60 };
static int sigDiffers(void) {
    int flip = 0, n = 0; unsigned sum = 0;
    for (int i = 0; i < 192; i++) {
        if (sigNow.d[i] != sigLast.d[i]) { flip++; continue; }
        if (!sigNow.d[i]) continue;
        sum += (unsigned)abs(sigNow.r[i] - sigLast.r[i]) + (unsigned)abs(sigNow.g[i] - sigLast.g[i]) + (unsigned)abs(sigNow.b[i] - sigLast.b[i]); n++; }
    return flip > kSigFlip || (n && sum / (unsigned)n > kSigColour);
}
/* after SIG_BUILD: a shot that does not match the ones before it starts the picture again (those were the normal view) */
static void shotCheck(void) {
    if (shots > 0 && sigDiffers()) { shotDropped += shots; memset(accC, 0, (size_t)PW * PH * 3 * sizeof(u16)); memset(accN, 0, (size_t)PW * PH); shots = 0; sideShots = 0; fullShots = 0; }
    if (!shots) shotFirst = camDrawn;
    sigLast = sigNow;
}
static int shotBegin(const char *how) {
    if (camWantFinal) { shotFinish(); return 0; }
    if (!accC) { accC = (u16 *)calloc((size_t)PW * PH * 3, sizeof(u16)); accN = (u8 *)calloc((size_t)PW * PH, 1); shots = 0;
        sideShots = 0; fullShots = 0;
        if (!accC || !accN) { free(accC); free(accN); accC = NULL; accN = NULL; camFail = 1; camHold = 0; liveStop(); PSPNativeMemLog("[BATTLEBG] camera: no memory for the shots"); return 0; } }
    camGrabDrawn = (unsigned)camDrawn; shotHow = how; return 1;
}
static inline void shotPut(int x, int y, u32 c) {   /* c: R<<24|G<<16|B<<8 */
    if (x < PX0 || x >= PX1 || y < PY0 || y >= PY1) return;
    const unsigned i = (unsigned)((y - PY0) * PW + (x - PX0)); u16 *a = accC + i * 3;
    a[0] = (u16)(a[0] + (c >> 24)); a[1] = (u16)(a[1] + ((c >> 16) & 255)); a[2] = (u16)(a[2] + ((c >> 8) & 255)); accN[i]++;
}
static void shotEnd(void) { if (++shots >= kShots) shotFinish(); }
/* CPU 3D layer: nf = GPU3D::NativeFrame (256x192, 6-bit 0xAA_BB_GG_RR, alpha 0 = empty); strip = wide side strips (64x192 PICA RGBA8, alpha 0 = empty) or NULL */
void P3DS_BaCamGrabCpu(const u32 *nf, const u32 *strip) {
    if (!shotBegin("3D layer")) return;
    SIG_BUILD(nf[y * 256 + x] >> 24 ? (((nf[y * 256 + x] & 0x3F) << 26) | (((nf[y * 256 + x] >> 8) & 0x3F) << 18) | (((nf[y * 256 + x] >> 16) & 0x3F) << 10) | 1u) : 0u);
    shotCheck();
    for (int y = 0; y < 192; y++) {
        for (int x = 0; x < 256; x++) { const u32 c = nf[y * 256 + x]; if (!(c >> 24)) continue;
            const u32 v = c & 0x3F3F3Fu, e = (v << 2) | ((v >> 4) & 0x030303u);   /* 6 -> 8 bit like melonDS */
            shotPut(x, y, ((e & 0xFF) << 24) | (((e >> 8) & 0xFF) << 16) | (((e >> 16) & 0xFF) << 8)); }
        if (strip) for (int j = 0; j < 32; j++) { const u32 l = strip[y * 64 + j], r = strip[y * 64 + 32 + j]; if (l & 0xFF) shotPut(-32 + j, y, l); if (r & 0xFF) shotPut(256 + j, y, r); }
    }
    if (strip) sideShots++;
    shotEnd();
}
/* native wide: rb = gpucomp.c's readback of the 400x240 field picture (512x256 RGBA8, DS pixel (x, y) at rb[(y + 32) * 512 + x + 72], alpha 0 = empty):
   the whole screen, DS x -72..327 and rows -24..215 */
void P3DS_BaCamTakeNative(const u32 *rb) {
    if (!shotBegin("native wide field picture")) return;
    SIG_BUILD(rb[(y + 32) * 512 + x + 72]);
    shotCheck();
    for (int y = PY0; y < PY1; y++) for (int x = PX0; x < PX1; x++) { const u32 c = rb[(y + 32) * 512 + x + 72]; if (c & 0xFF) shotPut(x, y, c); }
    sideShots++; fullShots++;
    shotEnd();
}

/* ---------------------------------------------------------------- battle start / end (gpucomp.c, first compose of a battle) */
/* gpucomp.c, first composed frame of a battle: this battle's picture (uploaded there), or NULL = the game's own background */
const u32 *P3DS_BaBattleStart(void) {
    if (P3DS_BattleAreaCfg() != 1) return NULL;
    if (camGrabbed && camEmpty && camBattleNote == noteN) { PSPNativeMemLog("[BATTLEBG] camera picture was empty: the game's own background for this battle"); return NULL; }
    if (camGrabbed && camBattleNote == noteN) {
        platOn = platReady; picShown = 1; liveT0 = 0; liveDone = 0; liveFrames = 0;
        groundShadows = 0; introPlatHid = 0;
        PSPNativeMemLog("[BATTLEBG] camera picture shown for this battle (%s, %s); platforms hidden, the Pokemon stand on the place (Look A)%s", kKindName[camKind], kFrameName[camFrame],
                        P3DS_BattleOyCfg() ? "; Battle layout NATIVE: the battle sits 24 rows lower" : "");
        return camPic; }
    if (!camFail) PSPNativeMemLog("[BATTLEBG] camera: no picture for this battle (it did not start from the overworld, or hook 0340 is missing): the game's own background");
    return NULL;
}
/* gpucomp.c, the battle ended: the next battle starts clean */
void P3DS_BaBattleEnd(void) {
    /* 2026-12-27: one line for this battle that the log keeps when it rolls over (the last 6 battles), mode and outcome included */
    if (P3DS_BattleAreaCfg() == 1 && (camGrabbed || camFail || picShown)) {
        static unsigned battleNo; char b[400], lv[200] = "";
        if (liveWanted) {
            if (liveTris > 0) snprintf(lv, sizeof lv, ", LIVE scene kept (%d triangles; past the left/right/top/bottom edges %u/%u/%u/%u) and drawn on %d frames",
                                       liveTris, G3G_LiveEdge[0], G3G_LiveEdge[1], G3G_LiveEdge[2], G3G_LiveEdge[3], liveFrames);
            else snprintf(lv, sizeof lv, ", LIVE not kept (%s)", liveWhy[0] ? liveWhy : "no picture");
        }
        char tr[80]; snprintf(tr, sizeof tr, ", trees %u found, %u stood up%s", treesPic[0], treesPic[1], P3DS_BattleTreesCfg() ? "" : " (switched OFF: 0 moved)");
        snprintf(b, sizeof b, "[BATTLEBG] battle %u: %s, %s %s facing %s, %s, %u upright flat pieces turned to the camera%s%s",
                 ++battleNo, liveWanted ? "LIVE" : "CAMERA", camKind >= 0 && camKind < K_N ? kKindName[camKind] : "no place", kFrameName[camFrame >= 0 && camFrame <= 2 ? camFrame : 1],
                 camDir >= 0 && camDir <= 3 ? kDirName[camDir] : "unknown", picShown ? "picture shown" : camEmpty ? "picture empty" : "no picture",
                 SS3DS_BbyCount - bbyAtHold, tr, lv);
        PSPNativeMemLog("%s", b); P3DS_LogPinBattle(b);
    }
    if (bmpPending && camPic) { const unsigned t = msNow(); const int ok = writeBmp(camPic);
        PSPNativeMemLog(ok ? "[BATTLEBG] camera picture saved to battle_area_camera.bmp in %u ms, after the battle (first picture since start-up only)"
                           : "[BATTLEBG] camera picture could not be saved to battle_area_camera.bmp (%u ms)", msNow() - t); }
    bmpPending = 0; cpuArmed = 0; P3DS_BaPicFull = 0;
    if (liveReady || liveOn) { if (liveReady) PSPNativeMemLog("[BATTLEBG] live: scene drawn on %d frames this battle", liveFrames); G3G_LiveFree(); } liveReady = liveOn = 0; platOn = 0; picShown = 0; free(accC); free(accN); accC = NULL; accN = NULL; shots = 0; camWantFinal = 0; noteBg = noteTerrain = -1; camHold = camFail = camGrabbed = camEmpty = 0; camDrawn = 0; camKind = -1; camDir = -1; camHook = 0; camBackUsed = camUpUsed = camClear = -1; }

/* ---------------------------------------------------------------- LIVE: the kept scene in battle (gpucomp.c, each composed frame)
   The opening move: the camera starts kLiveBack field units further back and kLiveUp higher, with a slightly wider view
   (kLiveZoom), and eases into the picture's own pose over kLiveMs from the first battle frame that is not fully black. After that
   the scene stays live for the whole battle with a slow sway: the camera drifts kSwayL units to the side and back over kSwayMs,
   turning so the ground about kPivot units ahead (where the foe's platform stands) stays put, and bobs kSwayH up and down. Near and
   far things move against each other, which a still picture cannot do. Kept small: the platforms are the game's and do not move,
   and frames the CPU draws (window effects) show the still picture. base = capTex (gpucomp.c), drawn first underneath. NULL =
   show the still picture. 2026-12-22. */
enum { kLiveMs = 1100, kSwayMs = 9000 };
/* Each eye (2026-12-22): with the 3D slider up, render3ds composes the right eye with BG3 moved by P3DS_GcCapDx and each tile row
   of it by P3DS_BattleRowExtra (the FOE DEEPER ground plane the Pokemon's feet follow). In LIVE the right eye's scene is drawn from
   a camera moved sideways and turned (liveEye) so that the ground under the foe's feet (row 96) and under yours (row 160) gets
   exactly those row shifts, and gpucomp.c then moves the picture by P3DS_GcCapDx alone: the ground still matches the Pokemon,
   while trees, hills and buildings get their own depth. If the ground's depth cannot be worked out, the rows stay as before. */
extern int P3DS_GcCapDx, P3DS_GcRowSd, P3DS_GcRowOn[4]; extern int P3DS_BattleRowExtra(int y, int sd);
static float groundDepth(int y) {   /* depth along the view of the flat ground seen at DS row y, from the picture's pose; <0 = none */
    const Pose *q = camPose(); const float up = (float)(camUpUsed >= 0 ? camUpUsed : q->up), tf = tanf(q->fov * 6.2831853f / 65536.0f);
    const float L = lookEff > 0 ? (float)lookEff : (float)q->look, a = lookEff > 0 ? (float)atUpEff : (float)q->atUp;   /* the pose as aimed (hook 0344) */
    const float pitch = atanf((up - a) / L), beta = pitch + atanf(((float)y - 96.0f) / 96.0f * tf);
    if (up <= 1.0f || beta < 0.02f) return -1.0f;
    return up / sinf(beta) * cosf(beta - pitch);
}
/* this compose's eye: 1 = the scene is drawn for the right eye (sideways + turn in le, th) and the bands drop their row shifts */
static int liveEye(float *le, float *th) {
    *le = *th = 0;
    if (P3DS_GcRowSd < 0 || !P3DS_GcRowOn[3]) return 0;
    const int oy = P3DS_BattleOy();   /* Battle layout NATIVE: the battle's rows 100 and 164 show the picture's rows 24 lower */
    const float D1 = groundDepth(100 + oy), D2 = groundDepth(164 + oy); if (D1 <= 0 || D2 <= 0 || D1 <= D2 + 1.0f) return 0;
    const float R1 = (float)P3DS_BattleRowExtra(100, P3DS_GcRowSd), R2 = (float)P3DS_BattleRowExtra(164, P3DS_GcRowSd);
    const float c = 128.0f * liveCot / 1.3333f;   /* DS px per unit of sideways view (the same aspect as the render) */
    const float l = -(R1 - R2) / (c * (1.0f / D1 - 1.0f / D2)), t = -R1 / c - l / D1;
    if (!(l > -8.0f && l < 8.0f && t > -0.12f && t < 0.12f)) return 0;
    *le = l; *th = t; return 1;
}
/* gpucomp.c capBands (before the compose draws): 1 = this compose draws LIVE for the right eye, so the bands keep only P3DS_GcCapDx */
int P3DS_BaLiveEyeRows(void) { float l, t; return liveReady && picShown && G3G_LiveKept() && liveEye(&l, &t); }
static const float kLiveBack = 28.0f, kLiveUp = 12.0f, kLiveZoom = 0.90f, kSwayL = 1.2f, kSwayH = 0.4f, kPivot = 80.0f, kAspect = 1.3333f;
static unsigned liveLastLog;
void *P3DS_BaLiveFrame(void *base) {
    if (!liveReady || !picShown || !G3G_LiveKept()) return NULL;
    const unsigned now = msNow();
    float t = 0, ts = 0;
    if (!liveT0) { if (!blackNow()) { liveT0 = now ? now : 1; liveLastLog = now; PSPNativeMemLog("[BATTLEBG] live: camera move started"); } }
    else { t = (float)(now - liveT0) / (float)kLiveMs; ts = (float)(now - liveT0) / (float)kSwayMs; }
    if (t >= 1.0f && !liveDone) { liveDone = 1; PSPNativeMemLog("[BATTLEBG] live: camera move done after %d frames; the place stays live for the battle", liveFrames); }
    const float u = t < 1.0f ? 1.0f - t : 0.0f, e = u * u * u;   /* what is left of the opening move (ease out) */
    const float sw = sinf(ts * 6.2831853f), sw2 = sinf(ts * 2.0f * 6.2831853f + 1.0f);
    const float ramp = t < 1.0f ? 0.0f : t < 2.0f ? t - 1.0f : 1.0f;   /* the sway fades in after the opening move */
    float le, th; const int eye = liveEye(&le, &th);
    static int saidEye; if (eye && !saidEye) { saidEye = 1; PSPNativeMemLog("[BATTLEBG] live: right eye drawn from its own camera (%.2f units sideways, turned %.3f rad; ground rows %d and %d px)", le, th,
                                                                    P3DS_BattleRowExtra(100, P3DS_GcRowSd), P3DS_BattleRowExtra(164, P3DS_GcRowSd)); }
    const float lat = kSwayL * sw * ramp + le, yaw = -atanf(kSwayL * sw * ramp / kPivot) + th;
    const float p[11] = { liveS, liveCot, liveA, -kLiveBack * e, kLiveUp * e + kSwayH * sw2 * ramp, 1.0f - (1.0f - kLiveZoom) * e, 1.0f,
                          lat, yaw, kAspect, liveB };
    void *r = G3G_LiveRender(base, p);
    if (r) liveFrames++;
    if (liveDone && now - liveLastLog > 30000) { liveLastLog = now; PSPNativeMemLog("[BATTLEBG] live: still drawing (%d frames so far)", liveFrames); }
    return r;
}

/* ---------------------------------------------------------------- frames the CPU draws (hook 0343, GPU2D_Soft.cpp)
   2026-12-20, Nathan: the backdrop flashed during move animations ("minus the flash effects"). His run 1137 log: 37 and 30 frames a
   battle were drawn by the CPU because the game used a window (DISPCNT windows, "ineligible ... win 37"), and those frames showed
   the game's own background. gpucomp.c P3DS_GcCapCpuFrame arms this for such a frame when BG3 still holds the battle background
   (same check as the GPU path); hook 0343 then calls P3DS_BaCpuLine for each line of engine A after its layers are drawn and
   before blending, so windows, priorities and blends stay the game's own: every BG3 pixel takes the picture's colour, except the
   platform pixels (tiles 608 and up, palette 0x71-0x7F, as gpucomp.c), which keep the game's colour, in the ground's hue when
   platOn. Lines are melonDS colours: R | G << 8 | B << 16 (6 bits each), layer flags in the top byte, BG3 = 0x08. */
static volatile int cpuArmed; static const u8 *cpuV; static unsigned cpuCharb, cpuMapb, cpuW, cpuH, cpuHofs, cpuVofs, cpuLines;
void P3DS_BaCpuArm(int on, const u8 *bgv, unsigned charb, unsigned mapb, unsigned w, unsigned h, unsigned hofs, unsigned vofs) {
    if (!on || !picShown || !camPic || !bgv) { cpuArmed = 0; return; }
    cpuV = bgv; cpuCharb = charb; cpuMapb = mapb; cpuW = w; cpuH = h; cpuHofs = hofs; cpuVofs = vofs; cpuArmed = 1;
    static unsigned n; if (n++ < 4) PSPNativeMemLog("[BATTLEBG] a frame drawn by the CPU keeps the battle area picture (BG3 pixels take it, platforms too)");
}
static inline u32 to666(u32 c) { return ((c >> 26) & 0x3F) | (((c >> 18) & 0x3F) << 8) | (((c >> 10) & 0x3F) << 16); }
static inline u32 from666(u32 v) { const u32 r = v & 0x3F, g = (v >> 8) & 0x3F, b = (v >> 16) & 0x3F;
    return (((r << 2) | (r >> 4)) << 24) | (((g << 2) | (g >> 4)) << 16) | (((b << 2) | (b >> 4)) << 8) | 0xFF; }
/* 1 = the BG3 pixel at screen (x, line) is a platform pixel (tile 608 and up, 256-colour index 0x71-0x7F) */
static int cpuPlat(unsigned x, unsigned line) {
    const unsigned px = (x + cpuHofs) & (cpuW * 8 - 1), py = (line + cpuVofs) & (cpuH * 8 - 1), tx = px >> 3, ty = py >> 3;
    const unsigned ma = (cpuMapb + ((tx >> 5) + (ty >> 5) * (cpuW >> 5)) * 0x800 + ((ty & 31) * 32 + (tx & 31)) * 2) & 0x7FFFF;
    const u16 me = (u16)(cpuV[ma] | (cpuV[ma + 1] << 8));
    if ((me & 0x3FF) < 608) return 0;
    unsigned fx = px & 7, fy = py & 7; if (me & 0x400) fx = 7 - fx; if (me & 0x800) fy = 7 - fy;
    const u8 ci = cpuV[(cpuCharb + (me & 0x3FF) * 64 + fy * 8 + fx) & 0x7FFFF];
    return ci >= 0x71 && ci <= 0x7F;
}
void P3DS_BaCpuLine(u32 line, u32 *bg, int layers) {
    if (!cpuArmed || line >= 192 || !camPic) return;
    const u32 *row = camPic + (line + 24 + P3DS_BattleOy()) * 512 + 72;   /* Battle layout NATIVE: the battle sits lower on the picture */
    const int ground = P3DS_BaGroundOn();   /* Look A: the platforms take the picture too */
    for (unsigned x = 0; x < 256; x++)
        for (int k = 0; k < layers && k < 3; k++) { u32 *v = bg + k * 256 + x; if ((*v >> 24) != 0x08) continue;
            if (!ground && cpuPlat(x, line)) { if (platOn) *v = 0x08000000u | to666(P3DS_BaPlatColor(from666(*v))); continue; }
            *v = 0x08000000u | to666(row[x]); }
    cpuLines++;
}

#ifndef SS3DS
/* tools/battle_camera_test.c on a PC: run camFinish on a picture (512x256) as if outdoors at time of day tod, framing f */
void P3DS_BaCamFinishForTest(u32 *buf, int f, int indoor, int tod_unused) {
    (void)tod_unused; gBuf = buf; camKind = indoor ? K_CAVE : K_GRASS; camFrame = f; camFinish(); edgeCopy();
}
/* tools/battle_camera_test.c: the far plane each pose hands the hook (must keep 2 * 150 * far under 2^19 units) */
int P3DS_BaFarForTest(int indoor, int f) { const Pose *q = &kPose[indoor][f]; return q->far < kFarMax ? q->far : kFarMax; }
/* tools/battle_camera_test.c: the eye-level pose (hook 0342) as {back, up, look, atUp, fov half angle index, far, near} */
void P3DS_BaEyePoseForTest(int indoor, int *o) { const Pose *q = &kEyeWide[indoor]; o[0] = q->back; o[1] = q->up; o[2] = q->look; o[3] = q->atUp; o[4] = q->fov; o[5] = q->far; o[6] = kNearEye; }
/* tools/battle_camera_test.c: hook 0344's aim on a made-up pose (holding, look point already handed over) */
void P3DS_BaAimForTest(int *p, int ahead, int lookL, int atUp) { camHold = 1; camGrabbed = 0; lookEff = lookL; atUpEff = atUp; P3DS_BattleCamAim(p, ahead); camHold = 0; }
int P3DS_BaAimAtUpForTest(void) { return atUpEff; }
void P3DS_BaCamBackForTest(u32 *buf, int f, int indoor) { gBuf = buf; camKind = indoor ? K_CAVE : K_GRASS; camFrame = f; camBack(); }
#endif
