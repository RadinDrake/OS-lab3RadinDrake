#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

#define EV_TICK_OF(e)      ((e).tick)
#define EV_PID_OF(e)       ((e).pid)
#define EV_TYPE_OF(e)      ((e).type)
#define EV_IS_DISPATCH(e)  (EV_TYPE_OF(e) == SCHED_EVENT_DISPATCH)


#define MAXEV   4096
#define MAXW    3
#define SETTLE  10

struct spec {
  char *name;
  int queue;
  int prio;
};

static struct spec e1[] = { {"A", 0, 1}, {"B", 0, 1}, {"V", 3, 5} };
static struct spec e2[] = { {"P1", 0, 1}, {"P2", 0, 5} };

static struct sched_event ev[MAXEV];

static void
worker(int queue, int prio)
{
  setpriority(getpid(), prio);
  setqueue(getpid(), queue);
  for(;;)
    ;
}

int
main(int argc, char *argv[])
{
  struct spec *sp;
  struct sched_info si;
  int which, nw, window = 450;
  int pid[MAXW], cnt[MAXW], prev[MAXW], gap[MAXW];
  int i, j, n, t0, t1, g, shown = 0;

  if(argc < 2){
    printf(1, "usage: starvetest <1|2> [window_ticks]\n");
    exit();
  }
  which = atoi(argv[1]);
  if(argc > 2)
    window = atoi(argv[2]);
  if(which == 1){
    sp = e1;
    nw = 3;
  } else if(which == 2){
    sp = e2;
    nw = 2;
  } else {
    printf(1, "usage: starvetest <1|2> [window_ticks]\n");
    exit();
  }
  if(window < 1)
    window = 450;

  setqueue(getpid(), 0);
  setpriority(getpid(), 0);

  for(i = 0; i < nw; i++){
    pid[i] = fork();
    if(pid[i] < 0){
      printf(1, "fork failed\n");
      exit();
    }
    if(pid[i] == 0)
      worker(sp[i].queue, sp[i].prio);
  }
  sleep(SETTLE);

  printf(1, "Experiment %d, requested window = %d ticks\n", which, window);
  for(i = 0; i < nw; i++)
    if(getschedinfo(pid[i], &si) == 0)
      printf(1, "  %s: pid=%d queue=%d priority=%d\n",
             sp[i].name, pid[i], si.queue, si.priority);

  t0 = uptime();
  sleep(window);
  t1 = uptime();
  n = getschedtrace(ev, MAXEV);

  printf(1, "queues at the end of the window (must be unchanged without Aging):\n");
  for(i = 0; i < nw; i++)
    if(getschedinfo(pid[i], &si) == 0)
      printf(1, "  %s: queue=%d\n", sp[i].name, si.queue);

  for(i = 0; i < nw; i++)
    kill(pid[i]);
  for(i = 0; i < nw; i++)
    wait();

  if(n <= 0){
    printf(1, "getschedtrace failed (%d)\n", n);
    exit();
  }
  if(n == MAXEV && EV_TICK_OF(ev[0]) > t0)
    printf(1, "WARNING: trace buffer wrapped, the window is incomplete!\n");

  for(i = 0; i < nw; i++){
    cnt[i] = 0;
    gap[i] = 0;
    prev[i] = t0;
  }

  printf(1, "history (first 40 dispatches in the window): ");
  for(j = 0; j < n; j++){
    if(!EV_IS_DISPATCH(ev[j]) || EV_TICK_OF(ev[j]) < t0 || EV_TICK_OF(ev[j]) >= t1)
      continue;
    for(i = 0; i < nw; i++){
      if(EV_PID_OF(ev[j]) != pid[i])
        continue;
      g = EV_TICK_OF(ev[j]) - prev[i];
      if(g > gap[i])
        gap[i] = g;
      prev[i] = EV_TICK_OF(ev[j]);
      cnt[i]++;
      if(shown < 40){
        printf(1, "%s ", sp[i].name);
        shown++;
      }
    }
  }
  printf(1, "\n");

  printf(1, "window = [%d, %d) = %d ticks\n", t0, t1, t1 - t0);
  for(i = 0; i < nw; i++){
    g = t1 - prev[i];
    if(g > gap[i])
      gap[i] = g;
    printf(1, "  %s: CPU time = %d ticks, longest wait = %d ticks%s\n",
           sp[i].name, cnt[i], gap[i], cnt[i] == 0 ? "   <-- never selected" : "");
  }
  exit();
}
