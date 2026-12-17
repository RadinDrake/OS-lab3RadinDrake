// Mission 01 Test: Scheduler Trace & 4096-entry Circular Buffer
// Verifies:
// 1. Argument validation (negative count, null pointer, zero count)
// 2. Non-destructive reads, chronological order, and most-recent-N slicing
// 3. Multi-queue DISPATCH event recording (Q0, Q1, Q2, Q3)
// 4. Circular buffer wrap-around after exceeding 4096 events
#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

static struct sched_event buf_a[SCHED_TRACE_SIZE];
static struct sched_event buf_b[SCHED_TRACE_SIZE];
static struct sched_event tail_buf[16];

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
burn_short(void)
{
  volatile uint x = 0;
  int i;
  for(i = 0; i < 500000; i++)
    x += i;
}

static void
test_args_and_non_destructive(void)
{
  int n1, n2, nt, i;
  int ordered = 1;
  int tail_match = 1;

  printf(1, "\n--- Test 1: Validation, Ordering & Non-Destructive Reads ---\n");
  check(getschedtrace(buf_a, -1) == -1, "getschedtrace rejects negative max_events");
  check(getschedtrace((struct sched_event*)0, 10) == -1, "getschedtrace rejects NULL buffer");
  check(getschedtrace(buf_a, 0) == 0, "getschedtrace(buf, 0) returns 0");

  // Run parent at Q0 prio 0 so no other process logs events between two reads
  setqueue(getpid(), 0);
  setpriority(getpid(), 0);

  n1 = getschedtrace(buf_a, SCHED_TRACE_SIZE);
  n2 = getschedtrace(buf_b, SCHED_TRACE_SIZE);
  check(n1 > 0 && n1 <= SCHED_TRACE_SIZE, "getschedtrace returns positive event count");
  check(n2 >= n1, "second read retains all prior events (non-destructive)");

  int prefix_match = 1;
  for(i = 0; i < n1; i++){
    if(buf_a[i].tick != buf_b[i].tick || buf_a[i].pid != buf_b[i].pid ||
       buf_a[i].type != buf_b[i].type || buf_a[i].q_from != buf_b[i].q_from ||
       buf_a[i].q_to != buf_b[i].q_to){
      prefix_match = 0;
      break;
    }
  }
  check(prefix_match, "all previously read events remain intact in buffer");

  for(i = 1; i < n2; i++){
    if(buf_b[i].tick < buf_b[i - 1].tick){
      ordered = 0;
      break;
    }
  }
  check(ordered, "events are ordered oldest-to-newest by tick");

  // Verify requesting fewer events returns the MOST RECENT ones in oldest-to-newest order
  if(n2 >= 10){
    nt = getschedtrace(tail_buf, 10);
    n1 = getschedtrace(buf_a, SCHED_TRACE_SIZE);
    check(nt == 10, "getschedtrace(tail_buf, 10) returns 10 events");
    // tail_buf must match a contiguous 10-event slice at the end of buf_a
    // (allowing at most 1-2 extra DISPATCH events if a timer tick fired between calls)
    int found_slice = 0;
    int start_off = n1 - 10;
    for(; start_off >= 0 && start_off >= n1 - 14; start_off--){
      tail_match = 1;
      for(i = 0; i < 10; i++){
        struct sched_event *e1 = &buf_a[start_off + i];
        struct sched_event *e2 = &tail_buf[i];
        if(e1->tick != e2->tick || e1->pid != e2->pid ||
           e1->type != e2->type || e1->q_from != e2->q_from ||
           e1->q_to != e2->q_to){
          tail_match = 0;
          break;
        }
      }
      if(tail_match){
        found_slice = 1;
        break;
      }
    }
    check(found_slice, "smaller max_events returns the exact most-recent N events");
  }
}

static void
test_multi_queue_dispatch_logging(void)
{
  int pids[4];
  int seen[4] = {0, 0, 0, 0};
  int start_tick, end_tick;
  int q, n, i;

  printf(1, "\n--- Test 2: Multi-Queue DISPATCH Recording (Q0..Q3) ---\n");
  setqueue(getpid(), 0);
  setpriority(getpid(), 0);

  start_tick = uptime();
  for(q = 0; q < 4; q++){
    pids[q] = fork();
    if(pids[q] == 0){
      burn_short();
      exit();
    }
    setqueue(pids[q], q);
    if(q == 0)
      setpriority(pids[q], 2);
  }

  for(q = 0; q < 4; q++)
    wait();
  end_tick = uptime();

  n = getschedtrace(buf_a, SCHED_TRACE_SIZE);
  for(i = 0; i < n; i++){
    struct sched_event *e = &buf_a[i];
    if(e->tick < (uint)start_tick || e->tick > (uint)end_tick)
      continue;
    if(e->type != SCHED_EVENT_DISPATCH)
      continue;
    for(q = 0; q < 4; q++){
      if(e->pid == pids[q] && e->q_from == q)
        seen[q]++;
    }
  }

  printf(1, "  Recorded DISPATCH counts: Q0(pid %d)=%d, Q1(pid %d)=%d, Q2(pid %d)=%d, Q3(pid %d)=%d\n",
         pids[0], seen[0], pids[1], seen[1], pids[2], seen[2], pids[3], seen[3]);
  check(seen[0] > 0 && seen[1] > 0 && seen[2] > 0 && seen[3] > 0,
        "DISPATCH events recorded accurately for all 4 queues (Q0..Q3)");
}

static void
test_circular_buffer_wraparound(void)
{
  int p2c[2], c2p[2];
  int c1, c2;
  int n_before, n_after, i;
  uint first_tick_before;
  int first_pid_before;
  int rounds = 2300; // 2300 * 2 = 4600+ context switches > 4096 capacity
  int ordered = 1;
  int pingpong_events = 0;

  printf(1, "\n--- Test 3: 4096-Entry Circular Buffer Wrap-Around ---\n");
  setqueue(getpid(), 0);
  setpriority(getpid(), 0);

  n_before = getschedtrace(buf_a, SCHED_TRACE_SIZE);
  first_tick_before = buf_a[0].tick;
  first_pid_before = buf_a[0].pid;
  printf(1, "  Before burst: count=%d, oldest=[%d] PID %d\n",
         n_before, first_tick_before, first_pid_before);

  pipe(p2c);
  pipe(c2p);

  c1 = fork();
  if(c1 == 0){
    char ch = 'A';
    int r;
    close(p2c[0]);
    close(c2p[1]);
    for(r = 0; r < rounds; r++){
      write(p2c[1], &ch, 1);
      read(c2p[0], &ch, 1);
    }
    close(p2c[1]);
    close(c2p[0]);
    exit();
  }
  setqueue(c1, 2);

  c2 = fork();
  if(c2 == 0){
    char ch;
    int r;
    close(p2c[1]);
    close(c2p[0]);
    for(r = 0; r < rounds; r++){
      read(p2c[0], &ch, 1);
      write(c2p[1], &ch, 1);
    }
    close(p2c[0]);
    close(c2p[1]);
    exit();
  }
  setqueue(c2, 2);

  close(p2c[0]); close(p2c[1]);
  close(c2p[0]); close(c2p[1]);

  wait();
  wait();

  n_after = getschedtrace(buf_a, SCHED_TRACE_SIZE);
  printf(1, "  After %d-round ping-pong (c1=%d, c2=%d): count=%d, oldest=[%d] PID %d, newest=[%d] PID %d\n",
         rounds, c1, c2, n_after,
         buf_a[0].tick, buf_a[0].pid,
         buf_a[n_after - 1].tick, buf_a[n_after - 1].pid);

  check(n_after == SCHED_TRACE_SIZE, "ring buffer fills to exact capacity (4096)");
  check(buf_a[0].pid != first_pid_before || buf_a[0].tick > first_tick_before,
        "oldest events were overwritten after exceeding 4096 events");

  for(i = 0; i < n_after; i++){
    if(i > 0 && buf_a[i].tick < buf_a[i - 1].tick)
      ordered = 0;
    if(buf_a[i].type == SCHED_EVENT_DISPATCH &&
       (buf_a[i].pid == c1 || buf_a[i].pid == c2))
      pingpong_events++;
  }
  check(ordered, "wrapped ring buffer maintains oldest-to-newest ordering");
  check(pingpong_events > 3500, "ring buffer holds recent ping-pong dispatch events");

  // Confirm read after wrap is still non-destructive
  int n_repeat = getschedtrace(buf_b, SCHED_TRACE_SIZE);
  check(n_repeat == SCHED_TRACE_SIZE,
        "ring buffer remains full (non-destructive) on repeated read after wrap-around");
}

int
main(void)
{
  printf(1, "=== Mission 01: Scheduler Trace Test ===\n");
  test_args_and_non_destructive();
  test_multi_queue_dispatch_logging();
  test_circular_buffer_wraparound();
  printf(1, "\n=== Mission 01: ALL TESTS PASSED ===\n");
  exit();
}
