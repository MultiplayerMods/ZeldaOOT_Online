"""Twinrova/Morpha phase helpers against the pinned native ARM routines.
Only native animation resources, audio and random-number services are mocked.
No emulator is accessed. Run after tools/build.py.
"""
import runpy,struct
from pathlib import Path
x=runpy.run_path(str(Path(__file__).with_name('test_sprint_arm.py')))
globals().update({k:x[k] for k in ['u','a','w','h','r','byte','symbols','SP','C','P','check']})
from unicorn import UC_HOOK_CODE
A=C+0x8000;K=C+0xa000;T=C+0xc000;OUT=C+0x7000;STOP=0x251d4c
calls=[]
def ret(uc,value=0):
 uc.reg_write(a.UC_ARM_REG_R0,value);uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
def mock(uc,pc,size,data):
 if pc in [0x374a58,0x36ae14,0x370350,0x375b70,0x375bcc,0x3655d0,0x371e50]:
  calls.append((pc,uc.reg_read(a.UC_ARM_REG_R0),uc.reg_read(a.UC_ARM_REG_R1)))
  if pc==0x371e50:uc.reg_write(a.UC_ARM_REG_S0,0x3f000000)
  ret(uc,20 if pc==0x36ae14 else 0)
u.hook_add(UC_HOOK_CODE,mock)
def call(fn,*args):
 u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
 for i,v in enumerate(args):u.reg_write(getattr(a,'UC_ARM_REG_R'+str(i)),v)
 u.emu_start(symbols[fn] if isinstance(fn,str)else fn,STOP,count=100000)
 check(u.reg_read(a.UC_ARM_REG_PC)==STOP,'routine returned')
 check(u.reg_read(a.UC_ARM_REG_SP)==SP,'stack balanced')
 return u.reg_read(a.UC_ARM_REG_R0)
def actor(at,type,params):
 u.mem_write(at,bytes(0x2000));w(at+0x144,0x50cd84+type*0x20);h(at+0x1c,params)
def twin():
 actor(A,0xdc,2);actor(K,0xdc,0);actor(T,0xdc,1)
 w(0x5168cc,K);w(0x5168d0,T);w(0x5168d4,A)
 w(A+0x13c,0x18741c);w(A+0x1a4,0x126758);byte(A+0xb7,24)
 w(K+0x1a4,0x3c95bc);w(T+0x1a4,0x3c95bc);calls.clear()
def read(type):
 check(call('enemy_health_phase_read',type,A,OUT)==1,'valid primary actor')
 return r(OUT)
twin();check(read(0xdc)==28,'zero sister counters represent full health, not death')
byte(K+0xb7,1);byte(T+0xb7,1);check(read(0xdc)==26,'sister hit counters become monotone effective HP')
call('enemy_health_phase_write',0xdc,A,24)
check(read(0xdc)==24,'received first phase completion advances counters')
# Execute the actual merge predicate/setup, which must retain the cinematic.
call(0x126758,A)
check(r(A+0x1a4)==0x1558a4 and r(K+0x1a4)==0x125d58 and r(T+0x1a4)==0x125d58,'native merge setup starts for both local sisters')
check(read(0xdc)==24,'fusion has no health reset in the monotone encoding')
call('enemy_health_phase_write',0xdc,A,0)
check(call('enemy_death_phase',0xdc,A,C)==0 and u.mem_read(A+0xb7,1)[0]==24,'fatal minimum waits through native fusion')
# Real native combat response prepares its own stun before the fatal branch.
w(A+0x1a4,0x125830);byte(A+0xb7,24)
check(call('enemy_death_phase',0xdc,A,C)==1,'remote death needs no local attack')
check(r(A+0x1a4)==0x175918 and read(0xdc)==0,'native fatal action and zero health installed')
check(r(K+0x1a4)==0x1385c0 and r(T+0x1a4)==0x1385c0,'native death prepares both sisters')
check(any(pc==0x375b70 for pc,*_ in calls),'native boss finish notification emitted')
n=len(calls);check(call('enemy_death_phase',0xdc,A,C)==1 and len(calls)==n,'death setup idempotent')
twin();w(K+0x1a4,0x109da0);call('enemy_health_phase_write',0xdc,A,24)
check(read(0xdc)==28,'first phase minimum waits until sister attack has finished')
h(A+0x1c,100);check(call('enemy_health_phase_read',0xdc,A,OUT)==0xffffffff,'projectile/secondary variants rejected')
def morpha():
 actor(A,0xc4,0);actor(K,0xc4,100);actor(T,0xc4,100)
 w(A+0x13c,0x1358d0);byte(A+0xb7,24);w(C+0x7f64,A);w(C+0x7f68,K);w(C+0x7f6c,T)
 w(C+0x20ac,P);w(P+0x124,K);h(P+0x2238,1);byte(P+0x12bc,1)
 byte(K+0x229,1);calls.clear()
morpha();check(read(0xc4)==24,'Morpha core health found independently of tentacle update')
h(K+0xfba,1);call('enemy_health_phase_write',0xc4,A,0)
check(call('enemy_death_phase',0xc4,A,C)==0 and read(0xc4)==24,'tentacle camera defers remote death without live actor at zero HP')
h(K+0xfba,0)
# Compare adapter fatal writes with the actual original fatal branch.
fields=[(A+0xfb8,2),(K+0x229,1),(K+0x1b0,2),(K+0x1fc,4),(T+0x1ac,1),(P+0x2238,2),(P+0x124,4),(P+0x12bc,1)]
def snapshot():return [bytes(u.mem_read(at,size)) for at,size in fields]
check(call('enemy_death_phase',0xc4,A,C)==1,'Morpha fatal transition accepted without hit')
expected=snapshot();check(read(0xc4)==0,'native death state publishes zero')
morpha();u.reg_write(a.UC_ARM_REG_SP,SP);w(SP+0x74,A+0xf00)
for reg,value in [(a.UC_ARM_REG_R4,P),(a.UC_ARM_REG_R5,A),(a.UC_ARM_REG_R8,C+0x7000),(a.UC_ARM_REG_R11,C),(a.UC_ARM_REG_S16,0)]:u.reg_write(reg,value)
u.emu_start(0x11fa14,0x11faec,count=100000)
check(u.reg_read(a.UC_ARM_REG_PC)==0x11faec,'original fatal branch completed')
check(snapshot()==expected,'Morpha adapter matches original native death branch writes')
h(A+0xfb8,1);byte(A+0xb7,24)
check(call('enemy_death_phase',0xc4,A,C)==0,'intro cannot be interrupted by remote death')
h(A+0x1c,100);check(call('enemy_health_phase_read',0xc4,A,OUT)==0xffffffff,'tentacle never becomes an independent boss health record')
print('OOT_ARM_TWINROVA_NATIVE_FUSION_FATAL_PREPARATION_AND_MORPHA_NATIVE_FATAL_EQUIVALENCE_OK')
