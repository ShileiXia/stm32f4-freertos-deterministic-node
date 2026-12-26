#include "wdg_supervisor.h"

#include <stddef.h>

void wdg_supervisor_init(
    wdg_supervisor_t *sup,
    uint32_t required_mask,
    uint32_t timeout_ms,
    uint32_t now_ms) {
    if (sup == NULL) {
        return;
    }
    sup->required_mask = required_mask;
    sup->seen_mask = 0U;
    sup->window_start_ms = now_ms;
    sup->timeout_ms = timeout_ms;
    sup->feed_count = 0U;
    sup->missed_count = 0U;
    sup->last_missed_mask = 0U;
}

void wdg_supervisor_checkin(wdg_supervisor_t *sup, uint32_t task_bit) {
    if (sup == NULL) {
        return;
    }
    sup->seen_mask |= (task_bit & sup->required_mask);
}

wdg_decision_t wdg_supervisor_evaluate(wdg_supervisor_t *sup, uint32_t now_ms) {
    if (sup == NULL || sup->required_mask == 0U) {
        return WDG_DECISION_WAIT;
    }
    if ((sup->seen_mask & sup->required_mask) == sup->required_mask) {
        sup->seen_mask = 0U;
        sup->window_start_ms = now_ms;
        sup->feed_count += 1U;
        return WDG_DECISION_FEED;
    }
    const uint32_t elapsed = now_ms - sup->window_start_ms; /* Wraparound-safe. */
    if (elapsed >= sup->timeout_ms) {
        sup->last_missed_mask = sup->required_mask & (~sup->seen_mask);
        sup->missed_count += 1U;
        return WDG_DECISION_TIMEOUT;
    }
    return WDG_DECISION_WAIT;
}
