.syntax unified
.arch armv6k
.arm
.fpu vfpv2
.section .text.visual_hooks,"ax",%progbits
.macro HSAVE
 push {r0-r12,lr}
 mrs r12,cpsr
 push {r12,lr}
 vpush {d0-d15}
 vmrs r12,fpscr
 push {r12,lr}
.endm
.macro HRESTORE
 pop {r12,lr}
 vmsr fpscr,r12
 vpop {d0-d15}
 pop {r12,lr}
 msr cpsr_f,r12
 pop {r0-r12,lr}
.endm
.global horse_update_hook
horse_update_hook:
 push {r4,r5,r12,lr}
 mov r4,r0
 mov r5,r1
 bl horse_update_original
 HSAVE
 mov r0,r4
 mov r1,r5
 bl horse_updated
 HRESTORE
 pop {r4,r5,r12,pc}
horse_update_original:
 .word 0xe92d4ff0
 ldr pc,=0x0014a5ac
.ltorg
.global horse_destroy_hook
horse_destroy_hook:
 HSAVE
 bl horse_destroyed
 HRESTORE
 .word 0xe92d4070
 ldr pc,=0x001d97fc
.ltorg
