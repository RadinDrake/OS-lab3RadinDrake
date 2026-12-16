// Mission 01: Kernel Scheduler Trace (4096-entry Circular Buffer)
#include "types.h"
#include "defs.h"
#include "param.h"
#include "spinlock.h"
#include "sched.h"

static struct {
  struct spinlock lock;
  struct sched_event buf[SCHED_TRACE_SIZE];
  uint head;     // Next slot to write
  uint count;    // Current number of stored events (<= SCHED_TRACE_SIZE)
  uint total;    // Total events logged since boot (for diagnostics)
} schedtrace_state;

void
schedlog_init(void)
{
  initlock(&schedtrace_state.lock, "schedlog");
  schedtrace_state.head = 0;
  schedtrace_state.count = 0;
  schedtrace_state.total = 0;
}

// Record a scheduler event (DISPATCH, AGING, BOOST_START, BOOST_END).
// Safe to call with ptable.lock held (lock order: tickslock -> ptable.lock -> schedlog).
void
sched_log(int pid, int type, int q_from, int q_to)
{
  struct sched_event *ev;

  acquire(&schedtrace_state.lock);
  ev = &schedtrace_state.buf[schedtrace_state.head];
  ev->tick = ticks;
  ev->pid = pid;
  ev->type = type;
  ev->q_from = q_from;
  ev->q_to = q_to;

  schedtrace_state.head = (schedtrace_state.head + 1) % SCHED_TRACE_SIZE;
  if(schedtrace_state.count < SCHED_TRACE_SIZE)
    schedtrace_state.count++;
  schedtrace_state.total++;
  release(&schedtrace_state.lock);
}

// Copy up to max_events of the most recent events into `events`,
// ordered from oldest to newest, without deleting stored events.
int
getschedtrace(struct sched_event *events, int max_events)
{
  int n, i;
  uint start, idx;

  if(events == 0 || max_events < 0)
    return -1;
  if(max_events == 0)
    return 0;

  acquire(&schedtrace_state.lock);
  n = (int)schedtrace_state.count;
  if(max_events < n)
    n = max_events;

  start = (schedtrace_state.head + SCHED_TRACE_SIZE - (uint)n) % SCHED_TRACE_SIZE;
  for(i = 0; i < n; i++){
    idx = (start + (uint)i) % SCHED_TRACE_SIZE;
    events[i] = schedtrace_state.buf[idx];
  }
  release(&schedtrace_state.lock);

  return n;
}
