/* Mouse fork: main.c's mouse report queueing, included once by main.c after queue_push */

static int8_t add_sat(int8_t a, int8_t b, bool *fits) {
    int sum = a + b;
    *fits = sum >= -127 && sum <= 127;
    return (int8_t)sum;
}

/* Mouse reports carry relative movement. While the host takes one notification per connection
 * interval, mouse key repeats can arrive faster: add a report's movement to a waiting one with the
 * same buttons (a click stays its own report), as long as the sums still fit. */
static bool queue_push_mouse(const uint8_t *data) {
    if (m_q_count) {
        pending_report_t *t = &m_queue[(m_q_head + m_q_count - 1) % QUEUE_LEN];
        if (t->index == REPORT_MOUSE && t->data[0] == data[0]) {
            bool ok = true, fits;
            int8_t sum[4];
            for (int i = 0; i < 4; i++) {
                sum[i] = add_sat((int8_t)t->data[1 + i], (int8_t)data[1 + i], &fits);
                ok = ok && fits;
            }
            if (ok) {
                memcpy(&t->data[1], sum, sizeof(sum));
                return true;
            }
        }
    }
    return queue_push(REPORT_MOUSE, data, MOUSE_REPORT_LEN);
}
