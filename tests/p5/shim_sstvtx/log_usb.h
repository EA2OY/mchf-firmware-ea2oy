/* PC-test shim: log_usb subset used by sstv_tx_feed.c (real: drivers/log). */
#ifndef SHIM_LOG_USB_H
#define SHIM_LOG_USB_H
typedef enum { UJ_IDLE = 0, UJ_RUNNING, UJ_DONE, UJ_ERROR } UsbJobState;
UsbJobState UsbJob_Status(void);
#endif
