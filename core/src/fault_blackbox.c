#include "fault_blackbox.h"

#include "crc32.h"

#include <string.h>

static uint32_t compute_bb_crc(const fault_blackbox_t *bb) {
    return det_crc32((const uint8_t *)bb, offsetof(fault_blackbox_t, crc32));
}

static void seal_bb(fault_blackbox_t *bb) {
    bb->magic_a = BLACKBOX_MAGIC_A;
    bb->magic_b = BLACKBOX_MAGIC_B;
    bb->crc32 = compute_bb_crc(bb);
}

bool blackbox_is_valid(const fault_blackbox_t *bb) {
    if (bb == NULL) {
        return false;
    }
    if (bb->magic_a != BLACKBOX_MAGIC_A || bb->magic_b != BLACKBOX_MAGIC_B) {
        return false;
    }
    return compute_bb_crc(bb) == bb->crc32;
}

bool blackbox_init_or_recover(fault_blackbox_t *bb, uint32_t reset_flags) {
    if (bb == NULL) {
        return false;
    }
    if (blackbox_is_valid(bb)) {
        bb->boot_count += 1U;
        bb->last_reset_flags = reset_flags;
        seal_bb(bb);
        return true;
    }

    (void)memset(bb, 0, sizeof(*bb));
    bb->boot_count = 1U;
    bb->last_reset_flags = reset_flags;
    bb->last_fault_kind = (uint32_t)BB_FAULT_NONE;
    seal_bb(bb);
    return false;
}

void blackbox_record_hardfault(
    fault_blackbox_t *bb,
    const uint32_t stacked_frame[8],
    uint32_t cfsr,
    uint32_t hfsr,
    uint32_t mmfar,
    uint32_t bfar) {
    if (bb == NULL) {
        return;
    }
    if (!blackbox_is_valid(bb)) {
        (void)memset(bb, 0, sizeof(*bb));
    }
    bb->last_fault_kind = (uint32_t)BB_FAULT_HARDFAULT;
    bb->fault_count += 1U;
    if (stacked_frame != NULL) {
        bb->hf_r0 = stacked_frame[0];
        bb->hf_r1 = stacked_frame[1];
        bb->hf_r2 = stacked_frame[2];
        bb->hf_r3 = stacked_frame[3];
        bb->hf_lr = stacked_frame[5];
        bb->hf_pc = stacked_frame[6];
        bb->hf_psr = stacked_frame[7];
    }
    bb->hf_cfsr = cfsr;
    bb->hf_hfsr = hfsr;
    bb->hf_mmfar = mmfar;
    bb->hf_bfar = bfar;
    seal_bb(bb);
}

void blackbox_record_wdg_timeout(fault_blackbox_t *bb, uint32_t missed_mask) {
    if (bb == NULL) {
        return;
    }
    if (!blackbox_is_valid(bb)) {
        (void)memset(bb, 0, sizeof(*bb));
    }
    bb->last_fault_kind = (uint32_t)BB_FAULT_WATCHDOG_TIMEOUT;
    bb->fault_count += 1U;
    bb->wdg_missed_mask = missed_mask;
    seal_bb(bb);
}

void blackbox_record_stack_overflow(fault_blackbox_t *bb, uint32_t task_id) {
    if (bb == NULL) {
        return;
    }
    if (!blackbox_is_valid(bb)) {
        (void)memset(bb, 0, sizeof(*bb));
    }
    bb->last_fault_kind = (uint32_t)BB_FAULT_STACK_OVERFLOW;
    bb->fault_count += 1U;
    bb->stack_overflow_task_id = task_id;
    seal_bb(bb);
}

void blackbox_clear_last_fault(fault_blackbox_t *bb) {
    if (bb == NULL || !blackbox_is_valid(bb)) {
        return;
    }
    bb->last_fault_kind = (uint32_t)BB_FAULT_NONE;
    bb->wdg_missed_mask = 0U;
    bb->stack_overflow_task_id = 0U;
    seal_bb(bb);
}
