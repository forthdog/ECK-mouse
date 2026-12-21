/* Mouse fork: the USB layer's mouse report (mouse keys).
 * app_usb_hid.h includes it; usb/usb_fork.inc and usb/app_usb_tinyusb_fork.inc define these. */
#ifndef USB_FORK_H
#define USB_FORK_H

#include <stdbool.h>
#include <stdint.h>

#pragma pack(push, 1)
/**
 * @brief Mouse input report (Report ID 3, sent without the ID byte): TinyUSB's mouse layout.
 */
typedef struct {
    uint8_t Buttons; /* Buttons 1-5, bits 0-4 */
    int8_t X;        /* Relative cursor, right positive */
    int8_t Y;        /* Relative cursor, down positive */
    int8_t Wheel;    /* Vertical wheel, up positive */
    int8_t Pan;      /* Horizontal wheel (AC Pan), right positive */
} USB_HID_MouseReport_TypeDef;
#pragma pack(pop)

/**
 * @brief  Sends a mouse report to the host: over Bluetooth when it is the route (it may decline), else USB.
 * @param  report: Pointer to the populated report structure.
 * @retval true on success, false otherwise.
 */
bool USB_HID_SendMouseReport(const USB_HID_MouseReport_TypeDef *report);

/* The alternate transport's mouse report (Hybrid: Bluetooth); default: false, not taken */
bool hid_alt_send_mouse(const USB_HID_MouseReport_TypeDef *report);

/**
 * @brief Send one mouse report (mouse keys): buttons 1-5 as bits 0-4, relative cursor, wheel and pan.
 */
void usb_process_mouse(uint8_t buttons, int8_t x, int8_t y, int8_t wheel, int8_t pan);

#endif /* USB_FORK_H */
