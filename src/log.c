#include "log.h"
#include <stdarg.h>
#include <stdio.h>
#define SIZE_MSG 1024

char *lvl_to_str(LogLevel l) {
  switch (l) {
  case LOG_DEBUG:
    return "LOG_DEBUG";
    break;
  case LOG_INFO:
    return "LOG_INFO";
    break;
  case LOG_WARN:
    return "LOG_INFO";
    break;
  case LOG_ERROR:
    return "LOG_ERROR";
    break;
  default:
    break;
  }
}

void log_write(LogLevel lvl, const char *file, int line, const char *func,
               int err, const char *fmt, ...) {
  char msg[SIZE_MSG];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(msg, sizeof msg, fmt, ap);
  va_end(ap);

  if (err) {
    errno = err;
    fprintf(stderr, "[%s] -> %s:%i %s: %s (%m)\n", lvl_to_str(lvl), file, line,
            func, msg, errno);
  } else
    fprintf(stderr, "[%s] -> %s:%i %s: %s\n", lvl_to_str(lvl), file, line, func,
            msg);
}
