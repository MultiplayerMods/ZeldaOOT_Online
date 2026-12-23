"""Actual built ARM time-sync loop with native gameplay/pause helpers.
No emulator access. Reuses the existing pinned-ROM Unicorn fixture.
"""
import runpy,struct
from pathlib import Path
x=runpy.run_path(str(Path(__file__).with_name('test_sprint_arm.py')))
globals().update({k:x[k] for k in ['u','a','w','h','r','defaults','symbols','SP','C','P','check']})
BUS=0x5e6000;STOP=0x251d4c
# The clock fixture has no CFG service/TLS; only the account lookup is mocked.
from unicorn import UC_HOOK_CODE
def account_name(uc,pc,size,data):
    uc.mem_write(uc.reg_read(a.UC_ARM_REG_R0),b'Player\0'.ljust(48,b'\0'))
    uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
u.hook_add(UC_HOOK_CODE,account_name,begin=symbols['mr_3ds_system_nickname'],end=symbols['mr_3ds_system_nickname'])
def call(name,*args):
    u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
    for i,v in enumerate(args):u.reg_write(getattr(a,'UC_ARM_REG_R'+str(i)),v)
    u.emu_start(symbols[name],STOP,count=300000)
    check(u.reg_read(a.UC_ARM_REG_PC)==STOP,'time call completed')
def setup(local):
    call('modrelay_config_init')
    from arm_fixture import key_hash
    for i in range(r(0x61b000+16)):
        slot=0x61b000+32+i*68
        if r(slot)==key_hash('sync.time'):w(slot+20,1)
    defaults();call('time_sync_init');w(BUS+0,1);w(BUS+4,10);h(0x587964,local)
    u.mem_write(0x5e8000,bytes(0x400))
def tick(remote,hb,gameplay=1):
    w(0x5c8004,hb)
    u.mem_write(BUS+44,struct.pack('<8I',2,1,gameplay,remote,0,hb,1,20))
    call('time_sync_tick',C,P)
def clock():return int.from_bytes(u.mem_read(0x587964,2),'little')
setup(0xff00)
for i in range(1,30):tick(0x100,i);check(clock()==0xff00,'settle prevents immediate writes')
tick(0x100,30)
check(clock()==0x100 and r(BUS+76)==1,'one forward correction crosses midnight')
check(r(BUS+80)==0xff00 and r(BUS+84)==0x100,'diagnostic preserves wrap correction')
tick(0xff80,1000)
check(clock()==0x100 and r(BUS+76)==1,'previous evening cannot pull after-midnight clock backwards')
tick(0x500,1001)
check(clock()==0x500 and r(BUS+76)==2,'later forward discrepancy can correct after cooldown')
tick(0x900,1002)
check(clock()==0x500 and r(BUS+76)==2,'cooldown prevents repeated writes')
for gap,expected in [(455,0),(456,1)]:
    setup(0xff00)
    for i in range(1,31):tick((0xff00+gap)&0xffff,i)
    check(r(BUS+76)==expected,'ten-minute threshold is exact across midnight')
setup(0xff00);w(0x5043e8,1)
for i in range(1,40):tick(0x100,i)
check(clock()==0xff00 and r(BUS+76)==0,'pause blocks midnight correction')
w(0x5043e8,0)
for i in range(40,69):tick(0x100,i)
check(clock()==0xff00,'unpause must settle before correcting')
tick(0x100,69)
check(clock()==0x100 and r(BUS+76)==1,'unpause resumes one-shot correction')
setup(0xff00)
for i in range(1,40):tick(0x100,i,gameplay=0)
check(clock()==0xff00,'remote cutscene blocks correction')
print('ARM_TIME_MIDNIGHT_TEN_MINUTES_DIRECTION_SETTLE_PAUSE_REMOTE_CUTSCENE_AND_COOLDOWN_OK')
setup(0xff00)
from arm_fixture import key_hash
for i in range(r(0x61b000+16)):
    slot=0x61b000+32+i*68
    if r(slot)==key_hash('sync.time'):w(slot+20,0)
for i in range(1,50):tick(0x100,i)
check(clock()==0xff00 and r(BUS+76)==0,'local option blocks enabled remote and stale enabled control bus')
print('ARM_OOT_LOCAL_TIME_OPT_OUT_ENFORCED_AT_NATIVE_APPLY_OK')
