/* Goldenrod Global Terminal counters (ScrCmd_662): Battle Videos, Box Data, Dress-Up, Trainer and Battle Video Rankings.
 * The screens are translated game code (overlays 39 Thumb, 40, 41). Their network client is the ARM half of overlay 39
 * (lib/NitroDWC/asm/overlay_39_arm.s, 53 functions), which the translator cannot read (Thumb only), so it is written here in C
 * from that assembly. Function names are the game's own; the game polls ov39_0222A13C every frame.
 *
 * Protocol: one TCP connection per request to pkgdsprod.nintendo.co.jp port 12400, no TLS.
 *   request : u32 total size | from here on XORed: u16 command, u16 0, 0x138 byte sender profile, payload
 *   answer  : u32 total size | from here on XORed: u16 command, u16 result (0 = ok), data
 * The community server (Poke Classic Network) answers it. The DS first fetched a Nintendo service token into the profile
 * (0x12D bytes at +6); it is sent as zeros here, so no login secret leaves the console over this unencrypted connection.
 *
 * Toggle: L+R+Y > PLAY > Global Terminal (global_terminal, default OFF). Same online rules as the GTS (Wi-Fi, no cheat).
 * Log tag [GDS]: one line per request and per result. Nothing here touches the save.
 * tools/gds_test.c + tools/gds_server.py run this file on a PC against a stand-in server (-DSS3DS_GDS_HOST). */
#include <errno.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#ifdef SS3DS_GDS_HOST
#include <pthread.h>
#include <time.h>
static pthread_t sThr;
static uint64_t nowMs(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000; }
#else
#include <3ds.h>
static Thread sThr;
static uint64_t nowMs(void) { return osGetTime(); }
#endif

extern void PSPNativeMemLog(const char *, ...);
extern void P3DS_LogFlushSync(void);
extern void P3DS_Toast(const char *);
extern int P3DS_CfgInt(const char *, int);
extern int P3DS_OnlineCheatBlocked(void);
extern int P3DS_NetInit(void);
extern int P3DS_GdsResolve(int which, uint32_t *addr); /* ss3ds_net.c: network order address of candidate 0, 1; 0 = found, 1 = no such candidate */
extern void *Heap_Alloc(int heapId, unsigned size);
extern volatile int P3DS_NetBusy;           /* ss3ds_net.c: the watchdog waits while this is set */

#define GLOG(...) do { PSPNativeMemLog(__VA_ARGS__); P3DS_LogFlushSync(); } while (0)
#define GDS_PORT 12400
enum { ST_READY = 1, ST_TOKEN, ST_SOCKET, ST_CONNECT, ST_SEND, ST_RECV, ST_CANCELLED, ST_DONE, ST_ERROR };
/* the game shows its own message for each of these (ov39_0222A158) */
enum { ERR_BUSY = 1, ERR_COMMAND = 2, ERR_SOCKET = 3, ERR_LOOKUP = 5, ERR_THREAD = 6, ERR_CONNECT = 7, ERR_CLOSED = 9, ERR_SEND = 11, ERR_RECV = 12 };
#define PROFILE_SIZE 0x138
#define HEAD_SIZE 0x140 /* size, command, 0, profile */
#define SEND_MS 30000
#define RECV_MS 30000

static volatile int sState = ST_READY, sError, sCancel, sRunning;
static unsigned char sProfile[PROFILE_SIZE];
static unsigned char *sReq;
static int sReqLen, sCmd, sCap;
static unsigned char *sResp;
static int sRespLen;

static const unsigned char kKey[256] = {
    0x93, 0x18, 0x33, 0x28, 0x0B, 0x07, 0x03, 0x82, 0x02, 0x43, 0x8A, 0x86, 0xDB, 0x38, 0x34, 0x19, 0xD6, 0xF9, 0x59, 0xB2,
    0xAD, 0x6A, 0x7D, 0xBC, 0xEE, 0xE0, 0x3A, 0x3F, 0xCA, 0x4C, 0x25, 0x68, 0xF4, 0xA9, 0x5B, 0xF7, 0x22, 0x60, 0x5A, 0x6F,
    0xFA, 0x1B, 0x79, 0xE9, 0x17, 0xB1, 0x00, 0x9C, 0xAA, 0x5E, 0x9D, 0xFF, 0xEA, 0xA0, 0x0D, 0x4B, 0x75, 0xF6, 0x61, 0x85,
    0x5D, 0xBB, 0xDC, 0xFB, 0x64, 0x2E, 0x7A, 0xAB, 0xF1, 0xE8, 0x44, 0x0C, 0xB8, 0x8F, 0xA8, 0x0A, 0x8E, 0xBD, 0xE1, 0x3B,
    0xFC, 0x3C, 0x9F, 0x1A, 0x56, 0xC5, 0xE2, 0xF5, 0x47, 0xD9, 0xD7, 0x8C, 0xCD, 0x97, 0xF0, 0x7B, 0x8B, 0xC3, 0x4F, 0x45,
    0x04, 0x90, 0x81, 0x1E, 0x6B, 0xC9, 0xD3, 0x73, 0xC6, 0xE7, 0x24, 0xBA, 0x32, 0xF3, 0xC0, 0xEC, 0x57, 0xCC, 0xC4, 0xB6,
    0xC1, 0xAE, 0xAF, 0x88, 0xF2, 0x84, 0xCE, 0x4A, 0x0F, 0x94, 0x41, 0xB4, 0x74, 0x2A, 0xD1, 0x70, 0x1C, 0xD4, 0xB0, 0xC2,
    0x09, 0x08, 0x16, 0x9B, 0xB5, 0x8D, 0x2B, 0xD2, 0x89, 0xB7, 0x99, 0xA1, 0x30, 0x65, 0x54, 0x40, 0x96, 0x71, 0xFE, 0xBF,
    0x31, 0x06, 0xE5, 0x14, 0xE6, 0xDA, 0x48, 0x26, 0xAC, 0x87, 0x9A, 0xD8, 0xA6, 0xEB, 0x92, 0xCF, 0xFD, 0x77, 0x1D, 0x21,
    0x9E, 0x36, 0x35, 0x53, 0x3E, 0xD0, 0xD5, 0x62, 0x58, 0x5F, 0x63, 0x7C, 0x7E, 0x52, 0x29, 0x12, 0x2C, 0x78, 0x05, 0x91,
    0x55, 0xE3, 0xA2, 0xB9, 0xF8, 0x50, 0x95, 0x13, 0x80, 0x7F, 0x11, 0x27, 0xCB, 0x37, 0x4E, 0x51, 0x15, 0xEF, 0xA7, 0x72,
    0x4D, 0x83, 0x49, 0xA4, 0x69, 0xDE, 0x20, 0xA3, 0x67, 0xDF, 0x10, 0x42, 0x39, 0x6C, 0x2D, 0xC7, 0x23, 0xE4, 0xDD, 0xED,
    0xBE, 0x66, 0xB3, 0x2F, 0x01, 0x6E, 0x6D, 0xC8, 0x1F, 0x98, 0xA5, 0x46, 0x76, 0x5C, 0x3D, 0x0E };

/* ov39_0222A4EC / ov39_0222A544: the first byte stays in the clear and seeds the rest; the same call undoes it */
static void gdsCrypt(unsigned char *d, int n)
{
    for (int i = 1; i < n; i++) d[i] ^= kKey[(d[0] + i + n) & 0xFF];
}

static const struct { int cmd, req, resp; } kCmds[] = { /* ov39_0222A59C (payload bytes), ov39_0222A6DC (answer bytes) */
    { 0x0000, 0x400, 0x400 },
    { 0x4E20, 0xE0, 8 },     { 0x4E21, 0xC, 0x93C },   /* dress-up: send, look */
    { 0x5208, 0x220, 8 },    { 0x5209, 0xC, 0x2B74 },  /* box data: send, look */
    { 0x55F0, 0, 4 },        { 0x55F1, 0x24, 0x630 },  /* trainer rankings: what is ranked, send mine and look */
    { 0x59D8, 0x1D4C, 8 },   { 0x59D9, 0x1C, 0x1C24 }, /* battle videos: send, search */
    { 0x59DA, 0xC, 0x1D58 }, { 0x59DB, 8, 0 },         /* battle videos: fetch, tell the server it was watched */
};
#define NCMDS ((int)(sizeof kCmds / sizeof kCmds[0]))

static int fail(int err, const char *what, int detail)
{
    if (!sCancel) GLOG("[GDS] request %04x failed: %s (%d)", sCmd, what, detail);
    sError = err;
    return sCancel ? ST_CANCELLED : ST_ERROR;
}

/* waits in short steps so leaving the counter does not hang on a silent server; 1 ready, 0 timeout or cancelled */
static int waitFor(int fd, int ev, uint64_t end)
{
    while (!sCancel && nowMs() < end) {
        struct pollfd p = { fd, (short)ev, 0 };
        int r = poll(&p, 1, 100);
        if (r > 0) return 1;
        if (r < 0 && errno != EINTR) return 0;
    }
    return 0;
}

static int talk(int fd, uint32_t ip)
{
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET; sa.sin_port = htons(GDS_PORT); sa.sin_addr.s_addr = ip;
    sState = ST_CONNECT; /* blocking: a non-blocking connect reports nothing useful on the 3DS (ss3ds_net.c, run 92) */
    if (connect(fd, (struct sockaddr *)&sa, sizeof sa) != 0) return fail(ERR_CONNECT, "no connection to the server, errno", errno);
    sState = ST_SEND;
    uint64_t end = nowMs() + SEND_MS;
    for (int o = 0; o < sReqLen;) {
        if (!waitFor(fd, POLLOUT, end)) return fail(ERR_SEND, "send timed out after bytes", o);
        int r = send(fd, sReq + o, sReqLen - o, 0);
        if (r <= 0) return fail(ERR_SEND, "send, errno", errno);
        o += r;
    }
    sState = ST_RECV;
    end = nowMs() + RECV_MS;
    int got = 0, want = 4;
    while (got < want) {
        if (!waitFor(fd, POLLIN, end)) return fail(ERR_RECV, "no full answer in 30 s, bytes", got);
        int r = recv(fd, sResp + got, want - got, 0);
        if (r <= 0) return fail(ERR_CLOSED, "server closed the connection after bytes", got);
        got += r;
        if (got == 4 && want == 4) {
            uint32_t size;
            memcpy(&size, sResp, 4);
            if (size < 8 || size > (uint32_t)sCap) return fail(ERR_CLOSED, "answer has an impossible size", (int)size);
            want = (int)size;
        }
    }
    gdsCrypt(sResp + 4, want - 4);
    sRespLen = want - 4;
    GLOG("[GDS] request %04x answered: %d bytes, command %02x%02x, result %d", sCmd, sRespLen, sResp[5], sResp[4], sResp[6] | sResp[7] << 8);
    return ST_DONE;
}

static void work(void)
{
    uint32_t ip = 0;
    int end = -1;
    for (int which = 0, r; !sCancel && (r = P3DS_GdsResolve(which, &ip)) != 1; which++) {
        if (r != 0) continue;
        int fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0) end = fail(ERR_SOCKET, "socket, errno", errno);
        else { end = talk(fd, ip); shutdown(fd, 2); close(fd); }
        if (!(end == ST_ERROR && sError == ERR_CONNECT)) break; /* only an unreachable server is worth a second address */
    }
    if (end < 0) end = fail(ERR_LOOKUP, "server name not found", 0);
    if (end == ST_DONE) sError = 0;
    __sync_synchronize();
    sState = end; /* last: the game reads the answer as soon as it sees this */
}

#ifdef SS3DS_GDS_HOST
static void *entry(void *a) { (void)a; work(); return NULL; }
static int startWork(void) { return pthread_create(&sThr, NULL, entry, NULL) == 0; }
static void joinWork(void) { pthread_join(sThr, NULL); }
#else
static void entry(void *a) { (void)a; work(); }
static int startWork(void) { sThr = threadCreate(entry, NULL, 0x8000, 0x30, -2, false); return sThr != NULL; }
static void joinWork(void) { threadJoin(sThr, U64_MAX); threadFree(sThr); sThr = NULL; }
#endif

/* game thread: a finished worker is joined here, so no thread outlives its request (thread slots, see the reset leak) */
static void reap(int stop)
{
    if (!sRunning || (!stop && sState < ST_CANCELLED)) return;
    if (stop) sCancel = 1;
    P3DS_NetBusy++;
    joinWork();
    P3DS_NetBusy--;
    sRunning = 0; sCancel = 0;
    free(sReq); sReq = NULL;
}

static void resetAll(void)
{
    reap(1);
    sState = ST_READY; sError = 0; sResp = NULL; sRespLen = 0;
}

/* ov39_0222A2C0: room the answer to a command needs; -1 = the largest of all */
int ov39_0222A2C0(int cmd)
{
    int best = -1;
    for (int i = 0; i < NCMDS; i++)
        if (cmd == -1 ? kCmds[i].resp + 8 > best : kCmds[i].cmd == cmd) best = kCmds[i].resp + 8;
    return best;
}

/* ov39_02229630: starts a request; 1 = started. resp belongs to the game and holds ov39_0222A2C0(-1) bytes. */
static int request(int cmd, const void *payload, void *resp)
{
    int len = -1;
    for (int i = 0; i < NCMDS; i++) if (kCmds[i].cmd == cmd) len = kCmds[i].req;
    reap(0);
    if (sRunning) { GLOG("[GDS] request %04x refused: one is still running", cmd); return 0; }
    sCmd = cmd; sError = 0; sRespLen = 0;
    if (len < 0 || !resp) { sError = ERR_COMMAND; sState = ST_ERROR; return 0; }
    sReqLen = HEAD_SIZE + len;
    sReq = calloc(1, sReqLen);
    if (!sReq) { sError = ERR_THREAD; sState = ST_ERROR; return 0; }
    uint32_t total = (uint32_t)sReqLen;
    uint16_t c = (uint16_t)cmd;
    memcpy(sReq, &total, 4);
    memcpy(sReq + 4, &c, 2);
    memcpy(sReq + 8, sProfile, PROFILE_SIZE);
    if (len) memcpy(sReq + HEAD_SIZE, payload, len);
    gdsCrypt(sReq + 4, sReqLen - 4);
    sResp = resp; sCap = ov39_0222A2C0(cmd); sCancel = 0;
    sState = ST_SOCKET;
    sRunning = 1;
    GLOG("[GDS] request %04x: sending %d bytes", cmd, sReqLen);
    if (!startWork()) {
        sRunning = 0; free(sReq); sReq = NULL;
        GLOG("[GDS] request %04x: no thread", cmd);
        sError = ERR_THREAD; sState = ST_ERROR;
        return 0;
    }
    return 1;
}

/* ---- the game's entry points ---- */
int ov39_0222A110(const void *profile) /* open the counter: the sender profile goes into every request */
{
    resetAll();
    if (profile) memcpy(sProfile, profile, PROFILE_SIZE);
    memset(sProfile + 6, 0, 0x12D); /* the service token, see the top */
    int pid; memcpy(&pid, sProfile, 4);
    GLOG("[GDS] terminal open (profile %s, version %d, language %d)", pid > 0 ? "ok" : "MISSING", sProfile[4], sProfile[5]);
    return 1;
}
void ov39_0222A130(void) { resetAll(); memset(sProfile, 0, sizeof sProfile); } /* close */
int ov39_0222A13C(void) { reap(0); return sState; }
int ov39_0222A158(void) { return sState == ST_ERROR ? sError : 0; }
int ov39_0222A2A8(void) { return sState == ST_DONE ? sRespLen : -1; }
void *ov39_0222A2B4(void) { return sState == ST_DONE ? sResp + 4 : NULL; }

static int look(int cmd, int value, void *resp) { int p[3] = { 0, value, value >> 31 }; return request(cmd, p, resp); }
int ov39_0222A164(const void *dressup, void *resp) { return request(0x4E20, dressup, resp); }
int ov39_0222A1C0(int species, void *resp) { return look(0x4E21, species, resp); }
int ov39_0222A200(int label, const void *box, void *resp)
{
    unsigned char p[0x220];
    memcpy(p, &label, 4); memcpy(p + 4, box, 0x21C);
    return request(0x5208, p, resp);
}
int ov39_0222A268(int label, void *resp) { return look(0x5209, label, resp); }
int ov39_0222A2CC(void *resp) { return request(0x55F0, NULL, resp); }
int ov39_0222A2EC(const void *mine, void *resp) { return request(0x55F1, mine, resp); }
int ov39_0222A33C(const void *video, void *resp) { return request(0x59D8, video, resp); }
int ov39_0222A394(const void *query, void *resp)
{
    unsigned char p[0x1C] = { 0 };
    memcpy(p + 4, query, 0x10);
    return request(0x59D9, p, resp);
}
static int ranking(int kind, const int *query, void *resp)
{
    int p[7] = { kind, 0, 0, query[0], 0, 0, 0 };
    return request(0x59D9, p, resp);
}
int ov39_0222A3DC(const int *query, void *resp) { return ranking(1, query, resp); }
int ov39_0222A434(const int *query, void *resp) { return ranking(2, query, resp); }
int ov39_0222A48C(int idLow, int idHigh, int version, void *resp) { int p[3] = { idLow, idHigh, version }; return request(0x59DA, p, resp); }
int ov39_0222A4C0(int idLow, int idHigh, void *resp) { int p[2] = { idLow, idHigh }; return request(0x59DB, p, resp); }

/* ov39_02227DEC / ov39_02227E3C made a Nitro OS heap in the main arena for the DS socket library. The 3DS sockets need none, and
 * moving the port's arena would hand out memory the game heaps already use. The game still frees the block it gets back. */
void *ov39_02227DEC(int heapId) { return Heap_Alloc(heapId, 0x2000); }
void ov39_02227E3C(void) {}

/* hook 0370 (ScrCmd_662): 1 = let the player in; 0 = the script's own "no connection" path, with the reason as a toast */
int P3DS_TerminalOpen(void)
{
    const char *why = NULL;
    if (!P3DS_CfgInt("global_terminal", 0)) why = "L+R+Y > PLAY > GLOBAL TERMINAL";
    else if (P3DS_OnlineCheatBlocked()) why = "TURN CHEATS OFF TO GO ONLINE";
    else if (!P3DS_NetInit()) why = "NO WI-FI CONNECTION";
    GLOG("[GDS] Global Terminal counter: %s", why ? why : "opening");
    if (why) P3DS_Toast(why);
    return why == NULL;
}
