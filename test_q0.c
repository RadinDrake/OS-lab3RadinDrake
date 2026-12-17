// Mission 02 Test: Q0 Priority Scheduling
// Test 1: Emergency Comes First (priorities 1, 3, 5 in Q0)
// Test 2: Equal Threats (3 equal-priority processes in Q0 -> Round Robin)
#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

static struct sched_event evbuf[SCHED_TRACE_SIZE];

static void
burn_cpu(int rounds)
{
  volatile uint x = 0;
  int r, i;
  for(r = 0; r < rounds; r++){
    for(i = 0; i < 1000000; i++){
      x += i;
    }
  }
}

static void
test_emergency_comes_first(void)
{
  int p1, p2, p3;
  int start_tick, end_tick;
  int n, i;
  int c1 = 0, c2 = 0, c3 = 0;
  int first1 = -1, last1 = -1, first2 = -1, last2 = -1, first3 = -1, last3 = -1;

  printf(1, "\n=== Mission 02 - Test 1: Emergency Comes First (Prio 1, 3, 5 in Q0) ===\n");

  // Parent runs at Q0 prio 0 so it can set up all children atomically before they compete
  setqueue(getpid(), 0);
  setpriority(getpid(), 0);

  start_tick = uptime();

  p3 = fork();
  if(p3 == 0){
    burn_cpu(15);
    exit();
  }
  setqueue(p3, 0);
  setpriority(p3, 5);

  p2 = fork();
  if(p2 == 0){
    burn_cpu(15);
    exit();
  }
  setqueue(p2, 0);
  setpriority(p2, 3);

  p1 = fork();
  if(p1 == 0){
    burn_cpu(15);
    exit();
  }
  setqueue(p1, 0);
  setpriority(p1, 1);

  printf(1, "Created P1(pid=%d, prio=1), P2(pid=%d, prio=3), P3(pid=%d, prio=5)\n", p1, p2, p3);

  // Wait for all 3 children to finish
  wait();
  wait();
  wait();
  end_tick = uptime();

  n = getschedtrace(evbuf, SCHED_TRACE_SIZE);
  printf(1, "Sample trace (ticks %d..%d):\n", start_tick, end_tick);
  int printed = 0;
  for(i = 0; i < n; i++){
    struct sched_event *e = &evbuf[i];
    if(e->tick < (uint)start_tick || e->tick > (uint)end_tick)
      continue;
    if(e->type != SCHED_EVENT_DISPATCH)
      continue;
    if(e->pid == p1 || e->pid == p2 || e->pid == p3){
      if(printed < 30){
        printf(1, "  [%d] PID %d | DISPATCH | Q%d\n", e->tick, e->pid, e->q_from);
        printed++;
      }
      if(e->pid == p1){
        c1++;
        if(first1 < 0) first1 = i;
        last1 = i;
      } else if(e->pid == p2){
        c2++;
        if(first2 < 0) first2 = i;
        last2 = i;
      } else if(e->pid == p3){
        c3++;
        if(first3 < 0) first3 = i;
        last3 = i;
      }
    }
  }

  printf(1, "Summary: P1 dispatches=%d, P2 dispatches=%d, P3 dispatches=%d\n", c1, c2, c3);
  if(last1 < first2 && last2 < first3){
    printf(1, "[PASS] Strict priority order inside Q0: P1 finished before P2 started, P2 finished before P3 started!\n");
  } else {
    printf(1, "[WARN] Overlap detected: P1(%d..%d), P2(%d..%d), P3(%d..%d)\n",
           first1, last1, first2, last2, first3, last3);
  }
}

static void
test_equal_threats(void)
{
  int p1, p2, p3;
  int start_tick, end_tick;
  int n, i;
  int c1 = 0, c2 = 0, c3 = 0;

  printf(1, "\n=== Mission 02 - Test 2: Equal Threats (3 procs with prio=4 in Q0) ===\n");

  setqueue(getpid(), 0);
  setpriority(getpid(), 0);

  p1 = fork();
  if(p1 == 0){
    for(;;) ;
  }
  setqueue(p1, 0);
  setpriority(p1, 4);

  p2 = fork();
  if(p2 == 0){
    for(;;) ;
  }
  setqueue(p2, 0);
  setpriority(p2, 4);

  p3 = fork();
  if(p3 == 0){
    for(;;) ;
  }
  setqueue(p3, 0);
  setpriority(p3, 4);

  printf(1, "Created equal-priority P1(pid=%d), P2(pid=%d), P3(pid=%d) in Q0 (prio=4)\n", p1, p2, p3);

  start_tick = uptime();
  sleep(30);
  end_tick = uptime();

  kill(p1);
  kill(p2);
  kill(p3);
  wait();
  wait();
  wait();

  n = getschedtrace(evbuf, SCHED_TRACE_SIZE);
  printf(1, "Dispatch sequence (first 18 events in window %d..%d):\n  ", start_tick, end_tick);
  int shown = 0;
  for(i = 0; i < n; i++){
    struct sched_event *e = &evbuf[i];
    if(e->tick < (uint)start_tick || e->tick > (uint)end_tick)
      continue;
    if(e->type != SCHED_EVENT_DISPATCH)
      continue;
    if(e->pid == p1 || e->pid == p2 || e->pid == p3){
      if(e->pid == p1) c1++;
      else if(e->pid == p2) c2++;
      else c3++;
      if(shown < 18){
        printf(1, "P%d ", e->pid == p1 ? 1 : (e->pid == p2 ? 2 : 3));
        shown++;
      }
    }
  }
  printf(1, "\nDispatches: P1=%d, P2=%d, P3=%d\n", c1, c2, c3);
}

int
main(void)
{
  test_emergency_comes_first();
  test_equal_threats();
  exit();
}
