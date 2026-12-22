/* PC-test shim: log_fs subset used by sstv_tx_feed.c (real: drivers/log). */
#ifndef SHIM_LOG_FS_H
#define SHIM_LOG_FS_H
#include <stdbool.h>
bool LogFs_IsMounted(void);
#endif
