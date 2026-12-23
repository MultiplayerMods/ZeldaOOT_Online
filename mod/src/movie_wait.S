.syntax unified
.arm
.section .text.movie_wait,"ax",%progbits
.global movie_wait_hook
.type movie_wait_hook,%function
// The native movie worker polls even in state 2 (the Visions menu).
// This replaces a NOP after its mutex has been released. Preserve the CMP
// flags consumed by the original BHI, and all registers across SleepThread.
movie_wait_hook:
    bls 1f
    push {r0-r3,r12,lr}
    mrs r12,cpsr
    push {r12,lr}
    // Temporary diagnostic in the unused gap below the executable payload.
    ldr r0,=0x005cf080
    ldr r1,[r0]
    add r1,r1,#1
    str r1,[r0]
    ldr r0,=1000000
    mov r1,#0
    svc 0x0a
    pop {r12,lr}
    msr cpsr_f,r12
    pop {r0-r3,r12,lr}
1:
    ldr pc,=0x00494c04
.ltorg
.size movie_wait_hook,.-movie_wait_hook
