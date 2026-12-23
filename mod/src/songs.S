.syntax unified
.arch armv6k
.arm
.fpu vfpv2
.section .text.visual_hooks,"ax",%progbits
.macro SAVE
 push {r0-r12,lr}
 mrs r12,cpsr
 push {r12,lr}
 vpush {d0-d15}
 vmrs r12,fpscr
 push {r12,lr}
.endm
.macro RESTORE
 pop {r12,lr}
 vmsr fpscr,r12
 vpop {d0-d15}
 pop {r12,lr}
 msr cpsr_f,r12
 pop {r0-r12,lr}
.endm

.global song_message_hook
song_message_hook:
 SAVE
 bl song_message_before
 RESTORE
 push {r4,r5,r12,lr}
 mov r4,r0
 mov r5,r1
 bl song_message_original
 SAVE
 mov r0,r4
 mov r1,r5
 bl song_message_after
 RESTORE
 pop {r4,r5,r12,pc}
song_message_original:
 .word 0xe92d4ff0
 ldr pc,=0x00473efc
.ltorg

.global song_sun_hook
song_sun_hook:
 SAVE
 bl song_sun_before
 RESTORE
 push {r4,r5,r12,lr}
 mov r4,r0
 mov r5,r1
 bl song_sun_original
 SAVE
 mov r0,r4
 mov r1,r5
 bl song_sun_after
 RESTORE
 pop {r4,r5,r12,pc}
song_sun_original:
 .word 0xe92d4010
 ldr pc,=0x0010fbd4
.ltorg

.global song_gossip_hook
song_gossip_hook:
 SAVE
 mov r2,#1
 bl song_actor_before
 RESTORE
 push {r4,r5,r12,lr}
 mov r4,r0
 mov r5,r1
 bl song_gossip_original
 SAVE
 mov r0,r4
 mov r1,r5
 bl song_actor_after
 RESTORE
 pop {r4,r5,r12,pc}
song_gossip_original:
 .word 0xe92d4070
 ldr pc,=0x003e33a0
.ltorg

.global song_tag_hook
song_tag_hook:
 SAVE
 mov r2,#2
 bl song_actor_before
 RESTORE
 push {r4,r5,r12,lr}
 mov r4,r0
 mov r5,r1
 bl song_tag_original
 SAVE
 mov r0,r4
 mov r1,r5
 bl song_actor_after
 RESTORE
 pop {r4,r5,r12,pc}
song_tag_original:
 .word 0xe92d4ff0
 ldr pc,=0x00274ad0
.ltorg

.global song_tag_switch_hook
song_tag_switch_hook:
 SAVE
 mov r2,#3
 bl song_actor_before
 RESTORE
 push {r4,r5,r12,lr}
 mov r4,r0
 mov r5,r1
 bl song_tag_switch_original
 SAVE
 mov r0,r4
 mov r1,r5
 bl song_actor_after
 RESTORE
 pop {r4,r5,r12,pc}
song_tag_switch_original:
 .word 0xe92d4ff0
 ldr pc,=0x00288e40
.ltorg

.global song_block_hook
song_block_hook:
 SAVE
 mov r2,#4
 bl song_actor_before
 RESTORE
 push {r4,r5,r12,lr}
 mov r4,r0
 mov r5,r1
 bl song_block_original
 SAVE
 mov r0,r4
 mov r1,r5
 bl song_actor_after
 RESTORE
 pop {r4,r5,r12,pc}
song_block_original:
 .word 0xe92d4070
 ldr pc,=0x0036d110
.ltorg

.macro NPC_SONG_HOOK name, instruction, resume
.global \name
\name:
 SAVE
 mov r2,#5
 bl song_actor_before
 RESTORE
 push {r4,r5,r12,lr}
 mov r4,r0
 mov r5,r1
 bl \name\()_original
 SAVE
 mov r0,r4
 mov r1,r5
 bl song_actor_after
 RESTORE
 pop {r4,r5,r12,pc}
\name\()_original:
 .word \instruction
 ldr pc,=\resume
.ltorg
.endm
NPC_SONG_HOOK song_mido_hook,0xe92d41f0,0x00196358
NPC_SONG_HOOK song_darunia_hook,0xe92d4ff0,0x00194828
NPC_SONG_HOOK song_malon_hook,0xe92d4070,0x001c533c
NPC_SONG_HOOK song_skullkid_hook,0xe92d4ff0,0x00217fbc

.global song_spawn_hook
song_spawn_hook:
 push {r4,r5,r6,r7,r12,lr}
 mov r4,r1
 sub sp,sp,#16
 ldr r5,[sp,#40]
 ldr r6,[sp,#44]
 ldr r7,[sp,#48]
 ldr r12,[sp,#52]
 str r5,[sp,#0]
 str r6,[sp,#4]
 str r7,[sp,#8]
 str r12,[sp,#12]
 bl song_spawn_original
 add sp,sp,#16
 SAVE
 mov r1,r4
 bl song_spawned
 RESTORE
 pop {r4,r5,r6,r7,r12,pc}
song_spawn_original:
 .word 0xe92d4fff
 ldr pc,=0x003738d4
.ltorg
.global song_native_warp
song_native_warp:
 /* Exact native stack frame and live registers for the post-YES branch.
  * Skip the ocarina animation gate, not the native transition lifecycle. */
 push {r4-r8,lr}
 mov r5,r0
 mov r6,r1
 vpush {d8}
 sub sp,sp,#16
 add r4,r5,#0x1000
 mov r8,#0
 add r0,r6,#0x2b00
 ldr pc,=0x00488858
.ltorg

.global song_spawn_native
song_spawn_native:
 push {r4,r5,r6,lr}
 mov r4,r0
 mov r5,r1
 mov r6,r2
 sub sp,sp,#16
 mov r3,#0
 str r3,[sp]
 str r3,[sp,#4]
 str r6,[sp,#8]
 mov r12,#1
 str r12,[sp,#12]
 add r0,r4,#0x2000
 ldr r12,[r0,#0xac]
 vldr s0,[r12,#0x28]
 vldr s1,[r12,#0x2c]
 vldr s2,[r12,#0x30]
 add r0,r4,#0x2000
 add r0,r0,#0x8c
 mov r1,r4
 mov r2,r5
 ldr r12,=0x003738d0
 blx r12
 add sp,sp,#16
 pop {r4,r5,r6,pc}
.ltorg
