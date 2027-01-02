/* Stand up trees (L+R+Y > DEBUG > Stand up trees, key battle_trees: 1 ON default, 0 OFF). Plain C, no 3DS headers, so
 * tools/tree_stand_test.c runs it on a PC.
 *
 * Nathan, 2027-01-02, with a photo of CAMERA mode (run 1178): "This is a photo of the camera mode not turning the trees towards
 * us". He picked "Stand them up" (the game's own trees turn to face the player, the camera keeps looking the way the player
 * faces, its own switch). The Gen IV map models draw a tree as a flat picture on a panel that leans back towards the field
 * camera, which always looks north from above (docs: "one polygon parallel to ground, and another angled"). The battle camera
 * looks from eye level and any way the player faces, so those panels showed as slanted strips from the side and squashed
 * from the front (his second photo, facing Goldenrod: the round bushes in front of the city).
 *
 * While the battle camera's frames are drawn (battlearea.c, hook 0340's SS3DS_BattleCamFrame: map and props only), each raw
 * 3D batch with a see-through texture goes through TS_StandUp before g3soft.cpp transforms it:
 *   - a triangle leans if its face tilts between ~12 and ~67 degrees from upright (|normal.y| in [kTiltMin, kTiltMax]);
 *     upright ones (already facing the camera or Y-billboards, PR 661) and flat ground are left alone;
 *   - leaning triangles that share a corner form one panel; a panel that shares a corner with a wall or any other steep
 *     non-panel triangle is left alone (a roof joined to its walls, say), joined to flat ground is fine (a tree's base);
 *   - each panel turns as one rigid piece about its bottom edge: its up-the-slope direction becomes straight up and its
 *     visible face (the side that looked up at the field camera) turns to face the battle camera across the ground. Size,
 *     texture and colours are the game's own. A panel wider than it is tall (a row of trees drawn as one strip) is cut into
 *     as many tree-sized parts as fit, each turned about its own middle, so a row seen from the side shows each tree.
 * The map model is drawn with no turn and no stretch (MapLoadManager_RenderLoadedMap: rotation ov01_02206BE4 = identity,
 * scale ov01_02206BD8 = 1), so object-space +Y is up; the camera's place in object space comes from the clip matrix.
 * The batch is never changed in place (it can be a cached display list): the changed copy goes to `out`. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "treestand.h"

enum { kMaxPanelTris = 768, kMaxWallVerts = 8192, kMaxParts = 12 };
static const float kTiltMin = 0.2f, kTiltMax = 0.92f;   /* |normal.y| of a leaning face (sin of its tilt from upright) */

typedef struct { float x, y, z; } V3;
static inline V3 v3(float x, float y, float z) { V3 r = { x, y, z }; return r; }
static inline V3 sub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V3 add(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 mul(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V3 cross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline float len(V3 a) { return sqrtf(dot(a, a)); }

static inline V3 posAt(const unsigned char *base, unsigned stride, unsigned i) { const float *f = (const float *)(base + (size_t)i * stride); return v3(f[0], f[1], f[2]); }
static inline void posPut(unsigned char *base, unsigned stride, unsigned i, V3 p) { float *f = (float *)(base + (size_t)i * stride); f[0] = p.x; f[1] = p.y; f[2] = p.z; }

/* the camera's position in object space: the point where clip x, y and w are all 0 (clip_c = x*M[c] + y*M[4+c] + z*M[8+c] + M[12+c]) */
int TS_CameraPos(const float *M, float *out) {
    const float a[3][4] = { { M[0], M[4], M[8], -M[12] }, { M[1], M[5], M[9], -M[13] }, { M[3], M[7], M[11], -M[15] } };
    const float det = a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0]) + a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
    if (!(fabsf(det) > 1e-9f)) return 0;   /* an orthographic view has no camera point */
    for (int k = 0; k < 3; k++) {
        float m[3][3];
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) m[r][c] = c == k ? a[r][3] : a[r][c];
        out[k] = (m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0])) / det;
    }
    return 1;
}

typedef struct { float x, y, z; unsigned tri; } Key;
static int keyCmp(const void *pa, const void *pb) {
    const Key *a = (const Key *)pa, *b = (const Key *)pb;
    if (a->x != b->x) return a->x < b->x ? -1 : 1;
    if (a->y != b->y) return a->y < b->y ? -1 : 1;
    if (a->z != b->z) return a->z < b->z ? -1 : 1;
    return 0;
}
static int ufFind(unsigned short *p, int i) { while (p[i] != i) { p[i] = p[p[i]]; i = p[i]; } return i; }

static Key keys[kMaxPanelTris * 3], walls[kMaxWallVerts];
static unsigned short cand[kMaxPanelTris], par[kMaxPanelTris];
static V3 nrm[kMaxPanelTris];
static float area[kMaxPanelTris];

static int wallHit(unsigned nw, V3 p) {   /* binary search in walls (sorted by x, then y, z) */
    Key k = { p.x, p.y, p.z, 0 }; unsigned lo = 0, hi = nw;
    while (lo < hi) { const unsigned mid = (lo + hi) / 2; if (keyCmp(&walls[mid], &k) < 0) lo = mid + 1; else hi = mid; }
    return lo < nw && walls[lo].x == p.x && walls[lo].y == p.y && walls[lo].z == p.z;
}

unsigned TS_StandUp(const float *M, const void *in, void *out, unsigned stride, unsigned posOff, unsigned n, int seeThrough, int apply, TsCount *c) {
    const unsigned char *src = (const unsigned char *)in + posOff;
    const unsigned nt = n / 3;
    unsigned m = 0, nw = 0;
    int moreLeaning = 0;
    if (nt == 0) return 0;
    /* pass 1: which triangles lean; the corners of steep non-leaning ones are walls */
    for (unsigned t = 0; t < nt; t++) {
        const V3 a = posAt(src, stride, 3 * t), b = posAt(src, stride, 3 * t + 1), cc = posAt(src, stride, 3 * t + 2);
        V3 nn = cross(sub(b, a), sub(cc, a)); const float l = len(nn);
        if (!(l > 1e-12f)) continue;
        nn = mul(nn, 1.0f / l); if (nn.y < 0) nn = mul(nn, -1.0f);   /* the face that looks up: the one the field camera saw */
        const int lean = nn.y >= kTiltMin && nn.y <= kTiltMax;
        if (lean && seeThrough) {
            if (m >= kMaxPanelTris) { moreLeaning = 1; continue; }
            cand[m] = (unsigned short)t; nrm[m] = nn; area[m] = l; par[m] = (unsigned short)m; m++;
        } else if (nn.y < kTiltMax) {
            if (lean && !seeThrough) c->opaque++;   /* counted per triangle here, per panel below */
            for (int k = 0; k < 3 && nw < kMaxWallVerts; k++) { const V3 p = posAt(src, stride, 3 * t + k); walls[nw].x = p.x; walls[nw].y = p.y; walls[nw].z = p.z; walls[nw].tri = t; nw++; }
        }
    }
    if (moreLeaning) c->capped++;
    if (!m) return 0;
    /* pass 2: leaning triangles that share a corner are one panel */
    for (unsigned i = 0; i < m; i++) for (int k = 0; k < 3; k++) { const V3 p = posAt(src, stride, 3 * cand[i] + k); Key *q = &keys[3 * i + k]; q->x = p.x; q->y = p.y; q->z = p.z; q->tri = i; }
    qsort(keys, 3 * m, sizeof(Key), keyCmp);
    for (unsigned i = 1; i < 3 * m; i++) if (!keyCmp(&keys[i - 1], &keys[i])) { const int ra = ufFind(par, keys[i - 1].tri), rb = ufFind(par, keys[i].tri); if (ra != rb) par[ra] = (unsigned short)rb; }
    if (nw) qsort(walls, nw, sizeof(Key), keyCmp);
    float C[3]; const int haveCam = TS_CameraPos(M, C);
    const V3 Y = v3(0, 1, 0);
    unsigned changed = 0; int copied = 0;
    for (unsigned r = 0; r < m; r++) {
        if (ufFind(par, r) != (int)r) continue;
        /* this panel: its triangles, visible face (area weighted), whether it touches a wall */
        V3 v = v3(0, 0, 0); int joined = 0; unsigned cnt = 0;
        for (unsigned i = 0; i < m; i++) if (ufFind(par, i) == (int)r) {
            v = add(v, mul(nrm[i], area[i])); cnt++;
            for (int k = 0; k < 3 && !joined; k++) if (nw && wallHit(nw, posAt(src, stride, 3 * cand[i] + k))) joined = 1;
        }
        c->found++;
        if (joined) { c->joined++; continue; }
        const float lv = len(v); if (!(lv > 1e-12f)) continue;
        v = mul(v, 1.0f / lv);
        if (v.y < kTiltMin * 0.5f || v.y > kTiltMax) { c->joined++; continue; }   /* a bent panel whose faces average out upright or flat */
        V3 u = sub(Y, mul(v, v.y)); u = mul(u, 1.0f / len(u));   /* up the slope, in the panel */
        const V3 h = cross(u, v);                                   /* across the panel: (h, u, v) right-handed, cross(h, u) = v */
        /* its extent in the panel's own axes, from one corner o */
        const V3 o = posAt(src, stride, 3 * cand[r]);
        float amin = 1e30f, amax = -1e30f, bmin = 1e30f, bmax = -1e30f;
        for (unsigned i = 0; i < m; i++) if (ufFind(par, i) == (int)r) for (int k = 0; k < 3; k++) {
            const V3 q = sub(posAt(src, stride, 3 * cand[i] + k), o); const float a = dot(q, h), b = dot(q, u);
            if (a < amin) amin = a; if (a > amax) amax = a; if (b < bmin) bmin = b; if (b > bmax) bmax = b; }
        const float W = amax - amin, H = bmax - bmin;
        if (!(H > 1e-6f)) continue;
        int parts = (int)(W / H + 0.5f); if (parts < 1) parts = 1; if (parts > kMaxParts) parts = kMaxParts;
        if (parts > 1)   /* only a strip made of tree-sized pieces can be cut: a triangle wider than a part keeps the panel whole */
            for (unsigned i = 0; i < m && parts > 1; i++) if (ufFind(par, i) == (int)r) {
                float lo = 1e30f, hi = -1e30f;
                for (int k = 0; k < 3; k++) { const float a = dot(sub(posAt(src, stride, 3 * cand[i] + k), o), h); if (a < lo) lo = a; if (a > hi) hi = a; }
                if (hi - lo > W / parts * 1.05f + 1e-4f) parts = 1;
            }
        if (parts > 1) c->split++;
        c->stood++; changed++;
        if (!apply) continue;
        if (!copied) { memcpy(out, in, (size_t)n * stride); copied = 1; }
        unsigned char *dst = (unsigned char *)out + posOff;
        for (unsigned i = 0; i < m; i++) if (ufFind(par, i) == (int)r) {
            const unsigned t = cand[i];
            float ac = 0; for (int k = 0; k < 3; k++) ac += dot(sub(posAt(src, stride, 3 * t + k), o), h); ac /= 3.0f;
            int s = W > 1e-6f ? (int)((ac - amin) / W * parts) : 0; if (s < 0) s = 0; if (s >= parts) s = parts - 1;
            const float amid = amin + (s + 0.5f) * W / parts;
            const V3 pivot = add(o, add(mul(h, amid), mul(u, bmin)));   /* the middle of this part's bottom edge */
            V3 d = v3(v.x, 0, v.z);                                      /* faces the camera across the ground */
            if (haveCam) { const V3 toCam = v3(C[0] - pivot.x, 0, C[2] - pivot.z); if (len(toCam) > 1e-3f) d = toCam; }
            const float ld = len(d); if (!(ld > 1e-9f)) d = v3(0, 0, 1); else d = mul(d, 1.0f / ld);
            const V3 h2 = v3(d.z, 0, -d.x);                              /* cross(h2, Y) = d: same handedness, same face forward */
            for (int k = 0; k < 3; k++) {
                const V3 q = sub(posAt(src, stride, 3 * t + k), o);
                const float a = dot(q, h) - amid, b = dot(q, u) - bmin, e = dot(q, v);
                posPut(dst, stride, 3 * t + k, add(pivot, add(mul(h2, a), add(mul(Y, b), mul(d, e)))));
            }
        }
    }
    return apply ? (copied ? changed : 0) : changed;
}
