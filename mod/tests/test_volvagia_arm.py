"""Actual original ARM fatal-branch parity for Volvagia's head cutscene."""
import runpy
from pathlib import Path
x=runpy.run_path(str(Path(__file__).with_name('test_barinade_arm.py')))
globals().update({k:x[k] for k in ('u','a','w','h','b','r','reg','calls','call','C','P','FX','SP','STOP')})
from unicorn import UC_HOOK_CODE
H=FX
def ret(uc,value=0):
 uc.reg_write(a.UC_ARM_REG_R0,value)
 uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
def mock(uc,pc,size,data):
 if pc in (0x36ae14,0x375c08,0x375bcc):
  vals=(pc,uc.reg_read(a.UC_ARM_REG_R0),uc.reg_read(a.UC_ARM_REG_R1))
  if pc==0x375c08:vals+=(uc.reg_read(a.UC_ARM_REG_R2),)+tuple(uc.reg_read(a.UC_ARM_REG_S0+i) for i in range(4))
  calls.append(vals);ret(uc,30 if pc==0x36ae14 else 0)
u.hook_add(UC_HOOK_CODE,mock)
def reset():
 u.mem_write(P,bytes(0x4000));u.mem_write(H,bytes(0x1000));calls.clear()
 w(P+0x128,H);w(H+0x124,P);w(H+0x144,0x50cd84+0xa2*0x20)
 w(H+0x138,0x20a668);w(H+0x140,0x20b070);w(H+0x2b0,0x137d74)
 b(P+0x93f,1);b(P+0xb7,1);w(H+4,0xff)
 u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
def snapshot():
 return ([bytes(u.mem_read(H+off,size)) for off,size in
          ((4,4),(0x310,4),(0x2b0,4),(0x818,2),(0x2c6,2),(0x2ca,2))],
         bytes(u.mem_read(P+0xb7,1)),list(calls))
reset();reg(4,H);reg(6,H+0x200);reg(7,P);reg(9,C);reg(10,10);reg(11,0)
w(SP+0x38,H+0x800);u.reg_write(a.UC_ARM_REG_S16,0)
u.emu_start(0x20aaa4,0x20ab28,count=200000);native=snapshot()
reset();assert call('enemy_health_dragon_write',0x96,P,0)==1
assert call('enemy_death_dragon',0x96,P,C)==1
assert snapshot()==native,'Volvagia setup differs from original fatal ARM branch'
assert call('enemy_death_dragon',0x96,P,C)==1 and len(calls)==5,'idempotent head cutscene'
for field in ('hidden','closed','uninitialized','wrong_profile','wrong_parent'):
 reset()
 if field=='hidden':w(H+0x140,0)
 if field=='closed':b(P+0x93f,0)
 if field=='uninitialized':w(H+0x134,0x1d08ac)
 if field=='wrong_profile':w(H+0x144,0x50cd84+0x96*0x20)
 if field=='wrong_parent':w(H+0x124,C)
 before=snapshot()
 assert call('enemy_health_dragon_write',0x96,P,0)==0xffffffff
 assert call('enemy_death_dragon',0x96,P,C)==0
 assert snapshot()==before,'deferred head must not leave zero HP or mutate state'
print('Volvagia: native fatal animation/VFP parity, deferred head validation and idempotence passed.')
