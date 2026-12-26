#ifndef DET_WDG_SUPERVISOR_H_
#define DET_WDG_SUPERVISOR_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t required_mask;
    uint32_t seen_mask;
    uint32_t window_start_ms;
    uint32_t timeout_ms;
    uint32_t feed_count;
    uint32_t missed_count;
    uint32_t last_missed_mask;
} wdg_supervisor_t;

typedef enum {
    WDG_DECISION_WAIT = 0,
    WDG_DECISION_FEED = 1,
    WDG_DECISION_TIMEOUT = 2
} wdg_decision_t;

void wdg_supervisor_init(
    wdg_supervisor_t *sup,
    uint32_t required_mask,
    uint32_t timeout_ms,
    uint32_t now_ms);

void wdg_supervisor_checkin(wdg_supervisor_t *sup, uint32_t task_bit);

/*
 * Feed hardware IWDG only when ALL required task bits check in before timeout_ms.
 * Unsigned delta handles 32-bit tick wraparound safely.
 */
wdg_decision_t wdg_supervisor_evaluate(wdg_supervisor_t *sup, uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif /* DET_WDG_SUPERVISOR_H_ */
