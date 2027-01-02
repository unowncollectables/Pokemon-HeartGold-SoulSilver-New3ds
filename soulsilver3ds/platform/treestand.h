/* Stand up trees (treestand.c): the battle camera's frames stand the map's leaning tree panels upright, facing the camera. */
#ifndef SS3DS_TREESTAND_H
#define SS3DS_TREESTAND_H
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    unsigned found;    /* leaning see-through panels */
    unsigned stood;    /* of those, stood up and turned to the camera */
    unsigned split;    /* of those, wider than tall: cut into tree-sized parts */
    unsigned joined;   /* left alone: joined to a wall or other steep shape */
    unsigned opaque;   /* leaning triangles left alone: no see-through texture (roofs and the like) */
    unsigned capped;   /* batches with more leaning triangles than the limit (the rest left alone) */
} TsCount;
/* in: n vertices (triangles), stride bytes apart, position (3 floats) at posOff. M: the batch's clip matrix (row-vector,
   clip_c = x*M[c] + y*M[4+c] + z*M[8+c] + M[12+c]). apply 0 = count only. Returns the panels stood up; when apply and > 0,
   out holds a full copy of in with those panels moved (in is never written). */
unsigned TS_StandUp(const float *M, const void *in, void *out, unsigned stride, unsigned posOff, unsigned n, int seeThrough, int apply, TsCount *c);
int TS_CameraPos(const float *M, float *out);
#ifdef __cplusplus
}
#endif
#endif
