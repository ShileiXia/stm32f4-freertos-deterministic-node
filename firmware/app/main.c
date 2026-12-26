#include "app_tasks.h"

#include "FreeRTOS.h"
#include "fault_blackbox.h"
#include "stm32f407_regs.h"
#include "task.h"

int main(void) {
    const uint32_t reset_flags = RCC_CSR;
    RCC_CSR |= RCC_CSR_RMVF;

    /* Recover prior fault blackbox from NOLOAD .noinit SRAM before scheduler starts. */
    (void)blackbox_init_or_recover(&g_fault_blackbox, reset_flags);

    bsp_dwt_init();
    bsp_can_init_500k();
    app_tasks_init_and_create();
    bsp_iwdg_init(1000U);

    vTaskStartScheduler();
    for (;;) {
    }
}
