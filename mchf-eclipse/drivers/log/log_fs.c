/* EA2OY fork - file access shim. GPLv3. */
#ifndef QSOLOG_HOST_TEST
#include "uhsdr_board.h"   /* core headers BEFORE any <stdbool.h> user: bool layout, see uhsdr_types.h */
#endif
#include "log_fs.h"
#include <string.h>
#ifndef QSOLOG_HOST_TEST
#include "uhsdr_board.h"   /* brings in uhsdr_board_config.h (USE_USBDRIVE) */
#endif

#if defined(QSOLOG_HOST_TEST)
/* ---------------------------------------------------------------- host: stdio */
#include <stdio.h>
static char   dir[200] = "";
static bool   present, mounted;
static FILE*  fp;
static long   fail_after = -1;

void LogFs_HostSetDir(const char* d) { strncpy(dir, d, sizeof dir - 1); }
void LogFs_HostSetPresent(bool p) { present = p; if (!p) { mounted = false; } }
void LogFs_HostFailWritesAfter(long b) { fail_after = b; }
static void path(char* out, const char* n) { strcpy(out, dir); strcat(out, n); }

bool LogFs_StickPresent(void) { return present; }
bool LogFs_Mount(void) { mounted = present; return mounted; }
void LogFs_Unmount(void) { if (fp) { fclose(fp); fp = 0; } mounted = false; }
bool LogFs_IsMounted(void) { return mounted; }
bool LogFs_Exists(const char* n)
{
    char p[260]; path(p, n);
    FILE* f = fopen(p, "rb");
    if (f) { fclose(f); }
    return f != 0;
}
bool LogFs_OpenWrite(const char* n) { char p[260]; path(p, n); if (fp) { fclose(fp); } fp = fopen(p, "wb"); return fp != 0; }
bool LogFs_OpenRead(const char* n) { char p[260]; path(p, n); if (fp) { fclose(fp); } fp = fopen(p, "rb"); return fp != 0; }
int LogFs_Write(const void* b, uint16_t l)
{
    if (!fp) { return -1; }
    if (fail_after >= 0)
    {
        if (fail_after < (long)l) { fail_after = 0; return -1; }
        fail_after -= l;
    }
    return fwrite(b, 1, l, fp) == l ? (int)l : -1;
}
int LogFs_Read(void* b, uint16_t l) { return fp ? (int)fread(b, 1, l, fp) : -1; }
bool LogFs_Seek(uint32_t offset) { return fp && fseek(fp, (long)offset, SEEK_SET) == 0; }
bool LogFs_IsOpen(void) { return fp != 0; }
bool LogFs_Close(void) { bool ok = fp && fclose(fp) == 0; fp = 0; return ok; }
void LogFs_Remove(const char* n) { char p[260]; path(p, n); remove(p); }
bool LogFs_Replace(const char* t, const char* f)
{
    char a[260], b[260]; path(a, t); path(b, f);
    remove(b);
    return rename(a, b) == 0;
}

#elif defined(USE_USBDRIVE)
/* ---------------------------------------------------------------- target: FatFs */
#include "ff.h"
#include "fatfs.h"
#include "usb_host.h"

extern ApplicationTypeDef Appli_state;
static FATFS fs;
static FIL   file;
static bool  mounted, open;

static void path(char* out, const char* n) { strcpy(out, USBH_Path); strcat(out, n); }

bool LogFs_StickPresent(void) { return Appli_state == APPLICATION_READY; }
bool LogFs_IsMounted(void) { return mounted; }
bool LogFs_Mount(void)
{
    mounted = f_mount(&fs, USBH_Path, 1) == FR_OK;
    return mounted;
}
void LogFs_Unmount(void)
{
    if (open) { f_close(&file); open = false; }
    f_mount(NULL, USBH_Path, 0);
    mounted = false;
}
bool LogFs_Exists(const char* n) { char p[24]; FILINFO fi; path(p, n); return f_stat(p, &fi) == FR_OK; }
bool LogFs_OpenWrite(const char* n)
{
    char p[24]; path(p, n);
    if (open) { f_close(&file); open = false; }
    open = f_open(&file, p, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK;
    return open;
}
bool LogFs_OpenRead(const char* n)
{
    char p[24]; path(p, n);
    if (open) { f_close(&file); open = false; }
    open = f_open(&file, p, FA_READ) == FR_OK;
    return open;
}
int LogFs_Write(const void* b, uint16_t l)
{
    UINT w = 0;
    if (!open || f_write(&file, b, l, &w) != FR_OK || w != l) { return -1; }
    return (int)w;
}
int LogFs_Read(void* b, uint16_t l)
{
    UINT r = 0;
    if (!open || f_read(&file, b, l, &r) != FR_OK) { return -1; }
    return (int)r;
}
bool LogFs_Seek(uint32_t offset)
{
    return open && f_lseek(&file, (DWORD)offset) == FR_OK;
}
bool LogFs_IsOpen(void) { return open; }
bool LogFs_Close(void)
{
    if (!open) { return false; }
    open = false;
    return f_close(&file) == FR_OK;
}
void LogFs_Remove(const char* n) { char p[24]; path(p, n); f_unlink(p); }
bool LogFs_Replace(const char* t, const char* f)
{
    char a[24], b[24]; path(a, t); path(b, f);
    f_unlink(b);
    return f_rename(a, b) == FR_OK;
}

#else
/* ---------------------------------------------------------------- no USB drive */
bool LogFs_StickPresent(void) { return false; }
bool LogFs_Mount(void) { return false; }
void LogFs_Unmount(void) {}
bool LogFs_IsMounted(void) { return false; }
bool LogFs_Exists(const char* n) { (void)n; return false; }
bool LogFs_OpenWrite(const char* n) { (void)n; return false; }
bool LogFs_OpenRead(const char* n) { (void)n; return false; }
int  LogFs_Write(const void* b, uint16_t l) { (void)b; (void)l; return -1; }
int  LogFs_Read(void* b, uint16_t l) { (void)b; (void)l; return -1; }
bool LogFs_Seek(uint32_t offset) { (void)offset; return false; }
bool LogFs_IsOpen(void) { return false; }
bool LogFs_Close(void) { return false; }
bool LogFs_Replace(const char* t, const char* f) { (void)t; (void)f; return false; }
void LogFs_Remove(const char* n) { (void)n; }
#endif
