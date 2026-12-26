#ifndef DET_CAN_PROTOCOL_H_
#define DET_CAN_PROTOCOL_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CAN_FRAME_MAX_DLC       8U
#define CAN_CMD_ID_BASE         0x120U
#define CAN_CMD_ID_ESTOP        0x080U
#define CAN_TELEM_ID_HEARTBEAT  0x220U
#define CAN_CMD_FIFO_CAP        16U
#define CAN_TELEM_SLOT_COUNT    4U

typedef struct {
    uint32_t std_id;
    uint8_t dlc;
    uint8_t data[CAN_FRAME_MAX_DLC];
} can_frame_t;

typedef struct {
    uint8_t seq;
    uint8_t opcode;
    uint16_t param;
} can_cmd_msg_t;

typedef struct {
    uint8_t seq;
    uint8_t state_flags;
    uint16_t wcet_us;
    uint16_t min_stack_words;
} can_telem_msg_t;

/* Fixed-size static ring buffer for high-priority commands (rejects on full). */
typedef struct {
    can_cmd_msg_t items[CAN_CMD_FIFO_CAP];
    uint16_t head;
    uint16_t tail;
    uint16_t count;
    uint32_t overflow_drops;
} can_cmd_fifo_t;

/* Non-blocking latest-value overwrite slot for backpressured telemetry. */
typedef struct {
    can_frame_t frame;
    bool pending;
    uint32_t overwrite_count;
} can_telem_slot_t;

typedef struct {
    can_cmd_fifo_t cmd_fifo;
    can_telem_slot_t telem_slots[CAN_TELEM_SLOT_COUNT];
    uint32_t rx_invalid_frames;
    uint32_t rx_crc_errors;
    uint32_t rx_estop_count;
} can_router_t;

void can_router_init(can_router_t *r);

/* Encode/decode 6-byte payload + 2-byte big-endian CRC16-CCITT (DLC == 8). */
bool can_encode_cmd(uint32_t std_id, const can_cmd_msg_t *msg, can_frame_t *out);
bool can_decode_cmd(const can_frame_t *frame, can_cmd_msg_t *out);

bool can_encode_telem(uint32_t std_id, const can_telem_msg_t *msg, can_frame_t *out);
bool can_decode_telem(const can_frame_t *frame, can_telem_msg_t *out);

/* High-priority ESTOP frames preempt normal FIFO order (pushed to front). */
bool can_router_ingest_rx(can_router_t *r, const can_frame_t *frame);
bool can_router_pop_cmd(can_router_t *r, can_cmd_msg_t *out);

/* Overwrites pending telemetry frame in-place instead of blocking when TX lags. */
bool can_router_publish_telem(can_router_t *r, uint8_t slot_idx, const can_frame_t *frame);
bool can_router_take_telem(can_router_t *r, uint8_t slot_idx, can_frame_t *out);

#ifdef __cplusplus
}
#endif

#endif /* DET_CAN_PROTOCOL_H_ */
