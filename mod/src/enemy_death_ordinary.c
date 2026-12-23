#include "enemy_death.h"
#include <stdint.h>

/* EUR 1.0, code SHA256 16a6b0aa...6213220. These are fatal-state
 * preparations recovered from each native Update, not simulated collisions.
 * The caller has already resolved/validated a local actor and lowered HP to 0.
 * Return 0 for a variant that needs a separate encounter-specific adapter. */
#define U32(a) (*(uint32_t *)(uintptr_t)(a))
#define U16(a) (*(uint16_t *)(uintptr_t)(a))
#define S16(a) (*(int16_t *)(uintptr_t)(a))
#define U8(a) (*(uint8_t *)(uintptr_t)(a))
#define CALL1(fn,a) ((void (*)(uint32_t))(uintptr_t)(fn))(a)
#define CALL2(fn,a,b) ((void (*)(uint32_t,uint32_t))(uintptr_t)(fn))(a,b)
#define CALL3(fn,a,b,c) ((void (*)(uint32_t,uint32_t,uint32_t))(uintptr_t)(fn))(a,b,c)
#define CALL4(fn,a,b,c,d) ((void (*)(uint32_t,uint32_t,uint32_t,uint32_t))(uintptr_t)(fn))(a,b,c,d)

static void one_shot(uint32_t actor,uint32_t skel_offset,uint32_t animation) {
    enemy_animation_f(actor+skel_offset,animation,0);
}
static void no_target(uint32_t a) { U32(a+4)&=~1u; }
static void fatal_notice(uint32_t a,uint32_t ctx,uint32_t sound) {
    CALL2(0x375b70,ctx,a);
    if(sound)CALL2(0x375bcc,a,sound);
    no_target(a);
}
static void filter(uint32_t a,uint32_t duration) {
    ((void (*)(uint32_t,uint32_t,uint32_t,uint32_t,uint32_t))0x375ed8)(a,0x400000,0xff,0,duration);
}

/* Deferred object loading must not publish an artificial 0-PV tombstone. The
 * Tailpasaran head keeps B7=1 even while its body death has already begun. */
int enemy_health_ordinary_read(uint32_t type,uint32_t a,uint32_t *health) {
    if(type==0x25 && *(int16_t *)(uintptr_t)0x53069a!=-1)return -1;
    if(type==0x2d) {*health=U32(a+0x1a4)==0x1321a8?0:1;return 1;}
    if(type==0x1d && U32(a+0x644)==0x2b2cc0){*health=0;return 1;}
    if(type==0x000d && U32(a+0x13c)==0x24d368)return -1;
    if(type==0x0035 && U32(a+0x1ac)==0x24dfe4) {*health=0;return 1;}
    return 0;
}

static int tail_actor_present(uint32_t a,uint32_t ctx) {
    if(!a)return 0;
    for(uint32_t cat=0;cat<12;cat++) {
        uint32_t p=U32(ctx+0x209c+cat*8);
        for(uint32_t n=0;p && n<256;n++,p=U32(p+0x130))if(p==a)return U16(a)==0x35;
    }
    return 0;
}

int enemy_death_ordinary(uint32_t type,uint32_t a,uint32_t ctx) {
    if(!a || !ctx || U8(a+0xb7)!=0)return 0;
    if(!U32(a+0x13c))return 1;
    switch(type) {
    case 0x0002: /* Stalfos: 12e2d0 fatal branch. Reassembly remains native. */
        if(U32(a+0x1c50)==0x387fec || U32(a+0x1c50)==0x3928cc ||
           U32(a+0x1c50)==0x2954a8 || U32(a+0x1c50)==0x26e080)return 1;
        CALL2(0x373d40,a+0x1e0,10); /* Native speed/start/end/morph entirely internal. */
        U8(a+0x1c4c)=6;U32(a+0x6c)=0;U16(a+0x11a)=0;U8(a+0x1c62)=0;
        if(S16(a+0x1c)<4)U32(a+0x1c50)=0x387fec;
        else {
            U8(a+0x1c4c)=2;CALL3(0x375e18,a+0x1c74,0x19,ctx);U16(a+0x14)=0;
            if((int8_t)U8(a+0x1c88)>=0) {
                uint32_t fx=((uint32_t (*)(uint32_t))0x362384)(U32(a+0x1c8c));
                CALL2(0x35eb74,fx,0);U8(a+0x1c88)=0xff;
            }
            if(S16(a+0x1c)==5)CALL4(0x375d3c,ctx,ctx+0x208c,a,6);
            U32(a+0x1c50)=0x26e080;
        }
        fatal_notice(a,ctx,0x10002ab);return 1;
    case 0x000d: /* Poe deferred loader 24d368 installs Update 1dd974; see disassembly. */
        if(U32(a+0x13c)!=0x1dd974)return 0; /* Wait for native object/skeleton loading. */
        if(U32(a+0x918)==0x120388 || U32(a+0x918)==0x3d64a4)return 1;
        fatal_notice(a,ctx,0x10002e6);
        if(U8(a+0x91f)==0)enemy_animation_f(a+0x1a4,4,0xc0c00000); /* Native morph -6. */
        else CALL2(0x373d40,a+0x1a4,1);
        U32(a+0x6c)=0x40a00000;U8(a+0x985)&=~1u;filter(a,0x10);U32(a+0x918)=0x120388;return 1;
    case 0x000e: /* Octorok: 2123a4 -> 120ed4 -> 3d55dc. */
        if(S16(a+0x1c)!=0)return 0; /* Projectile uses the same profile. */
        if(U32(a+0x8ac)==0x120ed4 || U32(a+0x8ac)==0x3d55dc || U32(a+0x8ac)==0x3ca350)return 1;
        fatal_notice(a,ctx,0x1000336);one_shot(a,0x1a4,3);filter(a,0xb);
        U8(a+0x8d5)&=0xfdu;CALL1(0x37572c,a);U32(a+0x8ac)=0x120ed4;return 1;
    case 0x0011: /* Wallmaster: 24f268 fatal/hurt animation checks HP at completion. */
        if(U32(a+0x7dc)==0x121204 || U32(a+0x7dc)==0x3d83f8)return 1;
        fatal_notice(a,ctx,0x1000306);one_shot(a,0x1a4,0);filter(a,0x14);
        U32(a+0x6c)=0x40a00000;U32(a+0x64)=0x41200000;U32(a+0x7dc)=0x121204;return 1;
    case 0x0012: /* Dodongo: 249428 fatal preparation, explosion remains native. */
        if(U32(a+0x97c)==0x249100)return 1;
        one_shot(a,0x1a4,10);U16(a+0x980)=0;U32(a+0x6c)=0;U32(a+0x978)=2;
        U32(a+0x97c)=0x249100;no_target(a);CALL2(0x375bcc,a,0x1000274);return 1;
    case 0x0013: /* Keese: 24a640 -> 121120 -> 3d8384, non-elemental death. */
        if(U32(a+0x24c)==0x121120 || U32(a+0x24c)==0x3d8384 || U32(a+0x24c)==0x3da128)return 1;
        fatal_notice(a,ctx,0x10002b2);U16(a+0x252)=0x3c;U32(a+0x64)=0;
        one_shot(a,0x1c8,0);U32(a+4)|=0x10;filter(a,0x28);U32(a+0x24c)=0x121120;return 1;
    case 0x001b: /* Tektite: 12ee3c -> 392bd0 initializes breakup itself. */
        if(U32(a+0x63c)==0x392bd0 || U32(a+0x63c)==0x29559c)return 1;
        U32(a+0x6c)=0;U8(a+0x638)=0;U16(a+0x11a)=0;U32(a+0x63c)=0x392bd0;return 1;
    case 0x001c: /* Leever: 14c184 ->174660; that function owns complete preparation. */
        if(U32(a+0x4a0)==0x174660 || U32(a+0x4a0)==0x3d4cb0 || U32(a+0x4a0)==0x11ff28)return 1;
        U16(a+0x4b0)=6;U16(a+0x4b2)=0;U16(a+0xc0)=0;U16(a+0xbc)=0;
        fatal_notice(a,ctx,0x10003f9);U32(a+0x4a0)=0x174660;return 1;
    case 0x001d: /* Peahat: 167644 death preparation, flight/fall/shrink handled natively. */
        if(S16(a+0x1c)==1) { /* Larva blocked/blade-fatal branch from391588. */
            if(U32(a+0x644)==0x2b2cc0)return 1;
            U8(a+0x765)&=0x7f;one_shot(a,0x1a4,3);U32(a+0x63c)=7;
            U32(a+0x6c)=0xc1100000;U16(a+0x36)=U16(a+0x92);U32(a+0x644)=0x2b2cc0;return 1;
        }
        if(U32(a+0x644)==0x37f2a0 && U32(a+0x640)==1)return 1;
        if(U32(a+0x644)==0x2a4c90)return 1;
        U32(a+0x6c)=0;U16(a+0x67c)=0;U32(a+0x640)=1;filter(a,8);
        U32(a+0x63c)=0;U16(a+0x36)=U16(a+0x92);U32(a+0x678)=0;U32(a+0x644)=0x37f2a0;return 1;
    case 0x0025: { /* Lizalfos/Dinolfos: 101c48 ->24f670. */
        if(U32(a+0xa54)==0x24f670)return 1;
        /* DAT_53069a belongs to the paired Dodongo Cavern miniboss encounter.
         * Applying its peer-healing side effects as an ordinary monster is unsafe. */
        if(*(int16_t *)(uintptr_t)0x53069a!=-1)return 0;
        one_shot(a,0x1a4,10);
        int grounded=(U16(a+0x90)&1) && (U32(a+0x64)==0 || U32(a+0x64)==0xc0800000);
        U32(a+0xa50)=!grounded;if(grounded)U32(a+0x6c)=0;
        U32(a+0xa48)=0xf;U16(0x530698)=0;fatal_notice(a,ctx,0x100029d);
        U32(a+0xa54)=0x24f670;CALL4(0x374444,ctx,a,a+0x28,S16(a+0x1c)==-2?0xe0:0x40);return 1;
    }
    case 0x002b: /* Gohma larva: 1f597c hurt completion tests HP -> native death. */
        if(S16(a+0x1c)>=10)return 0; /* Egg actors are not ordinary mobile larvae. */
        if(U32(a+0x708)==0x120948 || U32(a+0x708)==0x3d6e2c)return 1;
        one_shot(a,0x1a4,U32(0x525e70));U32(a+0x708)=0x120948;
        U16(a+0x724)=8;CALL2(0x375b70,ctx,a);U32(a+0x6c)=0x40400000;
        U16(a+0x36)=U16(a+0x92)-0x8000;filter(a,5);return 1;
    case 0x002d: { /* Shabom: 3b4fcc ->1321a8 (pop). Native collider template owns data. */
        if(U32(a+0x1a4)==0x1321a8)return 1;
        uint32_t element=U32(a+0x1c4);if(!element)return 0;
        U32(element)=8;U8(element+4)=0;U8(element+5)=4;U8(element+0x15)=1;
        U32(a+0x64)=0;U16(a+0x280)=0xc;U16(a+0x282)=9;U32(a+0x1a4)=0x1321a8;return 1;
    }
    case 0x002f: /* Baby Dodongo: 1630a4 normal fatal branch ->104648. */
        if(U32(a+0x498)==0x104648 || U32(a+0x498)==0x13336c || U32(a+0x498)==0x133434 ||
           U32(a+0x498)==0x3b7c64)return 1;
        if(U32(a+0x498)==0x219450 || U32(a+0x498)==0x3d05e4)U32(a+0xc8)=0x2096a0;
        CALL2(0x375b70,ctx,a);U16(a+0x514)=2;U32(a+0x498)=0x104648;return 1;
    case 0x0034: /* Biri: 1f33a0 ordinary fatal animation ->120844 ->3d6b20. */
        if(U32(a+0x664)==0x120844 || U32(a+0x664)==0x3d6b20 || U32(a+0x664)==0x3da010)return 1;
        fatal_notice(a,ctx,0x100030b);enemy_animation_loop_f(a+0x1a4,3,0);
        U16(a+0x66a)=0x1e;U8(a+0x680)&=~1u;U8(a+0x681)&=~1u;
        U32(a+0x6c)=0;U32(a+4)|=0x10;
        ((void (*)(uint32_t,uint32_t,uint32_t,uint32_t,uint32_t))0x375ed8)(a,0x400000,200,0x200000,0x14);
        U32(a+0x664)=0x120844;return 1;
    case 0x0035: { /* Tailpasaran: 1016bc redirects the whole local body to24dfe4. */
        uint32_t head=S16(a+0x1c)<0?a:U32(a+0x530);
        if(!tail_actor_present(head,ctx))return 0;
        if(U32(head+0x1ac)==0x24dfe4)return 1;
        if(S16(head+0x1c)>=0)return 0; /* Loose fragments are separate effects. */
        /* Validate the complete owned chain before writing it. Its native Init
         * creates seven child segments. A malformed chain is left untouched. */
        uint32_t segments[16],count=0,p=U32(head+0x128);
        while(p) {
            if(count==16 || !tail_actor_present(p,ctx))return 0;
            for(uint32_t i=0;i<count;i++)if(segments[i]==p)return 0;
            segments[count++]=p;p=U32(p+0x128);
        }
        for(uint32_t i=0;i<count;i++) {U16(segments[i]+0x1c)=0xb;U8(segments[i]+0xb7)=0;}
        U8(a+0x538)=0x26;U16(head+0x4a6)=0x14;
        CALL2(0x375bcc,head,0x10002d6);U32(head+0x1ac)=0x24dfe4;
        U32(head+0x1a4)=1;U8(head+0x4a4)=0;U16(head+0x1c)=0xc;no_target(a);return 1;
    }
    case 0x0037: { /* Skulltula: 1ba22c ->3c2844, native death without an attacker pointer. */
        if(U32(a+0x6a0)==0x3c2844 || U32(a+0x6a0)==0x3c26a4 || U32(a+0x6a0)==0x15f5d8)return 1;
        U16(a+0x936)=0;U16(a+0x92c)=0;U16(a+0x93c)=1;
        CALL3(0x3717ac,a+0x1a4,0x52efdc,3);U16(a+0x934)=(uint16_t)*(float *)(uintptr_t)(a+0x1f0);
        U32(a+0x70)=0xbf800000;U16(a+0x928)=3;
        /* Same game framerate divisor as 1ba22c. Avoid division by 0 at transitions. */
        int32_t divisor=S16(U32(0x51b2f4)+0x110);if(divisor<=0)divisor=1;
        U16(a+0x940)=(uint16_t)(60.0f/(float)divisor+0.5f);
        fatal_notice(a,ctx,0x10002f5);U32(a+0x6a0)=0x3c2844;return 1;
    }
    case 0x0038: /* Torch Slug: 1ae310 ->248264, normal lava-free fatal path. */
        if(U32(a+0x44c)==0x248264)return 1;
        filter(a,0x10);U8(a+0x454)=1;CALL4(0x374444,ctx,a,a+0x28,0x90);
        U8(a+0x444)=0;U32(a+0x6c)=0;U16(a+0x446)=0x3c;
        no_target(a);CALL2(0x375bcc,a,0x10003e8);U32(a+0x44c)=0x248264;return 1;
    case 0x003a: /* Floor Stinger: 20f700 fatal branch ->13f714. */
        if(U32(a+0x7dc)==0x13f714 || U32(a+0x7dc)==0x3d5578)return 1;
        fatal_notice(a,ctx,0x10003bd);U32(a+0x834)=U32(0x522e34);U16(a+0x7e0)=0x1e;filter(a,0x28);
        /* With HP 0 the native 0x19 hidden-state branch is skipped. */
        one_shot(a,0x1a4,2);U32(a+0x6c)=0x40c00000;U32(a+0x810)=0xffcfffff;
        U8(a+0x800)&=~1u;U8(a+0x801)&=~1u;U32(a+0x7dc)=0x13f714;return 1;
    case 0x004b: { /* Moblin: 1b6d80, two native fatal animations for club/spear variants. */
        if(U32(a+0x8f0)==0x3d4f38 || U32(a+0x8f0)==0x2501ac)return 1;
        uint32_t player=U32(ctx+0x20ac);
        if(player && (U32(player+0x1714)&0x80) && U32(player+0x124)==a)return 0;
        U16(a+0x902)=0;U16(a+0x8fc)=0;filter(a,0xc);
        if(S16(a+0x1c)==0) {
            one_shot(a,0x1e4,0x16);U32(a+0x8ec)=1;U32(a+0x6c)=0;
            U32(a+0x978)=0x42a00000;U32(a+0x974)=0x42be0000;
            U16(a+0x8f6)=0x2d;U32(a+0x8f0)=0x3d4f38;
        } else {
            one_shot(a,0x1e4,0xb);
            U32(a+0x6c)=((uint32_t)((int32_t)(int16_t)(U16(a+0x92)-U16(a+0xbe))+0x4000)<0x8001)?0xc1000000:0x41000000;
            U16(a+0x36)=U16(a+0xbe);U16(a+0x8f6)=0x2d;U32(a+0x8ec)=0;U32(a+0x8f0)=0x2501ac;
        }
        no_target(a);CALL2(0x375bcc,a,0x100032e);return 1;
    }
    default:return 0;
    }
}
