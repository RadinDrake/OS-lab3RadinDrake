#ifndef VICEOS_SCHED_H
#define VICEOS_SCHED_H

// Queue and scheduling attribute bounds/defaults
#define NUM_QUEUES        4
#define MIN_QUEUE         0
#define MAX_QUEUE         3
#define DEFAULT_QUEUE     2

#define MIN_PRIORITY      0
#define MAX_PRIORITY      9
#define DEFAULT_PRIORITY  5

#define MIN_WEIGHT        1
#define MAX_WEIGHT        4
#define DEFAULT_WEIGHT    1
#define WRR_BASE_QUANTUM  2

#define MIN_GROUP         0
#define MAX_GROUP         7
#define NUM_GROUPS        8
#define DEFAULT_GROUP     0

#define MIN_TICKETS       1
#define MAX_TICKETS       100
#define DEFAULT_TICKETS   10

// Aging & Temporary Priority Boost thresholds (ticks)
#define AGING_THRESHOLD   100
#define BOOST_THRESHOLD   250

// ViceOS Version:
// 1 = ViceOS 1.0 (Aging OFF, Boost OFF)
// 2 = ViceOS 2.0 (Aging ON,  Boost OFF)
// 3 = ViceOS 3.0 (Aging ON,  Boost ON)
#ifndef VICEOS_VERSION
#define VICEOS_VERSION    3
#endif
#define AGING_ENABLED     (VICEOS_VERSION >= 2)
#define BOOST_ENABLED     (VICEOS_VERSION >= 3)

// Scheduler trace ring buffer capacity
#define SCHED_TRACE_SIZE  4096

// Scheduler trace event types
#define SCHED_EVENT_DISPATCH    0
#define SCHED_EVENT_AGING       1
#define SCHED_EVENT_BOOST_START 2
#define SCHED_EVENT_BOOST_END   3

// User/kernel shared process scheduling info
struct sched_info {
  int queue;
  int priority;
  int weight;
  int group_id;
  int tickets;
};

// User/kernel shared scheduler trace event
struct sched_event {
  uint tick;
  int pid;
  int type;
  int q_from;
  int q_to;
};

#endif // VICEOS_SCHED_H
