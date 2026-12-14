#ifndef _DEBUG_H_INCLUDED_
#define _DEBUG_H_INCLUDED_

#define LOG_DEBUG 0
#define LOG_INFO  1
#define LOG_WARN  2
#define LOG_ERROR 3
#define LOG_FATAL 4

// [EA2OY] logging is compiled out on the target (no stdio, no float printf).
// Define FTX_HOST_LOG (PC tests) to get the original fprintf(stderr) behaviour.
#if defined(LOG_LEVEL) && defined(FTX_HOST_LOG)
#ifndef LOG_PRINTF
#include <stdio.h>
#define LOG_PRINTF(...) fprintf(stderr, __VA_ARGS__)
#endif
#define LOG(level, ...)     \
    if (level >= LOG_LEVEL) \
    LOG_PRINTF(__VA_ARGS__)
#else
#define LOG(level, ...) ((void)0)
#endif

#endif // _DEBUG_H_INCLUDED_
