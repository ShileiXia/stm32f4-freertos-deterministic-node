#ifndef DET_CRC32_H_
#define DET_CRC32_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* IEEE 802.3 CRC32 (compact 16-entry nibble table, 64 B Flash). */
uint32_t det_crc32_update(uint32_t crc, const uint8_t *data, size_t len);
uint32_t det_crc32(const uint8_t *data, size_t len);

/* CCITT-FALSE CRC16 (0x1021, init 0xFFFF) for compact CAN frame integrity. */
uint16_t det_crc16_ccitt(const uint8_t *data, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* DET_CRC32_H_ */
