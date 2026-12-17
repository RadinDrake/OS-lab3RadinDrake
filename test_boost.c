// Mission 09 Test: Temporary Priority Boost (Section 4.13)
// Test 1: A Second Chance (Q3 victim ages Q3->Q2->Q1, boosts at 250, returns to Q1)
// Test 2: Breaking the Hierarchy (Q0 prio=5 vs Q0 prio=1; periodic boost, priority preserved)
// Test 3: Everyone Gets a Chance (Part A: FIFO order; Part B: Same-tick ascending PID tie-breaker)
// Test 4: Edge cases (setqueue fails on boosted proc, fork does not inherit boost, exit logs BOOST_END)
#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

static struct sched_event evbuf[SCHED_TRACE_SIZE];

static void
check(int cond, const char *msg)
{
  if(!cond){
    printf(1, "[FAIL] %s\n", msg);
    exit();
  }
  printf(1, "[PASS] %s\n", msg);
}

static void
test_second_chance(void)
{
  int blocker, victim;
  int start_tick, end_tick;
  int n, i;
  int age32 = 0, age21 = 0, bstart = 0, bdisp = 0, bend = 0;
  int bs_from = -1, bs_to = -1, be_from = -1, be_to = -1;
  struct sched_info info;

  printf(1, "\n=== Mission 09 - Test 1: A Second Chance (Q3 victim vs Q0 blocker) ===\n");

  setqueue(getpid(), 0);
  setpriority(getpid(), 0);

  blocker = fork();
  if(blocker == 0){ for(;;) ; }
  setqueue(blocker, 0);
  setpriority(blocker, 1);

  victim = fork();
  if(victim == 0){ for(;;) ; }
  setqueue(victim, 3);
  setpriority(victim, 5);

  printf(1, "Blocker PID=%d (Q0, prio=1) | Victim PID=%d (Q3, prio=5)\n", blocker, victim);

  start_tick = uptime();
  sleep(275);
  end_tick = uptime();

  getschedinfo(victim, &info);
  kill(blocker);
  kill(victim);
  wait();
  wait();

  n = getschedtrace(evbuf, SCHED_TRACE_SIZE);
  printf(1, "Trace for Victim PID %d (window [%d..%d]):\n", victim, start_tick, end_tick);
  for(i = 0; i < n; i++){
    struct sched_event *e = &evbuf[i];
    if(e->tick < (uint)start_tick || e->tick >= (uint)end_tick)
      continue;
    if(e->pid != victim)
      continue;
    if(e->type == SCHED_EVENT_AGING){
      printf(1, "  [%d] PID %d | AGING | Q%d -> Q%d (+%d)\n",
             e->tick, e->pid, e->q_from, e->q_to, (int)e->tick - start_tick);
      if(e->q_from == 3 && e->q_to == 2) age32++;
      if(e->q_from == 2 && e->q_to == 1) age21++;
    } else if(e->type == SCHED_EVENT_BOOST_START){
      printf(1, "  [%d] PID %d | BOOST_START | Q%d -> Q%d (+%d)\n",
             e->tick, e->pid, e->q_from, e->q_to, (int)e->tick - start_tick);
      bstart++;
      bs_from = e->q_from;
      bs_to = e->q_to;
    } else if(e->type == SCHED_EVENT_DISPATCH){
      printf(1, "  [%d] PID %d | DISPATCH | Q%d (+%d)\n",
             e->tick, e->pid, e->q_from, (int)e->tick - start_tick);
      bdisp++;
    } else if(e->type == SCHED_EVENT_BOOST_END){
      printf(1, "  [%d] PID %d | BOOST_END | Q%d -> Q%d (+%d)\n",
             e->tick, e->pid, e->q_from, e->q_to, (int)e->tick - start_tick);
      bend++;
      be_from = e->q_from;
      be_to = e->q_to;
    }
  }

  printf(1, "Victim state after boost end: queue=Q%d, priority=%d\n", info.queue, info.priority);
  check(age32 == 1 && age21 == 1, "Victim aged Q3 -> Q2 (100) and Q2 -> Q1 (200)");
  check(bstart == 1 && bs_from == 1 && bs_to == 0, "BOOST_START logged Q1 -> Q0 at ~250 ticks");
  check(bdisp == 1, "Victim received exactly 1 special boosted dispatch turn");
  check(bend == 1 && be_from == 0 && be_to == 1, "BOOST_END logged Q0 -> Q1");
  check(info.queue == 1 && info.priority == 5, "Victim returned to pre-boost queue Q1 with priority 5 intact");
}

static void
test_breaking_hierarchy(void)
{
  int blocker, victim;
  int start_tick, end_tick;
  int n, i;
  int bstart = 0, bdisp = 0, bend = 0;
  int bt[4];
  struct sched_info info;

  printf(1, "\n=== Mission 09 - Test 2: Breaking the Hierarchy (Q0 prio=5 vs Q0 prio=1) ===\n");

  setqueue(getpid(), 0);
  setpriority(getpid(), 0);

  blocker = fork();
  if(blocker == 0){ for(;;) ; }
  setqueue(blocker, 0);
  setpriority(blocker, 1);

  victim = fork();
  if(victim == 0){ for(;;) ; }
  setqueue(victim, 0);
  setpriority(victim, 5);

  start_tick = uptime();
  sleep(540);
  end_tick = uptime();

  getschedinfo(victim, &info);
  kill(blocker);
  kill(victim);
  wait();
  wait();

  n = getschedtrace(evbuf, SCHED_TRACE_SIZE);
  printf(1, "Trace for Q0 Victim PID %d (window [%d..%d]):\n", victim, start_tick, end_tick);
  for(i = 0; i < n; i++){
    struct sched_event *e = &evbuf[i];
    if(e->tick < (uint)start_tick || e->tick >= (uint)end_tick)
      continue;
    if(e->pid != victim)
      continue;
    if(e->type == SCHED_EVENT_BOOST_START){
      printf(1, "  [%d] PID %d | BOOST_START | Q%d -> Q%d\n", e->tick, e->pid, e->q_from, e->q_to);
      if(bstart < 4) bt[bstart] = (int)e->tick;
      bstart++;
    } else if(e->type == SCHED_EVENT_DISPATCH){
      printf(1, "  [%d] PID %d | DISPATCH | Q%d\n", e->tick, e->pid, e->q_from);
      bdisp++;
    } else if(e->type == SCHED_EVENT_BOOST_END){
      printf(1, "  [%d] PID %d | BOOST_END | Q%d -> Q%d\n", e->tick, e->pid, e->q_from, e->q_to);
      bend++;
    }
  }

  if(bstart >= 2)
    printf(1, "Re-boost interval: %d ticks\n", bt[1] - bt[0]);
  printf(1, "After test: Victim queue=Q%d, priority=%d\n", info.queue, info.priority);

  check(bstart == 2 && bdisp == 2 && bend == 2,
        "Q0 prio=5 victim received 2 periodic Boost turns ahead of Q0 prio=1 blocker");
  check(info.queue == 0 && info.priority == 5,
        "Normal Q0 queue and priority (5) preserved after Boost");
}

static void
test_everyone_gets_a_chance(void)
{
  int blocker, v1, v2, v3;
  int start_tick, end_tick;
  int n, i;
  int disp_order[8];
  int ndisp = 0;

  printf(1, "\n=== Mission 09 - Test 3A: Everyone Gets a Chance — FIFO Order ===\n");

  setqueue(getpid(), 0);
  setpriority(getpid(), 0);

  // Put all 3 victims to sleep first before starting blocker:
  // v2 wakes at +5, v3 wakes at +15, v1 wakes at +30 (deliberately out of PID order!)
  // Use a short Q0 prio 2 setup so all 3 reach sleep() cleanly, then move them to target queues.
  v1 = fork();
  if(v1 == 0){ sleep(30); for(;;) ; }
  setqueue(v1, 3);
  setpriority(v1, 5);

  v2 = fork();
  if(v2 == 0){ sleep(5); for(;;) ; }
  setqueue(v2, 2);
  setpriority(v2, 5);

  v3 = fork();
  if(v3 == 0){ sleep(15); for(;;) ; }
  setqueue(v3, 1);
  setpriority(v3, 5);

  // Let all 3 victims call sleep() (none is spinning yet!)
  sleep(3);

  blocker = fork();
  if(blocker == 0){ for(;;) ; }
  setqueue(blocker, 0);
  setpriority(blocker, 1);

  printf(1, "Staggered victims: v2(pid=%d, +5t), v3(pid=%d, +15t), v1(pid=%d, +30t)\n",
         v2, v3, v1);

  start_tick = uptime();
  sleep(310);
  end_tick = uptime();

  kill(blocker); kill(v1); kill(v2); kill(v3);
  wait(); wait(); wait(); wait();

  n = getschedtrace(evbuf, SCHED_TRACE_SIZE);
  for(i = 0; i < n; i++){
    struct sched_event *e = &evbuf[i];
    if(e->tick < (uint)start_tick || e->tick >= (uint)end_tick)
      continue;
    if(e->pid != v1 && e->pid != v2 && e->pid != v3)
      continue;
    if(e->type == SCHED_EVENT_BOOST_START || e->type == SCHED_EVENT_BOOST_END ||
       e->type == SCHED_EVENT_DISPATCH){
      const char *name = (e->type == SCHED_EVENT_BOOST_START) ? "BOOST_START" :
                         (e->type == SCHED_EVENT_BOOST_END) ? "BOOST_END" : "DISPATCH";
      if(e->type == SCHED_EVENT_DISPATCH){
        printf(1, "  [%d] PID %d | %s | Q%d\n", e->tick, e->pid, name, e->q_from);
        if(ndisp < 8) disp_order[ndisp++] = e->pid;
      } else {
        printf(1, "  [%d] PID %d | %s | Q%d -> Q%d\n", e->tick, e->pid, name, e->q_from, e->q_to);
      }
    }
  }

  check(ndisp == 3 && disp_order[0] == v2 && disp_order[1] == v3 && disp_order[2] == v1,
        "Boosted processes dispatched in exact FIFO order (v2 -> v3 -> v1), independent of PID");

  printf(1, "\n=== Mission 09 - Test 3B: Everyone Gets a Chance — Same-Tick PID Tie-Breaker ===\n");
  int pfd[2];
  char ch;
  pipe(pfd);

  // Release 3 victims simultaneously via pipe close so all 3 hit cont_wait=250 on the SAME tick
  v1 = fork();
  if(v1 == 0){ close(pfd[1]); read(pfd[0], &ch, 1); close(pfd[0]); for(;;) ; }
  setqueue(v1, 3);
  setpriority(v1, 5);

  v2 = fork();
  if(v2 == 0){ close(pfd[1]); read(pfd[0], &ch, 1); close(pfd[0]); for(;;) ; }
  setqueue(v2, 2);
  setpriority(v2, 5);

  v3 = fork();
  if(v3 == 0){ close(pfd[1]); read(pfd[0], &ch, 1); close(pfd[0]); for(;;) ; }
  setqueue(v3, 1);
  setpriority(v3, 5);

  // Wait for all 3 victims to block on pipe read
  sleep(4);

  // Create blocker at Q0 prio 1 while parent holds CPU at Q0 prio 0
  blocker = fork();
  if(blocker == 0){ close(pfd[0]); close(pfd[1]); for(;;) ; }
  setqueue(blocker, 0);
  setpriority(blocker, 1);

  // Close pipe write end -> wakes v1, v2, v3 in the exact same tick!
  start_tick = uptime();
  close(pfd[1]);
  close(pfd[0]);

  sleep(275);
  end_tick = uptime();

  kill(blocker); kill(v1); kill(v2); kill(v3);
  wait(); wait(); wait(); wait();

  ndisp = 0;
  int bs_ticks[4];
  int nbs = 0;
  n = getschedtrace(evbuf, SCHED_TRACE_SIZE);
  for(i = 0; i < n; i++){
    struct sched_event *e = &evbuf[i];
    if(e->tick < (uint)start_tick || e->tick >= (uint)end_tick)
      continue;
    if(e->pid != v1 && e->pid != v2 && e->pid != v3)
      continue;
    if(e->type == SCHED_EVENT_BOOST_START){
      printf(1, "  [%d] PID %d | BOOST_START | Q%d -> Q%d\n", e->tick, e->pid, e->q_from, e->q_to);
      if(nbs < 4) bs_ticks[nbs++] = (int)e->tick;
    } else if(e->type == SCHED_EVENT_DISPATCH){
      printf(1, "  [%d] PID %d | DISPATCH | Q%d\n", e->tick, e->pid, e->q_from);
      if(ndisp < 8) disp_order[ndisp++] = e->pid;
    } else if(e->type == SCHED_EVENT_BOOST_END){
      printf(1, "  [%d] PID %d | BOOST_END | Q%d -> Q%d\n", e->tick, e->pid, e->q_from, e->q_to);
    }
  }

  check(nbs == 3 && bs_ticks[0] == bs_ticks[1] && bs_ticks[1] == bs_ticks[2],
        "All 3 victims entered Boost on the exact same tick");
  check(ndisp == 3 && disp_order[0] == v1 && disp_order[1] == v2 && disp_order[2] == v3,
        "Same-tick Boost ties broken by strictly ascending PID (v1 < v2 < v3)");
}

static void
test_boost_edge_cases(void)
{
  int blocker, victim;
  int pfd[2];
  int start_tick, end_tick;
  int n, i;
  int res[3]; // [setqueue_ret, child_queue, child_setqueue_ret]
  int bend_logged = 0;

  printf(1, "\n=== Mission 09 - Test 4: Boost Edge Cases (setqueue, fork, exit) ===\n");

  setqueue(getpid(), 0);
  setpriority(getpid(), 0);
  pipe(pfd);

  blocker = fork();
  if(blocker == 0){ close(pfd[0]); close(pfd[1]); for(;;) ; }
  setqueue(blocker, 0);
  setpriority(blocker, 1);

  // Victim starts in Q3, ages Q3->Q2->Q1, gets boosted Q1->Q0.
  // Its very first user instruction executes WHILE BOOSTED!
  victim = fork();
  if(victim == 0){
    close(pfd[0]);
    int out[3];
    // 1. setqueue on boosted process must fail (-1)
    out[0] = setqueue(getpid(), 2);

    // 2. fork() child must NOT inherit boost and must inherit saved_queue (Q1)
    int cpid = fork();
    if(cpid == 0){
      exit();
    }
    struct sched_info cinfo;
    getschedinfo(cpid, &cinfo);
    out[1] = cinfo.queue;
    out[2] = setqueue(cpid, 2); // Must succeed (0) since child is not boosted!
    write(pfd[1], out, sizeof(out));
    close(pfd[1]);
    // 3. exit() while still boosted -> must clear boost and log BOOST_END!
    exit();
  }
  setqueue(victim, 3);
  setpriority(victim, 5);
  close(pfd[1]);

  start_tick = uptime();
  sleep(270);
  end_tick = uptime();

  kill(blocker);
  read(pfd[0], res, sizeof(res));
  close(pfd[0]);
  wait();
  wait();

  n = getschedtrace(evbuf, SCHED_TRACE_SIZE);
  for(i = 0; i < n; i++){
    struct sched_event *e = &evbuf[i];
    if(e->tick < (uint)start_tick || e->tick >= (uint)end_tick)
      continue;
    if(e->pid == victim && e->type == SCHED_EVENT_BOOST_END){
      bend_logged++;
      printf(1, "  [%d] PID %d | BOOST_END | Q%d -> Q%d (on exit)\n",
             e->tick, e->pid, e->q_from, e->q_to);
    }
  }

  printf(1, "Results: setqueue(boosted)=%d, child_queue=Q%d, setqueue(child)=%d, BOOST_END_on_exit=%d\n",
         res[0], res[1], res[2], bend_logged);
  check(res[0] == -1, "setqueue() on a currently Boosted process fails with -1");
  check(res[1] == 1, "fork() child of Boosted process inherits saved normal queue (Q1), not Q0");
  check(res[2] == 0, "fork() child of Boosted process is NOT boosted (setqueue succeeds)");
  check(bend_logged == 1, "exit() while Boosted cleanly clears boost and logs BOOST_END");
}

int
main(void)
{
  printf(1, "=== Mission 09: Temporary Priority Boost Tests (VICEOS_VERSION=%d) ===\n",
         VICEOS_VERSION);
#if VICEOS_VERSION < 3
  printf(1, "Skipping Mission 09 tests (requires VICEOS_VERSION=3).\n");
  exit();
#endif
  test_second_chance();
  test_breaking_hierarchy();
  test_everyone_gets_a_chance();
  test_boost_edge_cases();
  printf(1, "\n=== Mission 09: ALL TESTS PASSED ===\n");
  exit();
}
