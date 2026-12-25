/* EA2OY fork - minimal one-file-at-a-time file access (FatFs on target, stdio in host tests). GPLv3. */
#ifndef LOG_FS_H
#define LOG_FS_H
#include <stdint.h>
#include <stdbool.h>

bool LogFs_StickPresent(void);          /* USB host reports a ready mass-storage device */
bool LogFs_Mount(void);
void LogFs_Unmount(void);
bool LogFs_IsMounted(void);
bool LogFs_Exists(const char* name83);
bool LogFs_OpenWrite(const char* name83);   /* create / truncate */
bool LogFs_OpenRead(const char* name83);
int  LogFs_Write(const void* buf, uint16_t len);  /* bytes written, -1 on error */
int  LogFs_Read(void* buf, uint16_t len);          /* bytes read, 0 at EOF, -1 on error */
bool LogFs_Seek(uint32_t offset);
bool LogFs_IsOpen(void);                    /* the only file is in use */
bool LogFs_Close(void);                     /* flush + close */
bool LogFs_Replace(const char* tmp, const char* final_name);  /* remove final, rename tmp */
void LogFs_Remove(const char* name83);

#ifdef QSOLOG_HOST_TEST
void LogFs_HostSetDir(const char* dir_with_trailing_slash);
void LogFs_HostSetPresent(bool present);
void LogFs_HostFailWritesAfter(long bytes);   /* -1 = never */
#endif
#endif
