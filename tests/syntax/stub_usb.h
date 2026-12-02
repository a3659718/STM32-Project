#ifndef STUB_USB_H
#define STUB_USB_H
#include <stdint.h>
typedef enum { USBD_OK = 0, USBD_BUSY, USBD_EMEM, USBD_FAIL } USBD_StatusTypeDef;
#define USBD_STATE_CONFIGURED 0x03U
typedef struct { volatile uint8_t dev_state; } USBD_HandleTypeDef;
extern USBD_HandleTypeDef hUsbDeviceFS;
uint8_t CDC_Transmit_FS(uint8_t *Buf, uint16_t Len);
#endif
