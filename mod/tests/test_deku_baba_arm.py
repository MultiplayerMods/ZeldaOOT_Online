"""Run remote Deku Baba death through the pinned native ARM callbacks.
Only model animation/rendering, audio, collider refresh and particle/drop
services are mocked; the death transition and shrinking execute game code.
"""
import runpy, struct
from pathlib import Path
x=runpy.run_path(str(Path(__file__).with_name('test_sprint_arm.py')))
globals().update({k:x[k] for k in ['u','a','w','h','r','byte','symbols','SP','C','check','fw','fr']})
from unicorn import UC_HOOK_CODE
A=C+0x8000;STOP=0x251d4c;calls=[]
services={0x374a58,0x37572c,0x375ed8,0x375b70,0x375bcc,
          0x3731e0,0x375c08,0x36ae14,0x366044,0x363ec4,0x36df58,0x374444,0x36f9d0}
def mock(uc,pc,size,data):
    if pc in services:
        calls.append((pc,uc.reg_read(a.UC_ARM_REG_R0),uc.reg_read(a.UC_ARM_REG_R1)))
        uc.reg_write(a.UC_ARM_REG_R0,20 if pc==0x36ae14 else 0)
        uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
u.hook_add(UC_HOOK_CODE,mock)
def call(fn,*args):
    u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
    for i,v in enumerate(args):u.reg_write(getattr(a,'UC_ARM_REG_R'+str(i)),v)
    u.emu_start(symbols[fn] if isinstance(fn,str) else fn,STOP,count=100000)
    check(u.reg_read(a.UC_ARM_REG_PC)==STOP,'death routine returned')
    check(u.reg_read(a.UC_ARM_REG_SP)==SP,'stack balanced')
    return u.reg_read(a.UC_ARM_REG_R0)
for variant,multiplier in [(0,1.0),(1,2.5)]:
    for growth in [1.0,.5]:
        u.mem_write(A,bytes(0x1000));h(A,0x55);h(A+0x1c,variant)
        w(A+0x13c,0x267018);w(A+0x140,0x266880);w(A+0x258,0x11d284)
        byte(A+0xb7,0);byte(A+0x3b9,0xff);fw(A+0x3a0,multiplier)
        for offset in [0x54,0x58,0x5c]:fw(A+offset,.01*multiplier*growth)
        # Fully bent orientation reaches the native terminal branch immediately.
        for offset in [0xbc,0x262,0x264,0x266]:h(A+offset,0xc000)
        before=bytes(u.mem_read(A+0x54,12));calls.clear()
        check(call('enemy_death_extra',0x55,A,C)==1,'remote death accepted')
        check(bytes(u.mem_read(A+0x54,12))==before,'size multiplier never replaces live model scale')
        check(r(A+0x258)==0x121654,'native recoil callback installed')
        check(any(pc==0x37572c for pc,*_ in calls),'native recoil prepares actor state')
        check(any(pc==0x375ed8 for pc,*_ in calls),'native damage filter initialized')
        count=len(calls);call('enemy_death_extra',0x55,A,C)
        check(len(calls)==count,'repeat synchronized zero does not restart death')
        call(0x121654,A,C)
        check(r(A+0x258)==0x1756b0,'zero HP enters native shrink without another local hit')
        initial=fr(A+0x54);previous=initial
        for frame in range(256):
            call(0x1756b0,A,C)
            scale=fr(A+0x54)
            check(0<=scale<=previous+1e-7,'native death scale shrinks monotonically')
            check(abs(fr(A+0x58)-scale)<1e-7 and abs(fr(A+0x5c)-scale)<1e-7,'shrink stays uniform')
            previous=scale
            if not r(A+0x13c):break
        check(not r(A+0x13c) and not r(A+0x140),'native actor kill completes')
        check(any(pc==0x363ec4 for pc,*_ in calls),'native final particle burst emitted')
        check(sum(pc==0x36df58 for pc,*_ in calls)==(3 if variant else 1),'native variant-specific drops preserved')
        count=len(calls);call('enemy_death_extra',0x55,A,C)
        check(len(calls)==count,'terminal death remains idempotent')
print('ARM_DEKU_BABA_NATIVE_DEATH_SCALE_PARTICLES_AND_VARIANTS_OK')
