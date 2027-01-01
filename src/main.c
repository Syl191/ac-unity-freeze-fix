/* AC Unity Freeze Fix - PS5 payload.
 *
 * Waits for Assassin's Creed Unity (PS4 version) and corrects, in the memory of
 * that process only, the task that freezes the game (see freeze.c). No file of
 * the game or of the system is modified.
 *
 * pt.c / pt.h come from ps5-payload-dev/elfldr (John Tornblom, GPLv3+).
 * This program is distributed under the same licence, WITHOUT ANY WARRANTY.
 */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

#include <sys/syscall.h>

#include <ps5/kernel.h>

#include "freeze.h"
#include "game.h"
#include "log.h"
#include "offline.h"

#ifndef OFFLINE_MODE
#define OFFLINE_MODE 1
#endif

#define PAYLOAD_NAME "acu_freeze.elf" // 16 characters at most
#define NAME         "AC Unity Freeze Fix"
#define VERSION      "1.1.1"
#define START_S      3  // left to the game to start
#define RETRY_S      3
#define MAX_TRIES    20
#define MAX_UNKNOWN  3  // unknown code is read again, then reported

static void
report(const game_t *game, patch_result_t fix, patch_result_t offline) {
  if(fix == PATCH_UNKNOWN) {
    notify("%s v%s\n" NAME " not applied\nThis game version is not supported",
           game->id, game->version);
  } else if(fix != PATCH_DONE) {
    notify("%s v%s\n" NAME " not applied\nSee %s", game->id, game->version,
           LOG_PATH);
  } else {
    notify("%s\nVersion : %s\nFreeze Fix successfully applied, enjoy!",
           game->id, game->version);
  }
  if(offline == PATCH_FAILED) {
    say("offline mode incomplete");
  }
}

/* Patches the game, then waits until it is closed. */
static void
handle_game(const game_t *game) {
  patch_result_t fix = PATCH_LATER;
  patch_result_t offline = OFFLINE_MODE ? PATCH_LATER : PATCH_DONE;
  uint32_t offline_done = 0;
  int reported = 0, unknown = 0;

  say("%s v%s found, pid %d", game->id, game->version, game->pid);
  sleep(START_S);
  for(int tries = 1; game_running(game->pid); tries++) {
    if(fix == PATCH_LATER && tries <= MAX_TRIES) {
      fix = freeze_fix(game->pid);
      if(fix == PATCH_UNKNOWN && ++unknown < MAX_UNKNOWN) {
        fix = PATCH_LATER;
      }
    }
    // A game that cannot be fixed is left as it is.
    if(fix == PATCH_DONE && offline == PATCH_LATER && tries <= MAX_TRIES) {
      offline = offline_mode(game->pid, &offline_done);
    }
    if(!reported && (fix != PATCH_LATER || tries == MAX_TRIES)) {
      report(game, fix, offline);
      reported = 1;
    }
    sleep(RETRY_S);
  }
  say("game closed");
}

int
main(void) {
  static const char *const instances[] = {
    PAYLOAD_NAME, "acu_freezefix.elf", "acu_offline.elf", NULL}; // and older ones
  uint32_t fw = kernel_get_fw_version();
  int errors = 0;
  game_t game;

  kill_previous_instances(instances);
  usleep(200000);
  syscall(SYS_thr_set_name, -1, PAYLOAD_NAME);
  remove(LOG_PATH);
  notify("Welcome to " NAME " " VERSION "\nFirmware : %x.%02x\nPlease run the game",
         fw >> 24, (fw >> 16) & 0xff);

  while(1) {
    int found = game_find(&game);

    if(found >= 0) {
      errors = 0;
    }
    if(found > 0) {
      handle_game(&game);
    } else if(found < 0 && ++errors == 5) {
      notify(NAME "\nFailed: cannot list processes (errno %d)", errno);
    }
    sleep(1);
  }
}
