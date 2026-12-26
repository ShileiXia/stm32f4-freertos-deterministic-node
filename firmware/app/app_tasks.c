#include "app_tasks.h"

#include "can_protocol.h"
#include "FreeRTOS.h"
#include "event_groups.h"
#include "nvm_pingpong.h"
#include "rt_monitor.h"
#include "semphr.h"
#include "stm32f407_regs.h"
#include "task.h"
#include "wdg_supervisor.h"

#include <string.h>

/* Heartbeat event bits monitored jointly by WatchdogTask. */
#define WDG_BIT_CONTROL   (1U << 0U)
#define WDG_BIT_CAN       (1U << 1U)
#define WDG_BIT_STORAGE   (1U << 2U)
#define WDG_BITS_REQUIRED (WDG_BIT_CONTROL | WDG_BIT_CAN | WDG_BIT_STORAGE)

#define CTRL_STACK_WORDS  256U
#define CAN_STACK_WORDS   256U
#define STOR_STACK_WORDS  384U
#define WDG_STACK_WORDS   192U

typedef struct {
    uint32_t tick_seq;
    uint32_t last_cmd_param;
    uint16_t last_wcet_us;
    uint16_t min_stack_words;
    uint8_t state_flags;
    bool config_dirty;
} shared_node_state_t;

/* Static task control blocks & stacks (high-priority stack placed in CCMRAM). */
static StaticTask_t s_ctrl_tcb;
__attribute__((section(".ccmram"), aligned(8)))
static StackType_t s_ctrl_stack[CTRL_STACK_WORDS];

static StaticTask_t s_can_tcb;
static StackType_t s_can_stack[CAN_STACK_WORDS];

static StaticTask_t s_stor_tcb;
static StackType_t s_stor_stack[STOR_STACK_WORDS];

static StaticTask_t s_wdg_tcb;
static StackType_t s_wdg_stack[WDG_STACK_WORDS];

static TaskHandle_t s_ctrl_task_handle = NULL;
static TaskHandle_t s_can_task_handle = NULL;
static TaskHandle_t s_wdg_task_handle = NULL;

/* Static synchronization primitives (zero heap). */
static StaticSemaphore_t s_state_mutex_buf;
static SemaphoreHandle_t s_state_mutex = NULL;

static StaticEventGroup_t s_wdg_ev_buf;
static EventGroupHandle_t s_wdg_ev = NULL;

/* Static subsystem state. */
static shared_node_state_t s_shared;
static wcet_stats_t s_ctrl_wcet;
static can_router_t s_can_router;
static nvm_pingpong_t s_nvm;
static wdg_supervisor_t s_wdg_sup;

/* Minimal STM32F407 Flash callbacks for sectors 10 (0x080C0000) & 11 (0x080E0000). */
static int flash_read_cb(void *ctx, uint8_t sector_idx, size_t offset, uint8_t *buf, size_t len) {
    (void)ctx;
    const uintptr_t base = (sector_idx == 0U) ? 0x080C0000U : 0x080E0000U;
    (void)memcpy(buf, (const void *)(base + offset), len);
    return 0;
}

static int flash_erase_cb(void *ctx, uint8_t sector_idx) {
    (void)ctx;
    const uint32_t hw_sector = (sector_idx == 0U) ? 10U : 11U;
    FLASH_KEYR = FLASH_KEY1;
    FLASH_KEYR = FLASH_KEY2;
    while ((FLASH_SR & FLASH_SR_BSY) != 0U) {
    }
    FLASH_CR = FLASH_CR_SER | (hw_sector << 3U);
    FLASH_CR |= FLASH_CR_STRT;
    while ((FLASH_SR & FLASH_SR_BSY) != 0U) {
    }
    FLASH_CR = FLASH_CR_LOCK;
    return ((FLASH_SR & 0xF2U) == 0U) ? 0 : -1;
}

static int flash_program_cb(void *ctx, uint8_t sector_idx, size_t offset, const uint8_t *buf, size_t len) {
    (void)ctx;
    const uintptr_t base = (sector_idx == 0U) ? 0x080C0000U : 0x080E0000U;
    FLASH_KEYR = FLASH_KEY1;
    FLASH_KEYR = FLASH_KEY2;
    while ((FLASH_SR & FLASH_SR_BSY) != 0U) {
    }
    FLASH_CR = FLASH_CR_PG; /* x8 byte programming for alignment safety */
    volatile uint8_t *dst = (volatile uint8_t *)(base + offset);
    for (size_t i = 0U; i < len; ++i) {
        dst[i] = buf[i];
        while ((FLASH_SR & FLASH_SR_BSY) != 0U) {
        }
    }
    FLASH_CR = FLASH_CR_LOCK;
    return ((FLASH_SR & 0xF2U) == 0U) ? 0 : -1;
}

static void on_can_rx_isr(uint32_t std_id, const uint8_t *data, uint8_t dlc) {
    can_frame_t fr;
    fr.std_id = std_id;
    fr.dlc = dlc;
    for (uint8_t i = 0U; i < 8U; ++i) {
        fr.data[i] = data[i];
    }
    (void)can_router_ingest_rx(&s_can_router, &fr);

    BaseType_t woken = pdFALSE;
    if (s_can_task_handle != NULL) {
        vTaskNotifyGiveFromISR(s_can_task_handle, &woken);
        portYIELD_FROM_ISR(woken);
    }
}

/* Priority 4: 1 kHz deterministic control loop with DWT WCET tracking. */
static void control_task(void *arg) {
    (void)arg;
    TickType_t last_wake = xTaskGetTickCount();
    const TickType_t period = pdMS_TO_TICKS(1U);

    for (;;) {
        const uint32_t t0 = bsp_dwt_cycles();

        if (xSemaphoreTake(s_state_mutex, pdMS_TO_TICKS(1U)) == pdTRUE) {
            s_shared.tick_seq += 1U;
            s_shared.state_flags = (uint8_t)(s_shared.state_flags | 0x01U);
            (void)xSemaphoreGive(s_state_mutex);
        }

        const uint32_t t1 = bsp_dwt_cycles();
        const uint32_t span = wcet_record_span(&s_ctrl_wcet, t0, t1);
        const uint16_t wcet_us = (uint16_t)(span / 168U); /* 168 MHz core clock */

        if (xSemaphoreTake(s_state_mutex, 0U) == pdTRUE) {
            if (wcet_us > s_shared.last_wcet_us) {
                s_shared.last_wcet_us = wcet_us;
            }
            (void)xSemaphoreGive(s_state_mutex);
        }

        (void)xEventGroupSetBits(s_wdg_ev, WDG_BIT_CONTROL);
        vTaskDelayUntil(&last_wake, period);
    }
}

/* Priority 3: Event-driven CAN RX/TX with command FIFO and telemetry backpressure slot. */
static void can_comm_task(void *arg) {
    (void)arg;
    uint8_t tx_seq = 0U;

    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20U));

        for (;;) {
            can_cmd_msg_t cmd;
            taskENTER_CRITICAL();
            const bool has_cmd = can_router_pop_cmd(&s_can_router, &cmd);
            taskEXIT_CRITICAL();
            if (!has_cmd) {
                break;
            }
            if (xSemaphoreTake(s_state_mutex, pdMS_TO_TICKS(2U)) == pdTRUE) {
                s_shared.last_cmd_param = cmd.param;
                s_shared.config_dirty = true;
                (void)xSemaphoreGive(s_state_mutex);
            }
        }

        can_telem_msg_t tm;
        tm.seq = tx_seq++;
        tm.state_flags = 0U;
        tm.wcet_us = 0U;
        tm.min_stack_words = 0U;
        if (xSemaphoreTake(s_state_mutex, pdMS_TO_TICKS(2U)) == pdTRUE) {
            tm.state_flags = s_shared.state_flags;
            tm.wcet_us = s_shared.last_wcet_us;
            tm.min_stack_words = s_shared.min_stack_words;
            (void)xSemaphoreGive(s_state_mutex);
        }

        can_frame_t tx_fr;
        if (can_encode_telem(CAN_TELEM_ID_HEARTBEAT, &tm, &tx_fr)) {
            (void)can_router_publish_telem(&s_can_router, 0U, &tx_fr);
        }
        if (can_router_take_telem(&s_can_router, 0U, &tx_fr)) {
            (void)bsp_can_try_send(tx_fr.std_id, tx_fr.data, tx_fr.dlc);
        }

        (void)xEventGroupSetBits(s_wdg_ev, WDG_BIT_CAN);
    }
}

/* Priority 2: 10 Hz dual-sector NVM persistence and stack watermark diagnostics. */
static void storage_diag_task(void *arg) {
    (void)arg;
    for (;;) {
        bool do_save = false;
        uint32_t param_snapshot = 0U;

        UBaseType_t min_wm = uxTaskGetStackHighWaterMark(NULL);
        if (s_ctrl_task_handle != NULL) {
            const UBaseType_t wm_ctrl = uxTaskGetStackHighWaterMark(s_ctrl_task_handle);
            if (wm_ctrl < min_wm) {
                min_wm = wm_ctrl;
            }
        }
        if (s_can_task_handle != NULL) {
            const UBaseType_t wm_can = uxTaskGetStackHighWaterMark(s_can_task_handle);
            if (wm_can < min_wm) {
                min_wm = wm_can;
            }
        }
        if (s_wdg_task_handle != NULL) {
            const UBaseType_t wm_wdg = uxTaskGetStackHighWaterMark(s_wdg_task_handle);
            if (wm_wdg < min_wm) {
                min_wm = wm_wdg;
            }
        }

        if (xSemaphoreTake(s_state_mutex, pdMS_TO_TICKS(5U)) == pdTRUE) {
            if (s_shared.config_dirty) {
                do_save = true;
                param_snapshot = s_shared.last_cmd_param;
                s_shared.config_dirty = false;
            }
            s_shared.min_stack_words = (uint16_t)min_wm;
            (void)xSemaphoreGive(s_state_mutex);
        }

        if (do_save) {
            uint8_t payload[8];
            payload[0] = (uint8_t)(param_snapshot >> 24U);
            payload[1] = (uint8_t)(param_snapshot >> 16U);
            payload[2] = (uint8_t)(param_snapshot >> 8U);
            payload[3] = (uint8_t)(param_snapshot & 0xFFU);
            payload[4] = (uint8_t)(g_fault_blackbox.boot_count & 0xFFU);
            payload[5] = (uint8_t)(g_fault_blackbox.last_fault_kind & 0xFFU);
            payload[6] = 0U;
            payload[7] = 0U;
            (void)nvm_pingpong_save(&s_nvm, payload, sizeof(payload), 1U);
        }

        (void)xEventGroupSetBits(s_wdg_ev, WDG_BIT_STORAGE);
        vTaskDelay(pdMS_TO_TICKS(100U));
    }
}

/* Priority 1: Cooperative multi-task watchdog supervisor feeding hardware IWDG. */
static void watchdog_task(void *arg) {
    (void)arg;
    wdg_supervisor_init(&s_wdg_sup, WDG_BITS_REQUIRED, 500U, (uint32_t)xTaskGetTickCount());

    for (;;) {
        const EventBits_t bits = xEventGroupWaitBits(
            s_wdg_ev,
            WDG_BITS_REQUIRED,
            pdTRUE,
            pdTRUE,
            pdMS_TO_TICKS(100U));
        wdg_supervisor_checkin(&s_wdg_sup, (uint32_t)bits);

        const wdg_decision_t dec = wdg_supervisor_evaluate(&s_wdg_sup, (uint32_t)xTaskGetTickCount());
        if (dec == WDG_DECISION_FEED) {
            bsp_iwdg_feed();
        } else if (dec == WDG_DECISION_TIMEOUT) {
            blackbox_record_wdg_timeout(&g_fault_blackbox, s_wdg_sup.last_missed_mask);
            /* Intentionally stop feeding IWDG so hardware triggers safe reset. */
            for (;;) {
                vTaskDelay(pdMS_TO_TICKS(1000U));
            }
        }
    }
}

void app_tasks_init_and_create(void) {
    (void)memset(&s_shared, 0, sizeof(s_shared));
    wcet_init(&s_ctrl_wcet, 168000U); /* 1 ms cycle budget at 168 MHz */
    can_router_init(&s_can_router);

    nvm_flash_ops_t flash_ops = {
        .read = flash_read_cb,
        .program = flash_program_cb,
        .erase_sector = flash_erase_cb,
        .ctx = NULL,
        .sector_size = 128U * 1024U
    };
    uint8_t cfg_buf[NVM_PINGPONG_MAX_PAYLOAD];
    size_t cfg_len = 0U;
    uint16_t cfg_ver = 0U;
    if (nvm_pingpong_init(&s_nvm, &flash_ops, cfg_buf, sizeof(cfg_buf), &cfg_len, &cfg_ver) == NVM_OK &&
        cfg_len >= 4U) {
        s_shared.last_cmd_param = ((uint32_t)cfg_buf[0] << 24U) | ((uint32_t)cfg_buf[1] << 16U) |
                                  ((uint32_t)cfg_buf[2] << 8U) | (uint32_t)cfg_buf[3];
        s_shared.state_flags |= 0x02U; /* NVM valid restored */
    }

    s_state_mutex = xSemaphoreCreateMutexStatic(&s_state_mutex_buf);
    s_wdg_ev = xEventGroupCreateStatic(&s_wdg_ev_buf);

    bsp_can_set_rx_callback(on_can_rx_isr);

    s_ctrl_task_handle = xTaskCreateStatic(control_task, "Control", CTRL_STACK_WORDS, NULL, 4U, s_ctrl_stack, &s_ctrl_tcb);
    s_can_task_handle = xTaskCreateStatic(can_comm_task, "CanComm", CAN_STACK_WORDS, NULL, 3U, s_can_stack, &s_can_tcb);
    (void)xTaskCreateStatic(storage_diag_task, "Storage", STOR_STACK_WORDS, NULL, 2U, s_stor_stack, &s_stor_tcb);
    s_wdg_task_handle = xTaskCreateStatic(watchdog_task, "Watchdog", WDG_STACK_WORDS, NULL, 1U, s_wdg_stack, &s_wdg_tcb);
}

/* Required static FreeRTOS kernel memory hooks (zero heap). */
static StaticTask_t s_idle_tcb;
static StackType_t s_idle_stack[configMINIMAL_STACK_SIZE];

void vApplicationGetIdleTaskMemory(
    StaticTask_t **ppxIdleTaskTCBBuffer,
    StackType_t **ppxIdleTaskStackBuffer,
    uint32_t *pulIdleTaskStackSize) {
    *ppxIdleTaskTCBBuffer = &s_idle_tcb;
    *ppxIdleTaskStackBuffer = s_idle_stack;
    *pulIdleTaskStackSize = configMINIMAL_STACK_SIZE;
}

static StaticTask_t s_timer_tcb;
static StackType_t s_timer_stack[configTIMER_TASK_STACK_DEPTH];

void vApplicationGetTimerTaskMemory(
    StaticTask_t **ppxTimerTaskTCBBuffer,
    StackType_t **ppxTimerTaskStackBuffer,
    uint32_t *pulTimerTaskStackSize) {
    *ppxTimerTaskTCBBuffer = &s_timer_tcb;
    *ppxTimerTaskStackBuffer = s_timer_stack;
    *pulTimerTaskStackSize = configTIMER_TASK_STACK_DEPTH;
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName) {
    (void)xTask;
    uint32_t id = (pcTaskName != NULL) ? (uint32_t)(uint8_t)pcTaskName[0] : 0U;
    blackbox_record_stack_overflow(&g_fault_blackbox, id);
    SCB_AIRCR = SCB_AIRCR_RESET_KEY;
    for (;;) {
    }
}
