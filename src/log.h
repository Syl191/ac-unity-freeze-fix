#pragma once

#define LOG_PATH "/data/acunity_freeze_fix.log"

/* One line in the log. */
void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* The same, plus a notification on the screen. */
void notify(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
