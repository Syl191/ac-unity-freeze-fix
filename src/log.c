#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <ps5/klog.h>

#include "log.h"

typedef struct notify_request {
  char header[45];
  char message[3075];
} notify_request_t;

int sceKernelSendNotificationRequest(int, void *, size_t, int);

static void
put_line(const char *msg) {
  FILE *f;

  klog_printf("[acu_freeze_fix] %s\n", msg);
  if((f = fopen(LOG_PATH, "a"))) {
    fprintf(f, "%s\n", msg);
    fclose(f);
  }
}

void
say(const char *fmt, ...) {
  char msg[512];
  va_list ap;

  va_start(ap, fmt);
  vsnprintf(msg, sizeof(msg), fmt, ap);
  va_end(ap);
  put_line(msg);
}

void
notify(const char *fmt, ...) {
  notify_request_t req = {0};
  va_list ap;

  va_start(ap, fmt);
  vsnprintf(req.message, 512, fmt, ap);
  va_end(ap);
  put_line(req.message);
  sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);
}
