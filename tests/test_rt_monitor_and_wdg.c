#include "rt_monitor.h"
#include "wdg_supervisor.h"

#include <assert.h>
#include <stdio.h>

int main(void) {
    /* 1. DWT 32-bit cycle counter wraparound-safe WCET tracking. */
    wcet_stats_t wcet;
    wcet_init(&wcet, 10000U);

    assert(wcet_record_span(&wcet, 100U, 2100U) == 2000U);
    assert(wcet_record_span(&wcet, 0xFFFFFF00U, 0x00000300U) == 1024U); /* Wraps across 2^32. */
    assert(wcet_record_span(&wcet, 500U, 15500U) == 15000U);            /* Exceeds budget. */

    assert(wcet.min_cycles == 1024U);
    assert(wcet.max_cycles == 15000U);
    assert(wcet.sample_count == 3U);
    assert(wcet.deadline_misses == 1U);

    /* 2. Stack painting and high-water scan. */
    uint32_t stack[64];
    rt_stack_paint(stack, 64U);
    assert(rt_stack_unused_words(stack, 64U) == 64U);
    /* Simulate downward growth using top 19 words. */
    for (size_t i = 45U; i < 64U; ++i) {
        stack[i] = 0x12340000U + (uint32_t)i;
    }
    assert(rt_stack_unused_words(stack, 64U) == 45U);
    assert(rt_stack_used_peak_words(stack, 64U) == 19U);

    /* 3. Multi-task watchdog supervisor: feeds only when ALL bits check in. */
    const uint32_t req = (1U << 0) | (1U << 1) | (1U << 2);
    wdg_supervisor_t sup;
    wdg_supervisor_init(&sup, req, 500U, 0xFFFFFF00U); /* Start near 32-bit tick wrap. */

    wdg_supervisor_checkin(&sup, 1U << 0);
    wdg_supervisor_checkin(&sup, 1U << 2);
    assert(wdg_supervisor_evaluate(&sup, 0xFFFFFF80U) == WDG_DECISION_WAIT);

    /* Missing bit 1 beyond timeout window must trigger TIMEOUT (refuse feed). */
    assert(wdg_supervisor_evaluate(&sup, 0x00000100U) == WDG_DECISION_TIMEOUT);
    assert(sup.last_missed_mask == (1U << 1));
    assert(sup.feed_count == 0U);
    assert(sup.missed_count == 1U);

    /* Once bit 1 recovers, supervisor feeds IWDG and clears seen mask. */
    wdg_supervisor_checkin(&sup, 1U << 1);
    assert(wdg_supervisor_evaluate(&sup, 0x00000110U) == WDG_DECISION_FEED);
    assert(sup.feed_count == 1U);
    assert(sup.seen_mask == 0U);

    (void)printf("[PASS] test_rt_monitor_and_wdg\n");
    return 0;
}
