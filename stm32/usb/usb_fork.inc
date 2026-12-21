/* Mouse fork: usb.c's mouse reports, included at the end of usb.c */

/**
 * @brief Send one mouse report (flushes any batched keys first, so key and click order holds).
 */
void usb_process_mouse(uint8_t buttons, int8_t x, int8_t y, int8_t wheel, int8_t pan) {
    usb_flush_batched_keys();
    USB_HID_MouseReport_TypeDef report = {.Buttons = buttons, .X = x, .Y = y, .Wheel = wheel, .Pan = pan};
    USB_HID_SendMouseReport(&report);
}
