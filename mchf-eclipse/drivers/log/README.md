# drivers/log - QSO log, ADIF export, config backup (EA2OY fork, P7)

All code is original, GPLv3. Nothing outside `drivers/log/` and `tests/p7/` was touched; the changes needed in
other files are listed with exact code in `INTEGRATION.md`.

| File | Purpose |
|------|---------|
| `qso_log.h/.c` | 32-byte `QsoRec`, ring buffer in EEPROM 0x2000..end, `Log_Init/Append/Get/Count/Clear` |
| `log_storage.h/.c` | EEPROM shim (target: `SerialEEPROM_24Cxx_*Bulk`; host test: RAM chip with page semantics, write/read counters, tear injection) |
| `log_util.h/.c` | IARU band from Hz, mode enum/names, callsign + locator validation/normalisation |
| `adif.h/.c` | ADIF 3.1.6 header/record formatter (pure) + callback streaming |
| `log_cat.h/.c` | resumable ADIF text iterator for CAT or any byte transport |
| `log_fs.h/.c` | one-file-at-a-time FatFs adapter (stdio in host tests, stubs without `USE_USBDRIVE`) |
| `log_usb.h/.c` | `UsbDrive_Poll`, resumable export/backup/restore jobs, CRC32, `Ea2oy_GetFatTime` |

## Storage layout (24LC1025, 128 KB)

```
0x0000-0x035F  config variables      (not ours)
0x1000-0x1257  keyer macros          (not ours)
0x1800-0x180F  clock estimate        (not ours)
0x2000         superblock A  (32 B in a 128 B page): "QLH1", epoch u32, CRC16
0x2080         superblock B  (second copy, written after A)
0x2100-0x1FFFF ring of 32 B slots: 3832 records on a 128 KB chip
```
Chip size comes from `SerialEEPROM_eepromTypeDescs[ts.ser_eeprom_type]` (must be `supported`, page size a
multiple of 32, size >= 16 KB); the ring is capped at 0x20000. 64 KB -> 1784 records, 32 KB -> 760.
Unsupported or tiny chips: `Log_Init()` returns false, `Log_Capacity()==0`, every other call fails with
`LOGERR_NO_STORAGE` (no crash).

## Ring index without a sequence number

`QsoRec` has no spare field, so:
* record CRC16-CCITT covers bytes 0..29 and is **seeded with a 32-bit epoch** from the superblocks;
* bit 7 of `flags` is a **lap parity** toggled at every wrap (the caller owns bits 0..6, masked out on `Log_Get`);
* slots `[0,head)` carry the current parity, the rest hold the older lap or are erased/torn, so
  "valid and parity == parity(slot 0)" is monotone and `Log_Init` finds the head by **binary search, about 12-15
  reads** (tests assert <= 20), not a 120 KB scan;
* `Log_Clear(LOG_CLEAR_TOKEN)` = epoch + 1 in two page writes (A then B): the old records stop validating at once.
  A torn clear leaves either the old or the new epoch, never garbage. A stale record validates under a new epoch
  with probability 2^-16 per slot examined (accepted, ~1e-4 per clear).

`Log_Append` is exactly one 32-byte write inside one EEPROM page (32 divides 64/128/256). A power cut mid-write
leaves a CRC-invalid slot which is ignored and rewritten by the next append; if the ring was full the oldest record
(the slot being overwritten) is lost.
Wear: each page is rewritten once per lap (4 writes per page per lap); at 1M-cycle endurance that is ~250k laps.

## TX rule

Every EEPROM access blocks `hi2c2`, shared with the codec. `qsolog_is_tx` (function pointer, NULL = never TX) makes
`Log_Append`, `Log_Get`, `Log_Clear`, the CAT iterator and all job steps refuse/pause while transmitting
(`LOGERR_TX`, `LOGCAT_PAUSED`, job stays `UJ_RUNNING`). Nothing ever waits for TX to end.

## USB jobs

`log_usb.c` contains the real engine only if `USE_USBDRIVE` is defined; otherwise it is a set of stubs returning
false and the firmware size is unchanged. Jobs are resumable state machines (`LogExport_Start()`, `UsbJob_Step()`
every main-loop pass, `UsbJob_Status()`): one step does <= 3 chunk operations (<= 128 B EEPROM + FatFs write), the
stick is mounted by `UsbDrive_Poll()` from `Appli_state == APPLICATION_READY`.
* Export -> `LOG.ADI`, or `LOG0001.ADI`.. if it exists (8.3 names).
* Backup -> `CFGBAK.BIN` = 24 B header (`EA2OYCFG`, version, header length, payload length 0x2000, CRC32) +
  EEPROM 0x0000-0x1FFF; written as `CFGBAK.TMP` and renamed, so a failed backup never destroys the old one;
  EEPROM is read twice (CRC pass, copy pass) and compared to detect concurrent config changes.
* Restore: pass 1 only reads the file and verifies magic/version/length/CRC32/EOF; EEPROM is written only in
  pass 2 (page by page, skipping identical pages). After success `ConfigRestore_RebootRequired()` is true: reset
  immediately **without** saving the RAM config.
* RAM: ~0.6 KB job state + ~1.1 KB FatFs `FATFS`+`FIL` (only with `USE_USBDRIVE`).

## Tests

`sh tests/p7/run_tests.sh` (MSVC via `tools/hostcc.bat`, `python -I` for the independent golden data).
