// Mission 06 Test: Multilevel Scheduling & Strict Priority (Q0 -> Q1 -> Q2 -> Q3)
// Test 1: Order of the City (P1 in Q0, P2 in Q1, P3 in Q2, P4 in Q3)
// Test 2: Preemption of Q1 mid-quantum when Q0 becomes runnable
// Test 3: Change of Plans (move process from Q3 to Q1 via setqueue, check getschedinfo & WRR)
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
test_order_of_the_city(void)
{
  int p1, p2, p3, p4;
  int start_tick, end_tick;
  int n, i;
  int pfd[2];
  char ch;
  int f[4] = {-1, -1, -1, -1};
  int l[4] = {-1, -1, -1, -1};
  int cnt[4] = {0, 0, 0, 0};

  printf(1, "\n=== Mission 06 - Test 1: Order of the City (Q0 -> Q1 -> Q2 -> Q3) ===\n");

  setqueue(getpid(), 0);
  setpriority(getpid(), 0);
  pipe(pfd);

  p4 = fork();
  if(p4 == 0){ close(pfd[1]); read(pfd[0], &ch, 1); close(pfd[0]); burn_cpu(12); exit(); }
  setqueue(p4, 3);

  p3 = fork();
  if(p3 == 0){ close(pfd[1]); read(pfd[0], &ch, 1); close(pfd[0]); burn_cpu(12); exit(); }
  setqueue(p3, 2);

  p2 = fork();
  if(p2 == 0){ close(pfd[1]); read(pfd[0], &ch, 1); close(pfd[0]); burn_cpu(12); exit(); }
  setqueue(p2, 1);
  setweight(p2, 1);

  p1 = fork();
  if(p1 == 0){ close(pfd[1]); read(pfd[0], &ch, 1); close(pfd[0]); burn_cpu(12); exit(); }
  setqueue(p1, 0);
  setpriority(p1, 2);

  // Give children a moment to block on pipe read, then release all 4 simultaneously
  sleep(2);
  printf(1, "Created P1(pid=%d,Q0), P2(pid=%d,Q1), P3(pid=%d,Q2), P4(pid=%d,Q3)\n", p1, p2, p3, p4);
  start_tick = uptime();
  close(pfd[1]);
  close(pfd[0]);

  wait(); wait(); wait(); wait();
  end_tick = uptime();

  n = getschedtrace(evbuf, SCHED_TRACE_SIZE);
  int shown = 0;
  for(i = 0; i < n; i++){
    struct sched_event *e = &evbuf[i];
    if(e->tick < (uint)start_tick || e->tick > (uint)end_tick)
      continue;
    if(e->type != SCHED_EVENT_DISPATCH)
      continue;
    int idx = -1;
    if(e->pid == p1) idx = 0;
    else if(e->pid == p2) idx = 1;
    else if(e->pid == p3) idx = 2;
    else if(e->pid == p4) idx = 3;
    if(idx >= 0){
      cnt[idx]++;
      if(f[idx] < 0) f[idx] = i;
      l[idx] = i;
      if(shown < 32){
        printf(1, "  [%d] P%d (PID %d) | DISPATCH | Q%d\n", e->tick, idx + 1, e->pid, e->q_from);
        shown++;
      }
    }
  }
  printf(1, "Dispatches: P1(Q0)=%d, P2(Q1)=%d, P3(Q2)=%d, P4(Q3)=%d\n", cnt[0], cnt[1], cnt[2], cnt[3]);
  if(l[0] < f[1] && l[1] < f[2] && l[2] < f[3])
    printf(1, "[PASS] Strict queue priority Q0 -> Q1 -> Q2 -> Q3 verified!\n");
  else
    printf(1, "[WARN] Queue order indices: Q0(%d..%d) Q1(%d..%d) Q2(%d..%d) Q3(%d..%d)\n",
           f[0], l[0], f[1], l[1], f[2], l[2], f[3], l[3]);
}

static void
test_q1_preemption(void)
{
  int q1a, q1b, q0p;
  int start_tick, end_tick;
  int n, i;

  printf(1, "\n=== Mission 06 - Test 2: Q1 Mid-Quantum Preemption by Q0 ===\n");
  setqueue(getpid(), 0);
  setpriority(getpid(), 0);

  // Two Q1 procs with weight 4 (quantum = 8 ticks)
  q1a = fork();
  if(q1a == 0){ for(;;) ; }
  setqueue(q1a, 1);
  setweight(q1a, 4);

  q1b = fork();
  if(q1b == 0){ for(;;) ; }
  setqueue(q1b, 1);
  setweight(q1b, 4);

  // Q0 proc that sleeps 3 ticks (waking up mid-quantum of q1a), burns CPU, then exits
  q0p = fork();
  if(q0p == 0){
    sleep(3);
    burn_cpu(8);
    exit();
  }
  setqueue(q0p, 0);
  setpriority(q0p, 1);

  printf(1, "Created Q1_A(pid=%d,w=4), Q1_B(pid=%d,w=4), Q0_P(pid=%d, sleeps 3 ticks then runs)\n",
         q1a, q1b, q0p);

  start_tick = uptime();
  sleep(35);
  end_tick = uptime();

  kill(q1a);
  kill(q1b);
  wait(); wait(); wait();

  n = getschedtrace(evbuf, SCHED_TRACE_SIZE);
  printf(1, "Preemption trace (ticks %d..%d):\n", start_tick, end_tick);
  for(i = 0; i < n; i++){
    struct sched_event *e = &evbuf[i];
    if(e->tick < (uint)start_tick || e->tick > (uint)end_tick)
      continue;
    if(e->type != SCHED_EVENT_DISPATCH)
      continue;
    if(e->pid == q1a || e->pid == q1b || e->pid == q0p){
      printf(1, "  [%d] PID %d | DISPATCH | Q%d\n", e->tick, e->pid, e->q_from);
    }
  }
}

static void
test_change_of_plans(void)
{
  int p, q1_peer;
  struct sched_info before, after;
  int start_tick, end_tick;
  int n, i;

  printf(1, "\n=== Mission 06 - Test 3: Change of Plans (Q3 -> Q1 via setqueue) ===\n");
  setqueue(getpid(), 0);
  setpriority(getpid(), 0);

  // Peer in Q1 with weight 1 (quantum 2) so we can observe WRR turns after migration
  q1_peer = fork();
  if(q1_peer == 0){ for(;;) ; }
  setqueue(q1_peer, 1);
  setweight(q1_peer, 1);

  // Target process initially in Q3 with custom attributes (prio=7, weight=3, group=4, tickets=55)
  p = fork();
  if(p == 0){ for(;;) ; }
  setqueue(p, 3);
  setpriority(p, 7);
  setweight(p, 3);
  setgroup(p, 4);
  settickets(p, 55);

  getschedinfo(p, &before);
  printf(1, "Before setqueue: PID=%d Q=%d prio=%d weight=%d group=%d tickets=%d\n",
         p, before.queue, before.priority, before.weight, before.group_id, before.tickets);

  // Move target from Q3 to Q1
  setqueue(p, 1);
  getschedinfo(p, &after);
  printf(1, "After  setqueue: PID=%d Q=%d prio=%d weight=%d group=%d tickets=%d\n",
         p, after.queue, after.priority, after.weight, after.group_id, after.tickets);

  if(after.queue == 1 && after.priority == 7 && after.weight == 3 &&
     after.group_id == 4 && after.tickets == 55){
    printf(1, "[PASS] Queue changed to Q1 and all other attributes remained unchanged!\n");
  } else {
    printf(1, "[FAIL] Attribute mismatch after setqueue!\n");
  }

  start_tick = uptime();
  sleep(32);
  end_tick = uptime();

  kill(p);
  kill(q1_peer);
  wait(); wait();

  n = getschedtrace(evbuf, SCHED_TRACE_SIZE);
  printf(1, "WRR trace after moving PID %d (w=3 -> 6 ticks) to Q1 alongside peer PID %d (w=1 -> 2 ticks):\n",
         p, q1_peer);
  for(i = 0; i < n; i++){
    struct sched_event *e = &evbuf[i];
    if(e->tick < (uint)start_tick || e->tick >= (uint)end_tick)
      continue;
    if(e->type == SCHED_EVENT_DISPATCH && (e->pid == p || e->pid == q1_peer)){
      printf(1, "  [%d] PID %d | DISPATCH | Q%d\n", e->tick, e->pid, e->q_from);
    }
  }
}

int
main(void)
{
  test_order_of_the_city();
  test_q1_preemption();
  test_change_of_plans();
  exit();
}
