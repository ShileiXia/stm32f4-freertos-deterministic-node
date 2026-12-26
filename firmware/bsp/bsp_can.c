#include "stm32f407_regs.h"

#include <stddef.h>

static void (*s_rx_cb)(uint32_t std_id, const uint8_t *data, uint8_t dlc) = NULL;

void bsp_can_set_rx_callback(void (*cb)(uint32_t std_id, const uint8_t *data, uint8_t dlc)) {
    s_rx_cb = cb;
}

void bsp_can_init_500k(void) {
    RCC_AHB1ENR |= RCC_AHB1ENR_GPIODEN;
    RCC_APB1ENR |= RCC_APB1ENR_CAN1EN;

    /* PD0 (RX), PD1 (TX) -> Alternate Function AF9 */
    GPIOD_MODER &= ~(0x0FU);
    GPIOD_MODER |= 0x0AU;
    GPIOD_OSPEEDR |= 0x0FU;
    GPIOD_AFRL &= ~(0xFFU);
    GPIOD_AFRL |= 0x99U;

    /* Enter initialization mode. */
    CAN1_MCR &= ~(1U << 1U); /* Exit sleep */
    CAN1_MCR |= (1U << 0U);  /* INRQ */
    while ((CAN1_MSR & (1U << 0U)) == 0U) {
    }

    /* 42 MHz APB1 / (6 * (1 + 11 + 2)) = 500 kbps */
    CAN1_BTR = (5U << 0U) | (10U << 16U) | (1U << 20U) | (0U << 24U);

    /* Open accept-all 32-bit mask filter bank 0 -> FIFO 0. */
    CAN1_FMR |= 1U;
    CAN1_FA1R &= ~1U;
    CAN1_FM1R &= ~1U;
    CAN1_FS1R |= 1U;
    CAN1_FFA1R &= ~1U;
    CAN1_F0R1 = 0U;
    CAN1_F0R2 = 0U;
    CAN1_FA1R |= 1U;
    CAN1_FMR &= ~1U;

    /* Leave init mode and enable RX FIFO 0 message pending IRQ. */
    CAN1_MCR &= ~(1U << 0U);
    while ((CAN1_MSR & (1U << 0U)) != 0U) {
    }
    CAN1_IER |= (1U << 1U); /* FMPIE0 */

    /* Set NVIC priority compatible with FreeRTOS FromISR API (>= configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY). */
    NVIC_IPR_BASE[CAN1_RX0_IRQn] = (uint8_t)(6U << 4U);
    NVIC_ISER0 = (1U << CAN1_RX0_IRQn);
}

int bsp_can_try_send(uint32_t std_id, const uint8_t *data, uint8_t dlc) {
    if (data == NULL || dlc > 8U) {
        return -1;
    }
    if ((CAN1_TSR & (1U << 26U)) == 0U) {
        return -2; /* Mailbox 0 busy (non-blocking). */
    }
    uint32_t lo = 0U;
    uint32_t hi = 0U;
    for (uint8_t i = 0U; i < dlc; ++i) {
        if (i < 4U) {
            lo |= ((uint32_t)data[i] << (uint32_t)(i * 8U));
        } else {
            hi |= ((uint32_t)data[i] << (uint32_t)((i - 4U) * 8U));
        }
    }
    CAN1_TDT0R = dlc;
    CAN1_TDL0R = lo;
    CAN1_TDH0R = hi;
    CAN1_TI0R = ((std_id & 0x7FFU) << 21U) | 1U; /* TXRQ */
    return 0;
}

void CAN1_RX0_IRQHandler(void) {
    while ((CAN1_RF0R & 0x03U) != 0U) {
        const uint32_t std_id = (CAN1_RI0R >> 21U) & 0x7FFU;
        const uint8_t dlc = (uint8_t)(CAN1_RDT0R & 0x0FU);
        const uint32_t lo = CAN1_RDL0R;
        const uint32_t hi = CAN1_RDH0R;
        uint8_t buf[8];
        for (uint8_t i = 0U; i < 4U; ++i) {
            buf[i] = (uint8_t)(lo >> (uint32_t)(i * 8U));
            buf[i + 4U] = (uint8_t)(hi >> (uint32_t)(i * 8U));
        }
        CAN1_RF0R |= (1U << 5U); /* RFOM0: release mailbox */
        if (s_rx_cb != NULL) {
            s_rx_cb(std_id, buf, dlc);
        }
    }
}
