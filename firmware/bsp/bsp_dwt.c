#include "stm32f407_regs.h"

void bsp_dwt_init(void) {
    COREDEBUG_DEMCR |= DEMCR_TRCENA;
    DWT_LAR = 0xC5ACCE55U;
    DWT_CYCCNT = 0U;
    DWT_CTRL |= DWT_CTRL_CYCCNTENA;
}

uint32_t bsp_dwt_cycles(void) {
    return DWT_CYCCNT;
}
