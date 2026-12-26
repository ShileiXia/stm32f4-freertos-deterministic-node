/* Clean-room linker script for STM32F407VG (1024 KiB Flash, 128 KiB SRAM, 64 KiB CCMRAM). */
ENTRY(Reset_Handler)

MEMORY
{
    FLASH  (rx) : ORIGIN = 0x08000000, LENGTH = 768K
    NVM_A  (r)  : ORIGIN = 0x080C0000, LENGTH = 128K
    NVM_B  (r)  : ORIGIN = 0x080E0000, LENGTH = 128K
    SRAM   (rw) : ORIGIN = 0x20000000, LENGTH = 128K
    CCMRAM (rw) : ORIGIN = 0x10000000, LENGTH = 64K
}

_nvm_a_start = ORIGIN(NVM_A);
_nvm_b_start = ORIGIN(NVM_B);
_nvm_sector_size = LENGTH(NVM_A);

_main_stack_size = 2048;

SECTIONS
{
    .isr_vector :
    {
        . = ALIGN(4);
        KEEP(*(.isr_vector))
        . = ALIGN(4);
    } > FLASH

    .text :
    {
        . = ALIGN(4);
        *(.text)
        *(.text*)
        *(.glue_7)
        *(.glue_7t)
        KEEP(*(.init))
        KEEP(*(.fini))
        . = ALIGN(4);
    } > FLASH

    .rodata :
    {
        . = ALIGN(4);
        *(.rodata)
        *(.rodata*)
        . = ALIGN(4);
    } > FLASH

    _sidata = LOADADDR(.data);

    .data :
    {
        . = ALIGN(4);
        _sdata = .;
        *(.data)
        *(.data*)
        . = ALIGN(4);
        _edata = .;
    } > SRAM AT > FLASH

    .bss (NOLOAD) :
    {
        . = ALIGN(4);
        _sbss = .;
        *(.bss)
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
    } > SRAM

    /* Retained across soft/watchdog resets; never cleared by startup code. */
    .noinit (NOLOAD) :
    {
        . = ALIGN(4);
        _snoinit = .;
        KEEP(*(.noinit))
        KEEP(*(.noinit*))
        . = ALIGN(4);
        _enoinit = .;
    } > SRAM

    ASSERT((_enoinit - _snoinit) <= 256, ".noinit section exceeds 256-byte budget")

    /* Main MSP stack placed inside SRAM and painted with 0xA5A5A5A5 at startup. */
    .stack (NOLOAD) :
    {
        . = ALIGN(8);
        _sstack = .;
        . = . + _main_stack_size;
        . = ALIGN(8);
        _estack = .;
    } > SRAM

    /* Tightly coupled RAM for deterministic RTOS task stacks. */
    .ccmram (NOLOAD) :
    {
        . = ALIGN(8);
        _sccmram = .;
        *(.ccmram)
        *(.ccmram*)
        . = ALIGN(8);
        _eccmram = .;
    } > CCMRAM

    /DISCARD/ :
    {
        libc.a ( * )
        libm.a ( * )
        libgcc.a ( * )
    }
}
