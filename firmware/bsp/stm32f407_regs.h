#ifndef STM32F407_REGS_H_
#define STM32F407_REGS_H_

#include <stdint.h>

/* Minimal clean-room register map for STM32F407VG peripherals used by BSP. */
#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

/* CoreDebug / DWT */
#define COREDEBUG_DEMCR     REG32(0xE000EDFCU)
#define DEMCR_TRCENA        (1U << 24U)
#define DWT_CTRL            REG32(0xE0001000U)
#define DWT_CYCCNT          REG32(0xE0001004U)
#define DWT_LAR             REG32(0xE0001FB0U)
#define DWT_CTRL_CYCCNTENA  (1U << 0U)

/* SCB / Fault registers */
#define SCB_CPACR           REG32(0xE000ED88U)
#define SCB_CFSR            REG32(0xE000ED28U)
#define SCB_HFSR            REG32(0xE000ED2CU)
#define SCB_MMFAR           REG32(0xE000ED34U)
#define SCB_BFAR            REG32(0xE000ED38U)
#define SCB_AIRCR           REG32(0xE000ED0CU)
#define SCB_AIRCR_RESET_KEY 0x05FA0004U

/* NVIC */
#define NVIC_ISER0          REG32(0xE000E100U)
#define NVIC_IPR_BASE       ((volatile uint8_t *)(uintptr_t)0xE000E400U)
#define CAN1_RX0_IRQn       20U

/* RCC */
#define RCC_BASE            0x40023800U
#define RCC_AHB1ENR         REG32(RCC_BASE + 0x30U)
#define RCC_APB1ENR         REG32(RCC_BASE + 0x40U)
#define RCC_CSR             REG32(RCC_BASE + 0x74U)
#define RCC_AHB1ENR_GPIODEN (1U << 3U)
#define RCC_APB1ENR_CAN1EN  (1U << 25U)
#define RCC_CSR_RMVF        (1U << 24U)

/* GPIOD (PD0 = CAN1_RX, PD1 = CAN1_TX, AF9) */
#define GPIOD_BASE          0x40020C00U
#define GPIOD_MODER         REG32(GPIOD_BASE + 0x00U)
#define GPIOD_OSPEEDR       REG32(GPIOD_BASE + 0x08U)
#define GPIOD_AFRL          REG32(GPIOD_BASE + 0x20U)

/* IWDG */
#define IWDG_BASE           0x40003000U
#define IWDG_KR             REG32(IWDG_BASE + 0x00U)
#define IWDG_PR             REG32(IWDG_BASE + 0x04U)
#define IWDG_RLR            REG32(IWDG_BASE + 0x08U)
#define IWDG_SR             REG32(IWDG_BASE + 0x0CU)
#define IWDG_KEY_UNLOCK     0x5555U
#define IWDG_KEY_RELOAD     0xAAAAU
#define IWDG_KEY_START      0xCCCCU

/* FLASH Interface (dual-sector NVM sectors 10 & 11) */
#define FLASH_BASE          0x40023C00U
#define FLASH_KEYR          REG32(FLASH_BASE + 0x04U)
#define FLASH_SR            REG32(FLASH_BASE + 0x0CU)
#define FLASH_CR            REG32(FLASH_BASE + 0x10U)
#define FLASH_KEY1          0x45670123U
#define FLASH_KEY2          0xCDEF89ABU
#define FLASH_SR_BSY        (1U << 16U)
#define FLASH_CR_PG         (1U << 0U)
#define FLASH_CR_SER        (1U << 1U)
#define FLASH_CR_STRT       (1U << 16U)
#define FLASH_CR_LOCK       (1U << 31U)

/* bxCAN1 */
#define CAN1_BASE           0x40006400U
#define CAN1_MCR            REG32(CAN1_BASE + 0x000U)
#define CAN1_MSR            REG32(CAN1_BASE + 0x004U)
#define CAN1_TSR            REG32(CAN1_BASE + 0x008U)
#define CAN1_RF0R           REG32(CAN1_BASE + 0x00CU)
#define CAN1_IER            REG32(CAN1_BASE + 0x014U)
#define CAN1_BTR            REG32(CAN1_BASE + 0x01CU)
#define CAN1_TI0R           REG32(CAN1_BASE + 0x180U)
#define CAN1_TDT0R          REG32(CAN1_BASE + 0x184U)
#define CAN1_TDL0R          REG32(CAN1_BASE + 0x188U)
#define CAN1_TDH0R          REG32(CAN1_BASE + 0x18CU)
#define CAN1_RI0R           REG32(CAN1_BASE + 0x1B0U)
#define CAN1_RDT0R          REG32(CAN1_BASE + 0x1B4U)
#define CAN1_RDL0R          REG32(CAN1_BASE + 0x1B8U)
#define CAN1_RDH0R          REG32(CAN1_BASE + 0x1BCU)
#define CAN1_FMR            REG32(CAN1_BASE + 0x200U)
#define CAN1_FM1R           REG32(CAN1_BASE + 0x204U)
#define CAN1_FS1R           REG32(CAN1_BASE + 0x20CU)
#define CAN1_FFA1R          REG32(CAN1_BASE + 0x214U)
#define CAN1_FA1R           REG32(CAN1_BASE + 0x21CU)
#define CAN1_F0R1           REG32(CAN1_BASE + 0x240U)
#define CAN1_F0R2           REG32(CAN1_BASE + 0x244U)

/* BSP prototypes */
void bsp_dwt_init(void);
uint32_t bsp_dwt_cycles(void);
void bsp_iwdg_init(uint32_t timeout_ms);
void bsp_iwdg_feed(void);
void bsp_can_init_500k(void);
int bsp_can_try_send(uint32_t std_id, const uint8_t *data, uint8_t dlc);
void bsp_can_set_rx_callback(void (*cb)(uint32_t std_id, const uint8_t *data, uint8_t dlc));

#endif /* STM32F407_REGS_H_ */
