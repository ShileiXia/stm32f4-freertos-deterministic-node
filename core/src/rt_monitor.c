#include "rt_monitor.h"

void wcet_init(wcet_stats_t *st, uint32_t budget_cycles) {
    if (st == NULL) {
        return;
    }
    st->last_cycles = 0U;
    st->min_cycles = 0xFFFFFFFFU;
    st->max_cycles = 0U;
    st->ewma_cycles = 0U;
    st->budget_cycles = budget_cycles;
    st->sample_count = 0U;
    st->deadline_misses = 0U;
}

uint32_t wcet_record_span(wcet_stats_t *st, uint32_t start_cyc, uint32_t end_cyc) {
    const uint32_t delta = end_cyc - start_cyc; /* Unsigned modulo-2^32 wraparound safe. */
    if (st == NULL) {
        return delta;
    }
    st->last_cycles = delta;
    if (delta < st->min_cycles) {
        st->min_cycles = delta;
    }
    if (delta > st->max_cycles) {
        st->max_cycles = delta;
    }
    if (st->sample_count == 0U) {
        st->ewma_cycles = delta;
    } else {
        /* Integer EWMA (alpha = 1/8) without floating point dependency. */
        st->ewma_cycles = st->ewma_cycles - (st->ewma_cycles >> 3U) + (delta >> 3U);
    }
    st->sample_count += 1U;
    if (st->budget_cycles > 0U && delta > st->budget_cycles) {
        st->deadline_misses += 1U;
    }
    return delta;
}

void rt_stack_paint(uint32_t *base, size_t word_count) {
    if (base == NULL) {
        return;
    }
    for (size_t i = 0; i < word_count; ++i) {
        base[i] = RT_STACK_PAINT_PATTERN;
    }
}

size_t rt_stack_unused_words(const uint32_t *base, size_t word_count) {
    if (base == NULL) {
        return 0U;
    }
    size_t unused = 0U;
    /* ARM descending stack grows from base[word_count-1] down toward base[0]. */
    while (unused < word_count && base[unused] == RT_STACK_PAINT_PATTERN) {
        unused += 1U;
    }
    return unused;
}

size_t rt_stack_used_peak_words(const uint32_t *base, size_t word_count) {
    return word_count - rt_stack_unused_words(base, word_count);
}
