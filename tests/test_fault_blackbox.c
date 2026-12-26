#include "fault_blackbox.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    fault_blackbox_t bb;

    /* 1. Cold boot with garbage RAM must invalidate and re-initialize cleanly. */
    (void)memset(&bb, 0xCD, sizeof(bb));
    assert(!blackbox_is_valid(&bb));
    assert(!blackbox_init_or_recover(&bb, 0x04000000U));
    assert(blackbox_is_valid(&bb));
    assert(bb.boot_count == 1U);
    assert(bb.fault_count == 0U);

    /* 2. Record HardFault snapshot and survive simulated soft reset. */
    const uint32_t frame[8] = {
        0x11111111U, 0x22222222U, 0x33333333U, 0x44444444U,
        0x55555555U, 0x08001235U, 0x08004568U, 0x61000000U
    };
    blackbox_record_hardfault(&bb, frame, 0x00008200U, 0x40000000U, 0xDEADBEEFU, 0xCAFEBABEU);
    assert(blackbox_init_or_recover(&bb, 0x10000000U));
    assert(bb.boot_count == 2U);
    assert(bb.last_fault_kind == (uint32_t)BB_FAULT_HARDFAULT);
    assert(bb.fault_count == 1U);
    assert(bb.hf_pc == 0x08004568U);
    assert(bb.hf_lr == 0x08001235U);
    assert(bb.hf_bfar == 0xCAFEBABEU);

    /* 3. Record watchdog timeout & stack overflow across subsequent boots. */
    blackbox_record_wdg_timeout(&bb, 0x05U);
    assert(blackbox_init_or_recover(&bb, 0x20000000U));
    assert(bb.boot_count == 3U);
    assert(bb.last_fault_kind == (uint32_t)BB_FAULT_WATCHDOG_TIMEOUT);
    assert(bb.wdg_missed_mask == 0x05U);
    assert(bb.fault_count == 2U);

    blackbox_record_stack_overflow(&bb, 2U);
    assert(bb.last_fault_kind == (uint32_t)BB_FAULT_STACK_OVERFLOW);
    assert(bb.stack_overflow_task_id == 2U);
    assert(bb.fault_count == 3U);

    /* 4. Single-bit SRAM corruption must trigger CRC rejection on next boot. */
    bb.hf_pc ^= 0x00000004U;
    assert(!blackbox_is_valid(&bb));
    assert(!blackbox_init_or_recover(&bb, 0x04000000U));
    assert(bb.boot_count == 1U);
    assert(bb.fault_count == 0U);

    (void)printf("[PASS] test_fault_blackbox\n");
    return 0;
}
