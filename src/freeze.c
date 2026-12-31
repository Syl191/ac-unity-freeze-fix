/* The freeze, as captured on a console with version 1.06 of the game:
 *
 *  - about once a minute, a thread of the game goes through a long text (it
 *    looks like the queue of usage statistics) one character at a time, and
 *    calls strlen() on the whole text for every character. That takes about
 *    55 s at 100 % of a core;
 *  - it holds a lock all along. After 45 s another thread needs that lock, and
 *    the picture stops until the work is finished. The freezes get longer.
 *
 * Only that call to strlen() is redirected, to the code of fastlen.S, which
 * returns the same value without measuring the text again every time. Nothing is
 * written unless the code of the game is the one that was analysed. */
#include <stdint.h>
#include <string.h>

#include <sys/mman.h>

#include <ps5/kernel.h>

#include "fastlen_code.h"
#include "freeze.h"
#include "log.h"

/* Offsets in eboot.bin, version 1.06. */
#define CALL_OFF   0x4625b41 // the call to strlen()
#define CHECK_OFF  0x4625ae6 // the code around it, checked before writing
#define CHECK_LEN  128
#define CHECK_HASH 0x76dc422624ee5f8dull

#define LIBC_LOOP  0x320c0   // inside strlen(), in the libc.prx of the game
#define LIBC_RANGE 0x60

#define TAIL_LEN  4096 // what is examined at the end of the code
#define TAIL_FREE 512  // zeros required there
#define TAIL_USED 256  // fastlen is written this far from the end

_Static_assert(sizeof(g_fastlen) <= TAIL_USED, "fastlen is too large");

/* Exported by the SDK, but missing from its headers. */
unsigned long kernel_get_vmem_entry(int pid, unsigned long addr);

static uint64_t
hash(const uint8_t *p, size_t n) { // FNV-1a
  uint64_t h = 0xcbf29ce484222325ull;

  while(n--) {
    h = (h ^ *p++) * 0x100000001b3ull;
  }
  return h;
}

/* Where a 5-byte call or a 6-byte "jmp [rip + x]" at addr points to. */
static uint64_t
rip_target(uint64_t addr, const uint8_t *code, size_t len) {
  int32_t rel;

  memcpy(&rel, code + len - 4, 4);
  return addr + len + (int64_t)rel;
}

/* The function called there must be strlen() in libc.prx. The import holds
   something else until the system has linked the game. */
static patch_result_t
check_import(pid_t pid, uint64_t entry, uint64_t libc) {
  uint64_t func;
  uint8_t jmp[6];

  if(game_read(pid, entry, jmp, sizeof(jmp)) || jmp[0] != 0xff || jmp[1] != 0x25 ||
     game_read(pid, rip_target(entry, jmp, sizeof(jmp)), &func, sizeof(func))) {
    say("freeze fix: unexpected import");
    return PATCH_UNKNOWN;
  }
  if(func > libc + LIBC_LOOP || func + LIBC_RANGE <= libc + LIBC_LOOP) {
    say("freeze fix: the game is not linked yet (%lx)", (unsigned long)func);
    return PATCH_LATER;
  }
  return PATCH_DONE;
}

/* The code of a program is followed by zeros up to the end of its last page.
   Returns an unused address there, or 0. */
static uint64_t
find_room(pid_t pid, uint64_t code) {
  static uint8_t tail[TAIL_LEN];
  unsigned long entry = kernel_get_vmem_entry(pid, code);
  uint64_t next, start, end, previous_end = 0;
  uint8_t prot;

  for(int i = 0; i < 64 && entry; i++, entry = next) {
    size_t zeros = 0;

    if(kernel_copyout(entry + 0x08, &next, sizeof(next)) ||
       kernel_copyout(entry + 0x20, &start, sizeof(start)) ||
       kernel_copyout(entry + 0x28, &end, sizeof(end)) ||
       kernel_copyout(entry + 0x64, &prot, sizeof(prot))) {
      break;
    }
    if((previous_end && start != previous_end) || !(prot & PROT_EXEC) ||
       end - start < TAIL_LEN || end - code > INT32_MAX) {
      break;
    }
    previous_end = end;
    if(game_read(pid, end - TAIL_LEN, tail, TAIL_LEN)) {
      continue;
    }
    while(zeros < TAIL_LEN && !tail[TAIL_LEN - 1 - zeros]) {
      zeros++;
    }
    if(zeros >= TAIL_FREE) {
      return end - TAIL_USED;
    }
  }
  return 0;
}

/* The payload may be sent again while the game is running. */
static int
already_fixed(pid_t pid, uint64_t target) {
  uint8_t code[sizeof(g_fastlen)];

  return !game_read(pid, target, code, sizeof(code)) &&
         !memcmp(code, g_fastlen, sizeof(code));
}

static patch_result_t
redirect_call(pid_t pid, uint64_t eboot, uint64_t libc) {
  uint64_t site = eboot + CALL_OFF, target, room;
  uint8_t code[CHECK_LEN], *old = code + (CALL_OFF - CHECK_OFF);
  uint8_t call[5] = {0xe8};
  patch_result_t res;
  int32_t rel;

  if(game_read(pid, eboot + CHECK_OFF, code, sizeof(code))) {
    say("freeze fix: cannot read the code of the game");
    return PATCH_UNKNOWN;
  }
  target = rip_target(site, old, sizeof(call));
  if(hash(code, sizeof(code)) != CHECK_HASH) {
    if(old[0] == 0xe8 && already_fixed(pid, target)) {
      say("freeze fix: already in place");
      return PATCH_DONE;
    }
    say("freeze fix: the code of this game version is different");
    return PATCH_UNKNOWN;
  }
  if((res = check_import(pid, target, libc)) != PATCH_DONE) {
    return res;
  }
  if(!(room = find_room(pid, site))) {
    say("freeze fix: no room for the new code");
    return PATCH_FAILED;
  }

  rel = (int32_t)(int64_t)(room - (site + sizeof(call)));
  memcpy(call + 1, &rel, sizeof(rel));
  if(game_write(pid, room, g_fastlen, sizeof(g_fastlen))) {
    return PATCH_FAILED;
  }
  if(game_write(pid, site, call, sizeof(call))) {
    game_write(pid, site, old, sizeof(call));
    return PATCH_FAILED;
  }
  say("freeze fix: ok, %lx now calls %lx", (unsigned long)site,
      (unsigned long)room);
  return PATCH_DONE;
}

patch_result_t
freeze_fix(pid_t pid) {
  uint64_t eboot, libc;
  uint32_t handle;
  patch_result_t res;

  if(kernel_dynlib_handle(pid, "libc.prx", &handle) ||
     !(libc = (uint64_t)kernel_dynlib_mapbase_addr(pid, handle)) ||
     kernel_dynlib_handle(pid, "eboot.bin", &handle) ||
     !(eboot = (uint64_t)kernel_dynlib_mapbase_addr(pid, handle))) {
    say("freeze fix: modules not loaded yet");
    return PATCH_LATER;
  }
  if(game_stop(pid)) {
    return PATCH_LATER;
  }
  res = redirect_call(pid, eboot, libc);
  return game_resume(pid) ? PATCH_FAILED : res;
}
