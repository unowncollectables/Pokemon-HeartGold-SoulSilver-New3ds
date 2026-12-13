/* Run from the repo root with cc -std=c11 -pthread tools/task_write_test.c -o /tmp/tasks && /tmp/tasks */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static unsigned long long clockMs;
static int attempts, failOnce, pauseWrite, writing;
static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t progress = PTHREAD_COND_INITIALIZER;

static FILE *testOpen(const char *path, const char *mode) {
    if (*mode == 'w') {
        attempts++;
        if (failOnce) { failOnce = 0; errno = EIO; return NULL; }
        pthread_mutex_lock(&gate);
        writing = 1;
        pthread_cond_signal(&progress);
        while (pauseWrite) pthread_cond_wait(&progress, &gate);
        pthread_mutex_unlock(&gate);
    }
    return fopen(path, mode);
}

#define TASK_HOST_TEST
#define TASK_MS() clockMs
#define TASK_DIR "./"
#define fopen testOpen
#include "../soulsilver3ds/platform/tasks.c"
#undef fopen

volatile int P3DS_PgLoc;
char P3DS_PgName[100][20];
int P3DS_AchDate(int id) { return id < 6; }
int P3DS_CfgInt(const char *k, int d) { (void)k; return d; }
void P3DS_CfgWrite(const char *k, int v) { (void)k; (void)v; }
void P3DS_Toast(const char *s) { (void)s; }
void PSPNativeMemLog(const char *s, ...) { (void)s; }

static void *pump(void *unused) { (void)unused; P3DS_TaskFlush(0); return NULL; }
static void step(unsigned count, unsigned bike) {
    unsigned v[S_COUNT] = { count, bike };
    P3DS_TaskStep(v, S_COUNT, 0, -1, -1);
}
static void checkFile(const char *needle) {
    FILE *file = fopen("tasks.txt", "r");
    char buf[1024];
    assert(file);
    buf[fread(buf, 1, sizeof buf - 1, file)] = 0;
    fclose(file);
    assert(strstr(buf, needle));
}

int main(void) {
    char dir[] = "/tmp/task-io-XXXXXX";
    assert(mkdtemp(dir) && chdir(dir) == 0);
    alarm(10);
    P3DS_TaskInit();
    loaded = 1;
    dayNo = nowDay(NULL);
    weekNo = (dayNo + 3) / 7;
    td[0] = (Task){ K_STEPS, 0, 0, R_HEART_SCALE, 1, 1407, 138 };
    tw[0] = (Task){ K_BIKE, 0, 0, R_NUGGET, 1, 4691, 0 };
    step(0, 0);
    for (int i = 1; i <= 36; ++i) {
        step(i, 0);
        clockMs += 80;
        P3DS_TaskFlush(0);
    }
    assert(td[0].prog == 174 && !attempts);

    /* Freeze the actual write, then advance both counters while it is blocked.
       Taking the task lock across a file operation would deadlock this test. */
    clockMs = 3000;
    pauseWrite = 1;
    pthread_t worker;
    assert(pthread_create(&worker, NULL, pump, NULL) == 0);
    pthread_mutex_lock(&gate);
    while (!writing) pthread_cond_wait(&progress, &gate);
    step(37, 1);
    pauseWrite = 0;
    pthread_cond_signal(&progress);
    pthread_mutex_unlock(&gate);
    assert(pthread_join(worker, NULL) == 0);
    assert(attempts == 1);
    checkFile("d0=0,0,0,0,1,1407,174\n");
    P3DS_TaskFlush(1);
    assert(attempts == 2);
    checkFile("d0=0,0,0,0,1,1407,175\n");
    checkFile("w0=9,0,0,7,1,4691,1\n");

    step(38, 2);
    failOnce = 1;
    P3DS_TaskFlush(1);
    checkFile("1407,175\n");
    clockMs += 3000;
    P3DS_TaskFlush(0);
    checkFile("1407,176\n");
    assert(!changes);

    step(1269, 2);
    int item, qty;
    assert(P3DS_TaskPending(&item, &qty) && item == R_HEART_SCALE && qty == 1);
    P3DS_TaskGranted(0);
    checkFile("p=0,0,0,1\n");
    int saved = attempts;
    step(1270, 2);
    P3DS_TaskFlush(1);
    assert(saved == attempts);
    P3DS_TaskGranted(1);
    assert(!npend && attempts == saved + 1);
    loaded = 0;
    load();
    assert(!npend && td[0].state == 0 && td[0].prog == 0 && done_total == 1);
    P3DS_TasksSetOn(3);
    step(1271, 3);
    assert(attempts == saved + 2 && !changes);
    P3DS_TasksSetOn(0);
    step(1272, 4);
    assert(!changes && tw[0].prog == 3);
    P3DS_TasksSetOn(1);
    dayNo--;
    step(1272, 4);
    assert(!changes && attempts == saved + 3);
    assert(unlink("tasks.txt") == 0 && chdir("/") == 0 && rmdir(dir) == 0);
    puts("PASS: batches, concurrent update, forced flush, retry, full bag, payout, reload, sync, off, rollover");
}
