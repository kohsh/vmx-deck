/*
 * bootloader.ld: the VMX Deck bootloader on an STM32 board (the STM32F411CE's
 * and the STM32G474CE's flash and RAM start at the same addresses).
 *
 * - The first 48 KB of flash (F411 sectors 0-2, G474 pages 0-23) at
 *   0x08000000: the vector table, the info
 *   block at 0x08000200, and the few routines that run before the copy
 *   (Reset_Handler, SystemInit, Default_Handler).
 * - Everything else (code, read-only data, data) is copied to RAM by the
 *   startup's .data loop and runs there, so an erase (which stalls
 *   reads from flash) never stalls the bootloader or its USB interrupt.
 * - The top 64 bytes of RAM are the mailbox (0x2001FFC0), never touched by
 *   the startup; the stack ends just below it.
 */
ENTRY(Reset_Handler)

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 48K
    RAM (xrw)   : ORIGIN = 0x20000000, LENGTH = 128K - 64
    MAILBOX (rw): ORIGIN = 0x2001FFC0, LENGTH = 64
}

_estack = ORIGIN(RAM) + LENGTH(RAM);
_Min_Heap_Size = 0;
_Min_Stack_Size = 0x1800;

SECTIONS
{
  .isr_vector :
  {
    . = ALIGN(4);
    KEEP(*(.isr_vector))
  } >FLASH

  .info_block 0x08000200 :
  {
    KEEP(*(.vmxdeck_info_block))
  } >FLASH

  /* Runs from flash, before the copy. */
  .boot_text :
  {
    . = ALIGN(4);
    *(.text.Reset_Handler)
    *(.text.SystemInit)
    *(.text.Default_Handler)
    . = ALIGN(4);
  } >FLASH

  .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } >FLASH
  .ARM :
  {
    __exidx_start = .;
    *(.ARM.exidx*)
    __exidx_end = .;
  } >FLASH

  .preinit_array (READONLY) :
  {
    PROVIDE_HIDDEN (__preinit_array_start = .);
    KEEP (*(.preinit_array*))
    PROVIDE_HIDDEN (__preinit_array_end = .);
  } >FLASH
  .init_array (READONLY) :
  {
    PROVIDE_HIDDEN (__init_array_start = .);
    KEEP (*(SORT(.init_array.*)))
    KEEP (*(.init_array*))
    PROVIDE_HIDDEN (__init_array_end = .);
  } >FLASH
  .fini_array (READONLY) :
  {
    PROVIDE_HIDDEN (__fini_array_start = .);
    KEEP (*(SORT(.fini_array.*)))
    KEEP (*(.fini_array*))
    PROVIDE_HIDDEN (__fini_array_end = .);
  } >FLASH

  _sidata = LOADADDR(.data);

  /* Code, constants and data: all copied to RAM at reset. */
  .data :
  {
    . = ALIGN(4);
    _sdata = .;
    /* The C library's and libgcc's assembly has no section of its own, and each host's
       package holds those archives' members in another order (Arm's Linux and Windows
       13.2.rel1): sorted by member, so that every host gives the same layout. */
    SORT_BY_NAME(*libc.a:*)(.text)
    SORT_BY_NAME(*libc_nano.a:*)(.text)
    SORT_BY_NAME(*libm.a:*)(.text)
    SORT_BY_NAME(*libgcc.a:*)(.text)
    *(.text)
    *(SORT_BY_NAME(.text*))
    *(.glue_7)
    *(.glue_7t)
    KEEP (*(.init))
    KEEP (*(.fini))
    *(.rodata)
    /* Merged strings first, so that the merged block has one place: the linker merges them
       into the first it meets. Inside it, their order is still the link line's. */
    *(SORT_BY_NAME(.rodata.*str1.*))
    *(SORT_BY_NAME(.rodata*))
    *(.data)
    *(SORT_BY_NAME(.data*))
    . = ALIGN(4);
    _edata = .;
  } >RAM AT> FLASH

  _flash_used = LOADADDR(.data) + SIZEOF(.data) - ORIGIN(FLASH);

  . = ALIGN(4);
  .bss (NOLOAD) :
  {
    _sbss = .;
    __bss_start__ = _sbss;
    *(.bss)
    *(SORT_BY_NAME(.bss*))
    *(COMMON)
    . = ALIGN(4);
    _ebss = .;
    __bss_end__ = _ebss;
  } >RAM

  ._user_heap_stack (NOLOAD) :
  {
    . = ALIGN(8);
    PROVIDE ( end = . );
    PROVIDE ( _end = . );
    . = . + _Min_Heap_Size;
    . = . + _Min_Stack_Size;
    . = ALIGN(8);
  } >RAM

  .mailbox (NOLOAD) :
  {
    KEEP(*(.vmxdeck_mailbox))
  } >MAILBOX

  .ARM.attributes 0 : { *(.ARM.attributes) }
}

/* The size gate: 44 KB of the 48 KB bootloader region. */
ASSERT(_flash_used <= 44K, "the bootloader is over its 44 KB size gate")
