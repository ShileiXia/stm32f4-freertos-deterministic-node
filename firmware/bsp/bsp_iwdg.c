#include "stm32f407_regs.h"

void bsp_iwdg_init(uint32_t timeout_ms) {
    /* LSI ~32 kHz, prescaler /64 -> 500 Hz (2 ms per tick). */
    uint32_t ticks = timeout_ms / 2U;
    if (ticks == 0U) {
        ticks = 1U;
    }
    if (ticks > 0x0FFFU) {
        ticks = 0x0FFFU;
    }
    IWDG_KR = IWDG_KEY_UNLOCK;
    IWDG_PR = 4U; /* /64 */
    IWDG_RLR = ticks;
    while ((IWDG_SR & 0x03U) != 0U) {
    }
    IWDG_KR = IWDG_KEY_RELOAD;
    IWDG_KR = IWDG_KEY_START;
}

void bsp_iwdg_feed(void) {
    IWDG_KR = IWDG_KEY_RELOAD;
}
