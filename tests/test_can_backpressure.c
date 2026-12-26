#include "can_protocol.h"

#include <assert.h>
#include <stdio.h>

int main(void) {
    can_router_t r;
    can_router_init(&r);

    /* 1. Reject invalid DLC and corrupted CRC16 frames. */
    can_frame_t bad_dlc = {.std_id = CAN_CMD_ID_BASE, .dlc = 5U, .data = {0}};
    assert(!can_router_ingest_rx(&r, &bad_dlc));
    assert(r.rx_invalid_frames == 1U);

    can_cmd_msg_t cmd = {.seq = 1U, .opcode = 0x10U, .param = 0x1234U};
    can_frame_t fr;
    assert(can_encode_cmd(CAN_CMD_ID_BASE, &cmd, &fr));
    fr.data[2] ^= 0x01U; /* Flip one payload bit */
    assert(!can_router_ingest_rx(&r, &fr));
    assert(r.rx_crc_errors == 1U);

    /* 2. Fill normal command FIFO completely and verify overflow drop protection. */
    for (uint8_t i = 0U; i < CAN_CMD_FIFO_CAP; ++i) {
        can_cmd_msg_t m = {.seq = i, .opcode = 0x01U, .param = (uint16_t)(100U + i)};
        assert(can_encode_cmd(CAN_CMD_ID_BASE, &m, &fr));
        assert(can_router_ingest_rx(&r, &fr));
    }
    can_cmd_msg_t extra = {.seq = 99U, .opcode = 0x02U, .param = 999U};
    assert(can_encode_cmd(CAN_CMD_ID_BASE, &extra, &fr));
    assert(!can_router_ingest_rx(&r, &fr));
    assert(r.cmd_fifo.overflow_drops == 1U);

    /* 3. High-priority ESTOP must preempt front of full FIFO. */
    can_cmd_msg_t estop = {.seq = 0xFEU, .opcode = 0xFFU, .param = 0xBEEFU};
    assert(can_encode_cmd(CAN_CMD_ID_ESTOP, &estop, &fr));
    assert(can_router_ingest_rx(&r, &fr));
    assert(r.rx_estop_count == 1U);

    can_cmd_msg_t popped;
    assert(can_router_pop_cmd(&r, &popped));
    assert(popped.seq == 0xFEU && popped.opcode == 0xFFU && popped.param == 0xBEEFU);

    /* Drain remaining 15 normal commands (FIFO order preserved). */
    for (uint8_t i = 0U; i < CAN_CMD_FIFO_CAP - 1U; ++i) {
        assert(can_router_pop_cmd(&r, &popped));
        assert(popped.seq == i);
    }
    assert(!can_router_pop_cmd(&r, &popped));

    /* 4. Telemetry backpressure slot must overwrite stale frames without blocking. */
    for (uint8_t seq = 1U; seq <= 5U; ++seq) {
        can_telem_msg_t tm = {.seq = seq, .state_flags = 0x03U, .wcet_us = (uint16_t)(10U + seq), .min_stack_words = 128U};
        assert(can_encode_telem(CAN_TELEM_ID_HEARTBEAT, &tm, &fr));
        assert(can_router_publish_telem(&r, 0U, &fr));
    }
    assert(r.telem_slots[0].overwrite_count == 4U);

    can_frame_t out_fr;
    assert(can_router_take_telem(&r, 0U, &out_fr));
    can_telem_msg_t dec_tm;
    assert(can_decode_telem(&out_fr, &dec_tm));
    assert(dec_tm.seq == 5U && dec_tm.wcet_us == 15U && dec_tm.min_stack_words == 128U);
    assert(!can_router_take_telem(&r, 0U, &out_fr));

    (void)printf("[PASS] test_can_backpressure\n");
    return 0;
}
