/* Mouse fork: hybrid_ble.c's mouse reports (link v10) and host switch stops, included once by
 * hybrid_ble.c (it uses that file's link state) so upstream's file only carries the hook calls. */
#include "mousekey.h"
#include "turbo.h"
#include "update_gate_fork.h"

/* Mouse reports that found the queue full, oldest first. They carry relative movement, so a
 * report joins the newest waiting one with the same buttons; a click stays its own report. */
#define MOUSE_HELD 4U
static uint8_t s_mouse_held[MOUSE_HELD][BLE_LINK_MOUSE_LEN];
static volatile uint8_t s_mouse_held_n;
static uint8_t s_nrf_version; /* link version in the nRF52's status: mouse reports need 10 */
static void send(const link_msg_t *m);

/* After an STM32 reset: the mouse's release too (link_task) */
static void mouse_release_send(void) {
    if (s_nrf_version >= 10) {
        link_msg_t mo = {.type = BLE_LINK_MOUSE, .len = BLE_LINK_MOUSE_LEN};
        send(&mo);
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

/* Mouse reports that waited for room (link_task, queue empty) */
static void mouse_held_send(void) {
    link_msg_t m;
    for (;;) { /* mouse reports, oldest first */
        taskENTER_CRITICAL();
        bool set = s_mouse_held_n != 0;
        if (set) {
            m = (link_msg_t){.type = BLE_LINK_MOUSE, .len = BLE_LINK_MOUSE_LEN};
            memcpy(m.data, s_mouse_held[0], BLE_LINK_MOUSE_LEN);
            s_mouse_held_n--;
            memmove(s_mouse_held[0], s_mouse_held[1], (size_t)s_mouse_held_n * BLE_LINK_MOUSE_LEN);
        }
        taskEXIT_CRITICAL();
        if (!set) break;
        send(&m);
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

/* Adds b's movement (X, Y, wheel, pan) to a; false (a unchanged) when a sum leaves -127..127 */
static bool mouse_add(uint8_t *a, const uint8_t *b) {
    int8_t sum[4];
    for (int i = 0; i < 4; i++) {
        int s = (int8_t)a[1 + i] + (int8_t)b[1 + i];
        if (s < -127 || s > 127) return false;
        sum[i] = (int8_t)s;
    }
    memcpy(&a[1], sum, sizeof(sum));
    return true;
}

/* Mouse keys: only to an nRF52 with link v10 (a mouse report in its HID map); older apps ignore
 * the frame, so the USB layer drops the report instead. */
bool hid_alt_send_mouse(const USB_HID_MouseReport_TypeDef *report) {
    if (!s_queue || !s_ready || s_nrf_version < 10) return false;
    link_msg_t m = {.type = BLE_LINK_MOUSE, .len = BLE_LINK_MOUSE_LEN,
                    .data = {report->Buttons, (uint8_t)report->X, (uint8_t)report->Y, (uint8_t)report->Wheel,
                             (uint8_t)report->Pan}};
    const uint8_t *r = m.data;
    s_last_active = xTaskGetTickCount();
    taskENTER_CRITICAL();
    bool queued = s_mouse_held_n == 0 && xQueueSend(s_queue, &m, 0) == pdTRUE; /* keeps the order */
    if (!queued) {
        uint8_t n = s_mouse_held_n;
        uint8_t *last = n ? s_mouse_held[n - 1] : NULL;
        if (last && last[0] == r[0] && mouse_add(last, r)) {
            /* joined the newest waiting report */
        } else if (n < MOUSE_HELD) {
            memcpy(s_mouse_held[n], r, BLE_LINK_MOUSE_LEN);
            s_mouse_held_n = (uint8_t)(n + 1);
        } else { /* all full: the newest buttons win, movement is dropped */
            last[0] = r[0];
        }
    }
    taskEXIT_CRITICAL();
    if (!queued) xQueueSend(s_queue, &(link_msg_t){.type = BLE_LINK_NOP}, 0); /* wake the link task */
    return true;
}

bool hybrid_ble_connected(void) {
    return s_ready && (s_flags & BLE_LINK_ST_CONNECTED);
}

/* Another host (slot, pairing or USB): key turbo, the mouse lock (latch, auto click) and jiggle end
 * first, so their last release reaches the old host and nothing keeps going on the new one; the
 * disconnect this causes shows no two blue flashes (owner, 2026-12-09) */
static void host_switch_stop(void) {
    TickType_t now = xTaskGetTickCount();
    turbo_stop(now, false);
    mousekey_host_switch(now);
}

/* The update chord (CHORD_ARM_UPDATE, on USB power or good batteries): USB writes allowed for
 * BLE_LINK_UPD_ARM_MS, as the nRF52 allows Bluetooth ones (hybrid_ble_fork.h) */
static update_gate_t s_usb_gate;

static void usb_update_arm(void) {
    update_gate_arm(&s_usb_gate, xTaskGetTickCount());
}

bool hybrid_update_allowed(void) {
    return update_gate_armed(&s_usb_gate, xTaskGetTickCount());
}

bool hybrid_nrf_update_allowed(uint8_t op) {
    return update_gate_nrf(&s_usb_gate, op, xTaskGetTickCount());
}
