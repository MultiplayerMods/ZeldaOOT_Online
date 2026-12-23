.syntax unified
.arch armv6k
.arm
.section .text.bootstrap,"ax",%progbits
.global mod_bootstrap
.type mod_bootstrap, %function
mod_bootstrap:
    push {r0-r12, lr}
    mrs r12, cpsr
    push {r12, lr}
    bl mod_check_rom
    cmp r0, #0
    beq mod_reject_rom
#ifdef OOT_LUMA
    adr r0, mod_luma_code_ranges
    mov r1, #3
    bl mr_luma_enable_code
    cmp r0, #0
    bne mod_luma_startup_error
#endif
    pop {r12, lr}
    msr cpsr_f, r12
    pop {r0-r12, lr}
    /* Finish original initialization before starting our independent worker. */
    bl original_init
    push {r0-r12, lr}
    mrs r12, cpsr
    push {r12, lr}
    bl mod_init
    pop {r12, lr}
    msr cpsr_f, r12
    pop {r0-r12, lr}
    ldr lr, =0x00100004
    ldr pc, =0x00100004
.size mod_bootstrap, .-mod_bootstrap
.ltorg

#ifdef OOT_LUMA
/* Luma loaded the module into the data segment. Set RX on the page-aligned
 * code ranges only: payload, ModRelay and
 * ImGui's code (its data stays writable). Sizes come from linker.ld. */
mod_luma_code_ranges:
    .word 0x005d0000, 0x10000
    .word 0x00678000, mod_relay_code_size
    .word mr_imgui_code_start, mr_imgui_code_size
mod_luma_startup_error:
    adr r0, mod_luma_error_text
    mov r1, #mod_luma_error_size
    b mr_luma_abort
mod_luma_error_text:
    .ascii "[OoT3D Online] Cannot map mod code RX.\n"
.equ mod_luma_error_size, . - mod_luma_error_text
.align 2
.ltorg
#endif

.section .text.player_snapshot,"ax",%progbits
.global mod_game_hook
.type mod_game_hook, %function
mod_game_hook:
    /* Entered via B at EUR Play_Update+4, r0=GlobalContext.
       Integer-only C capture leaves all VFP registers intact. */
    push {r0-r12, lr}
    mrs r12, cpsr
    push {r12, lr}
    /* Enemy death preparation calls native animation/VFP code. */
    .fpu vfpv2
    vpush {d0-d15}
    vmrs r12, fpscr
    push {r12, lr}
    bl mod_capture_game
    pop {r12, lr}
    vmsr fpscr, r12
    vpop {d0-d15}
    pop {r12, lr}
    msr cpsr_f, r12
    pop {r0-r12, lr}
    mov r7, r0
    ldr pc, =0x004523b4
.size mod_game_hook, .-mod_game_hook
.ltorg

.section .text.visual_hooks,"ax",%progbits
.fpu vfpv2
.macro SAVE_RENDER_STATE
    push {r0-r12, lr}
    mrs r12, cpsr
    push {r12, lr}
    vpush {d0-d15}
    vmrs r12, fpscr
    push {r12, lr}
.endm
.macro RESTORE_RENDER_STATE
    pop {r12, lr}
    vmsr fpscr, r12
    vpop {d0-d15}
    pop {r12, lr}
    msr cpsr_f, r12
    pop {r0-r12, lr}
.endm
.global mod_draw_hook
.type mod_draw_hook,%function
mod_draw_hook:
    SAVE_RENDER_STATE
    bl visual_before_draw
    RESTORE_RENDER_STATE
    /* Exact displaced prologue at SkelAnime_DrawOpa. */
    push {r4-r9, lr}
    ldr pc, =0x0035e244
.size mod_draw_hook,.-mod_draw_hook
.ltorg
.global mod_destroy_hook
.type mod_destroy_hook,%function
mod_destroy_hook:
    SAVE_RENDER_STATE
    bl visual_player_destroy
    RESTORE_RENDER_STATE
    push {r4-r10, lr}
    ldr pc, =0x00192630
.size mod_destroy_hook,.-mod_destroy_hook
.ltorg

.global mod_native_override_hook
.type mod_native_override_hook,%function
mod_native_override_hook:
    SAVE_RENDER_STATE
    bl native_override_trampoline
    /* Original callback arguments: ctx, limb, local matrix, player.
       The helper has now applied child scaling, root offset and rotation. */
    add r12, sp, #144
    ldm r12, {r0-r3}
    bl visual_after_native_override
    RESTORE_RENDER_STATE
    mov r0, #0
    bx lr
.size mod_native_override_hook,.-mod_native_override_hook
native_override_trampoline:
    /* Exact displaced prologue of EUR Player_OverrideLimbDrawCommon. */
    push {r4-r10, lr}
    ldr pc, =0x003255f4
.ltorg

.global mod_camera_hook
.type mod_camera_hook,%function
mod_camera_hook:
    /* Camera_Update+4, before its VFP prologue. r0=out, r1=camera. */
    /* Native push {r4-r11,lr} left SP misaligned for C calls. */
    sub sp,sp,#4
    SAVE_RENDER_STATE
    mov r0, r1
    bl freecam_enabled
    cmp r0, #0
    beq camera_original
    add r12, sp, #144
    ldm r12, {r0,r1}
    bl freecam_update
    RESTORE_RENDER_STATE
    add sp,sp,#4
    /* Native integer prologue is already on the stack; VFP prologue skipped. */
    pop {r4-r11,pc}
camera_original:
    RESTORE_RENDER_STATE
    add sp,sp,#4
    mov r6, r0
    ldr pc, =0x002d84cc
.size mod_camera_hook,.-mod_camera_hook
.ltorg

.section .text.native_calls,"ax",%progbits
.global mod_actor_init_hook
.type mod_actor_init_hook,%function
mod_actor_init_hook:
    SAVE_RENDER_STATE
    bl enemies_spawn
    RESTORE_RENDER_STATE
    push {r4-r8,lr}
    ldr pc,=0x004a31e4
.size mod_actor_init_hook,.-mod_actor_init_hook
.ltorg
.global mod_actor_kill_hook
.type mod_actor_kill_hook,%function
mod_actor_kill_hook:
    SAVE_RENDER_STATE
    bl enemies_kill
    RESTORE_RENDER_STATE
    mov r1,#0
    ldr pc,=0x0037442c
.size mod_actor_kill_hook,.-mod_actor_kill_hook
.ltorg
.global enemy_animation
.global mod_actor_destroy_hook
.type mod_actor_destroy_hook,%function
mod_actor_destroy_hook:
    SAVE_RENDER_STATE
    bl enemies_kill
    RESTORE_RENDER_STATE
    push {r4-r8,lr}
    ldr pc,=0x002d6450
.size mod_actor_destroy_hook,.-mod_actor_destroy_hook
.ltorg
.type enemy_animation,%function
enemy_animation:
    /* Native EUR call uses s0=-1.0 (not the soft-float r2 ABI). */
    ldr r12,=0xbf800000
    vmov s0,r12
    ldr pc,=0x00374a58
.size enemy_animation,.-enemy_animation
.ltorg
.global enemy_animation_f
.type enemy_animation_f,%function
enemy_animation_f:
    vmov s0,r2
    ldr pc,=0x00374a58
.size enemy_animation_f,.-enemy_animation_f
.ltorg
.global enemy_animation_once_f
.type enemy_animation_once_f,%function
enemy_animation_once_f:
    vmov s0,r2
    ldr pc,=0x00370350
.size enemy_animation_once_f,.-enemy_animation_once_f
.ltorg
.global enemy_animation_loop_f
.type enemy_animation_loop_f,%function
enemy_animation_loop_f:
    vmov s0,r2
    ldr pc,=0x0036e734
.size enemy_animation_loop_f,.-enemy_animation_loop_f
.ltorg
.global enemy_boss_animation
.type enemy_boss_animation,%function
enemy_boss_animation:
    /* 2625dc: speed 1, start 0, end=frames, morph -2. */
    vmov s2,r3
    mov r3,#0
    vmov s1,r3
    ldr r3,=0x3f800000
    vmov s0,r3
    ldr r3,=0xc0000000
    vmov s3,r3
    ldr pc,=0x00375c08
.size enemy_boss_animation,.-enemy_boss_animation
.ltorg

/* Replace only the player's call at 251d48, not Actor velocity globally. */
.global mod_sprint_velocity_hook
.type mod_sprint_velocity_hook,%function
mod_sprint_velocity_hook:
    push {r4,lr}
    ldr ip,=0x0035fb14
    blx ip
    pop {r4,lr}
    /* Preserve the original call's register/VFP results around our predicate. */
    SAVE_RENDER_STATE
    mov r0,r4
    mov r1,r10
    bl sprint_velocity
    RESTORE_RENDER_STATE
    bx lr
.size mod_sprint_velocity_hook,.-mod_sprint_velocity_hook
.ltorg

.global mod_sprint_animation_hook
.type mod_sprint_animation_hook,%function
mod_sprint_animation_hook:
    SAVE_RENDER_STATE
    mov r0,r5
    mov r1,r9
    bl sprint_eligible
    cmp r0,#0
    beq 1f
    /* SAVE_RENDER_STATE: saved d0 begins sp+8; s16 is sp+72.
     * Change only this update's delta after native clamp, before footsteps
     * and phase wrap. No persistent playSpeed / timer / multiplier is stored. */
    vldr s0,[sp,#72]
    ldr r0,=0x3fc00000
    vmov s1,r0
    vmul.f32 s0,s0,s1
    vstr s0,[sp,#72]
1:
    RESTORE_RENDER_STATE
    ldrb r0,[r5,#0x1a7]
    ldr pc,=0x002dd910
.size mod_sprint_animation_hook,.-mod_sprint_animation_hook
.ltorg

/* Scale only the forward threshold consumed by Actor_DrawAll's inline culling.
 * The native x/y frustum, flags and fade hysteresis still execute unchanged. */
.global mod_distance_actor_hook
.type mod_distance_actor_hook,%function
mod_distance_actor_hook:
    vldr s2,[r4,#0xfc]
    SAVE_RENDER_STATE
    vmov r0,s2
    bl draw_distance_scale
    str r0,[sp,#16] /* saved s2: FPSCR/pad + d0 */
    RESTORE_RENDER_STATE
    ldr pc,=0x00461a1c
.size mod_distance_actor_hook,.-mod_distance_actor_hook
.ltorg

/* Native projected-position helper used by actor submodels. */
.global mod_distance_submodel_hook
.type mod_distance_submodel_hook,%function
mod_distance_submodel_hook:
    vldr s1,[r1,#0xfc]
    SAVE_RENDER_STATE
    vmov r0,s1
    bl draw_distance_scale
    str r0,[sp,#12] /* saved s1 */
    RESTORE_RENDER_STATE
    ldr pc,=0x0031d154
.size mod_distance_submodel_hook,.-mod_distance_submodel_hook
.ltorg

.macro DISTANCE_PROJECTION name, resume
.global \name
.type \name,%function
\name:
    vldr s5,[r4,#0x18]
    SAVE_RENDER_STATE
    vmov r0,s5
    mov r1,r4
    bl draw_distance_projection
    str r0,[sp,#28] /* saved s5 */
    RESTORE_RENDER_STATE
    ldr pc,=\resume
.size \name,.-\name
.ltorg
.endm
DISTANCE_PROJECTION mod_distance_projection_hook,0x00471c5c
DISTANCE_PROJECTION mod_distance_projection_alt_hook,0x00471cd4
