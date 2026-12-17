#include "types.h"
#include "x86.h"
#include "defs.h"
#include "date.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"
#include "sched.h"

int
sys_fork(void)
{
  return fork();
}

int
sys_exit(void)
{
  exit();
  return 0;  // not reached
}

int
sys_wait(void)
{
  return wait();
}

int
sys_kill(void)
{
  int pid;

  if(argint(0, &pid) < 0)
    return -1;
  return kill(pid);
}

int
sys_getpid(void)
{
  return myproc()->pid;
}

int
sys_sbrk(void)
{
  int addr;
  int n;

  if(argint(0, &n) < 0)
    return -1;
  addr = myproc()->sz;
  if(growproc(n) < 0)
    return -1;
  return addr;
}

int
sys_sleep(void)
{
  int n;
  uint ticks0;

  if(argint(0, &n) < 0)
    return -1;
  acquire(&tickslock);
  ticks0 = ticks;
  myproc()->wakeup_tick = ticks0 + n;
  while(ticks - ticks0 < n){
    if(myproc()->killed){
      myproc()->wakeup_tick = 0;
      release(&tickslock);
      return -1;
    }
    sleep(&ticks, &tickslock);
  }
  myproc()->wakeup_tick = 0;
  release(&tickslock);
  return 0;
}

// return how many clock tick interrupts have occurred
// since start.
int
sys_uptime(void)
{
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}

int
sys_setqueue(void)
{
  int pid, queue;
  if(argint(0, &pid) < 0 || argint(1, &queue) < 0)
    return -1;
  return setqueue(pid, queue);
}

int
sys_setpriority(void)
{
  int pid, priority;
  if(argint(0, &pid) < 0 || argint(1, &priority) < 0)
    return -1;
  return setpriority(pid, priority);
}

int
sys_setweight(void)
{
  int pid, weight;
  if(argint(0, &pid) < 0 || argint(1, &weight) < 0)
    return -1;
  return setweight(pid, weight);
}

int
sys_setgroup(void)
{
  int pid, group_id;
  if(argint(0, &pid) < 0 || argint(1, &group_id) < 0)
    return -1;
  return setgroup(pid, group_id);
}

int
sys_settickets(void)
{
  int pid, tickets;
  if(argint(0, &pid) < 0 || argint(1, &tickets) < 0)
    return -1;
  return settickets(pid, tickets);
}

int
sys_getschedinfo(void)
{
  int pid;
  struct sched_info *info;
  if(argint(0, &pid) < 0)
    return -1;
  if(argptr(1, (char**)&info, sizeof(struct sched_info)) < 0)
    return -1;
  return getschedinfo(pid, info);
}

int
sys_getschedtrace(void)
{
  struct sched_event *events;
  int max_events;
  int req_events;

  if(argint(1, &max_events) < 0)
    return -1;
  if(max_events < 0)
    return -1;
  req_events = max_events;
  if(req_events > SCHED_TRACE_SIZE)
    req_events = SCHED_TRACE_SIZE;
  if(argptr(0, (char**)&events, req_events * sizeof(struct sched_event)) < 0)
    return -1;
  if(events == 0)
    return -1;
  if(req_events == 0)
    return 0;
  return getschedtrace(events, req_events);
}
