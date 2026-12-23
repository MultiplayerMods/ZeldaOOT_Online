#include "enemy_death.h"
#include <stdint.h>

/* EUR executable only. These are the native death preparations, not synthetic
 * collisions. The caller owns epoch/idempotence and invokes this on game thread.
 * No address, action pointer or animation resource comes from the network. */
#define B(a,o) (*(volatile uint8_t *)(uintptr_t)((a)+(o)))
#define H(a,o) (*(volatile uint16_t *)(uintptr_t)((a)+(o)))
#define W(a,o) (*(volatile uint32_t *)(uintptr_t)((a)+(o)))
#define F(a,o) (*(volatile float *)(uintptr_t)((a)+(o)))
#define CALL1(fn,a) ((void (*)(uint32_t))(uintptr_t)(fn))(a)
#define CALL2(fn,a,b) ((void (*)(uint32_t,uint32_t))(uintptr_t)(fn))(a,b)
#define CALL3(fn,a,b,c) ((void (*)(uint32_t,uint32_t,uint32_t))(uintptr_t)(fn))(a,b,c)
#define CALL4(fn,a,b,c,d) ((void (*)(uint32_t,uint32_t,uint32_t,uint32_t))(uintptr_t)(fn))(a,b,c,d)


/* Native animation change takes s0..s3 despite our soft-float ABI. */
static void __attribute__((naked,noinline)) extra_animation_change(
    uint32_t skel __attribute__((unused)),uint32_t animation __attribute__((unused)),uint32_t mode __attribute__((unused)),const uint32_t *fp __attribute__((unused)))
{
    __asm__ volatile(".fpu vfp\n vldmia r3,{s0-s3}\n mov r3,#0\n ldr ip,=0x0035302c\n bx ip\n");
}
static void animation(uint32_t skel,uint32_t clip,uint32_t mode,float speed,float morph)
{
    union { float f; uint32_t u; } fp[4];
    int frames=((int (*)(uint32_t,uint32_t))(uintptr_t)0x0036ae14)(skel,clip);
    fp[0].f=speed;fp[1].f=0;fp[2].f=(float)frames;fp[3].f=morph;
    extra_animation_change(skel,clip,mode,&fp[0].u);
}
/* Exact Actor_Spawn arguments of Beamos' native lethal branch, 102a58..a98.
 * Bomb lifetime is changed below exactly as the game's next instructions do. */
static uint32_t __attribute__((naked,noinline)) beamos_explosion(uint32_t a __attribute__((unused)),uint32_t c __attribute__((unused)))
{
    __asm__ volatile(
        ".fpu vfp\n push {r4,lr}\n sub sp,sp,#16\n mov r4,r0\n"
        "mov r2,#0\n str r2,[sp]\n str r2,[sp,#8]\n mov r3,#1\n str r3,[sp,#12]\n"
        "ldr r2,=0x601\n str r2,[sp,#4]\n"
        "vldr s0,[r4,#0x28]\n vldr s1,[r4,#0x2c]\n vldr s2,[r4,#0x30]\n"
        "ldr r2,=0x41a00000\n vmov s3,r2\n vadd.f32 s1,s1,s3\n"
        "add r0,r1,#0x2000\n add r0,r0,#0x8c\n mov r2,#0x10\n mov r3,#0\n"
        "ldr ip,=0x3738d0\n blx ip\n add sp,sp,#16\n pop {r4,pc}\n");
}
static void notify(uint32_t actor,uint32_t context,uint32_t sound)
{
    CALL2(0x00375b70,context,actor);
    W(actor,4)&=~1u;
    if(sound)CALL2(0x00375bcc,actor,sound);
}

int enemy_death_extra(uint32_t type,uint32_t a,uint32_t c)
{
    uint32_t i;
    switch(type) {
    case 0x54: /* Armos: 1acea8 ->3d4e70 -> timed native explosion. */
        if((int16_t)H(a,0x1c)==0)return 0; /* inert statue */
        if(W(a,0x448)==1 || W(a,0x448)==10)return 1;
        animation(a+0x1bc,2,2,1,-4);
        W(a,0x448)=1;H(a,0x36)=H(a,0x92);H(a,0x11a)=0;
        F(a,0x6c)=-6;
        notify(a,c,0x10002b7);W(a,0x44c)=0x003d4e70;return 1;
    case 0x55: /* Deku Baba: same recoil routine checks HP after bend completes. */
        if(W(a,0x258)==0x00121654 || W(a,0x258)==0x001756b0)return 1;
        /* +3a0 is a size multiplier (1 / 2.5), NOT the model scale.
         * Preserve all three live scale components, including partial growth.
         * Native recoil setup owns animation, collider flags and color filter;
         * with HP zero its callback enters the normal shrink/particle death. */
        CALL2(0x0032d48c,a,0);
        notify(a,c,(int16_t)H(a,0x1c)==1?0x10002cf:0x10002d2);return 1;
    case 0x60: /* Mad scrub: damage recoil transitions to death/spawn child. */
        if((int16_t)H(a,0x1c)==10)return 0;
        if(W(a,0x1a4)==0x001218c4 || W(a,0x1a4)==0x003d89c8)return 1;
        enemy_animation_f(a+0x208,W(0x00522004,0),0xc0800000);
        F(a,0x6c)=10;B(a,0x1c1)&=~1u;W(a,0x1a4)=0x001218c4;
        notify(a,c,0x10002f0);return 1;
    case 0x63: /* Bari: native recoil -> Biri children + death. */
        if(W(a,0x6a0)==0x00120ad0 || W(a,0x6a0)==0x003d53a0)return 1;
        CALL2(0x00373d40,a+0x1a4,2);
        H(a,0x1c)=0;B(a,0x8b8)=10;B(a,0x7c1)&=~1u;
        W(a,0x6a0)=0x00120ad0;notify(a,c,0x100030f);return 1;
    case 0x69: /* Bubble: native damage dispatcher 1d4b0c, health-zero arm. */
        if(W(a,0x524)==1)return 1;
        if((int16_t)H(a,0x1c)==-2) {
            /* Release the native chain just as the collision dispatcher does.
             * Bound traversal, because this hook must not hang on corruption. */
            uint32_t p=a;
            for(i=0;i<32;i++) {
                uint32_t child=W(p,0x128);
                if(child<0x100000 || child>=0x10000000 || (child&3))break;
                if(H(child,0)==0x69) {
                    W(child,0x124)=0;W(p,0x128)=0;H(child,0x1c)=11;
                }
                p=child;
            }
            W(a,0x128)=0;
        }
        if((int16_t)H(a,0x1c)<0) {
            H(a,0x36)=H(a,0x92);F(a,0x6c)=-7;W(a,0x534)=8;
            H(a,0xbc)+=20000;
            CALL2(0x00375bcc,a,0x100033e);
        }
        W(a,4)&=~1u;W(a,0x524)=1;W(a,0x52c)=0x00247338;return 1;
    case 0x8a: /* Beamos: reverse animation, bomb, then native head fall. */
        if(W(a,0x4a0)==3)return 1;
        {
            uint32_t bomb=beamos_explosion(a,c);
            union {float f;uint32_t u;} fp[4];
            if(bomb)H(bomb,0x26c)=0;
            fp[0].f=-1;fp[1].f=(float)((int (*)(uint32_t,uint32_t))(uintptr_t)0x36ae14)(a+0x1a4,0);
            fp[2].f=0;fp[3].f=0;
            extra_animation_change(a+0x1a4,0,2,&fp[0].u);
        }
        W(a,0x4a4)=50;H(a,0x4e4)=0;H(a,0x4e2)=0;
        W(a,0x4d4)=0;W(a,0x4d0)=0;W(a,0x4a0)=3;
        F(a,0xc4)=-5000;F(a,0x2c)+=F(a,0x58)*5000;
        F(a,0x64)=8;F(a,0x70)=-0.5f;F(a,0x6c)=1;
        W(a,0x498)=0x002503e4;return 1;
    case 0x8e: /* Floormaster: recoil checks health before splitting/removing. */
        if(W(a,0x7d8)==0x00121940)return 1;
        enemy_animation_f(a+0x1a4,0,0xc0800000);
        F(a,0x6c)=5;F(a,0x64)=5.5f;W(a,0x7d8)=0x00121940;
        notify(a,c,F(a,0x54)>0.01f?0x1000306:0x10003a2);return 1;
    case 0x95: /* Only normal Skullwalltula; Gold Skulltula is progression. */
        if(H(a,0x1c)&0xe000u)return 0;
        if(W(a,0x6a0)==0x003ac31c || W(a,0x6a0)==0x0015f738)return 1;
        W(a,0xc8)=0x002096a0;F(a,0xcc)=16;B(a,0xd0)=0xff;
        F(a,0x70)=-1;H(a,0x742)=2;W(a,0x6a0)=0x003ac31c;
        notify(a,c,0x10002f5);return 1;
    case 0xc5: /* Shellblade: native BodyBreak controller, no hit pointers. */
        if(H(a,0x29c))return 1;
        B(a,0x2a4)=0;CALL3(0x00375e18,a+0x284,3,c);
        H(a,0x29c)=1;notify(a,c,0x10002ba);return 1;
    case 0xc7: /* Withered Baba: native detached-head + stalk death. */
        if(W(a,0x228)==0x003d8be0 || W(a,0x228)==0x00198fcc)return 1;
        H(a,0x1c)=0;F(a,0x70)=-0.8f;F(a,0x64)=4;
        H(a,0x36)=H(a,0xbe)-0x8000;F(a,0x6c)=3;
        W(a,4)|=0x30;W(a,0x228)=0x003d8be0;
        notify(a,c,0x10002d2);return 1;
    case 0xdd: /* Like Like: exact non-elemental death state initialisation. */
        if(W(a,0x1a4)==0x003c3e54)return 1;
        /* Never kill it mid-swallow: native held-player cleanup must finish. */
        if(H(a,0x3e8))return 0;
        B(a,0x3e6)=0;H(a,0x260)=0x28;B(a,0x3e4)=0;
        B(a,0x3e1)=1;H(a,0x258)=0;W(a,0x3d8)=0;W(a,0x3d4)=0;
        for(i=0;i<5;i++) {
            W(a,0x298+i*0x40)=0;W(a,0x2c0+i*0x40)=0;W(a,0x2c8+i*0x40)=0;
        }
        W(a,0x1a4)=0x003c3e54;notify(a,c,0x1000406);return 1;
    case 0xe0: /* Anubis: invoke its native death setup (changes category). */
        if(W(a,0x638)==0x001746d4 || W(a,0x638)==0x003d5a38)return 1;
        CALL4(0x00375d3c,c,c+0x208c,a,6);
        notify(a,c,0x100040f);W(a,0x638)=0x001746d4;return 1;
    case 0xec: /* Spike: native broken-shell draw/update pair. */
        if(W(a,0x1a4)==0x00114930)return 1;
        W(a,0x244)=0;B(a,0xd0)=0;B(a,0x238)=0;
        /* Debris starts at this instance's local position. No remote pointers
         * or stale impact collider are retained by this native death path. */
        for(i=0;i<8;i++) {
            W(a,0x260+i*12)=W(a,0x28);W(a,0x264+i*12)=W(a,0x2c);
            W(a,0x268+i*12)=W(a,0x30);
        }
        for(i=0;i<4;i++) {
            W(a,0x320+i*12)=W(a,0x28);W(a,0x324+i*12)=W(a,0x2c);
            W(a,0x328+i*12)=W(a,0x30);
        }
        H(a,0x230)=0;W(a,0x13c)=0x0016761c;W(a,0x140)=0x00167204;
        W(a,0x1a4)=0x00114930;notify(a,c,0);return 1;
    case 0x121: /* Freezard: native nonfire break/melt sequence. */
        if(W(a,0x1a4)==0x003b3990 || W(a,0x1a4)==0x003c3c84)return 1;
        B(a,0x2dc)=3;B(a,0x2c4)=0;B(a,0x2de)=1;
        W(a,0x6c)=0;W(a,0x2d0)=0;W(a,0x1a4)=0x003b3990;
        notify(a,c,0x1000416);return 1;
    case 0x175: /* Field Poe: standard recoil -> ghost disappearance/death. */
        if(W(a,0x8f4)==0x00121a70 || W(a,0x8f4)==0x003d8eb4)return 1;
        enemy_animation_f(a+0x1a4,4,0xc0800000);
        F(a,0x6c)=5;B(a,0x949)&=~3u;W(a,0x8f4)=0x00121a70;
        notify(a,c,0x10002e6);return 1;
    case 0x18c: /* Water Stinger: death recoil then animation-specific fall. */
        if(W(a,0x228)==0x0013f804 || W(a,0x228)==0x003d59b8)return 1;
        /* Its recoil is a loop, unlike the animation-once wrapper. */
        animation(a+0x1a4,2,0,1,-4);
        H(a,0x22c)=0x1e;F(a,0x6c)=3;
        B(a,0x7f8)&=~1u;B(a,0x7f9)&=~1u;
        W(a,0x228)=0x0013f804;notify(a,c,0x10003bd);return 1;
    case 0x197: /* Gerudo fighter: native defeat is scripted; opt-in only. */
        if(W(a,0xbe8)==0 || W(a,0xbe8)==1)return 1;
        enemy_animation_f(a+0x1e0,4,0xc0800000);
        H(a,0xbe)=H(a,0x92);H(a,0x36)=H(a,0x92);
        if(H(a,0x90)&1) {F(a,0x6c)=-6;H(a,0xc14)=0;}
        else H(a,0xc14)=1;
        W(a,0xbe8)=1;W(a,0xbf0)=0x003d5ff8;
        notify(a,c,0x100040a);return 1;
    case 0x1af: /* Wolfos: native skeleton resource death clip. */
        if(W(a,0xcc0)==0x003d6230)return 1;
        enemy_animation_f(a+0x1e0,W(0x004d9f38,0),0xc0800000);
        H(a,0x36)=H(a,0x92);
        if(H(a,0x90)&1) {F(a,0x6c)=-6;H(a,0xce4)=0;}
        else H(a,0xce4)=1;
        W(a,0xcb8)=2;W(a,0xccc)=(int32_t)F(a,0x22c);
        W(a,0xcc0)=0x003d6230;notify(a,c,0x10002bb);return 1;
    case 0x1b0: /* Stalchild: native BodyBreak preparation then death action. */
        if(B(a,0xdf0)==1)return 1;
        enemy_animation_f(a+0x1a4,1,0xc0800000);
        H(a,0xbe)=H(a,0x92);H(a,0x36)=H(a,0x92);
        if(H(a,0x90)&1)F(a,0x6c)=-6;
        B(a,0xdf0)=1;B(a,0xdf1)=0;
        CALL3(0x00375e18,a+0xdfc,0x1d,c);B(a,0xdf3)|=4;
        W(a,0xdf4)=0x003d6a44;notify(a,c,0x10002a3);return 1;
    case 0x1c0: /* Guay: fall/death state from1f4d40; no attack replay. */
        if(W(a,0x598)==0x003d526c || W(a,0x598)==0x0010aa20)return 1;
        animation(a+0x1d4,B(a,0x614)!=0,1,1,0);
        W(a,0x64)=0;H(a,0x90)&=~1u;
        F(a,0x2c)+=F(a,0x54)*2000;W(a,0xc4)=0;W(a,0x50)=0;
        if(W(a,4)&0x8000)W(a,0x6c)=0;
        B(a,0x5b5)&=~1u;W(a,4)|=0x10;W(a,0x598)=0x003d526c;
        notify(a,c,0x100035b);return 1;
    default:return 0;
    }
}

/* These two enemies use action state rather than B7 as their native life. */
int enemy_health_extra_read(uint32_t type,uint32_t a,uint32_t *health) {
    uint32_t action;
    if(type==0xe0) {action=W(a,0x638);*health=(action==0x1746d4 || action==0x3d5a38)?0:1;return 1;}
    if(type==0xc7) {action=W(a,0x228);*health=(action==0x3d8be0 || action==0x198fcc)?0:1;return 1;}
    return 0;
}
int enemy_health_extra_write(uint32_t type,uint32_t a,uint32_t health) {
    (void)a;(void)health;return type==0xe0 || type==0xc7;
}
