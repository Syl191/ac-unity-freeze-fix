/* Copyright (C) 2024 John Törnblom

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the
Free Software Foundation; either version 3, or (at your option) any
later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; see the file COPYING. If not, see
<http://www.gnu.org/licenses/>.  */

/* Taken from ps5-payload-dev/elfldr. Changed for this project: only the needed
   functions are kept, pt_attach has a timeout, pt_release was added, and
   sys_ptrace preserves errno. */
#include <errno.h>
#include <signal.h>
#include <unistd.h>

#include <sys/ptrace.h>
#include <sys/syscall.h>
#include <sys/wait.h>

#include <ps5/kernel.h>

#include "pt.h"


static int
sys_ptrace(int request, pid_t pid, caddr_t addr, int data) {
  pid_t mypid = getpid();
  uint64_t authid;
  int err;
  int ret;

  if(!(authid=kernel_get_ucred_authid(mypid))) {
    return -1;
  }
  if(kernel_set_ucred_authid(mypid, 0x4800000000010003l)) {
    return -1;
  }

  errno = 0;
  ret = (int)syscall(SYS_ptrace, request, pid, addr, data);
  err = errno;

  if(kernel_set_ucred_authid(mypid, authid)) {
    return -1;
  }
  errno = err; // the call above must not hide the reason of a failure

  return ret;
}


int
pt_attach(pid_t pid) {
  if(sys_ptrace(PT_ATTACH, pid, 0, 0) == -1) {
    return -1;
  }

  // Never blocks forever, and never leaves the game stopped. If another signal
  // arrives first it is given back to the game, and the stop that PT_ATTACH
  // asked for is waited for again.
  for(int i=0; i<1000; i++) {
    int status = 0;
    pid_t r = waitpid(pid, &status, WNOHANG);

    if(r == pid) {
      if(!WIFSTOPPED(status)) {
        errno = ESRCH; // the game has just exited
        return -1;
      }
      if(WSTOPSIG(status) == SIGSTOP) {
        return 0;
      }
      pt_continue(pid, WSTOPSIG(status));
    } else if(r == -1 && errno != EINTR) {
      int err = errno;

      pt_release(pid);
      errno = err;
      return -1;
    }
    usleep(5000);
  }

  // Stopped too late or not at all: let it go whatever its state.
  pt_release(pid);
  errno = ETIMEDOUT;
  return -1;
}


int
pt_release(pid_t pid) {
  for(int i=0; i<50; i++) {
    if(!pt_detach(pid, 0)) {
      return 0;
    }
    if(kill(pid, 0) && errno == ESRCH) {
      return 0;
    }
    waitpid(pid, 0, WNOHANG); // it can only be detached once it has stopped
    usleep(100000);
  }
  return -1;
}


int
pt_detach(pid_t pid, int sig) {
  if(sys_ptrace(PT_DETACH, pid, 0, sig) == -1) {
    return -1;
  }

  return 0;
}


int
pt_continue(pid_t pid, int sig) {
  if(sys_ptrace(PT_CONTINUE, pid, (caddr_t)1, sig) == -1) {
    return -1;
  }

  return 0;
}


int
pt_copyin(pid_t pid, const void* buf, intptr_t addr, size_t len) {
  struct ptrace_io_desc iod = {
    .piod_op = PIOD_WRITE_D,
    .piod_offs = (void*)addr,
    .piod_addr = (void*)buf,
    .piod_len = len};
  return sys_ptrace(PT_IO, pid, (caddr_t)&iod, 0);
}


int
pt_copyout(pid_t pid, intptr_t addr, void* buf, size_t len) {
  struct ptrace_io_desc iod = {
    .piod_op = PIOD_READ_D,
    .piod_offs = (void*)addr,
    .piod_addr = buf,
    .piod_len = len};
  return sys_ptrace(PT_IO, pid, (caddr_t)&iod, 0);
}
