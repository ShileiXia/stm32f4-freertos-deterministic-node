#include "nvm_pingpong.h"

#include "crc32.h"

#include <string.h>

static bool is_seq_newer(uint32_t candidate, uint32_t current) {
    /* Wraparound-safe serial number comparison (RFC 1982). */
    return (int32_t)(candidate - current) > 0;
}

static bool validate_sector(
    const nvm_flash_ops_t *ops,
    uint8_t sector_idx,
    nvm_header_t *out_hdr,
    uint8_t *out_payload,
    size_t out_cap) {
    nvm_header_t hdr;
    if (ops->read(ops->ctx, sector_idx, 0U, (uint8_t *)&hdr, sizeof(hdr)) != 0) {
        return false;
    }
    if (hdr.magic != NVM_PINGPONG_MAGIC ||
        hdr.commit_marker != NVM_PINGPONG_COMMIT_MARKER ||
        hdr.payload_len == 0U ||
        hdr.payload_len > NVM_PINGPONG_MAX_PAYLOAD ||
        (sizeof(hdr) + hdr.payload_len) > ops->sector_size) {
        return false;
    }

    uint8_t scratch[NVM_PINGPONG_MAX_PAYLOAD];
    if (ops->read(ops->ctx, sector_idx, sizeof(hdr), scratch, hdr.payload_len) != 0) {
        return false;
    }
    const uint32_t calc_crc = det_crc32(scratch, hdr.payload_len);
    if (calc_crc != hdr.crc32) {
        return false;
    }

    if (out_hdr != NULL) {
        *out_hdr = hdr;
    }
    if (out_payload != NULL) {
        if (hdr.payload_len > out_cap) {
            return false;
        }
        (void)memcpy(out_payload, scratch, hdr.payload_len);
    }
    return true;
}

nvm_status_t nvm_pingpong_init(
    nvm_pingpong_t *nvm,
    const nvm_flash_ops_t *ops,
    uint8_t *out_payload,
    size_t out_cap,
    size_t *out_len,
    uint16_t *out_version) {
    if (nvm == NULL || ops == NULL || ops->read == NULL ||
        ops->program == NULL || ops->erase_sector == NULL ||
        ops->sector_size < (sizeof(nvm_header_t) + NVM_PINGPONG_MAX_PAYLOAD)) {
        return NVM_ERR_INVALID_ARG;
    }

    (void)memset(nvm, 0, sizeof(*nvm));
    nvm->ops = *ops;

    nvm_header_t h0, h1;
    const bool v0 = validate_sector(&nvm->ops, 0U, &h0, NULL, 0U);
    const bool v1 = validate_sector(&nvm->ops, 1U, &h1, NULL, 0U);

    if (!v0 && !v1) {
        return NVM_ERR_NO_VALID_RECORD;
    }

    uint8_t chosen = 0U;
    if (v0 && v1) {
        chosen = is_seq_newer(h1.seq, h0.seq) ? 1U : 0U;
    } else {
        chosen = (uint8_t)(v0 ? 0U : 1U);
        nvm->recovery_fallback_count += 1U;
    }

    nvm_header_t active_hdr;
    if (!validate_sector(&nvm->ops, chosen, &active_hdr, out_payload, out_cap)) {
        return NVM_ERR_READ_FAIL;
    }

    nvm->active_sector = chosen;
    nvm->valid_loaded = true;
    nvm->active_seq = active_hdr.seq;
    nvm->active_version = active_hdr.version;

    if (out_len != NULL) {
        *out_len = active_hdr.payload_len;
    }
    if (out_version != NULL) {
        *out_version = active_hdr.version;
    }
    return NVM_OK;
}

nvm_status_t nvm_pingpong_save(
    nvm_pingpong_t *nvm,
    const uint8_t *payload,
    size_t len,
    uint16_t version) {
    if (nvm == NULL || payload == NULL || len == 0U || len > NVM_PINGPONG_MAX_PAYLOAD) {
        return NVM_ERR_INVALID_ARG;
    }

    const uint8_t target = nvm->valid_loaded ? (uint8_t)(1U - nvm->active_sector) : 0U;
    const uint32_t next_seq = nvm->valid_loaded ? (nvm->active_seq + 1U) : 1U;

    /* 1. Erase standby sector completely. */
    if (nvm->ops.erase_sector(nvm->ops.ctx, target) != 0) {
        return NVM_ERR_ERASE_FAIL;
    }

    /* 2. Program header (commit_marker kept erased 0xFFFFFFFFU) then payload. */
    nvm_header_t hdr;
    hdr.magic = NVM_PINGPONG_MAGIC;
    hdr.seq = next_seq;
    hdr.payload_len = (uint16_t)len;
    hdr.version = version;
    hdr.crc32 = det_crc32(payload, len);
    hdr.commit_marker = 0xFFFFFFFFU;

    const size_t pre_commit_len = offsetof(nvm_header_t, commit_marker);
    if (nvm->ops.program(nvm->ops.ctx, target, 0U, (const uint8_t *)&hdr, pre_commit_len) != 0) {
        return NVM_ERR_WRITE_FAIL;
    }
    if (nvm->ops.program(nvm->ops.ctx, target, sizeof(nvm_header_t), payload, len) != 0) {
        return NVM_ERR_WRITE_FAIL;
    }

    /* 3. Read back header prefix and every payload byte + CRC32 before committing. */
    uint8_t rb_hdr[offsetof(nvm_header_t, commit_marker)];
    if (nvm->ops.read(nvm->ops.ctx, target, 0U, rb_hdr, pre_commit_len) != 0) {
        return NVM_ERR_READ_FAIL;
    }
    if (memcmp(rb_hdr, &hdr, pre_commit_len) != 0) {
        return NVM_ERR_VERIFY_FAIL;
    }

    uint8_t rb_payload[NVM_PINGPONG_MAX_PAYLOAD];
    if (nvm->ops.read(nvm->ops.ctx, target, sizeof(nvm_header_t), rb_payload, len) != 0) {
        return NVM_ERR_READ_FAIL;
    }
    if (memcmp(rb_payload, payload, len) != 0 || det_crc32(rb_payload, len) != hdr.crc32) {
        return NVM_ERR_VERIFY_FAIL;
    }

    /* 4. Program commit_marker LAST and perform second readback verification. */
    const uint32_t marker = NVM_PINGPONG_COMMIT_MARKER;
    if (nvm->ops.program(nvm->ops.ctx, target,
                         offsetof(nvm_header_t, commit_marker),
                         (const uint8_t *)&marker,
                         sizeof(marker)) != 0) {
        return NVM_ERR_WRITE_FAIL;
    }

    uint32_t rb_marker = 0U;
    if (nvm->ops.read(nvm->ops.ctx, target,
                      offsetof(nvm_header_t, commit_marker),
                      (uint8_t *)&rb_marker,
                      sizeof(rb_marker)) != 0) {
        return NVM_ERR_READ_FAIL;
    }
    if (rb_marker != NVM_PINGPONG_COMMIT_MARKER) {
        return NVM_ERR_VERIFY_FAIL;
    }

    nvm->active_sector = target;
    nvm->valid_loaded = true;
    nvm->active_seq = next_seq;
    nvm->active_version = version;
    return NVM_OK;
}
