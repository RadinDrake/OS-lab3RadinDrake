// Mission 08 Test: Aging Mechanism (Section 4.12)
// Test 1: Bringing Back Port Gellhorn (Q0 blocker prio=2 + Q3 victim prio=2)
// Test 2: Is Aging Enough? (Part A: Q3 victim prio=5 vs Q0 blocker prio=1; Part B: Q0 prio=5 vs Q0 prio=1)
// Test 3: Sleeping Process Does Not Age (Q3 sleeper sleeps 150 ticks > AGING_THRESHOLD)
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
test_bringing_back_port_gellhorn(void)
{
  int blocker, victim;
  int start_tick, end_tick;
  int n, i;
  int seen_32 = 0, seen_21 = 0, seen_10 = 0;
  int victim_q0_disp = 0, blocker_disp = 0;

  printf(1, "\n=== Mission 08 - Test 1: Bringing Back Port Gellhorn (VICEOS_VERSION=%d) ===\n",
         VICEOS_VERSION);

  setqueue(getpid(), 0);
  setpriority(getpid(), 0);

  blocker = fork();
  if(blocker == 0){ for(;;) ; }
  setqueue(blocker, 0);
  setpriority(blocker, 2);

  victim = fork();
  if(victim == 0){ for(;;) ; }
  setqueue(victim, 3);
  setpriority(victim, 2); // Equal to blocker once it reaches Q0

  printf(1, "Blocker PID=%d (Q0, prio=2) | Victim PID=%d (Q3, prio=2)\n", blocker, victim);

  start_tick = uptime();
  sleep(390);
  end_tick = uptime();

  kill(blocker);
  kill(victim);
  wait();
  wait();

  n = getschedtrace(evbuf, SCHED_TRACE_SIZE);
  int shown_disp = 0;
  printf(1, "Trace for Victim (window [%d..%d]):\n", start_tick, end_tick);
  for(i = 0; i < n; i++){
    struct sched_event *e = &evbuf[i];
    if(e->tick < (uint)start_tick || e->tick >= (uint)end_tick)
      continue;
    if(e->pid == blocker && e->type == SCHED_EVENT_DISPATCH){
      blocker_disp++;
    } else if(e->pid == victim){
      if(e->type == SCHED_EVENT_AGING){
        printf(1, "  [%d] PID %d | AGING | Q%d -> Q%d (+%d ticks)\n",
               e->tick, e->pid, e->q_from, e->q_to, (int)e->tick - start_tick);
        if(e->q_from == 3 && e->q_to == 2) seen_32++;
        else if(e->q_from == 2 && e->q_to == 1) seen_21++;
        else if(e->q_from == 1 && e->q_to == 0) seen_10++;
      } else if(e->type == SCHED_EVENT_BOOST_START){
        printf(1, "  [%d] PID %d | BOOST_START | Q%d -> Q%d (+%d ticks)\n",
               e->tick, e->pid, e->q_from, e->q_to, (int)e->tick - start_tick);
      } else if(e->type == SCHED_EVENT_BOOST_END){
        printf(1, "  [%d] PID %d | BOOST_END | Q%d -> Q%d (+%d ticks)\n",
               e->tick, e->pid, e->q_from, e->q_to, (int)e->tick - start_tick);
      } else if(e->type == SCHED_EVENT_DISPATCH){
        if(e->q_from == 0) victim_q0_disp++;
        if(shown_disp < 8){
          printf(1, "  [%d] PID %d | DISPATCH | Q%d (+%d ticks)\n",
                 e->tick, e->pid, e->q_from, (int)e->tick - start_tick);
          shown_disp++;
        }
      }
    }
  }

  printf(1, "Summary: Blocker dispatches=%d, Victim Q0 dispatches=%d, Aging(3->2=%d, 2->1=%d, 1->0=%d)\n",
         blocker_disp, victim_q0_disp, seen_32, seen_21, seen_10);

#if VICEOS_VERSION >= 2
  check(seen_32 == 1 && seen_21 == 1 && seen_10 == 1,
        "Victim aged step-by-step Q3 -> Q2 -> Q1 -> Q0");
  check(victim_q0_disp >= 10,
        "Victim receives CPU in Q0 RR after reaching Q0 with equal priority");
#else
  check(seen_32 == 0 && seen_21 == 0 && seen_10 == 0 && victim_q0_disp == 0,
        "ViceOS 1.0: Aging disabled, victim stays starved in Q3");
#endif
}

static void
test_is_aging_enough(void)
{
  int blocker, victim;
  int start_tick, end_tick;
  int n, i;
  int aging_cnt = 0, victim_disp = 0, boost_cnt = 0;

  printf(1, "\n=== Mission 08 - Test 2A: Is Aging Enough? (Q3 prio=5 vs Q0 prio=1) ===\n");

  setqueue(getpid(), 0);
  setpriority(getpid(), 0);

  blocker = fork();
  if(blocker == 0){ for(;;) ; }
  setqueue(blocker, 0);
  setpriority(blocker, 1);

  victim = fork();
  if(victim == 0){ for(;;) ; }
  setqueue(victim, 3);
  setpriority(victim, 5); // Strictly lower priority than blocker even in Q0!

  start_tick = uptime();
  sleep(340);
  end_tick = uptime();

  kill(blocker);
  kill(victim);
  wait();
  wait();

  n = getschedtrace(evbuf, SCHED_TRACE_SIZE);
  for(i = 0; i < n; i++){
    struct sched_event *e = &evbuf[i];
    if(e->tick < (uint)start_tick || e->tick >= (uint)end_tick)
      continue;
    if(e->pid != victim)
      continue;
    if(e->type == SCHED_EVENT_AGING){
      aging_cnt++;
      printf(1, "  [%d] PID %d | AGING | Q%d -> Q%d\n", e->tick, e->pid, e->q_from, e->q_to);
    } else if(e->type == SCHED_EVENT_BOOST_START){
      boost_cnt++;
      printf(1, "  [%d] PID %d | BOOST_START | Q%d -> Q%d\n", e->tick, e->pid, e->q_from, e->q_to);
    } else if(e->type == SCHED_EVENT_DISPATCH){
      victim_disp++;
    }
  }
  printf(1, "Test 2A Summary: Aging=%d, Boost=%d, Victim dispatches=%d\n",
         aging_cnt, boost_cnt, victim_disp);

#if VICEOS_VERSION == 2
  check(aging_cnt == 3 && victim_disp == 0,
        "ViceOS 2.0: Victim aged all the way to Q0 but STILL starved (0 dispatches) due to prio 5 > prio 1");
#endif

  printf(1, "\n=== Mission 08 - Test 2B: Intra-Q0 Starvation (Q0 prio=5 vs Q0 prio=1) ===\n");
  aging_cnt = 0;
  victim_disp = 0;
  boost_cnt = 0;

  blocker = fork();
  if(blocker == 0){ for(;;) ; }
  setqueue(blocker, 0);
  setpriority(blocker, 1);

  victim = fork();
  if(victim == 0){ for(;;) ; }
  setqueue(victim, 0);
  setpriority(victim, 5);

  start_tick = uptime();
  sleep(150);
  end_tick = uptime();

  kill(blocker);
  kill(victim);
  wait();
  wait();

  n = getschedtrace(evbuf, SCHED_TRACE_SIZE);
  for(i = 0; i < n; i++){
    struct sched_event *e = &evbuf[i];
    if(e->tick < (uint)start_tick || e->tick >= (uint)end_tick)
      continue;
    if(e->pid != victim)
      continue;
    if(e->type == SCHED_EVENT_AGING) aging_cnt++;
    else if(e->type == SCHED_EVENT_DISPATCH) victim_disp++;
  }
  printf(1, "Test 2B Summary (150 ticks): Aging=%d, Victim dispatches=%d\n",
         aging_cnt, victim_disp);
  check(aging_cnt == 0, "Process already in Q0 cannot age further (0 AGING events)");
  check(victim_disp == 0, "Lower-priority Q0 process stays starved without Boost within 150 ticks");
}

static void
test_sleeping_does_not_age(void)
{
  int blocker, sleeper;
  int start_tick, end_tick;
  int n, i;
  int aging_cnt = 0;
  struct sched_info info;

  printf(1, "\n=== Mission 08 - Test 3: Sleeping Process Does Not Age ===\n");

  setqueue(getpid(), 0);
  setpriority(getpid(), 0);

  sleeper = fork();
  if(sleeper == 0){
    sleep(160); // Sleep longer than AGING_THRESHOLD (100 ticks)
    for(;;) ;
  }
  setqueue(sleeper, 3);
  setpriority(sleeper, 5);

  // Let sleeper enter sleep(160) first
  sleep(3);

  blocker = fork();
  if(blocker == 0){ for(;;) ; }
  setqueue(blocker, 0);
  setpriority(blocker, 1);

  start_tick = uptime();
  sleep(140); // Sleeper is SLEEPING the entire 140 ticks (> 100 AGING_THRESHOLD)
  end_tick = uptime();

  getschedinfo(sleeper, &info);
  kill(blocker);
  kill(sleeper);
  wait();
  wait();

  n = getschedtrace(evbuf, SCHED_TRACE_SIZE);
  for(i = 0; i < n; i++){
    struct sched_event *e = &evbuf[i];
    if(e->tick < (uint)start_tick || e->tick >= (uint)end_tick)
      continue;
    if(e->pid == sleeper && e->type == SCHED_EVENT_AGING)
      aging_cnt++;
  }

  printf(1, "Sleeper PID=%d after 140 ticks sleeping: queue=Q%d, AGING events=%d\n",
         sleeper, info.queue, aging_cnt);
  check(aging_cnt == 0 && info.queue == 3,
        "SLEEPING time is not counted toward Aging; sleeper remains in Q3");
}

int
main(void)
{
  test_bringing_back_port_gellhorn();
  test_is_aging_enough();
  test_sleeping_does_not_age();
  printf(1, "\n=== Mission 08: ALL TESTS PASSED ===\n");
  exit();
}
