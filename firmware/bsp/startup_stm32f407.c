#include "fault_blackbox.h"
#include "rt_monitor.h"
#include "stm32f407_regs.h"

#include <stdint.h>

extern uint32_t _sidata;
extern uint32_t _sdata;
extern uint32_t _edata;
extern uint32_t _sbss;
extern uint32_t _ebss;
extern uint32_t _sstack;
extern uint32_t _estack;

extern int main(void);
extern void SVC_Handler(void);
extern void PendSV_Handler(void);
extern void SysTick_Handler(void);
extern void CAN1_RX0_IRQHandler(void);

/* Retained fault blackbox placed in NOLOAD .noinit SRAM section. */
__attribute__((section(".noinit"), aligned(4)))
fault_blackbox_t g_fault_blackbox;

void Reset_Handler(void);
void Default_Handler(void);
void HardFault_Handler(void);
void HardFault_RecordAndReset(const uint32_t *stacked_frame);

void NMI_Handler(void)        __attribute__((weak, alias("Default_Handler")));
void MemManage_Handler(void)  __attribute__((weak, alias("Default_Handler")));
void BusFault_Handler(void)   __attribute__((weak, alias("Default_Handler")));
void UsageFault_Handler(void) __attribute__((weak, alias("Default_Handler")));

typedef void (*isr_fn_t)(void);

__attribute__((section(".isr_vector"), used))
const isr_fn_t g_vector_table[37] = {
    (isr_fn_t)(uintptr_t)&_estack, /* 0: Initial MSP */
    Reset_Handler,                 /* 1: Reset */
    NMI_Handler,                   /* 2: NMI */
    HardFault_Handler,             /* 3: HardFault */
    MemManage_Handler,             /* 4: MemManage */
    BusFault_Handler,              /* 5: BusFault */
    UsageFault_Handler,            /* 6: UsageFault */
    0, 0, 0, 0,                    /* 7..10: Reserved */
    SVC_Handler,                   /* 11: SVCall (FreeRTOS) */
    0, 0,                          /* 12..13: DebugMon / Reserved */
    PendSV_Handler,                /* 14: PendSV (FreeRTOS) */
    SysTick_Handler,               /* 15: SysTick (FreeRTOS) */
    /* External IRQs 0..20 (IRQ 20 = CAN1_RX0) */
    Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    CAN1_RX0_IRQHandler
};

void Reset_Handler(void) {
    /* Enable FPU CP10/CP11 full access before any hard-float code runs. */
    SCB_CPACR |= (0xFU << 20U);
    __asm__ volatile("dsb" ::: "memory");
    __asm__ volatile("isb" ::: "memory");

    /* Copy initialized .data from Flash to SRAM. */
    uint32_t *src = &_sidata;
    uint32_t *dst = &_sdata;
    while (dst < &_edata) {
        *dst++ = *src++;
    }

    /* Zero-initialize .bss (intentionally skipping .noinit). */
    dst = &_sbss;
    while (dst < &_ebss) {
        *dst++ = 0U;
    }

    /* Paint main stack below current SP with watermark pattern for peak inspection. */
    uintptr_t cur_sp = 0U;
    __asm__ volatile("mov %0, sp" : "=r"(cur_sp));
    uint32_t *sp_limit = (uint32_t *)cur_sp;
    for (uint32_t *p = &_sstack; p < sp_limit; ++p) {
        *p = RT_STACK_PAINT_PATTERN;
    }

    (void)main();
    for (;;) {
    }
}

void Default_Handler(void) {
    for (;;) {
    }
}

void HardFault_RecordAndReset(const uint32_t *stacked_frame) {
    blackbox_record_hardfault(
        &g_fault_blackbox,
        stacked_frame,
        SCB_CFSR,
        SCB_HFSR,
        SCB_MMFAR,
        SCB_BFAR);
    SCB_AIRCR = SCB_AIRCR_RESET_KEY;
    for (;;) {
    }
}

__attribute__((naked)) void HardFault_Handler(void) {
    __asm__ volatile(
        "tst lr, #4                       \n"
        "ite eq                           \n"
        "mrseq r0, msp                    \n"
        "mrsne r0, psp                    \n"
        "b HardFault_RecordAndReset       \n"
    );
}
