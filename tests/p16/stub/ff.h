/* PC-test shim for sstv_tx_feed.c (host build, NOT firmware): minimal FatFs +
 * log_fs/log_usb/uhsdr_board stand-ins. The real FatFs-over-USB stack lives in
 * basesw/mcHF; here f_open/f_read/f_lseek map onto stdio with the "0:/" prefix
 * stripped, and f_opendir/f_readdir serve a fixed fake directory. */
#ifndef SHIM_FF_H
#define SHIM_FF_H
#include <stdint.h>

typedef uint32_t UINT;
typedef int FRESULT;
#define FR_OK 0
#define FR_INT_ERR (-1)

typedef struct {
    void* fp;                 /* FILE* */
} FIL;

typedef struct {
    char fname[13];
    uint8_t fattrib;
} FILINFO;

#define AM_HID 0x02
#define AM_SYS 0x04
#define AM_DIR 0x10

typedef struct {
    int fake_idx;             /* -1: closed */
} DIR;

#define FA_READ 1

FRESULT f_open(FIL* fp, const char* path, unsigned char mode);
FRESULT f_close(FIL* fp);
FRESULT f_read(FIL* fp, void* buff, UINT btr, UINT* br);
FRESULT f_lseek(FIL* fp, UINT ofs);
FRESULT f_opendir(DIR* dp, const char* path);
FRESULT f_readdir(DIR* dp, FILINFO* fno);
FRESULT f_closedir(DIR* dp);

/* fake directory content served by f_opendir (any path) */
void shim_ff_set_fakedir(const char* const* names, const uint8_t* attrs, int n);

#endif
