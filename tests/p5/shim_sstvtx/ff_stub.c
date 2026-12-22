/* ff_stub.c — PC-test FatFs shim implementation (see shim_sstvtx/ff.h).
 * f_open/f_read/f_lseek/f_close map onto stdio ("0:/" prefix stripped, so the
 * test runs in its own out/ dir); f_opendir/f_readdir serve a fixed fake
 * directory. Also provides the log_fs/log_usb stubs the feed includes. */
#include "ff.h"
#include "fatfs.h"
#include "log_fs.h"
#include "log_usb.h"
#include <stdio.h>
#include <string.h>

char USBH_Path[4] = "0:/";

bool LogFs_IsMounted(void) { return true; }
UsbJobState UsbJob_Status(void) { return UJ_IDLE; }

static const char* const* s_fake_names;
static const uint8_t*     s_fake_attrs;
static int                s_fake_n;

void shim_ff_set_fakedir(const char* const* names, const uint8_t* attrs, int n)
{
    s_fake_names = names;
    s_fake_attrs = attrs;
    s_fake_n = n;
}

static FILE* open_strip(const char* path)
{
    if (!strncmp(path, "0:/", 3)) { path += 3; }
    return fopen(path, "rb");
}

FRESULT f_open(FIL* fp, const char* path, unsigned char mode)
{
    (void)mode;
    FILE* f = open_strip(path);
    if (!f) { return FR_INT_ERR; }
    fp->fp = f;
    return FR_OK;
}

FRESULT f_close(FIL* fp)
{
    FILE* f = (FILE*)fp->fp;
    fp->fp = NULL;
    return (f && fclose(f) == 0) ? FR_OK : FR_INT_ERR;
}

FRESULT f_read(FIL* fp, void* buff, UINT btr, UINT* br)
{
    FILE* f = (FILE*)fp->fp;
    size_t n = fread(buff, 1, (size_t)btr, f);
    *br = (UINT)n;
    return (n == (size_t)btr || feof(f)) ? FR_OK : FR_INT_ERR;
}

FRESULT f_lseek(FIL* fp, UINT ofs)
{
    return fseek((FILE*)fp->fp, (long)ofs, SEEK_SET) == 0 ? FR_OK : FR_INT_ERR;
}

FRESULT f_opendir(DIR* dp, const char* path)
{
    (void)path;
    dp->fake_idx = 0;
    return FR_OK;
}

FRESULT f_readdir(DIR* dp, FILINFO* fno)
{
    if (dp->fake_idx >= s_fake_n) {
        fno->fname[0] = '\0';
        return FR_OK;
    }
    strncpy(fno->fname, s_fake_names[dp->fake_idx], 12u);
    fno->fname[12] = '\0';
    fno->fattrib = s_fake_attrs[dp->fake_idx];
    dp->fake_idx++;
    return FR_OK;
}

FRESULT f_closedir(DIR* dp)
{
    dp->fake_idx = -1;
    return FR_OK;
}
