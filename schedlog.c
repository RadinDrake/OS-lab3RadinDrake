// Temporary minimal scheduler trace implementation (Mission 01 interface)
// Kept in a separate file so Person 2 can replace it cleanly with their Mission 01 code.

#include "types.h"
#include "defs.h"
#include "param.h"
#include "spinlock.h"
#include "sched.h"

static struct {
  struct spinlock lock;
  struct sched_event buf[SCHED_TRACE_SIZE];
  uint head;
  uint count;
} schedtrace_state;

void
schedlog_init(void)
{
  initlock(&schedtrace_state.lock, "schedlog");
  schedtrace_state.head = 0;
  schedtrace_state.count = 0;
}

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
  release(&schedtrace_state.lock);
}

int
getschedtrace(struct sched_event *events, int max_events)
{
  int n, i;
  uint start, idx;

  if(max_events <= 0 || events == 0)
    return 0;

  acquire(&schedtrace_state.lock);
  n = (int)schedtrace_state.count;
  if(max_events < n)
    n = max_events;

  start = (schedtrace_state.head + SCHED_TRACE_SIZE - n) % SCHED_TRACE_SIZE;
  for(i = 0; i < n; i++){
    idx = (start + i) % SCHED_TRACE_SIZE;
    events[i] = schedtrace_state.buf[idx];
  }
  release(&schedtrace_state.lock);

  return n;
}
