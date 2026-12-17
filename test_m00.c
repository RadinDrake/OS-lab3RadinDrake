// Mission 00 Test: Infrastructure, defaults, fork inheritance, exec preservation, syscalls
#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

static void
check(int cond, const char *msg)
{
  if(!cond){
    printf(1, "[FAIL] %s\n", msg);
    exit();
  }
  printf(1, "[PASS] %s\n", msg);
}

int
main(int argc, char *argv[])
{
  struct sched_info info;
  int pid;

  // Sub-mode to verify exec() preserves scheduling attributes for normal processes
  if(argc > 1 && strcmp(argv[1], "exec_check") == 0){
    if(getschedinfo(getpid(), &info) < 0){
      printf(1, "[FAIL] getschedinfo in exec_check\n");
      exit();
    }
    check(info.queue == 1 && info.priority == 3 && info.weight == 4 &&
          info.group_id == 5 && info.tickets == 42,
          "exec() preserved normal process scheduling attributes");
    exit();
  }

  printf(1, "=== Mission 00: Infrastructure Test ===\n");

  // 1. Check default attributes of a normal process launched from shell
  pid = getpid();
  check(getschedinfo(pid, &info) == 0, "getschedinfo on self succeeds");
  check(info.queue == 2 && info.priority == 5 && info.weight == 1 &&
        info.group_id == 0 && info.tickets == 10,
        "Default attributes from shell: Q2, prio=5, weight=1, group=0, tickets=10");

  // 2. Check init (PID 1) and sh (PID 2) are in Q0 with priority 0
  if(getschedinfo(1, &info) == 0){
    check(info.queue == 0 && info.priority == 0, "init (PID 1) is in Q0 with priority 0");
  }
  if(getschedinfo(2, &info) == 0){
    check(info.queue == 0 && info.priority == 0, "sh (PID 2) is in Q0 with priority 0");
  }

  // 3. Test invalid arguments
  check(setqueue(pid, -1) == -1 && setqueue(pid, 4) == -1, "setqueue rejects out-of-range");
  check(setpriority(pid, -1) == -1 && setpriority(pid, 10) == -1, "setpriority rejects out-of-range");
  check(setweight(pid, 0) == -1 && setweight(pid, 5) == -1, "setweight rejects out-of-range");
  check(setgroup(pid, -1) == -1 && setgroup(pid, 8) == -1, "setgroup rejects out-of-range");
  check(settickets(pid, 0) == -1 && settickets(pid, 101) == -1, "settickets rejects out-of-range");
  check(getschedinfo(9999, &info) == -1, "getschedinfo rejects invalid PID");
  check(getschedinfo(pid, (struct sched_info*)0) == -1, "getschedinfo rejects null pointer");

  // 4. Test valid set* calls
  check(setqueue(pid, 1) == 0, "setqueue(pid, 1)");
  check(setpriority(pid, 3) == 0, "setpriority(pid, 3)");
  check(setweight(pid, 4) == 0, "setweight(pid, 4)");
  check(setgroup(pid, 5) == 0, "setgroup(pid, 5)");
  check(settickets(pid, 42) == 0, "settickets(pid, 42)");
  check(getschedinfo(pid, &info) == 0, "getschedinfo after set*");
  check(info.queue == 1 && info.priority == 3 && info.weight == 4 &&
        info.group_id == 5 && info.tickets == 42,
        "All attributes updated correctly");

  // 5. Test fork() inheritance + exec() preservation
  int cpid = fork();
  if(cpid == 0){
    struct sched_info cinfo;
    check(getschedinfo(getpid(), &cinfo) == 0, "child getschedinfo succeeds");
    check(cinfo.queue == 1 && cinfo.priority == 3 && cinfo.weight == 4 &&
          cinfo.group_id == 5 && cinfo.tickets == 42,
          "fork() child inherited all 5 scheduling attributes");
    char *eargv[] = { "test_m00", "exec_check", 0 };
    exec("test_m00", eargv);
    printf(1, "[FAIL] exec failed\n");
    exit();
  }
  wait();

  printf(1, "=== Mission 00: ALL TESTS PASSED ===\n");
  exit();
}
