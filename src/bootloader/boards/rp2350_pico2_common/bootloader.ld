/*
 * bootloader.ld: the VMX Deck bootloader on Raspberry Pi Pico 2 (RP2350), for
 * both ISAs (the ARM sections are empty on Hazard3 RISC-V, so the linker
 * drops them).
 *
 * - Flash sectors 0-15 (64 KB) at 0x10000000: vector table, binary_info_header,
 *   PICOBIN IMAGE_DEF, embrBootInfoBlock_t at 0x10000200, and startup .reset code.
 * - Everything else (code, read-only data, data) is copied to SRAM at reset
 *   so flash sector erase / page program never stalls XIP execution or USB.
 * - The top 64 bytes of 520 KB SRAM (0x20081FC0) are the mailbox, untouched by
 *   startup; the two scratch banks hold the stack just below it.
 */
ENTRY(_entry_point)

MEMORY
{
    FLASH (rx)     : ORIGIN = 0x10000000, LENGTH = 0x00010000
    RAM (rwx)      : ORIGIN = 0x20000000, LENGTH = 512k
    SCRATCH(rwx)   : ORIGIN = 0x20080000, LENGTH = 8k - 64
    MAILBOX (rw)   : ORIGIN = 0x20081FC0, LENGTH = 64
}

SECTIONS
{
    .flash_begin : {
        __flash_binary_start = .;
    } > FLASH

    .text : {
        __logical_binary_start = .;
        KEEP (*(.vectors))
        KEEP (*(.binary_info_header))
        __binary_info_header_end = .;
        KEEP (*(.embedded_block))
        __embedded_block_end = .;

        . = ORIGIN(FLASH) + 0x200;
        KEEP (*(.vmxdeck_info_block))

        KEEP (*(.reset))
        *(.init)
        *(.fini)
        *crtbegin.o(.ctors)
        *crtbegin?.o(.ctors)
        *(EXCLUDE_FILE(*crtend?.o *crtend.o) .ctors)
        *(SORT(.ctors.*))
        *(.ctors)
        *crtbegin.o(.dtors)
        *crtbegin?.o(.dtors)
        *(EXCLUDE_FILE(*crtend?.o *crtend.o) .dtors)
        *(SORT(.dtors.*))
        *(.dtors)

        . = ALIGN(4);
        PROVIDE_HIDDEN (__preinit_array_start = .);
        /* The Pico SDK's boot_lock.c and runtime_init.c both use priority 01000: those two
           by file, in the order they always had. */
        KEEP (*(SORT(.preinit_array.00*)))
        KEEP (*boot_lock.c.o*(.preinit_array.01000))
        KEEP (*(SORT(.preinit_array.*)))
        KEEP (*(.preinit_array*))
        PROVIDE_HIDDEN (__preinit_array_end = .);

        . = ALIGN(4);
        PROVIDE_HIDDEN (__init_array_start = .);
        KEEP (*(SORT(.init_array.*)))
        KEEP (*(.init_array*))
        PROVIDE_HIDDEN (__init_array_end = .);

        . = ALIGN(4);
        PROVIDE_HIDDEN (__fini_array_start = .);
        *(SORT(.fini_array.*))
        *(.fini_array*)
        PROVIDE_HIDDEN (__fini_array_end = .);

        *(.eh_frame*)
        . = ALIGN(4);
    } > FLASH

    .boot2 : {
        __boot2_start__ = .;
        *(.boot2)
        __boot2_end__ = .;
    } > FLASH

    ASSERT(__boot2_end__ - __boot2_start__ <= 256,
        "ERROR: Pico second stage bootloader must be no more than 256 bytes in size")

    .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } > FLASH

    __exidx_start = .;
    .ARM.exidx : { *(.ARM.exidx* .gnu.linkonce.armexidx.*) } > FLASH
    __exidx_end = .;

    . = ALIGN(4);
    __binary_info_start = .;
    .binary_info : {
        KEEP(*(.binary_info.keep.*))
        *(.binary_info.*)
    } > FLASH
    __binary_info_end = .;
    . = ALIGN(4);

    .ram_vector_table (NOLOAD) : {
        *(.ram_vector_table)
    } > RAM

    .uninitialized_data (NOLOAD) : {
        . = ALIGN(4);
        *(.uninitialized_data*)
    } > RAM

    /* Code, constants and data: all copied to SRAM at reset. */
    .data : {
        . = ALIGN(4);
        __data_start__ = .;
        *(vtable)
        *(SORT_BY_NAME(.time_critical*))
        /* Names that more than one file has, by file: libgcc's assembly (no section of its
           own), and on RISC-V crt0's plain .text. */
        *libgcc.a:_aeabi_uldivmod.o(.text)
        *libgcc.a:_dvmd_tls.o(.text)
        *crt0_riscv.S.o*(.text)
        *(SORT_BY_NAME(.text*))
        . = ALIGN(4);
        /* Merged strings first, so that the merged block has one place: the linker merges them
           into the first it meets. Inside it, their order is still the link line's. */
        *(SORT_BY_NAME(.rodata.*str1.*))
        *(SORT_BY_NAME(.rodata*))
        *(SORT_BY_NAME(.srodata*))
        *(SORT_BY_ALIGNMENT(SORT_BY_NAME(.flashdata*)))
        . = ALIGN(4);
        /* The assembly files' plain .data, by file: the sort can't order one name. */
        *crt0*.S.o*(.data)
        *irq_handler_chain.S.o*(.data)
        *(SORT_BY_NAME(.data*))
        *(SORT_BY_NAME(.sdata*))
        . = ALIGN(4);
        *(.after_data.*)
        . = ALIGN(4);
        PROVIDE_HIDDEN (__mutex_array_start = .);
        KEEP (*(SORT(.mutex_array.*)))
        KEEP (*(.mutex_array*))
        PROVIDE_HIDDEN (__mutex_array_end = .);
        *(.jcr)
        . = ALIGN(4);
    } > RAM AT> FLASH

    .tdata : {
        . = ALIGN(4);
        *(.tdata .tdata.* .gnu.linkonce.td.*)
        __tdata_end = .;
    } > RAM AT> FLASH
    PROVIDE(__data_end__ = .);

    __etext = LOADADDR(.data);

    .tbss (NOLOAD) : {
        . = ALIGN(4);
        __bss_start__ = .;
        __tls_base = .;
        *(.tbss .tbss.* .gnu.linkonce.tb.*)
        *(.tcommon)
        __tls_end = .;
    } > RAM

    .bss (NOLOAD) : {
        . = ALIGN(4);
        __tbss_end = .;
        *(SORT_BY_ALIGNMENT(SORT_BY_NAME(.bss*)))
        *(COMMON)
        PROVIDE(__global_pointer$ = . + 2K);
        /* RISC-V's small zeroed data, sorted like .bss. */
        *(SORT_BY_ALIGNMENT(SORT_BY_NAME(.sbss*)))
        . = ALIGN(4);
        __bss_end__ = .;
    } > RAM

    .heap (NOLOAD) : {
        __end__ = .;
        end = __end__;
        KEEP(*(.heap*))
    } > RAM
    __HeapLimit = ORIGIN(RAM) + LENGTH(RAM);

    .scratch_x : {
        __scratch_x_start__ = .;
        *(.scratch_x.*)
        . = ALIGN(4);
        __scratch_x_end__ = .;
    } > SCRATCH AT > FLASH
    __scratch_x_source__ = LOADADDR(.scratch_x);

    .scratch_y : {
        __scratch_y_start__ = .;
        *(.scratch_y.*)
        . = ALIGN(4);
        __scratch_y_end__ = .;
    } > SCRATCH AT > FLASH
    __scratch_y_source__ = LOADADDR(.scratch_y);

    /* The first core's stack is all that is left of both small banks: the second core never
     * leaves the boot ROM. A signature check takes 3 KB, and half has to be left. The SDK's
     * own sizes, for each core, don't count here. */
    .stack_dummy (NOLOAD) : {
        . = ALIGN(8);
        __StackBottom = .;
        . = . + 0x1C00;
    } > SCRATCH
    /DISCARD/ : {
        *(.stack*)
    }

    .mailbox (NOLOAD) : {
        KEEP(*(.vmxdeck_mailbox))
    } > MAILBOX

    .flash_end : {
        KEEP(*(.embedded_end_block*))
        PROVIDE(__flash_binary_end = .);
    } > FLASH =0xaa

    .ARM.attributes 0 : { *(.ARM.attributes) }

    __StackLimit = ORIGIN(RAM) + LENGTH(RAM);
    __StackTop = ORIGIN(SCRATCH) + LENGTH(SCRATCH);
    __StackOneTop = __StackTop;
    __StackOneBottom = __StackTop;
    PROVIDE(__stack = __StackTop);

    PROVIDE(__heap_start = __end__);
    PROVIDE(__heap_end = __HeapLimit);
    PROVIDE(__tls_align = MAX(ALIGNOF(.tdata), ALIGNOF(.tbss)));
    PROVIDE(__tls_size_align = (__tls_size + __tls_align - 1) & ~(__tls_align - 1));
    PROVIDE(__arm32_tls_tcb_offset = MAX(8, __tls_align));
    PROVIDE(_end = __end__);
    PROVIDE(__llvm_libc_heap_limit = __HeapLimit);

    _flash_used = LOADADDR(.scratch_y) + SIZEOF(.scratch_y) - ORIGIN(FLASH);
    ASSERT(_flash_used <= 60K, "the bootloader is over its 60 KB size gate")
    ASSERT(__StackLimit >= __HeapLimit, "region RAM overflowed")
    ASSERT(__binary_info_header_end - __logical_binary_start <= 1024, "Binary info must be in first 1024 bytes of the binary")
    ASSERT(__embedded_block_end - __logical_binary_start <= 4096, "Embedded block must be in first 4096 bytes of the binary")
}
