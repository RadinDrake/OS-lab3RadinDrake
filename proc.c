#include "types.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "x86.h"
#include "proc.h"
#include "spinlock.h"
#include "sched.h"

struct {
  struct spinlock lock;
  struct proc proc[NPROC];
} ptable;

#ifndef LOTTERY_SEED
#define LOTTERY_SEED 0
#endif

static uint lottery_state = 0;

static inline uint
rdtsc_lo(void)
{
  uint lo, hi;
  asm volatile("rdtsc" : "=a" (lo), "=d" (hi));
  return lo;
}

static uint
lottery_rand(void)
{
  uint x = lottery_state;

  if(x == 0){
    x = LOTTERY_SEED;
    if(x == 0)
      x = rdtsc_lo() ^ (ticks * 2654435761U);
    if(x == 0)
      x = 0x2545F491;
    cprintf("lottery: seed = 0x%x\n", x);
  }
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  lottery_state = x;
  return x;
}

static struct proc *initproc;

int nextpid = 1;
static uint next_rr_order = 1;
static int q2_last_group = MAX_GROUP;
extern void forkret(void);
extern void trapret(void);

static void wakeup1(void *chan);
static void end_boost_locked(struct proc *p);

void
pinit(void)
{
  initlock(&ptable.lock, "ptable");
  schedlog_init();
}

// Must be called with interrupts disabled
int
cpuid() {
  return mycpu()-cpus;
}

// Must be called with interrupts disabled to avoid the caller being
// rescheduled between reading lapicid and running through the loop.
struct cpu*
mycpu(void)
{
  int apicid, i;
  
  if(readeflags()&FL_IF)
    panic("mycpu called with interrupts enabled\n");
  
  apicid = lapicid();
  // APIC IDs are not guaranteed to be contiguous. Maybe we should have
  // a reverse map, or reserve a register to store &cpus[i].
  for (i = 0; i < ncpu; ++i) {
    if (cpus[i].apicid == apicid)
      return &cpus[i];
  }
  panic("unknown apicid\n");
}

// Disable interrupts so that we are not rescheduled
// while reading proc from the cpu structure
struct proc*
myproc(void) {
  struct cpu *c;
  struct proc *p;
  pushcli();
  c = mycpu();
  p = c->proc;
  popcli();
  return p;
}

//PAGEBREAK: 32
// Look in the process table for an UNUSED proc.
// If found, change state to EMBRYO and initialize
// state required to run in the kernel.
// Otherwise return 0.
static struct proc*
allocproc(void)
{
  struct proc *p;
  char *sp;

  acquire(&ptable.lock);

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++)
    if(p->state == UNUSED)
      goto found;

  release(&ptable.lock);
  return 0;

found:
  p->state = EMBRYO;
  p->pid = nextpid++;

  // Initialize ViceOS scheduling attributes (Mission 00)
  p->queue = DEFAULT_QUEUE;
  p->priority = DEFAULT_PRIORITY;
  p->weight = DEFAULT_WEIGHT;
  p->group_id = DEFAULT_GROUP;
  p->tickets = DEFAULT_TICKETS;
  p->is_sys = 0;
  p->quantum_rem = 0;
  p->rr_order = 0;
  p->wakeup_tick = 0;
  p->cpu_ticks = 0;
  p->queue_wait = 0;
  p->cont_wait = 0;
  p->boosted = 0;
  p->saved_queue = DEFAULT_QUEUE;
  p->boost_tick = 0;

  release(&ptable.lock);

  // Allocate kernel stack.
  if((p->kstack = kalloc()) == 0){
    p->state = UNUSED;
    return 0;
  }
  sp = p->kstack + KSTACKSIZE;

  // Leave room for trap frame.
  sp -= sizeof *p->tf;
  p->tf = (struct trapframe*)sp;

  // Set up new context to start executing at forkret,
  // which returns to trapret.
  sp -= 4;
  *(uint*)sp = (uint)trapret;

  sp -= sizeof *p->context;
  p->context = (struct context*)sp;
  memset(p->context, 0, sizeof *p->context);
  p->context->eip = (uint)forkret;

  return p;
}

//PAGEBREAK: 32
// Set up first user process.
void
userinit(void)
{
  struct proc *p;
  extern char _binary_initcode_start[], _binary_initcode_size[];

  p = allocproc();
  
  initproc = p;
  if((p->pgdir = setupkvm()) == 0)
    panic("userinit: out of memory?");
  inituvm(p->pgdir, _binary_initcode_start, (int)_binary_initcode_size);
  p->sz = PGSIZE;
  memset(p->tf, 0, sizeof(*p->tf));
  p->tf->cs = (SEG_UCODE << 3) | DPL_USER;
  p->tf->ds = (SEG_UDATA << 3) | DPL_USER;
  p->tf->es = p->tf->ds;
  p->tf->ss = p->tf->ds;
  p->tf->eflags = FL_IF;
  p->tf->esp = PGSIZE;
  p->tf->eip = 0;  // beginning of initcode.S

  safestrcpy(p->name, "initcode", sizeof(p->name));
  p->cwd = namei("/");

  // this assignment to p->state lets other cores
  // run this process. the acquire forces the above
  // writes to be visible, and the lock is also needed
  // because the assignment might not be atomic.
  acquire(&ptable.lock);

  p->queue = 0;
  p->priority = 0;
  p->is_sys = 1;
  p->rr_order = next_rr_order++;
  p->state = RUNNABLE;

  release(&ptable.lock);
}

// Grow current process's memory by n bytes.
// Return 0 on success, -1 on failure.
int
growproc(int n)
{
  uint sz;
  struct proc *curproc = myproc();

  sz = curproc->sz;
  if(n > 0){
    if((sz = allocuvm(curproc->pgdir, sz, sz + n)) == 0)
      return -1;
  } else if(n < 0){
    if((sz = deallocuvm(curproc->pgdir, sz, sz + n)) == 0)
      return -1;
  }
  curproc->sz = sz;
  switchuvm(curproc);
  return 0;
}

// Create a new process copying p as the parent.
// Sets up stack to return as if from system call.
// Caller must set state of returned proc to RUNNABLE.
int
fork(void)
{
  int i, pid;
  struct proc *np;
  struct proc *curproc = myproc();

  // Allocate process.
  if((np = allocproc()) == 0){
    return -1;
  }

  // Copy process state from proc.
  if((np->pgdir = copyuvm(curproc->pgdir, curproc->sz)) == 0){
    kfree(np->kstack);
    np->kstack = 0;
    np->state = UNUSED;
    return -1;
  }
  np->sz = curproc->sz;
  np->parent = curproc;
  *np->tf = *curproc->tf;

  // Clear %eax so that fork returns 0 in the child.
  np->tf->eax = 0;

  for(i = 0; i < NOFILE; i++)
    if(curproc->ofile[i])
      np->ofile[i] = filedup(curproc->ofile[i]);
  np->cwd = idup(curproc->cwd);

  safestrcpy(np->name, curproc->name, sizeof(curproc->name));

  pid = np->pid;

  acquire(&ptable.lock);

  // Inherit normal scheduling attributes from parent (not boost state or stats)
  np->queue = curproc->boosted ? curproc->saved_queue : curproc->queue;
  np->priority = curproc->priority;
  np->weight = curproc->weight;
  np->group_id = curproc->group_id;
  np->tickets = curproc->tickets;
  np->is_sys = curproc->is_sys;

  // Initialize statistics & wait counters independently
  np->quantum_rem = 0;
  np->wakeup_tick = 0;
  np->cpu_ticks = 0;
  np->queue_wait = 0;
  np->cont_wait = 0;
  np->boosted = 0;
  np->saved_queue = np->queue;
  np->boost_tick = 0;

  np->rr_order = next_rr_order++;
  np->state = RUNNABLE;

  release(&ptable.lock);

  return pid;
}

// Exit the current process.  Does not return.
// An exited process remains in the zombie state
// until its parent calls wait() to find out it exited.
void
exit(void)
{
  struct proc *curproc = myproc();
  struct proc *p;
  int fd;

  if(curproc == initproc)
    panic("init exiting");

  // Close all open files.
  for(fd = 0; fd < NOFILE; fd++){
    if(curproc->ofile[fd]){
      fileclose(curproc->ofile[fd]);
      curproc->ofile[fd] = 0;
    }
  }

  begin_op();
  iput(curproc->cwd);
  end_op();
  curproc->cwd = 0;

  acquire(&ptable.lock);

  // Parent might be sleeping in wait().
  wakeup1(curproc->parent);

  // Pass abandoned children to init.
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->parent == curproc){
      p->parent = initproc;
      if(p->state == ZOMBIE)
        wakeup1(initproc);
    }
  }

  // Jump into the scheduler, never to return.
  if(curproc->boosted)
    end_boost_locked(curproc);
  curproc->state = ZOMBIE;
  sched();
  panic("zombie exit");
}

// Wait for a child process to exit and return its pid.
// Return -1 if this process has no children.
int
wait(void)
{
  struct proc *p;
  int havekids, pid;
  struct proc *curproc = myproc();
  
  acquire(&ptable.lock);
  for(;;){
    // Scan through table looking for exited children.
    havekids = 0;
    for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
      if(p->parent != curproc)
        continue;
      havekids = 1;
      if(p->state == ZOMBIE){
        // Found one.
        pid = p->pid;
        kfree(p->kstack);
        p->kstack = 0;
        freevm(p->pgdir);
        p->pid = 0;
        p->parent = 0;
        p->name[0] = 0;
        p->killed = 0;
        p->state = UNUSED;
        release(&ptable.lock);
        return pid;
      }
    }

    // No point waiting if we don't have any children.
    if(!havekids || curproc->killed){
      release(&ptable.lock);
      return -1;
    }

    // Wait for children to exit.  (See wakeup1 call in proc_exit.)
    sleep(curproc, &ptable.lock);  //DOC: wait-sleep
  }
}

// Mission 09: End Temporary Priority Boost and restore saved normal queue.
// Caller must hold ptable.lock.
static void
end_boost_locked(struct proc *p)
{
  int from_q, to_q;

  if(!p->boosted)
    return;
  from_q = p->queue;
  to_q = p->saved_queue;
  p->boosted = 0;
  p->boost_tick = 0;
  p->queue = to_q;
  p->queue_wait = 0;
  p->cont_wait = 0;
  p->rr_order = next_rr_order++;
  sched_log(p->pid, SCHED_EVENT_BOOST_END, from_q, to_q);
}

// Per-queue picker helpers (called with ptable.lock held)

#if VICEOS_VERSION >= 3
// Mission 09: Pick boosted process first (FIFO by boost_tick, ascending PID on ties)
static struct proc*
pick_boosted(void)
{
  struct proc *p, *best = 0;
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->state != RUNNABLE || !p->boosted)
      continue;
    if(best == 0 ||
       p->boost_tick < best->boost_tick ||
       (p->boost_tick == best->boost_tick && p->pid < best->pid)){
      best = p;
    }
  }
  return best;
}
#endif

// Mission 02: Q0 — Priority Scheduling (smaller priority = higher, RR on ties)
static struct proc*
pick_q0(void)
{
  struct proc *p, *best = 0;
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->state != RUNNABLE || p->queue != 0 || p->boosted)
      continue;
    if(best == 0 ||
       p->priority < best->priority ||
       (p->priority == best->priority && p->rr_order < best->rr_order)){
      best = p;
    }
  }
  return best;
}

// Mission 03: Q1 — Weighted Round Robin (FIFO/RR by rr_order; quantum = 2 * weight)
static struct proc*
pick_q1(void)
{
  struct proc *p, *best = 0;
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->state != RUNNABLE || p->queue != 1 || p->boosted)
      continue;
    if(best == 0 || p->rr_order < best->rr_order)
      best = p;
  }
  return best;
}

// Mission 04: Q2 — Group Fair Scheduling (Two-stage: Group RR -> Intra-group RR)
static struct proc*
pick_q2(void)
{
  struct proc *p, *best;
  int step, g;

  for(step = 1; step <= NUM_GROUPS; step++){
    g = (q2_last_group + step) % NUM_GROUPS;
    best = 0;
    for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
      if(p->state != RUNNABLE || p->queue != 2 || p->boosted || p->group_id != g)
        continue;
      if(best == 0 || p->rr_order < best->rr_order)
        best = p;
    }
    if(best != 0){
      q2_last_group = g;
      return best;
    }
  }
  return 0;
}


struct proc*
pick_q3(void)
{
  struct proc *p;
  int total = 0, winner, counter = 0;

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++)
    if(p->state == RUNNABLE && p->queue == 3)
      total += p->tickets;
  if(total <= 0)
    return 0;

  winner = 1 + lottery_rand() % total;

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->state != RUNNABLE || p->queue != 3)
      continue;
    counter += p->tickets;
    if(winner <= counter)
      return p;
  }
  return 0;
}


static int
has_higher_queue_runnable(int q)
{
  struct proc *p;
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->state == RUNNABLE){
      if(p->boosted)
        return 1;
      if(p->queue < q)
        return 1;
    }
  }
  return 0;
}

// Called on every timer tick (from trap.c, after ticks++ and before wakeup(&ticks))
// to update waiting counters for RUNNABLE processes and apply Aging (Mission 08)
// and Temporary Priority Boost (Mission 09).
void
sched_wait_tick(void)
{
  struct proc *p;
#if VICEOS_VERSION >= 3
  struct proc *to_boost[NPROC];
  int nboost = 0;
  int i, j;
#endif

  acquire(&ptable.lock);
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->state != RUNNABLE)
      continue;
    if(p->boosted)
      continue;

    p->queue_wait++;
    p->cont_wait++;

#if VICEOS_VERSION >= 3
    // Boost has priority over Aging when both thresholds hold on the same tick
    if(p->cont_wait >= BOOST_THRESHOLD){
      to_boost[nboost++] = p;
      continue;
    }
#endif

#if VICEOS_VERSION >= 2
    if(p->queue > MIN_QUEUE && p->queue_wait >= AGING_THRESHOLD){
      int old_q = p->queue;
      p->queue = old_q - 1;
      p->saved_queue = p->queue;
      p->queue_wait = 0;
      p->rr_order = next_rr_order++;
      sched_log(p->pid, SCHED_EVENT_AGING, old_q, p->queue);
    }
#endif
  }

#if VICEOS_VERSION >= 3
  // Activate same-tick boosts in ascending PID order
  for(i = 1; i < nboost; i++){
    struct proc *key = to_boost[i];
    j = i - 1;
    while(j >= 0 && to_boost[j]->pid > key->pid){
      to_boost[j + 1] = to_boost[j];
      j--;
    }
    to_boost[j + 1] = key;
  }
  for(i = 0; i < nboost; i++){
    int old_q;
    p = to_boost[i];
    old_q = p->queue;
    p->saved_queue = old_q;
    p->queue = 0;
    p->boosted = 1;
    p->boost_tick = ticks;
    sched_log(p->pid, SCHED_EVENT_BOOST_START, old_q, 0);
  }
#endif

  release(&ptable.lock);
}

// Called from trap.c on timer tick while a process is RUNNING.
// Returns 1 if the running process should yield(), 0 to keep running.
int
sched_tick(void)
{
  struct proc *cur;
  int should_yield = 0;

  acquire(&ptable.lock);
  cur = myproc();
  if(cur == 0 || cur->state != RUNNING){
    release(&ptable.lock);
    return 0;
  }

  cur->cpu_ticks++;
  cur->quantum_rem--;

  if(cur->quantum_rem <= 0){
    should_yield = 1;
  } else if(cur->boosted || has_higher_queue_runnable(cur->queue)){
    should_yield = 1;
  }

  release(&ptable.lock);
  return should_yield;
}

//PAGEBREAK: 42
// Per-CPU process scheduler (Mission 06: Multilevel Strict Priority Q0->Q1->Q2->Q3).
void
scheduler(void)
{
  struct proc *p;
  struct cpu *c = mycpu();
  c->proc = 0;
  
  for(;;){
    // Enable interrupts on this processor.
    sti();

    acquire(&ptable.lock);
    p = 0;
#if VICEOS_VERSION >= 3
    p = pick_boosted();
#endif
    if(p == 0) p = pick_q0();
    if(p == 0) p = pick_q1();
    if(p == 0) p = pick_q2();
    if(p == 0) p = pick_q3();

    if(p != 0){
      // Compute time quantum for this turn
      if(p->queue == 1 && !p->boosted)
        p->quantum_rem = WRR_BASE_QUANTUM * p->weight;
      else
        p->quantum_rem = 1;

      // Reset waiting counters on dispatch
      p->queue_wait = 0;
      p->cont_wait = 0;

      // Log DISPATCH event
      sched_log(p->pid, SCHED_EVENT_DISPATCH, p->queue, p->queue);

      // Switch to chosen process.  It is the process's job
      // to release ptable.lock and then reacquire it
      // before jumping back to us.
      c->proc = p;
      switchuvm(p);
      p->state = RUNNING;

      swtch(&(c->scheduler), p->context);
      switchkvm();

      // Process is done running for now.
      // It should have changed its p->state before coming back.
      c->proc = 0;
    }
    release(&ptable.lock);

  }
}

// Enter scheduler.  Must hold only ptable.lock
// and have changed proc->state. Saves and restores
// intena because intena is a property of this
// kernel thread, not this CPU. It should
// be proc->intena and proc->ncli, but that would
// break in the few places where a lock is held but
// there's no process.
void
sched(void)
{
  int intena;
  struct proc *p = myproc();

  if(!holding(&ptable.lock))
    panic("sched ptable.lock");
  if(mycpu()->ncli != 1)
    panic("sched locks");
  if(p->state == RUNNING)
    panic("sched running");
  if(readeflags()&FL_IF)
    panic("sched interruptible");
  intena = mycpu()->intena;
  swtch(&p->context, mycpu()->scheduler);
  mycpu()->intena = intena;
}

// Give up the CPU for one scheduling round.
void
yield(void)
{
  struct proc *p = myproc();
  acquire(&ptable.lock);  //DOC: yieldlock
  if(p->boosted)
    end_boost_locked(p);
  p->state = RUNNABLE;
  p->quantum_rem = 0;
  p->rr_order = next_rr_order++;
  sched();
  release(&ptable.lock);
}

// A fork child's very first scheduling by scheduler()
// will swtch here.  "Return" to user space.
void
forkret(void)
{
  static int first = 1;
  // Still holding ptable.lock from scheduler.
  release(&ptable.lock);

  if (first) {
    // Some initialization functions must be run in the context
    // of a regular process (e.g., they call sleep), and thus cannot
    // be run from main().
    first = 0;
    iinit(ROOTDEV);
    initlog(ROOTDEV);
  }

  // Return to "caller", actually trapret (see allocproc).
}

// Atomically release lock and sleep on chan.
// Reacquires lock when awakened.
void
sleep(void *chan, struct spinlock *lk)
{
  struct proc *p = myproc();
  
  if(p == 0)
    panic("sleep");

  if(lk == 0)
    panic("sleep without lk");

  // Must acquire ptable.lock in order to
  // change p->state and then call sched.
  // Once we hold ptable.lock, we can be
  // guaranteed that we won't miss any wakeup
  // (wakeup runs with ptable.lock locked),
  // so it's okay to release lk.
  if(lk != &ptable.lock){  //DOC: sleeplock0
    acquire(&ptable.lock);  //DOC: sleeplock1
    release(lk);
  }
  // Go to sleep.
  if(p->boosted)
    end_boost_locked(p);
  p->chan = chan;
  p->state = SLEEPING;
  p->quantum_rem = 0;
  p->queue_wait = 0;
  p->cont_wait = 0;

  sched();

  // Tidy up.
  p->chan = 0;

  // Reacquire original lock.
  if(lk != &ptable.lock){  //DOC: sleeplock2
    release(&ptable.lock);
    acquire(lk);
  }
}

//PAGEBREAK!
// Wake up all processes sleeping on chan.
// The ptable lock must be held.
static void
wakeup1(void *chan)
{
  struct proc *p;

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++)
    if(p->state == SLEEPING && p->chan == chan){
      if(chan == &ticks && p->wakeup_tick > 0 && ticks < p->wakeup_tick)
        continue;
      p->state = RUNNABLE;
      p->rr_order = next_rr_order++;
    }
}

// Wake up all processes sleeping on chan.
void
wakeup(void *chan)
{
  acquire(&ptable.lock);
  wakeup1(chan);
  release(&ptable.lock);
}

// Kill the process with the given pid.
// Process won't exit until it returns
// to user space (see trap in trap.c).
int
kill(int pid)
{
  struct proc *p;

  acquire(&ptable.lock);
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->pid == pid){
      p->killed = 1;
      // Wake process from sleep if necessary.
      if(p->state == SLEEPING){
        p->state = RUNNABLE;
        p->rr_order = next_rr_order++;
      }
      release(&ptable.lock);
      return 0;
    }
  }
  release(&ptable.lock);
  return -1;
}

//PAGEBREAK: 36
// Print a process listing to console.  For debugging.
// Runs when user types ^P on console.
// No lock to avoid wedging a stuck machine further.
void
procdump(void)
{
  static char *states[] = {
  [UNUSED]    "unused",
  [EMBRYO]    "embryo",
  [SLEEPING]  "sleep ",
  [RUNNABLE]  "runble",
  [RUNNING]   "run   ",
  [ZOMBIE]    "zombie"
  };
  int i;
  struct proc *p;
  char *state;
  uint pc[10];

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->state == UNUSED)
      continue;
    if(p->state >= 0 && p->state < NELEM(states) && states[p->state])
      state = states[p->state];
    else
      state = "???";
    cprintf("%d %s %s", p->pid, state, p->name);
    if(p->state == SLEEPING){
      getcallerpcs((uint*)p->context->ebp+2, pc);
      for(i=0; i<10 && pc[i] != 0; i++)
        cprintf(" %p", pc[i]);
    }
    cprintf("\n");
  }
}

// Called from exec.c on successful commit of a new program image.
void
sched_exec_hook(struct proc *p, const char *name)
{
  acquire(&ptable.lock);
  if(p->is_sys){
    if(strncmp(name, "init", 5) != 0 && strncmp(name, "sh", 3) != 0){
      p->is_sys = 0;
      p->queue = DEFAULT_QUEUE;
      p->priority = DEFAULT_PRIORITY;
      p->rr_order = next_rr_order++;
      p->quantum_rem = 0;
    }
  }
  release(&ptable.lock);
}

// Mission 00: Scheduling system call implementations

int
setqueue(int pid, int queue)
{
  struct proc *p;

  if(queue < MIN_QUEUE || queue > MAX_QUEUE)
    return -1;

  acquire(&ptable.lock);
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->pid == pid && p->state != UNUSED && p->state != EMBRYO && p->state != ZOMBIE){
      if(p->boosted){
        release(&ptable.lock);
        return -1;
      }
      if(p->queue != queue){
        p->queue = queue;
        p->saved_queue = queue;
        p->queue_wait = 0;
        p->rr_order = next_rr_order++;
        if(p->state == RUNNING)
          p->quantum_rem = 0;
      }
      release(&ptable.lock);
      return 0;
    }
  }
  release(&ptable.lock);
  return -1;
}

int
setpriority(int pid, int priority)
{
  struct proc *p;

  if(priority < MIN_PRIORITY || priority > MAX_PRIORITY)
    return -1;

  acquire(&ptable.lock);
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->pid == pid && p->state != UNUSED && p->state != EMBRYO && p->state != ZOMBIE){
      if(p->priority != priority){
        p->priority = priority;
        if(p->queue == 0)
          p->rr_order = next_rr_order++;
      }
      release(&ptable.lock);
      return 0;
    }
  }
  release(&ptable.lock);
  return -1;
}

int
setweight(int pid, int weight)
{
  struct proc *p;

  if(weight < MIN_WEIGHT || weight > MAX_WEIGHT)
    return -1;

  acquire(&ptable.lock);
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->pid == pid && p->state != UNUSED && p->state != EMBRYO && p->state != ZOMBIE){
      p->weight = weight;
      release(&ptable.lock);
      return 0;
    }
  }
  release(&ptable.lock);
  return -1;
}

int
setgroup(int pid, int group_id)
{
  struct proc *p;

  if(group_id < MIN_GROUP || group_id > MAX_GROUP)
    return -1;

  acquire(&ptable.lock);
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->pid == pid && p->state != UNUSED && p->state != EMBRYO && p->state != ZOMBIE){
      if(p->group_id != group_id){
        p->group_id = group_id;
        p->rr_order = next_rr_order++;
      }
      release(&ptable.lock);
      return 0;
    }
  }
  release(&ptable.lock);
  return -1;
}

int
settickets(int pid, int tickets)
{
  struct proc *p;

  if(tickets < MIN_TICKETS || tickets > MAX_TICKETS)
    return -1;

  acquire(&ptable.lock);
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->pid == pid && p->state != UNUSED && p->state != EMBRYO && p->state != ZOMBIE){
      p->tickets = tickets;
      release(&ptable.lock);
      return 0;
    }
  }
  release(&ptable.lock);
  return -1;
}

int
getschedinfo(int pid, struct sched_info *info)
{
  struct proc *p;

  if(info == 0)
    return -1;

  acquire(&ptable.lock);
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->pid == pid && p->state != UNUSED && p->state != EMBRYO && p->state != ZOMBIE){
      info->queue = p->queue;
      info->priority = p->priority;
      info->weight = p->weight;
      info->group_id = p->group_id;
      info->tickets = p->tickets;
      release(&ptable.lock);
      return 0;
    }
  }
  release(&ptable.lock);
  return -1;
}
