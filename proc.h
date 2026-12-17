// Per-CPU state
struct cpu {
  uchar apicid;                // Local APIC ID
  struct context *scheduler;   // swtch() here to enter scheduler
  struct taskstate ts;         // Used by x86 to find stack for interrupt
  struct segdesc gdt[NSEGS];   // x86 global descriptor table
  volatile uint started;       // Has the CPU started?
  int ncli;                    // Depth of pushcli nesting.
  int intena;                  // Were interrupts enabled before pushcli?
  struct proc *proc;           // The process running on this cpu or null
};

extern struct cpu cpus[NCPU];
extern int ncpu;

//PAGEBREAK: 17
// Saved registers for kernel context switches.
// Don't need to save all the segment registers (%cs, etc),
// because they are constant across kernel contexts.
// Don't need to save %eax, %ecx, %edx, because the
// x86 convention is that the caller has saved them.
// Contexts are stored at the bottom of the stack they
// describe; the stack pointer is the address of the context.
// The layout of the context matches the layout of the stack in swtch.S
// at the "Switch stacks" comment. Switch doesn't save eip explicitly,
// but it is on the stack and allocproc() manipulates it.
struct context {
  uint edi;
  uint esi;
  uint ebx;
  uint ebp;
  uint eip;
};

enum procstate { UNUSED, EMBRYO, SLEEPING, RUNNABLE, RUNNING, ZOMBIE };

// Per-process state
struct proc {
  uint sz;                     // Size of process memory (bytes)
  pde_t* pgdir;                // Page table
  char *kstack;                // Bottom of kernel stack for this process
  enum procstate state;        // Process state
  int pid;                     // Process ID
  struct proc *parent;         // Parent process
  struct trapframe *tf;        // Trap frame for current syscall
  struct context *context;     // swtch() here to run process
  void *chan;                  // If non-zero, sleeping on chan
  int killed;                  // If non-zero, have been killed
  struct file *ofile[NOFILE];  // Open files
  struct inode *cwd;           // Current directory
  char name[16];               // Process name (debugging)

  // ViceOS scheduling attributes (Mission 00)
  int queue;                   // Queue number: 0..3 (default 2)
  int priority;                // Priority in Q0: 0..9, smaller = higher (default 5)
  int weight;                  // Weight in Q1: 1..4 (default 1)
  int group_id;                // Group ID in Q2: 0..7 (default 0)
  int tickets;                 // Tickets in Q3: 1..100 (default 10)
  int is_sys;                  // 1 for init/sh and shell helper procs

  // Quantum & Round-Robin ordering
  int quantum_rem;             // Remaining ticks in current turn
  uint rr_order;               // Monotonic sequence for FIFO/RR ordering
  uint wakeup_tick;            // Target tick for sys_sleep (0 if not timed sleep)

  // Statistics & Aging/Boost fields (shared contract with Person 2)
  uint cpu_ticks;              // Total CPU ticks consumed
  uint queue_wait;             // Ticks spent RUNNABLE in current queue
  uint cont_wait;              // Continuous ticks spent RUNNABLE across queues
  int boosted;                 // 1 if currently in Temporary Priority Boost
  int saved_queue;             // Queue before boost
  uint boost_tick;             // Tick when boost started (for FIFO)
};

// Process memory is laid out contiguously, low addresses first:
//   text
//   original data and bss
//   fixed-size stack
//   expandable heap
