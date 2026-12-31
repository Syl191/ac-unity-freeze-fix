/* Finding the game among the processes. */
#pragma once
#include <sys/types.h>

typedef struct game {
  pid_t pid;
  char  id[10];      // CUSA00663
  char  version[16]; // 01.06
} game_t;

/* Returns 1 if the game is running, 0 if not, -1 on error. */
int game_find(game_t *game);
int game_running(pid_t pid);

/* Ends the instances of this payload that were sent before. */
void kill_previous_instances(const char *const *names);
