/* EA2OY fork - USB stick export / config backup, resumable. GPLv3. */
#ifndef QSOLOG_HOST_TEST
#include "uhsdr_board.h"   /* core headers BEFORE any <stdbool.h> user: bool layout, see uhsdr_types.h */
#endif
#include "log_usb.h"
#include "qso_log.h"
#include "adif.h"
#include "log_cat.h"
#include "log_fs.h"
#include "log_storage.h"
#include <string.h>
#ifndef QSOLOG_HOST_TEST
#include "uhsdr_board.h"   /* brings in uhsdr_board_config.h (USE_USBDRIVE) */
#endif

/* ================================================================ pure helpers */
static void p16(uint8_t* p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void p32(uint8_t* p, uint32_t v) { p16(p, (uint16_t)v); p16(p + 2, (uint16_t)(v >> 16)); }
static uint16_t g16(const uint8_t* p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t g32(const uint8_t* p) { return (uint32_t)g16(p) | ((uint32_t)g16(p + 2) << 16); }

static const uint8_t CFG_MAGIC[8] = { 'E', 'A', '2', 'O', 'Y', 'C', 'F', 'G' };

void CfgImage_MakeHeader(uint8_t hdr[CFG_IMG_HDR_LEN], uint32_t crc)
{
    memset(hdr, 0, CFG_IMG_HDR_LEN);
    memcpy(hdr, CFG_MAGIC, 8);
    p16(hdr + 8, CFG_IMG_VERSION);
    p16(hdr + 10, CFG_IMG_HDR_LEN);
    p32(hdr + 12, CFG_IMG_LEN);
    p32(hdr + 16, crc);
}

bool CfgImage_ParseHeader(const uint8_t hdr[CFG_IMG_HDR_LEN], uint32_t* crc)
{
    if (memcmp(hdr, CFG_MAGIC, 8) != 0) { return false; }
    if (g16(hdr + 8) != CFG_IMG_VERSION || g16(hdr + 10) != CFG_IMG_HDR_LEN) { return false; }
    if (g32(hdr + 12) != CFG_IMG_LEN) { return false; }
    *crc = g32(hdr + 16);
    return true;
}

uint32_t Crc32_Update(uint32_t c, const void* data, uint32_t len)
{
    const uint8_t* p = (const uint8_t*)data;
    while (len--)
    {
        c ^= *p++;
        for (int i = 0; i < 8; i++) { c = (c >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(c & 1u))); }
    }
    return c;
}

uint32_t Ea2oy_GetFatTime(uint32_t utc_s)
{
    uint16_t y; uint8_t mo, d, h, mi, s;
    Adif_UtcToCivil(utc_s, &y, &mo, &d, &h, &mi, &s);
    return ((uint32_t)(y - 1980u) << 25) | ((uint32_t)mo << 21) | ((uint32_t)d << 16) |
           ((uint32_t)h << 11) | ((uint32_t)mi << 5) | (uint32_t)(s >> 1);
}

#if defined(QSOLOG_HOST_TEST) || defined(USE_USBDRIVE) || defined(LOG_USB_FORCE_ENGINE)
/* ================================================================ job engine */
#define CHUNK 128u

typedef enum {
    P_NAME, P_DATA, P_CLOSE,                   /* export */
    P_CRC, P_OPEN, P_COPY, P_FINISH,           /* backup */
    P_RS_OPEN, P_RS_VERIFY, P_RS_WRITE         /* restore */
} phase_t;

static struct {
    UsbJobKind  kind;
    UsbJobState st;
    UsbJobErr   err;
    phase_t     ph;
    uint32_t    off, crc, crc2;
    uint16_t    cand;
    char        name[13];
    LogCatIter  it;
    uint8_t     buf[256];
} J;
static bool tried_mount, reboot_req;

static void fail(UsbJobErr e)
{
    LogFs_Close();
    if (J.kind == UJK_BACKUP) { LogFs_Remove("CFGBAK.TMP"); }
    J.st = UJ_ERROR; J.err = e;
}

bool UsbDrive_IsReady(void) { return LogFs_IsMounted(); }

void UsbDrive_Poll(void)
{
    bool present = LogFs_StickPresent();
    if (present && !LogFs_IsMounted() && !tried_mount)
    {
        tried_mount = true;
        LogFs_Mount();
    }
    else if (!present && (LogFs_IsMounted() || tried_mount))
    {
        if (J.st == UJ_RUNNING) { fail(UJE_NO_STICK); }
        LogFs_Unmount();
        tried_mount = false;
    }
}

static bool begin(UsbJobKind k, phase_t ph)
{
    if (J.st == UJ_RUNNING) { return false; }
    memset(&J, 0, sizeof J);
    J.kind = k;
    if (LogFs_IsOpen()) { J.st = UJ_ERROR; J.err = UJE_BUSY; return false; }     /* a voice recording is being used */
    if (!LogFs_IsMounted()) { J.st = UJ_ERROR; J.err = UJE_NO_STICK; return false; }
    if (k != UJK_EXPORT && LogStor_Size() < CFG_IMG_START + CFG_IMG_LEN) { J.st = UJ_ERROR; J.err = UJE_NO_EEPROM; return false; }
    J.ph = ph;
    J.st = UJ_RUNNING;
    return true;
}

bool LogExport_Start(void)
{
    if (J.st == UJ_RUNNING) { return false; }
    return begin(UJK_EXPORT, P_NAME);
}
bool ConfigBackup_Start(void) { return begin(UJK_BACKUP, P_CRC); }
bool ConfigRestore_Start(void) { return begin(UJK_RESTORE, P_RS_OPEN); }

UsbJobState UsbJob_Status(void) { return J.st; }
UsbJobKind  UsbJob_Kind(void) { return J.kind; }
UsbJobErr   UsbJob_Error(void) { return J.err; }
const char* UsbJob_FileName(void) { return J.kind == UJK_EXPORT ? J.name : ""; }
bool ConfigRestore_RebootRequired(void) { return reboot_req; }
void UsbJob_Reset(void)
{
    if (J.st == UJ_RUNNING) { fail(UJE_ABORTED); }
    memset(&J, 0, sizeof J);
}

uint8_t UsbJob_Percent(void)
{
    if (J.st == UJ_DONE) { return 100; }
    if (J.st != UJ_RUNNING) { return 0; }
    switch (J.kind)
    {
    case UJK_EXPORT: return J.it.total ? (uint8_t)((uint32_t)J.it.index * 100u / J.it.total) : 0;
    case UJK_BACKUP: return (uint8_t)((J.ph == P_CRC ? J.off / 2u : CFG_IMG_LEN / 2u + J.off / 2u) * 100u / CFG_IMG_LEN);
    default:         return (uint8_t)(J.off * 100u / CFG_IMG_LEN);
    }
}

static void bname(char* d, uint16_t n)
{
    if (n == 0) { strcpy(d, "LOG.ADI"); return; }
    strcpy(d, "LOG0000.ADI");
    for (int i = 6; i >= 3; i--) { d[i] = (char)('0' + n % 10u); n = (uint16_t)(n / 10u); }
}

static void step_export(void)
{
    switch (J.ph)
    {
    case P_NAME:
        bname(J.name, J.cand);
        if (LogFs_Exists(J.name)) { if (++J.cand > 9999u) { fail(UJE_FILE); } return; }
        if (!LogFs_OpenWrite(J.name)) { fail(UJE_FILE); return; }
        LogCat_Start(&J.it);
        J.ph = P_DATA;
        break;
    case P_DATA:
        for (int k = 0; k < 3; k++)
        {
            int n = LogCat_Next(&J.it, (char*)J.buf, (int)sizeof J.buf);
            if (n == LOGCAT_PAUSED) { return; }
            if (n == LOGCAT_ERROR) { fail(UJE_IO); return; }
            if (n == LOGCAT_DONE) { J.ph = P_CLOSE; return; }
            if (LogFs_Write(J.buf, (uint16_t)n) != n) { fail(UJE_FILE); return; }
        }
        break;
    default: /* P_CLOSE */
        if (LogFs_Close()) { J.st = UJ_DONE; } else { fail(UJE_FILE); }
        break;
    }
}

static void step_backup(void)
{
    switch (J.ph)
    {
    case P_CRC:
        if (J.off == 0) { J.crc = 0xFFFFFFFFu; }
        if (Log_Busy()) { return; }
        if (!LogStor_Read(CFG_IMG_START + J.off, J.buf, CHUNK)) { fail(UJE_IO); return; }
        J.crc = Crc32_Update(J.crc, J.buf, CHUNK);
        J.off += CHUNK;
        if (J.off >= CFG_IMG_LEN) { J.crc ^= 0xFFFFFFFFu; J.off = 0; J.ph = P_OPEN; }
        break;
    case P_OPEN:
        CfgImage_MakeHeader(J.buf, J.crc);
        if (!LogFs_OpenWrite("CFGBAK.TMP") || LogFs_Write(J.buf, CFG_IMG_HDR_LEN) != (int)CFG_IMG_HDR_LEN) { fail(UJE_FILE); return; }
        J.crc2 = 0xFFFFFFFFu;
        J.ph = P_COPY;
        break;
    case P_COPY:
        if (Log_Busy()) { return; }
        if (!LogStor_Read(CFG_IMG_START + J.off, J.buf, CHUNK)) { fail(UJE_IO); return; }
        J.crc2 = Crc32_Update(J.crc2, J.buf, CHUNK);
        if (LogFs_Write(J.buf, CHUNK) != (int)CHUNK) { fail(UJE_FILE); return; }
        J.off += CHUNK;
        if (J.off >= CFG_IMG_LEN)
        {
            if ((J.crc2 ^ 0xFFFFFFFFu) != J.crc) { fail(UJE_IO); return; }   /* config changed meanwhile */
            J.ph = P_FINISH;
        }
        break;
    default: /* P_FINISH */
        if (LogFs_Close() && LogFs_Replace("CFGBAK.TMP", "CFGBAK.BIN")) { J.st = UJ_DONE; } else { fail(UJE_FILE); }
        break;
    }
}

static bool open_image(void)
{
    uint8_t h[CFG_IMG_HDR_LEN];
    uint32_t c;
    if (!LogFs_OpenRead("CFGBAK.BIN")) { fail(UJE_FILE); return false; }
    if (LogFs_Read(h, CFG_IMG_HDR_LEN) != (int)CFG_IMG_HDR_LEN || !CfgImage_ParseHeader(h, &c)) { fail(UJE_BAD_IMAGE); return false; }
    J.crc = c;
    return true;
}

static void step_restore(void)
{
    switch (J.ph)
    {
    case P_RS_OPEN:
        if (!open_image()) { return; }
        J.crc2 = 0xFFFFFFFFu; J.off = 0; J.ph = P_RS_VERIFY;
        break;
    case P_RS_VERIFY:
        if (LogFs_Read(J.buf, CHUNK) != (int)CHUNK) { fail(UJE_BAD_IMAGE); return; }
        J.crc2 = Crc32_Update(J.crc2, J.buf, CHUNK);
        J.off += CHUNK;
        if (J.off >= CFG_IMG_LEN)
        {
            if (LogFs_Read(J.buf, 1) != 0 || (J.crc2 ^ 0xFFFFFFFFu) != J.crc) { fail(UJE_BAD_IMAGE); return; }
            LogFs_Close();
            if (!open_image()) { return; }       /* second pass: same file, header again */
            J.off = 0; J.ph = P_RS_WRITE;
        }
        break;
    default: /* P_RS_WRITE */
        if (Log_Busy()) { return; }
        if (LogFs_Read(J.buf, CHUNK) != (int)CHUNK) { fail(UJE_FILE); return; }
        if (!LogStor_Read(CFG_IMG_START + J.off, J.buf + CHUNK, CHUNK)) { fail(UJE_IO); return; }
        if (memcmp(J.buf, J.buf + CHUNK, CHUNK) != 0 &&
            !LogStor_Write(CFG_IMG_START + J.off, J.buf, CHUNK)) { fail(UJE_IO); return; }
        J.off += CHUNK;
        if (J.off >= CFG_IMG_LEN) { LogFs_Close(); reboot_req = true; J.st = UJ_DONE; }
        break;
    }
}

void UsbJob_Step(void)
{
    if (J.st != UJ_RUNNING) { return; }
    if (!LogFs_IsMounted()) { fail(UJE_NO_STICK); return; }
    switch (J.kind)
    {
    case UJK_EXPORT:  step_export(); break;
    case UJK_BACKUP:  step_backup(); break;
    case UJK_RESTORE: step_restore(); break;
    default: break;
    }
}

static bool run_blocking(bool started)
{
    if (!started) { return false; }
    while (J.st == UJ_RUNNING)
    {
        if (Log_Busy()) { UsbJob_Reset(); return false; }
        UsbJob_Step();
    }
    bool ok = J.st == UJ_DONE;
    UsbJob_Reset();
    return ok;
}

bool Log_ExportAdif(void) { return run_blocking(LogExport_Start()); }
bool Config_BackupToUsb(void) { return run_blocking(ConfigBackup_Start()); }
bool Config_RestoreFromUsb(void) { return run_blocking(ConfigRestore_Start()); }

#else
/* ================================================================ stubs (no USB drive) */
bool        LogExport_Start(void) { return false; }
bool        ConfigBackup_Start(void) { return false; }
bool        ConfigRestore_Start(void) { return false; }
void        UsbDrive_Poll(void) {}
bool        UsbDrive_IsReady(void) { return false; }
void        UsbJob_Step(void) {}
UsbJobState UsbJob_Status(void) { return UJ_IDLE; }
UsbJobKind  UsbJob_Kind(void) { return UJK_NONE; }
UsbJobErr   UsbJob_Error(void) { return UJE_NONE; }
uint8_t     UsbJob_Percent(void) { return 0; }
const char* UsbJob_FileName(void) { return ""; }
void        UsbJob_Reset(void) {}
bool        ConfigRestore_RebootRequired(void) { return false; }
bool        Log_ExportAdif(void) { return false; }
bool        Config_BackupToUsb(void) { return false; }
bool        Config_RestoreFromUsb(void) { return false; }
#endif
