/* PC test of soulsilver3ds/platform/ss3ds_gds.c (the Global Terminal network client) against tools/gds_server.py.
 *   gcc -g -fsanitize=address,undefined -DSS3DS_GDS_HOST -o /tmp/gds_test tools/gds_test.c soulsilver3ds/platform/ss3ds_gds.c -lpthread
 *   python3 tools/gds_server.py 12400 & /tmp/gds_test */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <arpa/inet.h>
volatile int P3DS_NetBusy;
static int toggle, cheat, net = 1, resolveFails; static char toast[96];
void PSPNativeMemLog(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); }
void P3DS_LogFlushSync(void) {}
void P3DS_Toast(const char *t) { snprintf(toast, sizeof toast, "%s", t); }
int P3DS_CfgInt(const char *k, int d) { return strcmp(k, "global_terminal") ? d : toggle; }
int P3DS_OnlineCheatBlocked(void) { return cheat; }
int P3DS_NetInit(void) { return net; }
int P3DS_GdsResolve(int which, uint32_t *a) /* resolveFails: 1 no name known, 2 both unreachable, 3 first unknown, 4 first unreachable */
{
    if (which > 1) return 1;
    if (resolveFails == 1 || (resolveFails == 3 && which == 0)) return -1;
    *a = inet_addr(resolveFails == 2 || (resolveFails == 4 && which == 0) ? "127.0.0.2" : "127.0.0.1");
    return 0;
}
void *Heap_Alloc(int h, unsigned n) { (void)h; return malloc(n); }
int ov39_0222A110(const void *), ov39_0222A13C(void), ov39_0222A158(void), ov39_0222A2C0(int), ov39_0222A2A8(void), P3DS_TerminalOpen(void);
void ov39_0222A130(void); void *ov39_0222A2B4(void);
int ov39_0222A164(const void *, void *), ov39_0222A1C0(int, void *), ov39_0222A200(int, const void *, void *), ov39_0222A268(int, void *),
    ov39_0222A2CC(void *), ov39_0222A2EC(const void *, void *), ov39_0222A33C(const void *, void *), ov39_0222A394(const void *, void *),
    ov39_0222A3DC(const int *, void *), ov39_0222A434(const int *, void *), ov39_0222A48C(int, int, int, void *), ov39_0222A4C0(int, int, void *);
static int bad;
#define CHECK(x) do { if (!(x)) { bad++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
static int waitEnd(void) { struct timespec t = { 0, 1000000 }; int s; while ((s = ov39_0222A13C()) >= 2 && s <= 6) nanosleep(&t, NULL); return s; }
static void good(int started, int cmd, int len, const void *echo, int n)
{
    CHECK(started == 1); CHECK(waitEnd() == 8); CHECK(ov39_0222A158() == 0);
    unsigned char *r = ov39_0222A2B4();
    CHECK(r != NULL); if (!r) return;
    CHECK((r[0] | r[1] << 8) == cmd); CHECK((r[2] | r[3] << 8) == 0); CHECK(ov39_0222A2A8() == len);
    if (n) CHECK(!memcmp(r + 4, echo, n));
}
int main(void)
{
    unsigned char prof[0x138], big[0x1D4C]; int pid = 603803353;
    memset(prof, 0xEE, sizeof prof); memcpy(prof, &pid, 4); prof[4] = 8; prof[5] = 2;
    for (unsigned i = 0; i < sizeof big; i++) big[i] = (unsigned char)(i * 7 + 3);
    CHECK(P3DS_TerminalOpen() == 0 && strstr(toast, "PLAY")); toggle = 1; cheat = 1;
    CHECK(P3DS_TerminalOpen() == 0 && strstr(toast, "CHEATS")); cheat = 0; net = 0;
    CHECK(P3DS_TerminalOpen() == 0 && strstr(toast, "WI-FI")); net = 1; CHECK(P3DS_TerminalOpen() == 1);
    int cap = ov39_0222A2C0(-1); CHECK(cap == 0x2B74 + 8); CHECK(ov39_0222A2C0(12345) == -1);
    void *buf = malloc(cap); /* exactly what the game allocates, so the sanitizer sees an overrun */
    CHECK(ov39_0222A110(prof) == 1 && ov39_0222A13C() == 1);
    good(ov39_0222A164(big, buf), 0x4E20, 4, NULL, 0);
    { int p[3] = { 0, 25, 0 }; good(ov39_0222A1C0(25, buf), 0x4E21, 0x93C, p, 12); }
    good(ov39_0222A200(3, big, buf), 0x5208, 4, NULL, 0);
    { int p[3] = { 0, -5, -1 }; good(ov39_0222A268(-5, buf), 0x5209, 0x2B74, p, 12); }
    good(ov39_0222A2CC(buf), 0x55F0, 8, NULL, 0);
    good(ov39_0222A2EC(big, buf), 0x55F1, 0x630, big, 0x24);
    good(ov39_0222A33C(big, buf), 0x59D8, 12, big, 8);
    { unsigned char p[0x1C] = { 0 }; memcpy(p + 4, big, 16); good(ov39_0222A394(big, buf), 0x59D9, 0x1C24, p, 0x1C); }
    { int q = 77, p[7] = { 1, 0, 0, 77 }; good(ov39_0222A3DC(&q, buf), 0x59D9, 0x1C24, p, 0x1C); p[0] = 2; good(ov39_0222A434(&q, buf), 0x59D9, 0x1C24, p, 0x1C); }
    { int p[3] = { 11, 22, 33 }; good(ov39_0222A48C(11, 22, 33, buf), 0x59DA, 0x1D54, p, 12); }
    good(ov39_0222A4C0(11, 22, buf), 0x59DB, 4, NULL, 0);
    for (int m = -101; m >= -104; m--) if (m != -103) { CHECK(ov39_0222A1C0(m, buf) == 1); CHECK(waitEnd() == 9); CHECK(ov39_0222A158() == 9); CHECK(ov39_0222A2B4() == NULL); }
    /* a second request while one runs is refused and leaves the first alone; closing the counter stops it quickly */
    CHECK(ov39_0222A1C0(-103, buf) == 1); CHECK(ov39_0222A2CC(buf) == 0);
    struct timespec a, b, w = { 0, 200000000 }; nanosleep(&w, NULL); clock_gettime(CLOCK_MONOTONIC, &a); ov39_0222A130(); clock_gettime(CLOCK_MONOTONIC, &b);
    CHECK((b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000 < 500); CHECK(ov39_0222A13C() == 1);
    ov39_0222A110(prof); resolveFails = 1; CHECK(ov39_0222A2CC(buf) == 1); CHECK(waitEnd() == 9); CHECK(ov39_0222A158() == 5);
    resolveFails = 2; CHECK(ov39_0222A2CC(buf) == 1); CHECK(waitEnd() == 9); CHECK(ov39_0222A158() == 7);
    for (resolveFails = 4; resolveFails >= 3; resolveFails--) good(ov39_0222A2CC(buf), 0x55F0, 8, NULL, 0); /* second address used */
    resolveFails = 0; good(ov39_0222A2CC(buf), 0x55F0, 8, NULL, 0); /* works again after an error */
    ov39_0222A130(); free(buf);
    printf(bad ? "%d FAILED\n" : "all passed\n", bad);
    return bad != 0;
}
