#include "can_protocol.h"

#include "crc32.h"

#include <string.h>

void can_router_init(can_router_t *r) {
    if (r == NULL) {
        return;
    }
    (void)memset(r, 0, sizeof(*r));
}

bool can_encode_cmd(uint32_t std_id, const can_cmd_msg_t *msg, can_frame_t *out) {
    if (msg == NULL || out == NULL || std_id > 0x7FFU) {
        return false;
    }
    out->std_id = std_id;
    out->dlc = CAN_FRAME_MAX_DLC;
    out->data[0] = msg->seq;
    out->data[1] = msg->opcode;
    out->data[2] = (uint8_t)(msg->param >> 8U);
    out->data[3] = (uint8_t)(msg->param & 0xFFU);
    out->data[4] = 0U;
    out->data[5] = 0U;
    const uint16_t crc = det_crc16_ccitt(out->data, 6U);
    out->data[6] = (uint8_t)(crc >> 8U);
    out->data[7] = (uint8_t)(crc & 0xFFU);
    return true;
}

bool can_decode_cmd(const can_frame_t *frame, can_cmd_msg_t *out) {
    if (frame == NULL || out == NULL || frame->dlc != CAN_FRAME_MAX_DLC) {
        return false;
    }
    const uint16_t rx_crc = (uint16_t)(((uint16_t)frame->data[6] << 8U) | (uint16_t)frame->data[7]);
    const uint16_t calc_crc = det_crc16_ccitt(frame->data, 6U);
    if (rx_crc != calc_crc) {
        return false;
    }
    out->seq = frame->data[0];
    out->opcode = frame->data[1];
    out->param = (uint16_t)(((uint16_t)frame->data[2] << 8U) | (uint16_t)frame->data[3]);
    return true;
}

bool can_encode_telem(uint32_t std_id, const can_telem_msg_t *msg, can_frame_t *out) {
    if (msg == NULL || out == NULL || std_id > 0x7FFU) {
        return false;
    }
    out->std_id = std_id;
    out->dlc = CAN_FRAME_MAX_DLC;
    out->data[0] = msg->seq;
    out->data[1] = msg->state_flags;
    out->data[2] = (uint8_t)(msg->wcet_us >> 8U);
    out->data[3] = (uint8_t)(msg->wcet_us & 0xFFU);
    out->data[4] = (uint8_t)(msg->min_stack_words >> 8U);
    out->data[5] = (uint8_t)(msg->min_stack_words & 0xFFU);
    const uint16_t crc = det_crc16_ccitt(out->data, 6U);
    out->data[6] = (uint8_t)(crc >> 8U);
    out->data[7] = (uint8_t)(crc & 0xFFU);
    return true;
}

bool can_decode_telem(const can_frame_t *frame, can_telem_msg_t *out) {
    if (frame == NULL || out == NULL || frame->dlc != CAN_FRAME_MAX_DLC) {
        return false;
    }
    const uint16_t rx_crc = (uint16_t)(((uint16_t)frame->data[6] << 8U) | (uint16_t)frame->data[7]);
    if (rx_crc != det_crc16_ccitt(frame->data, 6U)) {
        return false;
    }
    out->seq = frame->data[0];
    out->state_flags = frame->data[1];
    out->wcet_us = (uint16_t)(((uint16_t)frame->data[2] << 8U) | (uint16_t)frame->data[3]);
    out->min_stack_words = (uint16_t)(((uint16_t)frame->data[4] << 8U) | (uint16_t)frame->data[5]);
    return true;
}

bool can_router_ingest_rx(can_router_t *r, const can_frame_t *frame) {
    if (r == NULL || frame == NULL) {
        return false;
    }
    if (frame->dlc != CAN_FRAME_MAX_DLC) {
        r->rx_invalid_frames += 1U;
        return false;
    }
    if (frame->std_id != CAN_CMD_ID_BASE && frame->std_id != CAN_CMD_ID_ESTOP) {
        r->rx_invalid_frames += 1U;
        return false;
    }

    can_cmd_msg_t msg;
    if (!can_decode_cmd(frame, &msg)) {
        r->rx_crc_errors += 1U;
        return false;
    }

    const bool is_estop = (frame->std_id == CAN_CMD_ID_ESTOP);
    if (is_estop) {
        r->rx_estop_count += 1U;
        /* Preempt front of ring buffer; overwrite oldest tail entry if completely full. */
        if (r->cmd_fifo.count == CAN_CMD_FIFO_CAP) {
            r->cmd_fifo.tail = (uint16_t)((r->cmd_fifo.tail + CAN_CMD_FIFO_CAP - 1U) % CAN_CMD_FIFO_CAP);
            r->cmd_fifo.count = (uint16_t)(r->cmd_fifo.count - 1U);
            r->cmd_fifo.overflow_drops += 1U;
        }
        r->cmd_fifo.head = (uint16_t)((r->cmd_fifo.head + CAN_CMD_FIFO_CAP - 1U) % CAN_CMD_FIFO_CAP);
        r->cmd_fifo.items[r->cmd_fifo.head] = msg;
        r->cmd_fifo.count = (uint16_t)(r->cmd_fifo.count + 1U);
        return true;
    }

    if (r->cmd_fifo.count >= CAN_CMD_FIFO_CAP) {
        r->cmd_fifo.overflow_drops += 1U;
        return false;
    }
    r->cmd_fifo.items[r->cmd_fifo.tail] = msg;
    r->cmd_fifo.tail = (uint16_t)((r->cmd_fifo.tail + 1U) % CAN_CMD_FIFO_CAP);
    r->cmd_fifo.count = (uint16_t)(r->cmd_fifo.count + 1U);
    return true;
}

bool can_router_pop_cmd(can_router_t *r, can_cmd_msg_t *out) {
    if (r == NULL || out == NULL || r->cmd_fifo.count == 0U) {
        return false;
    }
    *out = r->cmd_fifo.items[r->cmd_fifo.head];
    r->cmd_fifo.head = (uint16_t)((r->cmd_fifo.head + 1U) % CAN_CMD_FIFO_CAP);
    r->cmd_fifo.count = (uint16_t)(r->cmd_fifo.count - 1U);
    return true;
}

bool can_router_publish_telem(can_router_t *r, uint8_t slot_idx, const can_frame_t *frame) {
    if (r == NULL || frame == NULL || slot_idx >= CAN_TELEM_SLOT_COUNT || frame->dlc > CAN_FRAME_MAX_DLC) {
        return false;
    }
    can_telem_slot_t *slot = &r->telem_slots[slot_idx];
    if (slot->pending) {
        slot->overwrite_count += 1U;
    }
    slot->frame = *frame;
    slot->pending = true;
    return true;
}

bool can_router_take_telem(can_router_t *r, uint8_t slot_idx, can_frame_t *out) {
    if (r == NULL || out == NULL || slot_idx >= CAN_TELEM_SLOT_COUNT) {
        return false;
    }
    can_telem_slot_t *slot = &r->telem_slots[slot_idx];
    if (!slot->pending) {
        return false;
    }
    *out = slot->frame;
    slot->pending = false;
    return true;
}
