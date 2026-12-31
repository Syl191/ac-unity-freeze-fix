/* Writing in the memory of the game. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

typedef enum {
  PATCH_DONE,
  PATCH_LATER,  // the game is not ready yet, try again
  PATCH_FAILED,
  PATCH_UNKNOWN // the code of the game is not the expected one
} patch_result_t;

/* Stops the game / lets it run again. Return 0 on success. */
int game_stop(pid_t pid);
int game_resume(pid_t pid);

/* The game must be stopped. Return 0 on success. */
int game_read(pid_t pid, uint64_t addr, void *buf, size_t len);
int game_write(pid_t pid, uint64_t addr, const void *buf, size_t len);
