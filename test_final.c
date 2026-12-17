// Final Mission — The Last Audit (Section 4.14)
// Runs all 3 scenarios for >= 600 ticks with fresh processes and identical initial conditions.
// Compile with: make VICEOS_VERSION=1|2|3 CPUS=1
#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

static struct sched_event evbuf[SCHED_TRACE_SIZE];

#define AUDIT_TICKS 620

static void
run_scenario(const char *title, int victim_q, int victim_prio, int blocker_prio)
{
  int blocker, victim;
  int start_tick, end_tick;
  int n, i;
  int blocker_disp = 0, victim_disp = 0;
  int aging_cnt = 0, boost_start_cnt = 0, boost_end_cnt = 0;
  int prev_boost_tick = -1;

  printf(1, "\n====================================================\n");
  printf(1, "ViceOS %d.0 | %s\n", VICEOS_VERSION, title);
  printf(1, "  Blocker: Q0, prio=%d | Victim: Q%d, prio=%d | Window: %d ticks\n",
         blocker_prio, victim_q, victim_prio, AUDIT_TICKS);
  printf(1, "====================================================\n");

  // Parent at Q0 prio 0 for clean atomic setup
  setqueue(getpid(), 0);
  setpriority(getpid(), 0);

  blocker = fork();
  if(blocker == 0){
    for(;;) ;
  }
  setqueue(blocker, 0);
  setpriority(blocker, blocker_prio);

  victim = fork();
  if(victim == 0){
    for(;;) ;
  }
  setqueue(victim, victim_q);
  setpriority(victim, victim_prio);

  start_tick = uptime();
  sleep(AUDIT_TICKS);
  end_tick = uptime();

  kill(blocker);
  kill(victim);
  wait();
  wait();

  n = getschedtrace(evbuf, SCHED_TRACE_SIZE);
  int shown = 0;
  printf(1, "Window: [%d .. %d] (elapsed=%d ticks), Blocker PID=%d, Victim PID=%d\n",
         start_tick, end_tick, end_tick - start_tick, blocker, victim);
  printf(1, "Key events (Aging / Boost / first victim dispatches):\n");

  for(i = 0; i < n; i++){
    struct sched_event *e = &evbuf[i];
    if(e->tick < (uint)start_tick || e->tick >= (uint)end_tick)
      continue;

    if(e->pid == blocker && e->type == SCHED_EVENT_DISPATCH){
      blocker_disp++;
    } else if(e->pid == victim){
      if(e->type == SCHED_EVENT_DISPATCH){
        victim_disp++;
        if(shown < 12){
          printf(1, "  [%d] PID %d | DISPATCH | Q%d\n", e->tick, e->pid, e->q_from);
          shown++;
        }
      } else if(e->type == SCHED_EVENT_AGING){
        aging_cnt++;
        printf(1, "  [%d] PID %d | AGING | Q%d -> Q%d\n", e->tick, e->pid, e->q_from, e->q_to);
      } else if(e->type == SCHED_EVENT_BOOST_START){
        boost_start_cnt++;
        if(prev_boost_tick >= 0){
          printf(1, "  [%d] PID %d | BOOST_START | Q%d -> Q%d (interval=%d ticks)\n",
                 e->tick, e->pid, e->q_from, e->q_to, (int)e->tick - prev_boost_tick);
        } else {
          printf(1, "  [%d] PID %d | BOOST_START | Q%d -> Q%d\n",
                 e->tick, e->pid, e->q_from, e->q_to);
        }
        prev_boost_tick = (int)e->tick;
      } else if(e->type == SCHED_EVENT_BOOST_END){
        boost_end_cnt++;
        printf(1, "  [%d] PID %d | BOOST_END | Q%d -> Q%d\n", e->tick, e->pid, e->q_from, e->q_to);
      }
    }
  }

  printf(1, "Stats: Blocker dispatches=%d, Victim dispatches=%d, Aging=%d, Boost=%d/%d\n",
         blocker_disp, victim_disp, aging_cnt, boost_start_cnt, boost_end_cnt);
}

int
main(void)
{
  printf(1, "=== Final Mission: The Last Audit (VICEOS_VERSION=%d, AGING=%d, BOOST=%d) ===\n",
         VICEOS_VERSION, AGING_THRESHOLD, BOOST_THRESHOLD);

  // Scenario 1: A Fair Second Chance
  // Victim in Q3 with prio=2 (equal to blocker in Q0 with prio=2)
  run_scenario("Scenario 1: A Fair Second Chance", 3, 2, 2);

  // Scenario 2: Still Not Important Enough
  // Victim in Q3 with prio=5 (lower priority than blocker in Q0 with prio=1)
  run_scenario("Scenario 2: Still Not Important Enough", 3, 5, 1);

  // Scenario 3: The Forgotten One
  // Victim in Q0 with prio=5 alongside blocker in Q0 with prio=1
  run_scenario("Scenario 3: The Forgotten One", 0, 5, 1);

  exit();
}
