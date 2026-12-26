#ifndef DET_RT_MONITOR_H_
#define DET_RT_MONITOR_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RT_STACK_PAINT_PATTERN 0xA5A5A5A5U

typedef struct {
    uint32_t last_cycles;
    uint32_t min_cycles;
    uint32_t max_cycles;
    uint32_t ewma_cycles;
    uint32_t budget_cycles;
    uint32_t sample_count;
    uint32_t deadline_misses;
} wcet_stats_t;

void wcet_init(wcet_stats_t *st, uint32_t budget_cycles);

/* Unsigned subtraction safely handles 32-bit DWT->CYCCNT wraparound. */
uint32_t wcet_record_span(wcet_stats_t *st, uint32_t start_cyc, uint32_t end_cyc);

/* Paint stack array with 0xA5A5A5A5U and measure high-water usage in words. */
void rt_stack_paint(uint32_t *base, size_t word_count);
size_t rt_stack_unused_words(const uint32_t *base, size_t word_count);
size_t rt_stack_used_peak_words(const uint32_t *base, size_t word_count);

#ifdef __cplusplus
}
#endif

#endif /* DET_RT_MONITOR_H_ */
