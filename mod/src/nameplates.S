.syntax unified
.arch armv6k
.fpu vfpv2
.arm
.text
.global nameplate_sqrt
.type nameplate_sqrt,%function
nameplate_sqrt:
 vmov s0,r0
 vsqrt.f32 s0,s0
 vmov r0,s0
 bx lr
