// Mission 03 Test: Q1 Weighted Round Robin
// Test 1: Different Needs, Different Quanta (weights 1, 2, 3 -> 2, 4, 6 ticks)
// Test 2: CPU Distribution (>= 120 ticks total, theoretical 16.67%, 33.33%, 50.00%)
#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

static struct sched_event evbuf[SCHED_TRACE_SIZE];

int
main(void)
{
  int p1, p2, p3;
  int start_tick, end_tick;
  int n, i;

  printf(1, "\n=== Mission 03: Q1 Weighted Round Robin (Weights 1, 2, 3) ===\n");

  // Parent at Q0 prio 0 to set up children cleanly
  setqueue(getpid(), 0);
  setpriority(getpid(), 0);

  p1 = fork();
  if(p1 == 0){
    for(;;) ;
  }
  setqueue(p1, 1);
  setweight(p1, 1);

  p2 = fork();
  if(p2 == 0){
    for(;;) ;
  }
  setqueue(p2, 1);
  setweight(p2, 2);

  p3 = fork();
  if(p3 == 0){
    for(;;) ;
  }
  setqueue(p3, 1);
  setweight(p3, 3);

  printf(1, "Created P1(pid=%d, w=1, q=2), P2(pid=%d, w=2, q=4), P3(pid=%d, w=3, q=6) in Q1\n",
         p1, p2, p3);

  // Let them run for 144 ticks (12 full cycles of 2+4+6 = 12 ticks)
  start_tick = uptime();
  sleep(144);
  end_tick = uptime();

  kill(p1);
  kill(p2);
  kill(p3);
  wait();
  wait();
  wait();

  n = getschedtrace(evbuf, SCHED_TRACE_SIZE);

  // Compute duration of each turn using tick difference between consecutive DISPATCH events
  int t1 = 0, t2 = 0, t3 = 0;
  int turns1 = 0, turns2 = 0, turns3 = 0;
  int shown = 0;

  printf(1, "Sample WRR turns (Test 1 - Different Needs, Different Quanta):\n");
  for(i = 0; i < n; i++){
    struct sched_event *e = &evbuf[i];
    if(e->tick < (uint)start_tick || e->tick >= (uint)end_tick)
      continue;
    if(e->type != SCHED_EVENT_DISPATCH)
      continue;
    if(e->pid != p1 && e->pid != p2 && e->pid != p3)
      continue;

    // Find next DISPATCH event to measure duration
    uint next_tick = (uint)end_tick;
    int j;
    for(j = i + 1; j < n; j++){
      if(evbuf[j].type == SCHED_EVENT_DISPATCH){
        next_tick = evbuf[j].tick;
        break;
      }
    }
    if(next_tick > (uint)end_tick)
      next_tick = (uint)end_tick;
    int dur = (int)(next_tick - e->tick);
    if(dur < 0) dur = 0;

    if(shown < 15){
      printf(1, "  [%d] P%d (PID %d) | Q%d | duration = %d ticks\n",
             e->tick, e->pid == p1 ? 1 : (e->pid == p2 ? 2 : 3), e->pid, e->q_from, dur);
      shown++;
    }

    if(e->pid == p1){ t1 += dur; turns1++; }
    else if(e->pid == p2){ t2 += dur; turns2++; }
    else if(e->pid == p3){ t3 += dur; turns3++; }
  }

  int total = t1 + t2 + t3;
  printf(1, "\nTest 2 - CPU Distribution (total = %d ticks):\n", total);
  if(total > 0){
    // Print integer percentage * 100 for 2 decimal places (xv6 printf has no %f)
    int pct1 = (t1 * 10000) / total;
    int pct2 = (t2 * 10000) / total;
    int pct3 = (t3 * 10000) / total;
    printf(1, "  P1 (w=1): %d ticks (%d turns) -> %d.%d%% (theoretical 16.67%%)\n",
           t1, turns1, pct1 / 100, pct1 % 100);
    printf(1, "  P2 (w=2): %d ticks (%d turns) -> %d.%d%% (theoretical 33.33%%)\n",
           t2, turns2, pct2 / 100, pct2 % 100);
    printf(1, "  P3 (w=3): %d ticks (%d turns) -> %d.%d%% (theoretical 50.00%%)\n",
           t3, turns3, pct3 / 100, pct3 % 100);
  }

  exit();
}
