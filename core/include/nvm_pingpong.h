#ifndef DET_NVM_PINGPONG_H_
#define DET_NVM_PINGPONG_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NVM_PINGPONG_MAGIC         0x4E564D31U
#define NVM_PINGPONG_COMMIT_MARKER 0xA55A3CC3U
#define NVM_PINGPONG_MAX_PAYLOAD   256U

typedef enum {
    NVM_OK = 0,
    NVM_ERR_INVALID_ARG,
    NVM_ERR_NO_VALID_RECORD,
    NVM_ERR_ERASE_FAIL,
    NVM_ERR_WRITE_FAIL,
    NVM_ERR_READ_FAIL,
    NVM_ERR_VERIFY_FAIL
} nvm_status_t;

typedef struct {
    uint32_t magic;
    uint32_t seq;
    uint16_t payload_len;
    uint16_t version;
    uint32_t crc32;
    uint32_t commit_marker; /* Always programmed LAST after full readback verify. */
} nvm_header_t;

/* Abstract Flash HAL callbacks; return 0 on success, non-zero on failure/power-loss. */
typedef struct {
    int (*read)(void *ctx, uint8_t sector_idx, size_t offset, uint8_t *buf, size_t len);
    int (*program)(void *ctx, uint8_t sector_idx, size_t offset, const uint8_t *buf, size_t len);
    int (*erase_sector)(void *ctx, uint8_t sector_idx);
    void *ctx;
    size_t sector_size;
} nvm_flash_ops_t;

typedef struct {
    nvm_flash_ops_t ops;
    uint8_t active_sector; /* 0 or 1 when valid_loaded is true */
    bool valid_loaded;
    uint32_t active_seq;
    uint16_t active_version;
    uint32_t recovery_fallback_count;
} nvm_pingpong_t;

/*
 * Mount dual-sector NVM, validate both headers + CRC32 + commit_marker, and
 * copy the newest valid record into out_payload (up to out_cap bytes).
 */
nvm_status_t nvm_pingpong_init(
    nvm_pingpong_t *nvm,
    const nvm_flash_ops_t *ops,
    uint8_t *out_payload,
    size_t out_cap,
    size_t *out_len,
    uint16_t *out_version);

/*
 * Atomically persist payload to the standby sector:
 *   1. Erase standby sector.
 *   2. Program header (commit_marker = 0xFFFFFFFFU) + payload.
 *   3. Read back and verify every byte + CRC32.
 *   4. Program commit_marker LAST and perform second readback verify.
 */
nvm_status_t nvm_pingpong_save(
    nvm_pingpong_t *nvm,
    const uint8_t *payload,
    size_t len,
    uint16_t version);

#ifdef __cplusplus
}
#endif

#endif /* DET_NVM_PINGPONG_H_ */
