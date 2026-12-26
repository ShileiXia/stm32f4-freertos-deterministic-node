#include "nvm_pingpong.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SIM_SECTOR_SIZE 512U

typedef struct {
    uint8_t mem[2][SIM_SECTOR_SIZE];
    bool inject_active;
    bool fail_erase;
    size_t write_budget;
    size_t written_so_far;
    bool fail_next_read;
} sim_flash_t;

static int sim_read(void *ctx, uint8_t sector_idx, size_t offset, uint8_t *buf, size_t len) {
    sim_flash_t *f = (sim_flash_t *)ctx;
    if (sector_idx >= 2U || offset + len > SIM_SECTOR_SIZE) {
        return -1;
    }
    if (f->fail_next_read) {
        f->fail_next_read = false;
        return -2;
    }
    (void)memcpy(buf, &f->mem[sector_idx][offset], len);
    return 0;
}

static int sim_program(void *ctx, uint8_t sector_idx, size_t offset, const uint8_t *buf, size_t len) {
    sim_flash_t *f = (sim_flash_t *)ctx;
    if (sector_idx >= 2U || offset + len > SIM_SECTOR_SIZE) {
        return -1;
    }
    for (size_t i = 0; i < len; ++i) {
        if (f->inject_active && f->written_so_far >= f->write_budget) {
            /* Simulate torn half-byte power loss right before aborting. */
            f->mem[sector_idx][offset + i] &= (uint8_t)(buf[i] | 0xF0U);
            return -9;
        }
        /* NOR Flash can only clear bits 1 -> 0 during program. */
        f->mem[sector_idx][offset + i] &= buf[i];
        f->written_so_far += 1U;
    }
    return 0;
}

static int sim_erase(void *ctx, uint8_t sector_idx) {
    sim_flash_t *f = (sim_flash_t *)ctx;
    if (sector_idx >= 2U) {
        return -1;
    }
    if (f->fail_erase) {
        /* Half-erased corrupted pattern simulating erase power loss. */
        for (size_t i = 0; i < SIM_SECTOR_SIZE / 2U; ++i) {
            f->mem[sector_idx][i] = 0xFFU;
        }
        f->fail_erase = false;
        return -8;
    }
    (void)memset(f->mem[sector_idx], 0xFF, SIM_SECTOR_SIZE);
    return 0;
}

static void fill_pattern(uint8_t *buf, size_t len, uint8_t seed) {
    for (size_t i = 0; i < len; ++i) {
        buf[i] = (uint8_t)(seed ^ (uint8_t)(i * 29U + 7U));
    }
}

int main(void) {
    sim_flash_t flash;
    (void)memset(&flash, 0xFF, sizeof(flash));
    flash.inject_active = false;
    flash.fail_erase = false;
    flash.write_budget = 0U;
    flash.written_so_far = 0U;
    flash.fail_next_read = false;

    nvm_flash_ops_t ops = {
        .read = sim_read,
        .program = sim_program,
        .erase_sector = sim_erase,
        .ctx = &flash,
        .sector_size = SIM_SECTOR_SIZE
    };

    nvm_pingpong_t nvm;
    uint8_t rx_buf[NVM_PINGPONG_MAX_PAYLOAD];
    size_t rx_len = 0U;
    uint16_t rx_ver = 0U;

    /* 1. Blank Flash must report NVM_ERR_NO_VALID_RECORD. */
    assert(nvm_pingpong_init(&nvm, &ops, rx_buf, sizeof(rx_buf), &rx_len, &rx_ver) == NVM_ERR_NO_VALID_RECORD);

    /* 2. Save 20 sequential versions across alternating sectors and remount each time. */
    const size_t payload_len = 120U;
    uint8_t expected[120];
    uint16_t expected_ver = 1U;
    for (uint8_t i = 1U; i <= 20U; ++i) {
        fill_pattern(expected, payload_len, i);
        expected_ver = (uint16_t)(100U + i);
        assert(nvm_pingpong_save(&nvm, expected, payload_len, expected_ver) == NVM_OK);
        assert(nvm.active_seq == i);

        nvm_pingpong_t remount;
        assert(nvm_pingpong_init(&remount, &ops, rx_buf, sizeof(rx_buf), &rx_len, &rx_ver) == NVM_OK);
        assert(remount.active_seq == i);
        assert(rx_len == payload_len);
        assert(rx_ver == expected_ver);
        assert(memcmp(rx_buf, expected, payload_len) == 0);
    }

    /* 3. Exhaustive torn-write power-loss sweep across ALL 140 byte cut points (0..139). */
    const uint32_t safe_seq = nvm.active_seq;
    const uint8_t safe_sector = nvm.active_sector;
    uint8_t torn_payload[120];
    fill_pattern(torn_payload, payload_len, 0xEEU);

    size_t tested_cuts = 0U;
    for (size_t cut = 0U; cut < (sizeof(nvm_header_t) + payload_len); ++cut) {
        flash.inject_active = true;
        flash.written_so_far = 0U;
        flash.write_budget = cut;

        const nvm_status_t st = nvm_pingpong_save(&nvm, torn_payload, payload_len, 999U);
        assert(st != NVM_OK);
        flash.inject_active = false;

        nvm_pingpong_t recovered;
        assert(nvm_pingpong_init(&recovered, &ops, rx_buf, sizeof(rx_buf), &rx_len, &rx_ver) == NVM_OK);
        assert(recovered.active_sector == safe_sector);
        assert(recovered.active_seq == safe_seq);
        assert(rx_ver == expected_ver);
        assert(memcmp(rx_buf, expected, payload_len) == 0);
        tested_cuts += 1U;
    }

    /* 4. Mid-erase power loss must preserve active sector intact. */
    flash.fail_erase = true;
    assert(nvm_pingpong_save(&nvm, torn_payload, payload_len, 888U) == NVM_ERR_ERASE_FAIL);
    nvm_pingpong_t after_erase_fail;
    assert(nvm_pingpong_init(&after_erase_fail, &ops, rx_buf, sizeof(rx_buf), &rx_len, &rx_ver) == NVM_OK);
    assert(after_erase_fail.active_seq == safe_seq);
    assert(memcmp(rx_buf, expected, payload_len) == 0);

    /* 5. Commit marker corruption in standby sector must fall back to valid sector. */
    const uint8_t standby = (uint8_t)(1U - safe_sector);
    flash.inject_active = false;
    assert(nvm_pingpong_save(&nvm, torn_payload, payload_len, 500U) == NVM_OK);
    /* Corrupt one payload byte in the newly written sector -> CRC mismatch forces fallback. */
    flash.mem[standby][sizeof(nvm_header_t) + 17U] ^= 0x10U;
    nvm_pingpong_t after_bitflip;
    assert(nvm_pingpong_init(&after_bitflip, &ops, rx_buf, sizeof(rx_buf), &rx_len, &rx_ver) == NVM_OK);
    assert(after_bitflip.active_sector == safe_sector);
    assert(after_bitflip.active_seq == safe_seq);
    assert(after_bitflip.recovery_fallback_count == 1U);

    /* 6. Readback failure must abort save without flipping active sector. */
    flash.fail_next_read = true;
    assert(nvm_pingpong_save(&after_bitflip, torn_payload, payload_len, 501U) == NVM_ERR_READ_FAIL);
    assert(after_bitflip.active_sector == safe_sector);

    /* 7. Undersized caller buffer must be rejected instead of silently skipping copy. */
    uint8_t tiny_buf[8];
    nvm_pingpong_t small_cap_nvm;
    assert(nvm_pingpong_init(&small_cap_nvm, &ops, tiny_buf, sizeof(tiny_buf), &rx_len, &rx_ver) != NVM_OK);
    assert(!small_cap_nvm.valid_loaded);

    (void)printf("[PASS] test_nvm_powerloss (tested_cuts=%zu, pingpong_cycles=20, bitflip_fallback=1)\n",
                 tested_cuts);
    return 0;
}
