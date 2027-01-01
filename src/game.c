#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sys/types.h>
#include <sys/proc.h>
#include <sys/sysctl.h>
#include <sys/user.h>

#include "game.h"
#include "log.h"
#include "scan.h"
#include "sfo.h"

int sceKernelGetAppInfo(pid_t pid, void *info);

static const char *const g_ids[] = {"CUSA00605", "CUSA00663"};

static struct kinfo_proc *
proc_list(size_t *size) {
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
  void *buf;

  if(sysctl(mib, 4, NULL, size, NULL, 0)) {
    return NULL;
  }
  *size += 16 * sizeof(struct kinfo_proc); // processes may appear meanwhile
  if(!(buf = malloc(*size))) {
    return NULL;
  }
  if(sysctl(mib, 4, buf, size, NULL, 0)) {
    free(buf);
    return NULL;
  }
  return buf;
}

static struct kinfo_proc *
proc_next(struct kinfo_proc *list, size_t size, struct kinfo_proc *ki) {
  char *p = ki ? (char *)ki + ki->ki_structsize : (char *)list;
  char *end = (char *)list + size;

  if(p >= end || ((struct kinfo_proc *)p)->ki_structsize <= 0) {
    return NULL;
  }
  return (struct kinfo_proc *)p;
}

void
kill_previous_instances(const char *const *names) {
  size_t size;
  struct kinfo_proc *list = proc_list(&size), *ki = NULL;

  while(list && (ki = proc_next(list, size, ki))) {
    for(int i = 0; names[i]; i++) {
      // The system keeps only the first 16 characters of the name there.
      if(ki->ki_pid != getpid() &&
         !strncmp(ki->ki_tdname, names[i], sizeof(ki->ki_tdname) - 1)) {
        kill(ki->ki_pid, SIGKILL);
      }
    }
  }
  free(list);
}

/* Reads the title and version of an application from its metadata. */
static void
read_meta(const char *id, char title[128], char version[16]) {
  static const char *const dirs[] = {
    "/system_data/priv/appmeta", "/system_data/priv/appmeta/external",
    "/user/appmeta", "/user/appmeta/external"};
  static uint8_t buf[65536];

  strcpy(title, "?");
  strcpy(version, "?");
  for(size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++) {
    char path[128];
    size_t n;
    FILE *f;

    snprintf(path, sizeof(path), "%s/%s/param.sfo", dirs[i], id);
    if(!(f = fopen(path, "rb"))) {
      continue;
    }
    n = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    if(!sfo_string(buf, n, "TITLE", title, 128)) {
      sfo_string(buf, n, "APP_VER", version, 16);
      return;
    }
  }
}

/* Only decides whether the game is worth a look: freeze.c checks its code. */
static int
is_unity(const char *id, const char *title) {
  for(size_t i = 0; i < sizeof(g_ids) / sizeof(g_ids[0]); i++) {
    if(!strcmp(id, g_ids[i])) {
      return 1;
    }
  }
  return (strcasestr(title, "creed") && strcasestr(title, "unity")) ||
         (strstr(title, "クリード") && strstr(title, "ユニティ")); // Japan
}

/* Fills game if this process is the game. */
static int
check_process(const struct kinfo_proc *ki, game_t *game) {
  static char ignored[10]; // last game that is not Unity, reported once
  static uint8_t info[4096]; // larger than any known version of the structure
  char title[128];

  if(ki->ki_pid <= 0 || strcmp(ki->ki_comm, "eboot.bin")) {
    return 0;
  }
  memset(info, 0, sizeof(info));
  sceKernelGetAppInfo(ki->ki_pid, info);
  find_title_id(info, 256, game->id);
  if(!game->id[0] || !strcmp(game->id, ignored)) {
    return 0;
  }
  read_meta(game->id, title, game->version);
  if(!is_unity(game->id, title)) {
    strcpy(ignored, game->id);
    say("ignored: %s '%s'", game->id, title);
    return 0;
  }
  game->pid = ki->ki_pid;
  return 1;
}

int
game_find(game_t *game) {
  size_t size;
  struct kinfo_proc *list = proc_list(&size), *ki = NULL;
  int found = 0;

  if(!list) {
    return -1;
  }
  while(!found && (ki = proc_next(list, size, ki))) {
    found = check_process(ki, game);
  }
  free(list);
  return found;
}

int
game_running(pid_t pid) {
  return !kill(pid, 0) || errno != ESRCH;
}
