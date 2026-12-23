OUTPUT_FORMAT("elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(mod_bootstrap)
original_init = 0x00100028;
MEMORY {
    cave (rx) : ORIGIN = 0x004c99b0, LENGTH = 0x650
    payload (rx) : ORIGIN = 0x005d0000, LENGTH = 0x10000
    relay (rx) : ORIGIN = 0x00678000, LENGTH = 0x64000
}
SECTIONS
{
    .bootstrap : { KEEP(*(.text.bootstrap)) KEEP(*(.text.bootstrap.*)) } > cave
    .modrelay : { KEEP(*(.modrelay.title_hooks)) *(.modrelay) *relay_sync.o(.text* .rodata*) *relay_config.o(.text* .rodata*) KEEP(*connection.o(.text.oot_title_layout .text.oot_title_load_atlas .text.oot_save_menu_update)) *connection.o(.text* .rodata*) *transport.o(.text* .rodata*) *link.o(.text* .rodata*) *native.o(.text* .rodata*) *link_thread.o(.text* .rodata*) *storage.o(.text* .rodata*) *settings.o(.text* .rodata*) *nickname.o(.text* .rodata*) KEEP(*item_buttons.o(.text* .rodata*)) *(.rodata.nameplate) } > relay
    .text : { KEEP(*(.text.player_snapshot)) KEEP(*(.text.visual_hooks)) KEEP(*(.text.movie_wait)) *(.text*) *(.rodata*) } > payload
    .data : { *(.data*) } > payload
    .bss (NOLOAD) : { *(.bss*) *(COMMON) } > payload
    /* Whole pages Luma builds make executable (bootstrap.S). */
    mod_relay_code_size = ALIGN(SIZEOF(.modrelay), 0x1000);
    /DISCARD/ : { *(.comment) *(.ARM.attributes) *(.ARM.exidx*) *(.ARM.extab*) }
    ASSERT(SIZEOF(.data) == 0, "Initialized writable globals are not supported by this bootstrap")
    ASSERT(SIZEOF(.bss) == 0, "BSS globals are not supported by this bootstrap")
}
