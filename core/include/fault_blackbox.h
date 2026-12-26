#ifndef DET_FAULT_BLACKBOX_H_
#define DET_FAULT_BLACKBOX_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BLACKBOX_MAGIC_A 0xB1ACCB0CU
#define BLACKBOX_MAGIC_B 0x5EED2026U

typedef enum {
    BB_FAULT_NONE = 0U,
    BB_FAULT_HARDFAULT = 1U,
    BB_FAULT_WATCHDOG_TIMEOUT = 2U,
    BB_FAULT_STACK_OVERFLOW = 3U
} blackbox_fault_kind_t;

/* Fits strictly inside a 256-byte NOLOAD .noinit SRAM section. */
typedef struct {
    uint32_t magic_a;
    uint32_t magic_b;
    uint32_t boot_count;
    uint32_t last_reset_flags;
    uint32_t last_fault_kind;
    uint32_t fault_count;
    uint32_t wdg_missed_mask;
    uint32_t stack_overflow_task_id;
    uint32_t hf_pc;
    uint32_t hf_lr;
    uint32_t hf_psr;
    uint32_t hf_r0;
    uint32_t hf_r1;
    uint32_t hf_r2;
    uint32_t hf_r3;
    uint32_t hf_cfsr;
    uint32_t hf_hfsr;
    uint32_t hf_mmfar;
    uint32_t hf_bfar;
    uint32_t reserved[4];
    uint32_t crc32;
} fault_blackbox_t;

_Static_assert(sizeof(fault_blackbox_t) <= 256U, "fault_blackbox_t exceeds 256 B .noinit budget");

/*
 * Validate magic + CRC32 across reset. Returns true if valid prior state was
 * recovered; returns false and re-initializes cleanly on cold boot or corruption.
 */
bool blackbox_init_or_recover(fault_blackbox_t *bb, uint32_t reset_flags);

void blackbox_record_hardfault(
    fault_blackbox_t *bb,
    const uint32_t stacked_frame[8],
    uint32_t cfsr,
    uint32_t hfsr,
    uint32_t mmfar,
    uint32_t bfar);

void blackbox_record_wdg_timeout(fault_blackbox_t *bb, uint32_t missed_mask);
void blackbox_record_stack_overflow(fault_blackbox_t *bb, uint32_t task_id);
bool blackbox_is_valid(const fault_blackbox_t *bb);
void blackbox_clear_last_fault(fault_blackbox_t *bb);

#ifdef __cplusplus
}
#endif

#endif /* DET_FAULT_BLACKBOX_H_ */
