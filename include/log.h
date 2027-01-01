#ifndef LOG_H
#define LOG_H

#include <errno.h>

/* log.h */
typedef enum { LOG_DEBUG, LOG_INFO, LOG_WARN, LOG_ERROR } LogLevel;

void log_write(LogLevel lvl, const char *file, int line, const char *func,
               int err, const char *fmt, ...);

#define LOG(lvl, ...)                                                          \
  log_write(lvl, __FILE__, __LINE__, __func__, 0, __VA_ARGS__)
#define LOG_ERRNO(...)                                                         \
  log_write(LOG_ERROR, __FILE__, __LINE__, __func__, errno, __VA_ARGS__)

#endif
