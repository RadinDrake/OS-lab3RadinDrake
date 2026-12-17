#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

#define EV_TICK_OF(e)      ((e).tick)
#define EV_PID_OF(e)       ((e).pid)
#define EV_TYPE_OF(e)      ((e).type)
#define EV_IS_DISPATCH(e)  (EV_TYPE_OF(e) == SCHED_EVENT_DISPATCH)

#define MAXEV   4096 
#define NW      3
#define SETTLE  10

static struct sched_event ev[MAXEV];
static int tk[NW] = {10, 20, 30};

static void
worker(int tickets)
{
  settickets(getpid(), tickets);
  setqueue(getpid(), 3);
  for(;;)
    ;
}

static void
printpct(int v)
{
  printf(1, "%d.%d%d", v / 100, (v % 100) / 10, v % 10);
}

static void
one_run(int window, int show_seq, int cnt[NW], int *tot)
{
  int pid[NW], i, j, n, t0, t1, shown = 0;
  struct sched_info si;

  for(i = 0; i < NW; i++){
    pid[i] = fork();
    if(pid[i] < 0){
      printf(1, "fork failed\n");
      exit();
    }
    if(pid[i] == 0)
      worker(tk[i]);
  }
  sleep(SETTLE);

  for(i = 0; i < NW; i++){
    if(getschedinfo(pid[i], &si) < 0)
      printf(1, "  getschedinfo(%d) failed\n", pid[i]);
    else
      printf(1, "  P%d pid=%d queue=%d tickets=%d\n", i + 1, pid[i], si.queue, si.tickets);
  }

  t0 = uptime();
  sleep(window);
  t1 = uptime();
  n = getschedtrace(ev, MAXEV);

  for(i = 0; i < NW; i++)
    kill(pid[i]);
  for(i = 0; i < NW; i++)
    wait();

  if(n <= 0){
    printf(1, "getschedtrace failed (%d)\n", n);
    exit();
  }
  if(n == MAXEV && EV_TICK_OF(ev[0]) > t0)
    printf(1, "  WARNING: trace buffer wrapped, the window is incomplete!\n");

  for(i = 0; i < NW; i++)
    cnt[i] = 0;
  *tot = 0;
  if(show_seq)
    printf(1, "  sequence: ");
  for(j = 0; j < n; j++){
    if(!EV_IS_DISPATCH(ev[j]) || EV_TICK_OF(ev[j]) < t0 || EV_TICK_OF(ev[j]) >= t1)
      continue;
    for(i = 0; i < NW; i++){
      if(EV_PID_OF(ev[j]) != pid[i])
        continue;
      cnt[i]++;
      (*tot)++;
      if(show_seq && shown < 60){
        printf(1, "P%d ", i + 1);
        shown++;
      }
    }
  }
  if(show_seq)
    printf(1, "\n");
  printf(1, "  window = [%d, %d) = %d ticks, worker dispatches = %d\n",
         t0, t1, t1 - t0, *tot);
}

int
main(int argc, char *argv[])
{
  int window = 60, runs = 1, r, i, tot, th, d, ticket_sum = 0;
  int cnt[NW], share[NW], avg[NW];

  if(argc > 1)
    window = atoi(argv[1]);
  if(argc > 2)
    runs = atoi(argv[2]);
  if(window < 1 || runs < 1){
    printf(1, "usage: lotterytest <window_ticks> [runs]\n");
    exit();
  }
  for(i = 0; i < NW; i++){
    ticket_sum += tk[i];
    avg[i] = 0;
  }

  setqueue(getpid(), 0);
  setpriority(getpid(), 0);

  for(r = 1; r <= runs; r++){
    printf(1, "== run %d/%d (window %d ticks) ==\n", r, runs, window);
    one_run(window, window <= 100, cnt, &tot);
    for(i = 0; i < NW; i++){
      share[i] = tot > 0 ? cnt[i] * 10000 / tot : 0;
      avg[i] += share[i];
      printf(1, "  P%d (%d tickets): %d dispatches = ", i + 1, tk[i], cnt[i]);
      printpct(share[i]);
      printf(1, "%% (theory ");
      printpct(tk[i] * 10000 / ticket_sum);
      printf(1, "%%)\n");
    }
    if(window <= 100)
      printf(1, "  all three selected: %s\n",
             (cnt[0] > 0 && cnt[1] > 0 && cnt[2] > 0) ? "yes" : "NO");
  }

  if(runs > 1){
    printf(1, "== average over %d runs ==\n", runs);
    for(i = 0; i < NW; i++){
      avg[i] /= runs;
      th = tk[i] * 10000 / ticket_sum;
      d = avg[i] - th;
      if(d < 0)
        d = -d;
      printf(1, "  P%d: average ", i + 1);
      printpct(avg[i]);
      printf(1, "%% vs theory ");
      printpct(th);
      printf(1, "%% -> %s\n", d <= 500 ? "within 5 points" : "OUTSIDE 5 points");
    }
  }
  exit();
}
