#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

#define DEFAULT_PRINT_EVENTS 128

static struct sched_event events_buf[SCHED_TRACE_SIZE];

int
main(int argc, char *argv[])
{
  int max_ev = DEFAULT_PRINT_EVENTS;
  int n, i;

  if(argc > 1){
    max_ev = atoi(argv[1]);
    if(max_ev <= 0)
      max_ev = DEFAULT_PRINT_EVENTS;
    if(max_ev > SCHED_TRACE_SIZE)
      max_ev = SCHED_TRACE_SIZE;
  }

  n = getschedtrace(events_buf, max_ev);
  if(n < 0){
    printf(2, "schedtrace: getschedtrace failed\n");
    exit();
  }

  printf(1, "==========================================\n");
  printf(1, "  VICE OS - SCHEDULER LOG (%d events)\n", n);
  printf(1, "==========================================\n");

  for(i = 0; i < n; i++){
    struct sched_event *e = &events_buf[i];
    if(e->type == SCHED_EVENT_DISPATCH){
      printf(1, "[%d] PID %d | DISPATCH | Q%d\n", e->tick, e->pid, e->q_from);
    } else if(e->type == SCHED_EVENT_AGING){
      printf(1, "[%d] PID %d | AGING | Q%d -> Q%d\n", e->tick, e->pid, e->q_from, e->q_to);
    } else if(e->type == SCHED_EVENT_BOOST_START){
      printf(1, "[%d] PID %d | BOOST_START | Q%d -> Q%d\n", e->tick, e->pid, e->q_from, e->q_to);
    } else if(e->type == SCHED_EVENT_BOOST_END){
      printf(1, "[%d] PID %d | BOOST_END | Q%d -> Q%d\n", e->tick, e->pid, e->q_from, e->q_to);
    }
  }

  exit();
}
