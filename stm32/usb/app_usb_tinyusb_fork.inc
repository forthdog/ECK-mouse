/* Mouse fork: app_usb_tinyusb.c's mouse reports, included at the end of app_usb_tinyusb.c (it
 * uses that file's queue and routing) */

/* Default when no alternate transport is built in: not taken. The Hybrid's hybrid_ble_fork.inc
 * sends it over Bluetooth (link v10 nRF52 apps; older ones decline). */
__attribute__((weak)) bool hid_alt_send_mouse(const USB_HID_MouseReport_TypeDef *report) {
    (void)report;
    return false;
}

static bool s_mouse_on_alt;

bool USB_HID_SendMouseReport(const USB_HID_MouseReport_TypeDef *report) {
    if (!report || !s_keyboard_queue) return false;
    bool to_alt = hid_route_to_alt();
    if (to_alt != s_mouse_on_alt) {
        static const USB_HID_MouseReport_TypeDef released;
        queued_key_report_t usb_released = {.report_id = 3};
        if (s_mouse_on_alt) (void)hid_alt_send_mouse(&released);
        else (void)usb_enqueue_key_report(&usb_released);
        s_mouse_on_alt = to_alt;
    }
    if (to_alt && hid_alt_send_mouse(report)) return true;
    if (hid_alt_preferred()) return false; /* Bluetooth selected but it declined (nRF52 app before link v10): drop */
    queued_key_report_t queued = {.report_id = 3, .mouse = *report};
    return usb_enqueue_key_report(&queued);
}
