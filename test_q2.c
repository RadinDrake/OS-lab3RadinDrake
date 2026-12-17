// Mission 04 Test: Q2 Group Fair Scheduling
// Test 1: Fair Business (Group 1: 4 procs vs Group 2: 2 procs, >= 120 ticks)
// Test 2: Business Is Closed (Group 2 sleeps temporarily, Group 1 gets full Q2, then Group 2 wakes up)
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
print_pct(int num, int den)
{
  int pct100 = (den > 0) ? (num * 10000) / den : 0;
  int whole = pct100 / 100;
  int frac = pct100 % 100;
  if(frac < 10)
    printf(1, "%d.0%d%%", whole, frac);
  else
    printf(1, "%d.%d%%", whole, frac);
}

static void
test_fair_business(void)
{
  int g1[4], g2[2];
  int c_g1[4] = {0, 0, 0, 0};
  int c_g2[2] = {0, 0};
  int start_tick, end_tick;
  int n, i, k;
  int alt_ok = 1;
  int prev_grp = 0;

  printf(1, "\n=== Mission 04 - Test 1: Fair Business (G1: 4 procs, G2: 2 procs in Q2) ===\n");

  // Parent at Q0 prio 0 for clean atomic setup
  setqueue(getpid(), 0);
  setpriority(getpid(), 0);

  for(k = 0; k < 4; k++){
    g1[k] = fork();
    if(g1[k] == 0){
      for(;;) ;
    }
    setqueue(g1[k], 2);
    setgroup(g1[k], 1);
  }

  for(k = 0; k < 2; k++){
    g2[k] = fork();
    if(g2[k] == 0){
      for(;;) ;
    }
    setqueue(g2[k], 2);
    setgroup(g2[k], 2);
  }

  printf(1, "Created G1 (Jack of Hearts): PIDs %d, %d, %d, %d\n", g1[0], g1[1], g1[2], g1[3]);
  printf(1, "Created G2 (Only Raw Records): PIDs %d, %d\n", g2[0], g2[1]);

  start_tick = uptime();
  sleep(160);
  end_tick = uptime();

  for(k = 0; k < 4; k++) kill(g1[k]);
  for(k = 0; k < 2; k++) kill(g2[k]);
  for(k = 0; k < 6; k++) wait();

  n = getschedtrace(evbuf, SCHED_TRACE_SIZE);

  printf(1, "Sample dispatch sequence (first 24 Q2 test dispatches in [%d..%d]):\n  ",
         start_tick, end_tick);
  int shown = 0;
  for(i = 0; i < n; i++){
    struct sched_event *e = &evbuf[i];
    if(e->tick < (uint)start_tick || e->tick >= (uint)end_tick)
      continue;
    if(e->type != SCHED_EVENT_DISPATCH || e->q_from != 2)
      continue;

    int grp = 0, idx = -1;
    for(k = 0; k < 4; k++){
      if(e->pid == g1[k]){ grp = 1; idx = k; break; }
    }
    if(grp == 0){
      for(k = 0; k < 2; k++){
        if(e->pid == g2[k]){ grp = 2; idx = k; break; }
      }
    }
    if(grp == 0)
      continue;

    if(grp == 1) c_g1[idx]++;
    else c_g2[idx]++;

    if(prev_grp != 0 && prev_grp == grp)
      alt_ok = 0;
    prev_grp = grp;

    if(shown < 24){
      printf(1, "G%dP%d ", grp, idx + 1);
      shown++;
      if(shown == 12)
        printf(1, "\n  ");
    }
  }
  printf(1, "\n");

  int sum_g1 = c_g1[0] + c_g1[1] + c_g1[2] + c_g1[3];
  int sum_g2 = c_g2[0] + c_g2[1];
  int total = sum_g1 + sum_g2;

  printf(1, "\nCPU Share Table (total Q2 dispatches = %d):\n", total);
  printf(1, "  Group 1 (Jack of Hearts, 4 procs): %d ticks (", sum_g1);
  print_pct(sum_g1, total);
  printf(1, ", theoretical 50.00%%)\n");
  for(k = 0; k < 4; k++){
    printf(1, "    G1P%d (PID %d): %d ticks (", k + 1, g1[k], c_g1[k]);
    print_pct(c_g1[k], total);
    printf(1, ", theoretical 12.50%%)\n");
  }
  printf(1, "  Group 2 (Only Raw Records, 2 procs): %d ticks (", sum_g2);
  print_pct(sum_g2, total);
  printf(1, ", theoretical 50.00%%)\n");
  for(k = 0; k < 2; k++){
    printf(1, "    G2P%d (PID %d): %d ticks (", k + 1, g2[k], c_g2[k]);
    print_pct(c_g2[k], total);
    printf(1, ", theoretical 25.00%%)\n");
  }

  check(total >= 120, "collected >= 120 ticks of Q2 test execution");
  check(alt_ok, "strict group-level Round Robin alternation (G1 <-> G2)");
  int g1_pct = (sum_g1 * 100) / total;
  int g2_pct = (sum_g2 * 100) / total;
  check(g1_pct >= 47 && g1_pct <= 53 && g2_pct >= 47 && g2_pct <= 53,
        "Group 1 and Group 2 each receive ~50% CPU share");

  // Check intra-group fairness (max-min diff <= 2 ticks)
  int min1 = c_g1[0], max1 = c_g1[0];
  for(k = 1; k < 4; k++){
    if(c_g1[k] < min1) min1 = c_g1[k];
    if(c_g1[k] > max1) max1 = c_g1[k];
  }
  check(max1 - min1 <= 2, "Group 1 members receive equal intra-group RR share (~12.5% each)");
  int diff2 = c_g2[0] - c_g2[1];
  if(diff2 < 0) diff2 = -diff2;
  check(diff2 <= 2, "Group 2 members receive equal intra-group RR share (~25.0% each)");
}

static void
test_business_is_closed(void)
{
  int g1[2], g2[2];
  int start_tick, sleep_start, wake_tick, end_tick;
  int n, i, k;
  int p1_g1 = 0, p1_g2 = 0;
  int p2_g1 = 0, p2_g2 = 0;
  int p3_g1 = 0, p3_g2 = 0;

  printf(1, "\n=== Mission 04 - Test 2: Business Is Closed (G2 sleeps mid-run) ===\n");

  setqueue(getpid(), 0);
  setpriority(getpid(), 0);

  start_tick = uptime();
  sleep_start = start_tick + 40;
  wake_tick = sleep_start + 50;

  for(k = 0; k < 2; k++){
    g1[k] = fork();
    if(g1[k] == 0){
      for(;;) ;
    }
    setqueue(g1[k], 2);
    setgroup(g1[k], 1);
  }

  for(k = 0; k < 2; k++){
    g2[k] = fork();
    if(g2[k] == 0){
      while(uptime() < sleep_start) ;
      int rem = wake_tick - uptime();
      if(rem > 0)
        sleep(rem);
      for(;;) ;
    }
    setqueue(g2[k], 2);
    setgroup(g2[k], 2);
  }

  printf(1, "G1 (active always): PIDs %d, %d | G2 (sleeps [%d..%d]): PIDs %d, %d\n",
         g1[0], g1[1], sleep_start, wake_tick, g2[0], g2[1]);

  sleep(135);
  end_tick = uptime();

  for(k = 0; k < 2; k++) kill(g1[k]);
  for(k = 0; k < 2; k++) kill(g2[k]);
  for(k = 0; k < 4; k++) wait();

  // Inner phase windows with small margins around transition ticks
  int ph1_lo = start_tick + 2, ph1_hi = sleep_start - 2;
  int ph2_lo = sleep_start + 4, ph2_hi = wake_tick - 2;
  int ph3_lo = wake_tick + 3, ph3_hi = end_tick - 2;

  n = getschedtrace(evbuf, SCHED_TRACE_SIZE);
  for(i = 0; i < n; i++){
    struct sched_event *e = &evbuf[i];
    if(e->type != SCHED_EVENT_DISPATCH || e->q_from != 2)
      continue;
    int grp = 0;
    if(e->pid == g1[0] || e->pid == g1[1]) grp = 1;
    else if(e->pid == g2[0] || e->pid == g2[1]) grp = 2;
    if(grp == 0)
      continue;

    int t = (int)e->tick;
    if(t >= ph1_lo && t < ph1_hi){
      if(grp == 1) p1_g1++; else p1_g2++;
    } else if(t >= ph2_lo && t < ph2_hi){
      if(grp == 1) p2_g1++; else p2_g2++;
    } else if(t >= ph3_lo && t < ph3_hi){
      if(grp == 1) p3_g1++; else p3_g2++;
    }
  }

  printf(1, "Phase 1 (both active [%d..%d]): G1=%d (", ph1_lo, ph1_hi, p1_g1);
  print_pct(p1_g1, p1_g1 + p1_g2);
  printf(1, "), G2=%d (", p1_g2);
  print_pct(p1_g2, p1_g1 + p1_g2);
  printf(1, ")\n");

  printf(1, "Phase 2 (G2 sleeping [%d..%d]): G1=%d (", ph2_lo, ph2_hi, p2_g1);
  print_pct(p2_g1, p2_g1 + p2_g2);
  printf(1, "), G2=%d (", p2_g2);
  print_pct(p2_g2, p2_g1 + p2_g2);
  printf(1, ")\n");

  printf(1, "Phase 3 (G2 awake    [%d..%d]): G1=%d (", ph3_lo, ph3_hi, p3_g1);
  print_pct(p3_g1, p3_g1 + p3_g2);
  printf(1, "), G2=%d (", p3_g2);
  print_pct(p3_g2, p3_g1 + p3_g2);
  printf(1, ")\n");

  check(p1_g1 > 10 && p1_g2 > 10, "Phase 1: both groups share Q2 fairly");
  check(p2_g2 == 0 && p2_g1 >= (ph2_hi - ph2_lo) - 4,
        "Phase 2: sleeping G2 skipped with no wasted CPU turns; G1 uses 100% of Q2");
  int p3_tot = p3_g1 + p3_g2;
  int p3_g1_pct = (p3_tot > 0) ? (p3_g1 * 100) / p3_tot : 0;
  check(p3_g1 > 10 && p3_g2 > 10 && p3_g1_pct >= 44 && p3_g1_pct <= 56,
        "Phase 3: fair ~50/50 group RR resumes immediately after G2 wakes up");
}

int
main(void)
{
  test_fair_business();
  test_business_is_closed();
  printf(1, "\n=== Mission 04: ALL TESTS PASSED ===\n");
  exit();
}
