#include <errno.h>
#include <string.h>

#include <sys/mman.h>

#include <ps5/kernel.h>

#include "log.h"
#include "patch.h"
#include "pt.h"

int
game_stop(pid_t pid) {
  if(pt_attach(pid)) {
    say("cannot stop the game, errno %d", errno);
    return -1;
  }
  return 0;
}

int
game_resume(pid_t pid) {
  if(pt_release(pid)) {
    notify("AC Unity Freeze Fix\n"
           "Failed: game is paused, please close and restart it");
    return -1;
  }
  return 0;
}

int
game_read(pid_t pid, uint64_t addr, void *buf, size_t len) {
  return pt_copyout(pid, (intptr_t)addr, buf, len) ? -1 : 0;
}

/* Succeeds only if what was written can be read back. Otherwise the previous
   bytes are put back. */
int
game_write(pid_t pid, uint64_t addr, const void *buf, size_t len) {
  uint8_t old[16], back[16];
  int prot = kernel_get_vmem_protection(pid, (intptr_t)addr, len);
  int err = -1;

  if(len > sizeof(back) || prot < 0 ||
     kernel_mprotect(pid, (intptr_t)addr, len,
                     PROT_READ | PROT_WRITE | PROT_EXEC)) {
    say("  %lx: cannot change the page protection", (unsigned long)addr);
    return -1;
  }
  if(game_read(pid, addr, old, len)) {
    say("  %lx: read failed, errno %d", (unsigned long)addr, errno);
  } else if(pt_copyin(pid, buf, (intptr_t)addr, len)) {
    say("  %lx: write failed, errno %d", (unsigned long)addr, errno);
    pt_copyin(pid, old, (intptr_t)addr, len);
  } else if(game_read(pid, addr, back, len) || memcmp(back, buf, len)) {
    say("  %lx: read back does not match", (unsigned long)addr);
    pt_copyin(pid, old, (intptr_t)addr, len);
  } else {
    err = 0;
  }
  kernel_mprotect(pid, (intptr_t)addr, len, prot);
  return err;
}
