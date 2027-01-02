/* PC test for soulsilver3ds/platform/treestand.c (Stand up trees).
   cc -O1 -I soulsilver3ds/platform tools/tree_stand_test.c soulsilver3ds/platform/treestand.c -lm -o /tmp/tst && /tmp/tst */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "treestand.h"

typedef struct { float u, v; unsigned color; float x, y, z; } Vtx;   /* g3soft.cpp GuVertex */
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* a DS-style clip matrix (row-vector: clip_c = x*M[c] + y*M[4+c] + z*M[8+c] + M[12+c]) for a camera at C looking at T, up +Y */
static void camMatrix(float *M, const float *C, const float *T) {
    float F[3] = { T[0] - C[0], T[1] - C[1], T[2] - C[2] }, l = sqrtf(F[0] * F[0] + F[1] * F[1] + F[2] * F[2]);
    for (int i = 0; i < 3; i++) F[i] /= l;
    float R[3] = { -F[2], 0, F[0] }; l = sqrtf(R[0] * R[0] + R[2] * R[2]); R[0] /= l; R[2] /= l;   /* F x Y */
    float U[3] = { R[1] * F[2] - R[2] * F[1], R[2] * F[0] - R[0] * F[2], R[0] * F[1] - R[1] * F[0] };
    const float f = 2.0f, A = -1.01f, B = -2.0f;
    memset(M, 0, 16 * sizeof(float));
    for (int i = 0; i < 3; i++) { M[4 * i + 0] = f * R[i]; M[4 * i + 1] = f * U[i]; M[4 * i + 2] = -A * F[i]; M[4 * i + 3] = F[i]; }
    M[12] = -f * (R[0] * C[0] + R[1] * C[1] + R[2] * C[2]); M[13] = -f * (U[0] * C[0] + U[1] * C[1] + U[2] * C[2]);
    M[15] = -(F[0] * C[0] + F[1] * C[1] + F[2] * C[2]); M[14] = A * M[15] + B;
}
static unsigned nv;
static void tri(Vtx *o, const float *a, const float *b, const float *c) {
    const float *p[3] = { a, b, c };
    for (int k = 0; k < 3; k++) { memset(&o[nv], 0, sizeof(Vtx)); o[nv].u = (float)k; o[nv].x = p[k][0]; o[nv].y = p[k][1]; o[nv].z = p[k][2]; o[nv].color = 0xFF00FF00u; nv++; }
}
/* a quad from x0 to x1 at the bottom (z = zb, y = 0), leaning back (towards -z) by tilt degrees from upright, height H */
static void leanQuad(Vtx *o, float x0, float x1, float zb, float H, float tiltDeg, int flipWinding) {
    const float t = tiltDeg * 3.14159265f / 180.0f, yt = H * cosf(t), zt = zb - H * sinf(t);
    const float a[3] = { x0, 0, zb }, b[3] = { x1, 0, zb }, c[3] = { x1, yt, zt }, d[3] = { x0, yt, zt };
    if (!flipWinding) { tri(o, a, b, c); tri(o, c, d, a); } else { tri(o, a, c, b); tri(o, c, a, d); }
}
static void faceNormal(const Vtx *v, float *n) {
    const float e1[3] = { v[1].x - v[0].x, v[1].y - v[0].y, v[1].z - v[0].z }, e2[3] = { v[2].x - v[0].x, v[2].y - v[0].y, v[2].z - v[0].z };
    n[0] = e1[1] * e2[2] - e1[2] * e2[1]; n[1] = e1[2] * e2[0] - e1[0] * e2[2]; n[2] = e1[0] * e2[1] - e1[1] * e2[0];
    const float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); for (int i = 0; i < 3; i++) n[i] /= l;
}
static unsigned run(const float *C, const float *T, Vtx *in, Vtx *out, int see, int apply, TsCount *c) {
    float M[16]; camMatrix(M, C, T); memset(c, 0, sizeof *c);
    memset(out, 0xAB, sizeof(Vtx) * nv);
    return TS_StandUp(M, in, out, sizeof(Vtx), 12, nv, see, apply, c);
}

int main(void) {
    static Vtx in[256], out[256]; TsCount c; float M[16];
    const float west[3] = { -100, 6, 0 }, east[3] = { 0, 6, 0 }, south[3] = { 0, 20, 100 }, north[3] = { 0, 8, 0 };

    /* the camera's place comes back from its clip matrix */
    { float p[3]; camMatrix(M, west, east); CHECK(TS_CameraPos(M, p) && fabsf(p[0] + 100) < 1e-2f && fabsf(p[1] - 6) < 1e-2f && fabsf(p[2]) < 1e-2f, "camera at %.2f %.2f %.2f", p[0], p[1], p[2]); }

    /* one tree panel leaning 40 degrees, camera to the west looking east (Nathan's first photo: the row seen from the side) */
    for (int flip = 0; flip < 2; flip++) {
        nv = 0; leanQuad(in, -8, 8, 0, 16, 40, flip);
        float n0[3]; faceNormal(&in[0], n0); const int upSide = n0[1] > 0 ? 1 : -1;   /* winding face vs the face that looks up */
        const unsigned k = run(west, east, in, out, 1, 1, &c);
        CHECK(k == 1 && c.found == 1 && c.stood == 1 && c.split == 0 && c.joined == 0, "flip %d: k %u found %u stood %u split %u", flip, k, c.found, c.stood, c.split);
        float ymax = -1, ymin = 99, zmin = 99, zmax = -99, xs = 0;
        for (unsigned i = 0; i < nv; i++) {
            CHECK(fabsf(out[i].x) < 1e-3f, "flip %d: vertex %u x %.4f (the panel should stand in the plane facing west)", flip, i, out[i].x);
            if (out[i].y > ymax) ymax = out[i].y; if (out[i].y < ymin) ymin = out[i].y; if (out[i].z < zmin) zmin = out[i].z; if (out[i].z > zmax) zmax = out[i].z; xs += out[i].x;
            CHECK(out[i].u == in[i].u && out[i].color == in[i].color, "texture and colour kept");
        }
        CHECK(fabsf(ymin) < 1e-3f && fabsf(ymax - 16) < 1e-3f, "flip %d: height %.3f..%.3f (want 0..16: the slope's length stands up)", flip, ymin, ymax);
        CHECK(fabsf(zmin + 8) < 1e-3f && fabsf(zmax - 8) < 1e-3f, "flip %d: width %.3f..%.3f", flip, zmin, zmax);
        float n1[3]; faceNormal(&out[0], n1);
        CHECK(n1[0] * upSide < -0.999f, "flip %d: the face that looked up now faces the camera (winding normal x %.3f, side %d)", flip, n1[0], upSide);
        CHECK(fabsf(n1[1]) < 1e-3f, "flip %d: upright (normal y %.4f)", flip, n1[1]);
        CHECK(memcmp(&in[0], &out[0], sizeof(Vtx)) != 0, "moved");
    }

    /* the same panel seen from the field's own side (camera south, looking north): upright, facing south */
    nv = 0; leanQuad(in, -8, 8, 0, 16, 40, 0);
    CHECK(run(south, north, in, out, 1, 1, &c) == 1, "south: stood");
    for (unsigned i = 0; i < nv; i++) CHECK(fabsf(out[i].z) < 1e-3f && out[i].x >= -8.001f && out[i].x <= 8.001f, "south: vertex %u at %.3f %.3f %.3f", i, out[i].x, out[i].y, out[i].z);

    /* count only: nothing written, the same count */
    { Vtx keep[8]; nv = 0; leanQuad(in, -8, 8, 0, 16, 40, 0); const unsigned k = run(west, east, in, out, 1, 0, &c); memset(keep, 0xAB, sizeof keep);
      CHECK(k == 1 && c.stood == 1 && memcmp(out, keep, sizeof(Vtx) * 6) == 0, "count only: k %u, out untouched", k); }

    /* a leaning panel with an opaque texture (a roof) is left alone */
    nv = 0; leanQuad(in, -8, 8, 0, 16, 40, 0);
    CHECK(run(west, east, in, out, 0, 1, &c) == 0 && c.found == 0 && c.opaque == 2, "opaque: found %u opaque %u", c.found, c.opaque);

    /* upright (already facing, or a Y-billboard) and flat ground are left alone */
    nv = 0; leanQuad(in, -8, 8, 0, 16, 0, 0);
    CHECK(run(west, east, in, out, 1, 1, &c) == 0 && c.found == 0, "upright: found %u", c.found);
    nv = 0; leanQuad(in, -8, 8, 0, 16, 90, 0);
    CHECK(run(west, east, in, out, 1, 1, &c) == 0 && c.found == 0, "flat: found %u", c.found);

    /* joined to flat ground (a tree's base) is fine, joined to a wall is left alone */
    { nv = 0; leanQuad(in, -8, 8, 0, 16, 40, 0);
      const float g0[3] = { -8, 0, 0 }, g1[3] = { 8, 0, 0 }, g2[3] = { 0, 0, 10 }; tri(in, g0, g1, g2);
      CHECK(run(west, east, in, out, 1, 1, &c) == 1 && c.stood == 1, "with a flat base: stood %u joined %u", c.stood, c.joined);
      CHECK(memcmp(&in[6], &out[6], 3 * sizeof(Vtx)) == 0, "the flat base itself is not moved");
      nv = 0; leanQuad(in, -8, 8, 0, 16, 40, 0);
      const float w0[3] = { 8, 0, 0 }, w1[3] = { 8, 0, 10 }, w2[3] = { 8, 10, 10 }; tri(in, w0, w1, w2);
      CHECK(run(west, east, in, out, 1, 1, &c) == 0 && c.found == 1 && c.joined == 1, "with a wall: found %u joined %u", c.found, c.joined); }

    /* a row of 4 trees drawn as one strip of 4 quads that share corners, seen from the west: 4 parts, each faces west about its own middle */
    { nv = 0; for (int q = 0; q < 4; q++) leanQuad(in, -32.0f + 16 * q, -16.0f + 16 * q, 0, 16, 40, 0);
      const unsigned k = run(west, east, in, out, 1, 1, &c);
      CHECK(k == 1 && c.found == 1 && c.split == 1, "strip: k %u found %u split %u", k, c.found, c.split);
      for (int q = 0; q < 4; q++) { const float mid = -24.0f + 16 * q;
          for (unsigned i = 6 * q; i < 6u * q + 6; i++) CHECK(fabsf(out[i].x - mid) < 1e-3f && fabsf(out[i].z) <= 8.001f, "strip part %d vertex %u at %.3f %.3f %.3f (want x %.1f)", q, i, out[i].x, out[i].y, out[i].z, mid); } }

    /* the same strip as two long triangles cannot be cut: it turns whole */
    { nv = 0; leanQuad(in, -32, 32, 0, 16, 40, 0);
      CHECK(run(west, east, in, out, 1, 1, &c) == 1 && c.split == 0, "long strip: split %u", c.split);
      for (unsigned i = 0; i < nv; i++) CHECK(fabsf(out[i].x) < 1e-3f, "long strip vertex %u x %.3f", i, out[i].x); }

    /* two separate trees turn separately, each towards the camera */
    { nv = 0; leanQuad(in, -40, -24, 0, 16, 40, 0); leanQuad(in, 24, 40, 0, 16, 40, 0);
      const float cam[3] = { 0, 6, 100 }, at[3] = { 0, 6, 0 };
      CHECK(run(cam, at, in, out, 1, 1, &c) == 2 && c.stood == 2, "two trees: stood %u", c.stood);
      float n1[3], n2[3]; faceNormal(&out[0], n1); faceNormal(&out[6], n2);
      const float d1[2] = { 0 - (-32), 100 - 0 }, d2[2] = { 0 - 32, 100 - 0 };
      const float c1 = (n1[0] * d1[0] + n1[2] * d1[1]) / sqrtf(d1[0] * d1[0] + d1[1] * d1[1]), c2 = (n2[0] * d2[0] + n2[2] * d2[1]) / sqrtf(d2[0] * d2[0] + d2[1] * d2[1]);
      CHECK(c1 > 0.999f && c2 > 0.999f, "each faces the camera: %.4f %.4f", c1, c2); }

    printf(fails ? "tree_stand_test: %d failures\n" : "tree_stand_test: ok\n", fails);
    return fails != 0;
}
