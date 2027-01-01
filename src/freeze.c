/* The freeze, as captured on a console with version 1.06 of the game:
 *
 *  - the game keeps a long text, which looks like its usage statistics, and the
 *    text grows with play time. About once a minute a task reads all of it
 *    again, one character at a time, and calls strlen() on it every time;
 *  - the task holds a lock. When it needs more than 45 s, another thread waits
 *    for that lock and the picture stops. After two hours it no longer ends.
 *
 * The task starts with "if the text is empty, there is nothing to read". That
 * jump is made unconditional, so the text is never read. Two bytes change, and
 * only if the code around them is the one that was analysed. */
#include <stdint.h>
#include <string.h>

#include <ps5/kernel.h>

#include "freeze.h"
#include "log.h"

/* Offsets in eboot.bin, version 1.06. */
#define TASK_OFF  0x46286c0 // start of the task, checked before writing
#define TASK_LEN  0x118
#define TASK_HASH 0xc75c6a4fda73b1a8ull
#define JUMP_OFF  0x4628725 // the jump taken when the text is empty

static const uint8_t g_old[2] = {0x0f, 0x84}; // je  end
static const uint8_t g_new[2] = {0x90, 0xe9}; // nop ; jmp end

static uint64_t
hash(const uint8_t *p, size_t n) { // FNV-1a
  uint64_t h = 0xcbf29ce484222325ull;

  while(n--) {
    h = (h ^ *p++) * 0x100000001b3ull;
  }
  return h;
}

/* The game is stopped. */
static patch_result_t
skip_text(pid_t pid, uint64_t eboot) {
  uint8_t code[TASK_LEN], *jump = code + (JUMP_OFF - TASK_OFF);
  int already;

  if(game_read(pid, eboot + TASK_OFF, code, sizeof(code))) {
    say("freeze fix: cannot read the code of the game");
    return PATCH_UNKNOWN;
  }
  // The payload may be sent again while the game is running.
  already = !memcmp(jump, g_new, sizeof(g_new));
  if(already) {
    memcpy(jump, g_old, sizeof(g_old));
  }
  if(hash(code, sizeof(code)) != TASK_HASH) {
    say("freeze fix: the code of this game version is different");
    return PATCH_UNKNOWN;
  }
  if(already) {
    say("freeze fix: already in place");
    return PATCH_DONE;
  }
  if(game_write(pid, eboot + JUMP_OFF, g_new, sizeof(g_new))) {
    game_write(pid, eboot + JUMP_OFF, g_old, sizeof(g_old));
    return PATCH_FAILED;
  }
  say("freeze fix: ok, the text is no longer read (%lx)",
      (unsigned long)(eboot + JUMP_OFF));
  return PATCH_DONE;
}

patch_result_t
freeze_fix(pid_t pid) {
  uint64_t eboot;
  uint32_t handle;
  patch_result_t res;

  if(kernel_dynlib_handle(pid, "eboot.bin", &handle) ||
     !(eboot = (uint64_t)kernel_dynlib_mapbase_addr(pid, handle))) {
    say("freeze fix: eboot.bin not loaded yet");
    return PATCH_LATER;
  }
  if(game_stop(pid)) {
    return PATCH_LATER;
  }
  res = skip_text(pid, eboot);
  return game_resume(pid) ? PATCH_FAILED : res;
}
