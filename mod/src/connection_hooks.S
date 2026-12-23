.syntax unified
.arch armv6k
.fpu vfpv2
.arm
.section .modrelay.title_hooks,"ax",%progbits

.global oot_title_input_hook
oot_title_input_hook:
    push {r0-r3,r12,lr}
    bl oot_title_input
    cmp r0,#0
    pop {r0-r3,r12,lr}
    ldrne pc,=0x430f3c
    ldr r0,[r6,#12]
    ldr pc,=0x42fe58

.global oot_title_clear_hook
oot_title_clear_hook:
    push {r0-r3,r12,lr}
    bl oot_title_clear
    pop {r0-r3,r12,lr}
    push {r4-r8,lr}
    ldr pc,=0x2ee46c

/* The game's close routine tells the system the game closes, then ends the
 * process. End the network session first. */
.global oot_close_application_hook
oot_close_application_hook:
    push {r0-r3,r12,lr}
    bl oot_connection_exit
    pop {r0-r3,r12,lr}
    push {r0-r2,r4-r7,lr}
    ldr pc,=0x301f38

.global oot_title_cursor_hook
oot_title_cursor_hook:
    ldr r0,=0x504fb0
    ldr r1,[r0]
    cmp r1,#3
    ldreq r1,[r0,#4]
    cmpeq r1,#3
    ldrne pc,=0x4450a8

    push {r4,lr}
    ldr r4,[r0,#0x24]
    ldr r0,=0x434e0000  @ 206.0
    ldr r1,=0x43460000  @ 198.0
    vmov s0,r0
    vmov s1,r1
    mov r0,r4
    ldr r12,=0x2f7af4
    blx r12
    ldr r0,=0x42b80000  @ 92.0
    ldr r1,=0x41e00000  @ 28.0
    vmov s0,r0
    vmov s1,r1
    mov r0,r4
    pop {r4,lr}
    ldr pc,=0x2f79b4

/* The loader walks the sixteen common menu textures with its index in r4. */
.global oot_save_atlas_hook
oot_save_atlas_hook:
    mov r2,r4
    b oot_save_load_atlas

/* Calls a native function that takes an object and two floats. */
.global oot_call_float2
oot_call_float2:
    vmov s0,r2
    vmov s1,r3
    mov r12,r0
    mov r0,r1
    bx r12

/* The game suspends the NDM scheduler at startup, which drops the access
 * point. Report success without suspending so the link stays up. */
.global oot_keep_network_scheduler
oot_keep_network_scheduler:
    mov r0,#0
    bx lr

/* The game maps its full heap first, then builds its allocators. Leave a
 * page for swkbd, 1 MiB for SOC and ImGui's GPU memory (imgui_overlay.c)
 * at the end of that existing mapping. */
#define NATIVE_RESERVE 0x161000
.global oot_reserve_native_heap
oot_reserve_native_heap:
    ldr r0,=0x54ab30
    ldr r0,[r0]
    cmp r0,r4
    bxne lr
    ldr r12,=NATIVE_RESERVE
    cmp r5,r12
    bxls lr
    sub r0,r0,r12
    sub r5,r5,r12
    add r1,r0,#0x08000000
    ldr r12,=0x710000
    str r1,[r12,#4]
    bx lr

.global oot_title_apt_hook
oot_title_apt_hook:
    ldr r12,=0x710000
    ldr r12,[r12]
    cmp r12,#0
    bxeq r1
    @ Zero drops the parameter. Nonzero would signal the main thread's
    @ event, which nothing consumes, and stall every later APT parameter.
    mov r0,#0
    bx lr
.ltorg
