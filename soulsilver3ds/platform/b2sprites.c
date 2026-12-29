/* ss3ds 0298/0299: Black 2 / White 2 animated sprites (Settings > BATTLE "Black 2 sprites", key b2_sprites, default OFF).
 *
 * The pack sdmc:/3ds/soulsilver3ds/b2sprites.bin is made on the PC from the user's own Black 2 / White 2 ROM by
 * tools/b2sprites/build_pack.sh (AnimaEngine, MIT). It is never part of the build or the repository. Format: b2pack.py.
 *
 * Game side (hook 0298): pokemon.c tells us what each battle sprite template shows (SS3DS_B2Note), pokepic.c asks for
 * the Black 2 palette when a battler's palette loads (SS3DS_B2Palette) and for the current frame when it draws
 * (SS3DS_B2Pic). Each of the four battler slots gets its own platform texture (g3soft.cpp P3DS_B2TexPixels), so big
 * Pokemon are drawn at full size. Any "no" here makes the game draw its own sprite, unchanged.
 * The toggle is read once at the start of each battle, so a battle never mixes palettes. Never touches the save. */
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int P3DS_InBattle;
extern int P3DS_CfgInt(const char *, int);
extern void P3DS_CfgWrite(const char *, int);
extern void PSPNativeMemLog(const char *, ...);
extern u32 *P3DS_B2TexPixels(int slot, unsigned w, unsigned h);
extern void P3DS_B2TexFree(int slot);
extern void P3DS_Use(const char *);

#define B2_PATH "sdmc:/3ds/soulsilver3ds/b2sprites.bin"
#define B2_TEX_OFF 0x7FF80 /* + 8 * slot; port-side textures, see g3soft.cpp b2Lookup */
#define B2_PLTT 0x1FE80

typedef struct { u16 species; u8 form, flags; u32 off, size, pad; } B2Dir;

static int b2Cfg = -1;
int P3DS_B2Cfg(void) { if (b2Cfg < 0) { b2Cfg = P3DS_CfgInt("b2_sprites", 0); if (b2Cfg < 0 || b2Cfg > 3) b2Cfg = 1; PSPNativeMemLog("[B2] b2_sprites=%d (Black 2 battle sprites, hook 0298, default OFF)", b2Cfg); } return b2Cfg; }
void P3DS_B2SetCfg(int on) { b2Cfg = on < 0 || on > 3 ? 1 : on; P3DS_CfgWrite("b2_sprites", b2Cfg); PSPNativeMemLog("[B2] b2_sprites=%d from settings (next battle)", b2Cfg); }

/* 2026-12-01 (Discord: "Turtwig is very small", own Pokemon small and flickering): Black 2 draws the player's back sprites
   at twice their size in battle (they are made at half resolution), and the front sprites 1:1. The port drew both 1:1, so
   your own Pokemon looked half size. 2026-12-02 (Discord: "almost seems too big"; Nathan: sizes in a menu): the Settings row
   picks it: b2_sprites 1 = ON (2x, Black 2's size), 2 = ON BACK 1.5X, 3 = ON BACK 1X (the old look). */
static int b2BackScale256(void) {
    static int lastV = -1;
    const int v = P3DS_B2Cfg();
    const int sc = v == 3 ? 256 : v == 2 ? 384 : 512;
    if (v != lastV) { lastV = v; PSPNativeMemLog("[B2] battle back sprites at %d%% (b2_sprites=%d)", sc * 100 / 256, v); }
    return sc;
}

/* ---- pack directory ---- */
static int packState = -1; /* -1 not tried, 0 missing/bad, 1 ok */
static FILE *packF; /* kept open: a send-out used to fopen the pack on the SD card twice (2026-11-26 battle hitch) */
static B2Dir *packDir;
static unsigned packN;
static int packOpen(void) {
    if (packState >= 0) return packState;
    packState = 0;
    FILE *f = fopen(B2_PATH, "rb");
    if (!f) { PSPNativeMemLog("[B2] %s missing: battles use the game's own sprites (make it with the builder's Black 2 sprites step)", B2_PATH); return 0; }
    u32 h[4];
    if (fread(h, 4, 4, f) == 4 && h[0] == 0x50533242u /* 'B2SP' */ && h[1] == 1 && h[2] && h[2] < 8192) {
        packDir = (B2Dir *)malloc(h[2] * sizeof(B2Dir));
        if (packDir && fread(packDir, sizeof(B2Dir), h[2], f) == h[2]) { packN = h[2]; packState = 1; }
        else { free(packDir); packDir = NULL; }
    }
    if (packState) { packF = f; setvbuf(f, NULL, _IONBF, 0); } /* entries are read whole: no stdio buffer copy */
    else fclose(f);
    PSPNativeMemLog("[B2] b2sprites.bin %s: %u sprites", packState ? "ok" : "BAD (rebuild it with the builder)", packN);
    return packState;
}
static int packFind(int species, int form, int back) {
    int lo = 0, hi = (int)packN - 1;
    const u32 key = ((u32)species << 16) | ((u32)form << 8) | (u32)back; /* back: bit0 back, bit1 female */
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        const u32 k = ((u32)packDir[mid].species << 16) | ((u32)packDir[mid].form << 8) | packDir[mid].flags;
        if (k == key) return mid;
        if (k < key) lo = mid + 1; else hi = mid - 1;
    }
    return -1;
}

/* ---- slots (defined below) ---- */
typedef struct Slot Slot;
static void slotsFree(void);
/* ---- entry cache (2026-11-26, Nathan: hitch to ~21 fps when the next Pokemon comes out): an entry is 0.1-2 MB. A
   send-out read it from the SD card twice (the 2D picture file and the 3D slot each had their own copy), and a
   Pokemon switched back in read it again. Entries are now read once, shared by reference and kept (least recently
   used out first) up to a budget. ---- */
typedef struct { int dir; u8 *data; u32 size; int refs; u32 stamp; } Blob;
#define B2_BLOBS 12
#define B2_BLOB_BUDGET (3u << 20) /* bytes kept with no slot using them */
static Blob blobs[B2_BLOBS];
static u32 blobClock;
static void blobDrop(Blob *b) { free(b->data); memset(b, 0, sizeof *b); b->dir = -1; }
static void blobTrim(void) {
    for (;;) {
        u32 idle = 0; Blob *old = NULL;
        for (int i = 0; i < B2_BLOBS; i++) {
            Blob *b = &blobs[i];
            if (!b->data || b->refs) continue;
            idle += b->size;
            if (!old || b->stamp < old->stamp) old = b;
        }
        if (idle <= B2_BLOB_BUDGET || !old) return;
        blobDrop(old);
    }
}
static Blob *blobFind(int dir) { for (int i = 0; i < B2_BLOBS; i++) if (blobs[i].data && blobs[i].dir == dir) return &blobs[i]; return NULL; }
static void blobFlush(void) { for (int i = 0; i < B2_BLOBS; i++) if (blobs[i].data && !blobs[i].refs) blobDrop(&blobs[i]); }
static void blobRelease(Blob *b) { if (b && b->refs > 0) b->refs--; }
/* per battler speed for the Black 2 feel (hook 0300, below); speed4: 4 normal, 6 yellow, 8 red, 0 stopped */
typedef struct { u16 narc, chr, pal; u8 speed4, used; } BState;
static BState bstate[4];
typedef struct { void *ms, *spr; int slot, dir, lastFr, lastK; u32 dst, lastTick; u8 want, used; } B2Copy; /* move-effect copies, see the end of the file */
static B2Copy b2Copies[8];

/* ---- per battle latch ---- */
static int latched, wasBattle;
static int battleOn(void) {
    if (P3DS_InBattle && !wasBattle) {
        slotsFree(); /* last battle's sprites */
        memset(bstate, 0, sizeof bstate);
        memset(b2Copies, 0, sizeof b2Copies);
        latched = P3DS_B2Cfg() && packOpen() == 1;
        if (latched) { P3DS_Use("b2_sprites"); PSPNativeMemLog("[B2] battle: Black 2 sprites ON"); }
    }
    else if (!P3DS_InBattle && wasBattle) blobFlush(); /* battle over: give the cached entries back */
    wasBattle = P3DS_InBattle != 0;
    return P3DS_InBattle && latched;
}
/* Outside battle (summary, Hall of Fame, starter pick...): live toggle, no latch; pictures loaded while it was off keep
   the game's art because each slot only draws after its own palette load said yes (palOk). */
static int anyLoaded;
int SS3DS_B2Want(void) {
    if (P3DS_InBattle) return battleOn();
    battleOn(); /* notes the end of a battle */
    const int on = P3DS_B2Cfg() && packOpen() == 1;
    if (!on && anyLoaded) { slotsFree(); blobFlush(); anyLoaded = 0; }
    return on;
}

/* ---- what each template shows (filled from pokemon.c) ---- */
typedef struct { u16 narc, chr, pal; u16 species; u8 gender, facing, shiny, form, height, used; } Note;
static Note notes[32];
static unsigned noteNext;
void SS3DS_B2Note(int narc, int chr, int pal, int species, int gender, int facing, int shiny, int form, int height) {
    for (unsigned i = 0; i < 32; i++) {
        Note *n = &notes[i];
        if (n->used && n->narc == narc && n->chr == chr && n->pal == pal) {
            n->species = (u16)species; n->gender = (u8)gender; n->facing = (u8)facing; n->shiny = (u8)(shiny != 0); n->form = (u8)form; n->height = (u8)height;
            return;
        }
    }
    Note *n = &notes[noteNext++ & 31];
    n->used = 1; n->narc = (u16)narc; n->chr = (u16)chr; n->pal = (u16)pal; n->species = (u16)species; n->gender = (u8)gender;
    n->facing = (u8)facing; n->shiny = (u8)(shiny != 0); n->form = (u8)form; n->height = (u8)height;
}
static const Note *noteFind(int narc, int chr, int pal) {
    for (unsigned i = 0; i < 32; i++) if (notes[i].used && notes[i].narc == narc && notes[i].chr == chr && notes[i].pal == pal) return &notes[i];
    return NULL;
}

/* ---- slots ---- */
struct Slot {
    int dir;           /* pack entry index, -1 none */
    u8 *blob;          /* whole entry (owned by bl) */
    Blob *bl;
    unsigned w, h, tw, th, nUniq, nSeq, delayCs, bw;
    int ox, oy;
    const u16 *palN, *palS, *seq;
    const u8 *frames;
    u64 t0, lastT, acc; /* acc: animation time so far, scaled by the battle speed (hook 0300) */
    int palId, noteH; /* the template palette file and the note's height (move-effect copies) */
    int drawSc;        /* scale the 3D quad was last drawn at (256 = 1:1, 512 = a battle back sprite at 2x) */
    int lastFrame, lastSc;
    int palOk; /* the last palette load of this pic took the Black 2 colours */
    u16 lastPal[16];
};
static Slot slots[4] = { { .dir = -1 }, { .dir = -1 }, { .dir = -1 }, { .dir = -1 } };
static Slot fileSlot = { .dir = -1 }; /* the sprite last used for a 2D picture (file substitution below) */
static void slotsFree(void) { for (int i = 0; i < 4; i++) { blobRelease(slots[i].bl); slots[i].bl = NULL; slots[i].blob = NULL; slots[i].dir = -1; slots[i].palOk = 0; P3DS_B2TexFree(i); } }
static unsigned loads;

static unsigned pow2(unsigned v) { unsigned p = 8; while (p < v) p <<= 1; return p; }
static Blob *blobGet(int dir) {
    Blob *b = blobFind(dir);
    if (b) { b->stamp = ++blobClock; return b; }
    const B2Dir *d = &packDir[dir];
    if (d->size < 80 || d->size > 4u << 20) return NULL;
    Blob *slot = NULL;
    for (int i = 0; i < B2_BLOBS && !slot; i++) if (!blobs[i].data) slot = &blobs[i];
    if (!slot) { /* all in use: drop the oldest idle one */
        for (int i = 0; i < B2_BLOBS; i++) if (!blobs[i].refs && (!slot || blobs[i].stamp < slot->stamp)) slot = &blobs[i];
        if (!slot) return NULL;
        blobDrop(slot);
    }
    u8 *buf = (u8 *)malloc(d->size);
    if (!buf) { blobTrim(); buf = (u8 *)malloc(d->size); }
    if (!buf) { PSPNativeMemLog("[B2] out of memory for sprite %u (%u bytes)", (unsigned)dir, (unsigned)d->size); return NULL; }
    if (!packF) packF = fopen(B2_PATH, "rb");
    const u64 t0 = svcGetSystemTick();
    const int ok = packF && !fseek(packF, (long)d->off, SEEK_SET) && fread(buf, 1, d->size, packF) == d->size;
    if (!ok) { free(buf); PSPNativeMemLog("[B2] sprite %u read failed", (unsigned)dir); return NULL; }
    *slot = (Blob){ dir, buf, d->size, 0, ++blobClock };
    static unsigned reads;
    if (reads++ < 24) PSPNativeMemLog("[B2] entry %d read from SD: %u bytes, %u ms", dir, (unsigned)d->size, (unsigned)((svcGetSystemTick() - t0) / CPU_TICKS_PER_MSEC));
    slot->refs++; blobTrim(); slot->refs--; /* the entry just read is idle until slotLoad takes it: a 3-4 MB one must not trim itself away */
    return slot;
}
static int slotLoad(Slot *s, int dir) {
    if (s->dir == dir) return 1;
    blobRelease(s->bl); s->bl = NULL; s->blob = NULL; s->dir = -1;
    const B2Dir *d = &packDir[dir];
    Blob *bl = blobGet(dir);
    if (!bl) return 0;
    u8 *b = bl->data;
    const int ok = 1;
    const u16 *h16 = (const u16 *)b;
    const unsigned w = h16[0], hh = h16[1], nu = h16[4], ns = h16[5], dl = h16[6];
    const unsigned bw = (w + 1) / 2, hdr = 16 + 64 + ns * 2, hdrA = (hdr + 3) & ~3u;
    if (!ok || !w || !hh || w > 256 || hh > 256 || !nu || !ns || hdrA + nu * bw * hh > d->size) {
        PSPNativeMemLog("[B2] sprite %u unreadable (%s)", (unsigned)dir, ok ? "bad entry" : "read failed"); return 0;
    }
    bl->refs++; s->bl = bl;
    s->blob = b; s->dir = dir; s->w = w; s->h = hh; s->tw = pow2(w); s->th = pow2(hh); s->nUniq = nu; s->nSeq = ns; s->delayCs = dl ? dl : 5; s->bw = bw;
    s->ox = (s16)h16[2]; s->oy = (s16)h16[3]; s->palN = h16 + 8; s->palS = h16 + 24; s->seq = h16 + 40; s->frames = b + hdrA;
    s->t0 = s->lastT = svcGetSystemTick(); s->acc = 0; s->lastFrame = -1; s->lastSc = 0; anyLoaded = 1;
    if (loads++ < 40) PSPNativeMemLog("[B2] %s %d: species %u form %u %s, %ux%u, %u frames (%u unique)", s == &fileSlot ? "file" : "slot", s == &fileSlot ? 0 : (int)(s - slots), d->species, d->form, (d->flags & 1) ? "back" : "front", w, hh, ns, nu);
    return 1;
}
/* Spinda uses its plain Black 2 sprite (Nathan 2026-11-24: turn the toggle off to see its spots). */
static int noteDir(const Note *n) {
    if (!n || !n->species) return -1;
    const int back = n->facing != 2;
    const int fem = n->gender == 1 ? 2 : 0; /* flags bit1: the Pokemon's own female art, if it has any */
    int dir = fem ? packFind(n->species, n->form, back | fem) : -1;
    if (dir < 0 && fem && n->form) dir = packFind(n->species, 0, back | fem);
    if (dir < 0) dir = packFind(n->species, n->form, back);
    if (dir < 0 && n->form) dir = packFind(n->species, 0, back);
    return dir;
}
static int slotFor(int slot, int narc, int chr, int pal, const Note **outNote) {
    if (slot < 0 || slot > 3 || !SS3DS_B2Want()) return 0;
    const Note *n = noteFind(narc, chr, pal);
    const int dir = noteDir(n);
    if (dir < 0) return 0;
    if (!slotLoad(&slots[slot], dir)) return 0;
    *outNote = n;
    return 1;
}

int SS3DS_B2Palette(int slot, int narc, int chr, int pal, u16 *dst16) {
    const Note *n;
    if (slot >= 0 && slot < 4) slots[slot].palOk = 0;
    if (!slotFor(slot, narc, chr, pal, &n)) return 0;
    memcpy(dst16, n->shiny ? slots[slot].palS : slots[slot].palN, 32);
    slots[slot].palOk = 1;
    return 1;
}

/* Where a w x h frame (feet at ox, oy) goes inside the game's 80x80 box when it has to fit there: scale s256 (<= 1),
   left edge x0 and top y0, feet on the game's ground line (80 - height) as far as the box allows. */
static void fitBox(unsigned w, unsigned h, int ox, int oy, int height, int *s256, int *x0, int *y0) {
    int s = 256;
    if (w > 80) s = 80 * 256 / (int)w;
    if (h > 80 && 80 * 256 / (int)h < s) s = 80 * 256 / (int)h;
    const int sw = (int)w * s >> 8, sh = (int)h * s >> 8;
    int x = 40 - (ox * s >> 8), y = (80 - height) - (oy * s >> 8);
    if (x < 0) x = 0;
    if (x > 80 - sw) x = 80 - sw;
    if (y < 0) y = 0;
    if (y > 80 - sh) y = 80 - sh;
    *s256 = s; *x0 = x; *y0 = y;
}

/* Area-average downscale (scale s256 < 256): the mean of the source pixels a destination pixel covers, so a shrunk sprite
   keeps its detail instead of dropping every other pixel (the blurry / jagged look in party and summary pictures).
   col[] are 8-bit R,G,B of the 16 colours (index 0 transparent). Returns coverage 0..255, rgb in out[3] (not premultiplied). */
static unsigned boxSample(const u8 *src, unsigned bw, unsigned w, unsigned h, int s256, int x, int y, const u8 col[16][3], u8 out[3]) {
    int sx0 = x * 256 / s256, sx1 = ((x + 1) * 256 + s256 - 1) / s256, sy0 = y * 256 / s256, sy1 = ((y + 1) * 256 + s256 - 1) / s256;
    if (sx1 <= sx0) sx1 = sx0 + 1;
    if (sy1 <= sy0) sy1 = sy0 + 1;
    if (sx1 > (int)w) sx1 = (int)w;
    if (sy1 > (int)h) sy1 = (int)h;
    unsigned n = 0, a = 0, r = 0, g = 0, b = 0;
    for (int yy = sy0; yy < sy1; yy++)
        for (int xx = sx0; xx < sx1; xx++) {
            const unsigned v = (src[yy * bw + (xx >> 1)] >> ((xx & 1) * 4)) & 15;
            n++;
            if (v) { a++; r += col[v][0]; g += col[v][1]; b += col[v][2]; }
        }
    out[0] = out[1] = out[2] = 0;
    if (!n || !a) return 0;
    out[0] = (u8)(r / a); out[1] = (u8)(g / a); out[2] = (u8)(b / a);
    return a * 255 / n;
}
static void palRgb(const u16 *pal, u8 col[16][3]) {
    for (int i = 0; i < 16; i++) {
        const unsigned v = pal[i], r = v & 31, g = (v >> 5) & 31, b = (v >> 10) & 31;
        col[i][0] = (u8)(r << 3 | r >> 2); col[i][1] = (u8)(g << 3 | g >> 2); col[i][2] = (u8)(b << 3 | b >> 2);
    }
}

/* ---- Black 2 battle feel (hook 0300): Battle_Run reports each battler's picture, HP and status every frame. Like Black 2
   the loop slows in the yellow (x1.5) and red (x2) HP range and stops while the Pokemon is asleep or frozen. ---- */
static void b2CopiesTick(void);
void SS3DS_B2BattleMon(int battler, int narc, int chr, int pal, int hp, int maxHp, unsigned status) {
    if ((unsigned)battler >= 4) return;
    if (battler == 0) b2CopiesTick();
    BState *b = &bstate[battler];
    if (!b->used) { b->speed4 = 4; PSPNativeMemLog("[B2] battler %d: speed follows HP and status (hook 0300)", battler); }
    b->narc = (u16)narc; b->chr = (u16)chr; b->pal = (u16)pal; b->used = 1;
    unsigned sp = 4;
    if (status & (7u | (1u << 5))) sp = 0; /* STATUS_SLEEP, STATUS_FREEZE */
    else if (maxHp > 0 && hp > 0) {
        unsigned px = (unsigned)hp * 48u / (unsigned)maxHp; /* the HP bar's 48 pixels, same colour rule as HpBar_GetColorIdx */
        if (px == 0) px = 1;
        sp = px * 2 > 48 ? 4 : px * 5 > 48 ? 6 : 8;
    }
    if (sp != b->speed4) PSPNativeMemLog("[B2] battler %d %s", battler, sp == 0 ? "asleep/frozen: still" : sp == 4 ? "normal speed" : sp == 6 ? "yellow HP: slower" : "red HP: slowest");
    b->speed4 = (u8)sp;
}
static unsigned battleSpeed4(int narc, int chr, int pal) {
    if (!P3DS_InBattle) return 4;
    for (int i = 0; i < 4; i++) if (bstate[i].used && bstate[i].narc == narc && bstate[i].chr == chr && bstate[i].pal == pal) return bstate[i].speed4;
    return 4;
}

typedef struct { int texOff, sizeS, sizeT, w, h, ox, oy, height, scale256, pltt; } SS3DSB2Pic;
/* advance a sprite's animation clock (sp4: 4 normal, 6 / 8 slower, 0 stopped) and return the frame to show */
static int slotStep(Slot *s, unsigned sp4) {
    const u64 now = svcGetSystemTick();
    u64 dt = now - s->lastT;
    s->lastT = now;
    if (dt > CPU_TICKS_PER_MSEC * 500ull) dt = CPU_TICKS_PER_MSEC * 500ull; /* a long pause (menu, load) is not a jump */
    if (sp4) s->acc += dt * 4u / sp4;
    const unsigned step = (unsigned)(s->acc / (CPU_TICKS_PER_MSEC * 10ull * s->delayCs));
    return s->seq[step % s->nSeq] < s->nUniq ? s->seq[step % s->nSeq] : 0;
}
int SS3DS_B2Pic(int slot, int narc, int chr, int pal, const u16 *livePltt, SS3DSB2Pic *o) {
    const Note *n;
    if (!slotFor(slot, narc, chr, pal, &n) || !slots[slot].palOk) return 0;
    Slot *s = &slots[slot];
    const int fr = slotStep(s, battleSpeed4(narc, chr, pal));
    int sc = 256, bx0 = 0, by0 = 0;
    if (!P3DS_InBattle) fitBox(s->w, s->h, s->ox, s->oy, n->height, &sc, &bx0, &by0); /* summary, Hall of Fame...: fit the 80x80 box */
    /* a shrunk sprite is area-averaged into its own smaller texture and drawn 1:1 (nearest sampling of a scaled quad was jagged) */
    const unsigned dw = sc == 256 ? s->w : (unsigned)((int)s->w * sc >> 8), dh = sc == 256 ? s->h : (unsigned)((int)s->h * sc >> 8);
    const unsigned dtw = pow2(dw ? dw : 1), dth = pow2(dh ? dh : 1);
    if (fr != s->lastFrame || sc != s->lastSc || memcmp(livePltt, s->lastPal, 32)) {
        u32 *px = P3DS_B2TexPixels(slot, dtw, dth);
        if (!px) return 0;
        u32 c[16];
        for (int i = 0; i < 16; i++) { const unsigned v = livePltt[i], r = v & 31, g = (v >> 5) & 31, b = (v >> 10) & 31; c[i] = (r << 3 | r >> 2) | ((g << 3 | g >> 2) << 8) | ((b << 3 | b >> 2) << 16) | 0xFF000000u; }
        c[0] = 0;
        memset(px, 0, dtw * dth * 4);
        const u8 *src = s->frames + (size_t)fr * s->bw * s->h;
        if (sc == 256) {
            for (unsigned y = 0; y < s->h; y++) {
                u32 *row = px + y * dtw;
                const u8 *sr = src + y * s->bw;
                for (unsigned x = 0; x < s->w; x++) row[x] = c[(sr[x >> 1] >> ((x & 1) * 4)) & 15];
            }
        } else {
            u8 col[16][3];
            palRgb(livePltt, col);
            for (unsigned y = 0; y < dh; y++)
                for (unsigned x = 0; x < dw; x++) {
                    u8 rgb[3];
                    const unsigned a = boxSample(src, s->bw, s->w, s->h, sc, (int)x, (int)y, col, rgb);
                    if (a) px[y * dtw + x] = (u32)rgb[0] | ((u32)rgb[1] << 8) | ((u32)rgb[2] << 16) | ((u32)a << 24);
                }
        }
        s->lastFrame = fr; s->lastSc = sc;
        memcpy(s->lastPal, livePltt, 32);
    }
    unsigned ls = 0, lt = 0;
    while ((8u << ls) < dtw) ls++;
    while ((8u << lt) < dth) lt++;
    s->palId = pal; s->noteH = n->height;
    o->texOff = B2_TEX_OFF + slot * 8; o->sizeS = (int)ls; o->sizeT = (int)lt; o->w = (int)dw; o->h = (int)dh; o->ox = s->ox; o->oy = s->oy;
    o->height = n->height; o->scale256 = 256; o->pltt = B2_PLTT;
    if (sc != 256) {
        o->ox = 40 - bx0;
        o->oy = s->oy * sc >> 8;
        o->height = 80 - (by0 + (s->oy * sc >> 8));
    }
    else if (P3DS_InBattle && n->facing != 2) o->scale256 = b2BackScale256(); /* back sprite: Black 2's own 2x battle size */
    s->drawSc = o->scale256;
    return 1;
}

/* ---- the game's own file reads (link wraps, see Makefile) ----
   Battle move effects (Intimidate, Rock Throw...), send-outs and the 2D screens build their Pokemon pictures straight
   from the pokegra files, not from the 3D quad above. When a file read is a sprite or palette a note stands for, the
   loaded file is rewritten in place: the NCGR gets the first Black 2 frame fitted into the game's 80x80 box (both
   80x80 halves, scrambled again the way UnscanPokepic expects), the NCLR the Black 2 colours. Same size, same format. */
static const Note *noteForFile(int narc, int file, int *isPal) {
    for (unsigned i = 0; i < 32; i++) {
        const Note *n = &notes[i];
        if (!n->used || n->narc != narc) continue;
        if (n->chr == file) { *isPal = 0; return n; }
        if (n->pal == file) { *isPal = 1; return n; }
    }
    return NULL;
}
static u8 *nitroSection(u8 *f, unsigned size, u32 magic) {
    if (size < 0x10) return NULL;
    unsigned off = ((u16 *)f)[6]; /* header size */
    const unsigned nsec = ((u16 *)f)[7];
    for (unsigned i = 0; i < nsec && off + 8 <= size; i++) {
        u32 m, sl;
        memcpy(&m, f + off, 4); memcpy(&sl, f + off + 4, 4);
        if (m == magic) return f + off;
        if (sl < 8) break;
        off += sl;
    }
    return NULL;
}
static unsigned fileSubs;
static void fileSubst(int narc, int file, void *data, unsigned size) {
    if (!data || size < 0x30 || !packState || !SS3DS_B2Want()) return;
    int isPal;
    const Note *n = noteForFile(narc, file, &isPal);
    const int dir = noteDir(n);
    if (dir < 0) return;
    u8 *f = (u8 *)data;
    u32 magic, fsz; /* Nitro file header: magic, BOM/version, file size */
    memcpy(&magic, f, 4); memcpy(&fsz, f + 8, 4);
    if (magic != (isPal ? 0x4E434C52u /* 'RLCN' */ : 0x4E434752u /* 'RGCN' */) || fsz < 0x30 || fsz > size) return;
    size = fsz;
    if (isPal) {
        u8 *sec = nitroSection(f, size, 0x504C5454u /* 'TTLP' */);
        if (!sec || !slotLoad(&fileSlot, dir)) return;
        u32 doff; memcpy(&doff, sec + 0x14, 4);
        if (sec + 8 + doff + 32 > f + size) return;
        memcpy(sec + 8 + doff, n->shiny ? fileSlot.palS : fileSlot.palN, 32);
    } else {
        u8 *sec = nitroSection(f, size, 0x43484152u /* 'RAHC' */);
        if (!sec) return;
        u32 doff; memcpy(&doff, sec + 0x1C, 4);
        u16 *c = (u16 *)(sec + 8 + doff);
        if ((u8 *)(c + 3200) > f + size || ((uintptr_t)c & 1) || !slotLoad(&fileSlot, dir)) return;
        static u16 plain[3200]; /* 160x80 4bpp, 80 bytes a row, two 80x80 frames side by side */
        memset(plain, 0, sizeof(plain));
        u8 *pb = (u8 *)plain;
        const Slot *s = &fileSlot;
        int sc, x0, y0;
        fitBox(s->w, s->h, s->ox, s->oy, n->height, &sc, &x0, &y0);
        const int fr = s->seq[0] < s->nUniq ? s->seq[0] : 0;
        const u8 *src = s->frames + (size_t)fr * s->bw * s->h;
        const int sw = (int)s->w * sc >> 8, sh = (int)s->h * sc >> 8;
        u8 col[16][3];
        palRgb(n->shiny ? s->palS : s->palN, col);
        for (int y = 0; y < sh && y0 + y < 80; y++) {
            for (int x = 0; x < sw && x0 + x < 80; x++) {
                unsigned v;
                if (sc == 256) {
                    v = (src[y * s->bw + (x >> 1)] >> ((x & 1) * 4)) & 15;
                } else { /* area average, then the nearest of the 15 colours (4 bit art has no alpha) */
                    u8 rgb[3];
                    const unsigned a = boxSample(src, s->bw, s->w, s->h, sc, x, y, col, rgb);
                    v = 0;
                    if (a >= 110) {
                        int best = 1 << 30;
                        for (int k = 1; k < 16; k++) {
                            const int dr = rgb[0] - col[k][0], dg = rgb[1] - col[k][1], db = rgb[2] - col[k][2], d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
                            if (d < best) { best = d; v = (unsigned)k; }
                        }
                    }
                }
                if (!v) continue;
                for (int half = 0; half < 2; half++) {
                    const int px = half * 80 + x0 + x, py = y0 + y;
                    pb[py * 80 + (px >> 1)] |= (u8)(v << ((px & 1) * 4));
                }
            }
        }
        plain[0] = 0; /* UnscanPokepic always turns the first word into 0 */
        u32 seed = c[0];
        for (int i = 1; i < 3200; i++) { seed = seed * 1103515245u + 24691u; c[i] = plain[i] ^ (u16)seed; }
    }
    if (fileSubs++ < 24) PSPNativeMemLog("[B2] file %d/%d (%s) -> Black 2 species %u", narc, file, isPal ? "palette" : "sprite", n->species);
}

/* NARC_New knows the archive id; the NARC_* readers only get the handle. */
typedef struct { void *narc; int id; } NarcId;
static NarcId narcIds[8];
extern void *__real_NARC_New(int narcId, int heapID);
void *__wrap_NARC_New(int narcId, int heapID) {
    void *h = __real_NARC_New(narcId, heapID);
    if (h) { static unsigned k; narcIds[k++ & 7] = (NarcId){ h, narcId }; }
    return h;
}
static int narcIdOf(void *h) { for (int i = 0; i < 8; i++) if (narcIds[i].narc == h) return narcIds[i].id; return -1; }
extern void *__real_AllocAndReadWholeNarcMemberByIdPair(int narcId, int fileId, int heapID);
void *__wrap_AllocAndReadWholeNarcMemberByIdPair(int narcId, int fileId, int heapID) {
    void *d = __real_AllocAndReadWholeNarcMemberByIdPair(narcId, fileId, heapID);
    if (d) fileSubst(narcId, fileId, d, 1u << 20);
    return d;
}
extern void __real_ReadWholeNarcMemberByIdPair(void *dest, int narcId, int fileId);
void __wrap_ReadWholeNarcMemberByIdPair(void *dest, int narcId, int fileId) {
    __real_ReadWholeNarcMemberByIdPair(dest, narcId, fileId);
    fileSubst(narcId, fileId, dest, 1u << 20);
}
extern void *__real_NARC_AllocAndReadWholeMember(void *narc, u32 fileId, int heapID);
void *__wrap_NARC_AllocAndReadWholeMember(void *narc, u32 fileId, int heapID) {
    void *d = __real_NARC_AllocAndReadWholeMember(narc, fileId, heapID);
    const int id = narcIdOf(narc);
    if (d && id >= 0) fileSubst(id, (int)fileId, d, 1u << 20);
    return d;
}
extern void __real_NARC_ReadWholeMember(void *narc, u32 fileId, void *dest);
void __wrap_NARC_ReadWholeMember(void *narc, u32 fileId, void *dest) {
    __real_NARC_ReadWholeMember(narc, fileId, dest);
    const int id = narcIdOf(narc);
    if (id >= 0) fileSubst(id, (int)fileId, dest, 1u << 20);
}

/* ---- move-effect copies (2026-11-25, Nathan: Dragon Rage / Rock Throw flash, then "all effects, properly") ----
   Many move animations use the battle animation command that makes a 2D OBJ copy of a battler (ov07_0221D874, Platinum's
   BattleAnimScriptCmd_AddPokemonSprite): the battler's 80x80 picture, its palette, following the battler. The effect then
   moves, tints, fades, turns translucent or uses the copy as an OBJ window (stat change arrows, Intimidate, level up). On the
   DS the copy is the very same picture as the battler, so it never shows as a second Pokemon. Here every copy gets the
   battler's current Black 2 frame at full size (1:1, placed exactly where the 3D sprite draws it, cropped to the copy's
   80x80 box) and keeps animating with it, so the game's effects all play as on the DS on top of the moving sprite.
   A copy is recognised by its char transfer (80x80, 3200 bytes into OBJ) and palette load right after its creation. */
extern void GX_LoadOBJ(const void *src, u32 offset, u32 size);
static u8 b2CopyBuf[8][3200];
static void *lastNewSprite;
static int pendingCopy = -1;
/* the 80x80 picture as the game's OBJ cells want it: 8x8 tiles, 4bpp, regions 64x64, 16x32, 16x32, 32x16, 32x16, 16x16 */
static void copyRender(B2Copy *c, int fr) {
    static const u8 reg[6][4] = { { 0, 0, 8, 8 }, { 8, 0, 2, 4 }, { 8, 4, 2, 4 }, { 0, 8, 4, 2 }, { 4, 8, 4, 2 }, { 8, 8, 2, 2 } };
    const Slot *s = &slots[c->slot];
    const u8 *src = s->frames + (size_t)fr * s->bw * s->h;
    const int k = s->drawSc > 0 ? s->drawSc : 256; /* the 3D sprite's scale: a 2x back sprite gets a 2x copy */
    const int bx0 = 40 - (s->ox * k >> 8), by0 = 80 - s->noteH - (s->oy * k >> 8); /* Black 2 pixel (0,0) inside the 80x80 box, as ss3dsB2Draw puts it */
    u8 *d = b2CopyBuf[c - b2Copies];
    for (int r = 0; r < 6; r++)
        for (int ty = reg[r][1]; ty < reg[r][1] + reg[r][3]; ty++)
            for (int tx = reg[r][0]; tx < reg[r][0] + reg[r][2]; tx++)
                for (int py = 0; py < 8; py++) {
                    const int ry = ty * 8 + py - by0, sy = ry >= 0 ? ry * 256 / k : -1;
                    for (int px = 0; px < 8; px += 2, d++) {
                        u8 v = 0;
                        for (int h = 0; h < 2; h++) {
                            const int rx = tx * 8 + px + h - bx0, sx = rx >= 0 ? rx * 256 / k : -1;
                            if (sy >= 0 && sy < (int)s->h && sx >= 0 && sx < (int)s->w) v |= (u8)(((src[sy * s->bw + (sx >> 1)] >> ((sx & 1) * 4)) & 15) << (h * 4));
                        }
                        *d = v;
                    }
                }
    c->lastFr = fr; c->lastK = k;
}
extern void *__real_SpriteSystem_NewSprite(void *spriteSystem, void *spriteManager, const void *template);
void *__wrap_SpriteSystem_NewSprite(void *spriteSystem, void *spriteManager, const void *template) {
    void *ms = __real_SpriteSystem_NewSprite(spriteSystem, spriteManager, template);
    lastNewSprite = P3DS_InBattle ? ms : NULL;
    pendingCopy = -1;
    return ms;
}
/* the copy's picture goes to OBJ VRAM through a transfer at the next vblank: send it from our own buffer */
extern int __real_GF_CreateNewVramTransferTask(int type, u32 dst, void *src, u32 size);
int __wrap_GF_CreateNewVramTransferTask(int type, u32 dst, void *src, u32 size) {
    if (type == 0x13 /* NNS_GFD_DST_2D_OBJ_CHAR_MAIN */ && size == 3200 && lastNewSprite && P3DS_InBattle && latched && src) {
        for (int i = 0; i < 8; i++)
            if (!b2Copies[i].used) {
                b2Copies[i] = (B2Copy){ .ms = lastNewSprite, .spr = *(void **)lastNewSprite, .slot = -1, .dir = -1, .lastFr = -1, .dst = dst, .used = 1 };
                memcpy(b2CopyBuf[i], src, 3200);
                src = b2CopyBuf[i];
                pendingCopy = i;
                break;
            }
    }
    return __real_GF_CreateNewVramTransferTask(type, dst, src, size);
}
extern int Sprite_GetDrawFlag(void *sprite);
extern void __real_PaletteData_LoadNarc(void *data, int narcId, int memberNo, int heapID, int bufferID, u32 size, u16 pos);
void __wrap_PaletteData_LoadNarc(void *data, int narcId, int memberNo, int heapID, int bufferID, u32 size, u16 pos) {
    __real_PaletteData_LoadNarc(data, narcId, memberNo, heapID, bufferID, size, pos);
    const int k = pendingCopy;
    pendingCopy = -1;
    lastNewSprite = NULL;
    if (k < 0 || narcId != 4 || !P3DS_InBattle) return;
    B2Copy *c = &b2Copies[k];
    for (int i = 0; i < 4; i++)
        if (slots[i].blob && slots[i].palId == memberNo) {
            c->slot = i; c->dir = slots[i].dir;
            c->want = (u8)(Sprite_GetDrawFlag(c->spr) != 0);
            copyRender(c, slots[i].lastFrame >= 0 ? slots[i].lastFrame : 0); /* before the vblank transfer reads it */
            static unsigned n; if (n++ < 6) PSPNativeMemLog("[B2] move effect copy of slot %d drawn with its Black 2 frames", i);
            return;
        }
}
extern void __real_Sprite_Delete(void *sprite);
void __wrap_Sprite_Delete(void *sprite) {
    for (int i = 0; i < 8; i++) if (b2Copies[i].used && b2Copies[i].spr == sprite) b2Copies[i].used = 0;
    __real_Sprite_Delete(sprite);
}
/* a whole sprite list torn down (SpriteManager_DeleteAllSprites, e.g. the battle animation's Pokemon sprite manager being
   freed): its sprites are deleted inside sprite.c, past the Sprite_Delete wrap, so forget every copy rather than keep
   uploading frames into OBJ VRAM that now belongs to someone else */
extern int __real_SpriteList_Delete(void *list);
int __wrap_SpriteList_Delete(void *list) {
    if (P3DS_InBattle) { for (int i = 0; i < 8; i++) b2Copies[i].used = 0; pendingCopy = -1; }
    return __real_SpriteList_Delete(list);
}
/* every battle frame (hook 0300, battler 0): copies follow their battler's animation, also while the move hides it */
static void b2CopiesTick(void) {
    if (!P3DS_InBattle) { memset(b2Copies, 0, sizeof b2Copies); pendingCopy = -1; return; }
    const u64 now = svcGetSystemTick();
    static u32 tick;
    tick++;
    for (int i = 0; i < 8; i++) {
        B2Copy *c = &b2Copies[i];
        if (!c->used || c->slot < 0) continue;
        Slot *s = &slots[c->slot];
        if (!s->blob || s->dir != c->dir) { c->slot = -1; continue; }
        int fr = s->lastFrame;
        if (now - s->lastT > CPU_TICKS_PER_MSEC * 40ull) fr = slotStep(s, 4); /* the 3D sprite is hidden: keep the clock going */
        if (fr < 0 || (fr == c->lastFr && c->lastK == (s->drawSc > 0 ? s->drawSc : 256))) continue;
        int from = -1; /* another copy of the same battler already drawn this tick with this frame: just copy it */
        for (int j = 0; j < i; j++) if (b2Copies[j].used && b2Copies[j].slot == c->slot && b2Copies[j].dir == c->dir && b2Copies[j].lastFr == fr && b2Copies[j].lastK == (s->drawSc > 0 ? s->drawSc : 256) && b2Copies[j].lastTick == tick) { from = j; break; }
        if (from >= 0) { memcpy(b2CopyBuf[i], b2CopyBuf[from], 3200); c->lastFr = fr; c->lastK = b2Copies[from].lastK; }
        else copyRender(c, fr);
        c->lastTick = tick;
        GX_LoadOBJ(b2CopyBuf[i], c->dst, 3200);
    }
}
