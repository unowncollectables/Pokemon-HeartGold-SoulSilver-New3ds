/* Daily and weekly tasks (Settings > Play "Daily tasks", default ON): small goals ("Catch 2 Water-type Pokemon", "Walk 1000 steps") that are random, re-dealt every day/week and replaced the moment one is finished, and pay out HGSS items. Progress is port-side only, kept in sdmc:/3ds/soulsilver3ds/tasks.txt (a sidecar, never the save).
 * Progress comes from read-only GameStats counters (hook 0312 reuses the 0213 reading); the ONLY thing written to the save is the reward item,
 * added to the bag with the game's own Bag_AddItem when a task is done. Shown at the top of the achievements list on the Pokegear panel. */
#ifndef P3DS_TASKS_H
#define P3DS_TASKS_H
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { char title[48]; char reward[28]; unsigned prog, goal; int diff; /* 0 easy, 1 medium, 2 hard */ int state; /* 0 active, 1 done and paid, 2 done, reward waiting (bag full or not in the field yet) */ } P3DS_TaskView;
void P3DS_TaskInit(void); /* main, before starting the log writer */
void P3DS_TaskFlush(int force); /* 0 = background deadline, 1 = drain immediately */
int P3DS_TasksOn(void);
int P3DS_TasksMode(void);                               /* 0 off, 1 on, 2 TEST, 3 SYNC */
void P3DS_TasksSetOn(int v);                            /* 0..2 */
int P3DS_TaskCount(int scope);                          /* scope 0 = daily, 1 = weekly */
int P3DS_TaskGet(int scope, int i, P3DS_TaskView *out);
void P3DS_TaskResets(int scope, char *out, int n);      /* "resets in 5h" */
/* game thread (hook 0312, on field load and each step): v[] = GameStats {0 steps, 1 bike steps, 5 berries, 8 wild met, 9 trainers, 10 caught, 11 fish, 12 hatched},
 * sp/t1/t2 = the last foe's species and base types (0 / -1 when unknown) */
void P3DS_TaskStep(const unsigned *v, int n, int sp, int t1, int t2);
int P3DS_TaskPending(int *item, int *qty);              /* 1 = a finished task's reward waits; item = reward index (see tasks.c kItem), qty */
void P3DS_TaskGranted(int ok);                          /* the hook called Bag_AddItem: 1 = added, 0 = bag full (kept for the next step) */
#ifdef __cplusplus
}
#endif
#endif
