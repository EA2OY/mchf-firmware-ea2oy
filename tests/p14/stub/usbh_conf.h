/* host stand-in for basesw/mcHF/Inc/usbh_conf.h: same limits, no HAL */
#ifndef __USBH_CONF__H__
#define __USBH_CONF__H__
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define __IO volatile
#define UNUSED(x) ((void)(x))
#define USBH_MAX_NUM_ENDPOINTS         5
#define USBH_MAX_NUM_INTERFACES        10
#define USBH_MAX_NUM_CONFIGURATION     1
#define USBH_KEEP_CFG_DESCRIPTOR       1
#define USBH_MAX_NUM_SUPPORTED_CLASS   5
#define USBH_MAX_SIZE_CONFIGURATION    256
#define USBH_MAX_DATA_BUFFER           512
#define USBH_DEBUG_LEVEL               0
#define USBH_USE_OS                    0
#define HOST_HS 0
#define HOST_FS 1
void* Test_malloc(size_t n);
void  Test_free(void* p);
#define USBH_malloc Test_malloc
#define USBH_free   Test_free
#define USBH_memset memset
#define USBH_memcpy memcpy
#define USBH_UsrLog(...)
#define USBH_ErrLog(...)
#define USBH_DbgLog(...)
uint32_t HAL_GetTick(void);
void Test_IrqOff(void); void Test_IrqOn(void);
#define __disable_irq Test_IrqOff
#define __enable_irq  Test_IrqOn
#endif
