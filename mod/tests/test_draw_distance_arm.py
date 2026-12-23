"""Execute the actual native culling routine and all four built hook wrappers."""
from pathlib import Path
from arm_fixture import GAME_CODE
import struct,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'build/test-deps'))
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM
from unicorn import arm_const as a
nm=subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe','-n',str(ROOT/'build/mod.elf')],text=True)
symbols={p[-1]:int(p[0],16) for line in nm.splitlines() if len(p:=line.split())==3}
u=Uc(UC_ARCH_ARM,UC_MODE_ARM);u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
u.mem_map(0x100000,0x580000);u.mem_write(0x100000,GAME_CODE.read_bytes());u.mem_write(0x5d0000,(ROOT/'build/payload.bin').read_bytes())
u.mem_map(0x8000000,0x100000)
u.reg_write(a.UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(a.UC_ARM_REG_FPEXC,0x40000000)
C=0x8000000;ACTOR=C+0x10000;VECTOR=C+0x20000;SP=C+0xf0000;STOP=SP+0xff00;BUS=0x5e6300
registers=[a.UC_ARM_REG_R0,a.UC_ARM_REG_R1,a.UC_ARM_REG_R2,a.UC_ARM_REG_R3,a.UC_ARM_REG_R4,a.UC_ARM_REG_R5,a.UC_ARM_REG_R6,a.UC_ARM_REG_R7,a.UC_ARM_REG_R8,a.UC_ARM_REG_R9,a.UC_ARM_REG_R10,a.UC_ARM_REG_R11,a.UC_ARM_REG_R12,a.UC_ARM_REG_LR]
sregs=[getattr(a,'UC_ARM_REG_S'+str(i)) for i in range(32)]
def check(ok,msg):
 if not ok:raise AssertionError(msg)
def w(at,v):u.mem_write(at,struct.pack('<I',v))
def r(at):return struct.unpack('<I',u.mem_read(at,4))[0]
def bits(f):return struct.unpack('<I',struct.pack('<f',f))[0]
def scale(percent,seq=2):w(BUS+12,seq);w(BUS+16,percent)
def call(name,*args):
 u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
 for reg,v in zip(registers,args):u.reg_write(reg,v)
 u.emu_start(symbols[name],STOP,count=1000000)
 check(u.reg_read(a.UC_ARM_REG_PC)==STOP,'bounded ARM return '+name)
 return u.reg_read(a.UC_ARM_REG_R0)
call('draw_distance_init');check(r(BUS)==0x31545344 and r(BUS+16)==100,'native defaults are the minimum')
for native in (1000.,32000.,700.):
 for percent in (100,125,200,500):
  scale(percent);check(call('draw_distance_scale',bits(native))==bits(native*percent/100),'native float scaling')
for invalid in (0,99,501,0xffffffff):
 scale(invalid);check(call('draw_distance_scale',bits(1000))==bits(1000),'invalid multiplier stays native')
scale(500,3);check(call('draw_distance_scale',bits(1000))==bits(1000),'in-flight update stays native')
scale(500)
for native in (0,0x80000000,0xbf800000,0x7f800000,0x7fc01234):check(call('draw_distance_scale',native)==native,'special native thresholds are not corrupted')
w(0x5c8020,C)
check(call('draw_distance_projection',bits(32000),C+0x188)==bits(160000),'world far plane extended')
check(call('draw_distance_projection',bits(32000),C+0x5000)==bits(32000),'inventory and preview views stay native')
# The real EUR projected-position culling helper, with only its guarded word hooked.
w(0x31d150,0xea000000|(((symbols['mod_distance_submodel_hook']-0x31d158)//4)&0xffffff))
w(ACTOR+0xfc,bits(1000));w(ACTOR+0x100,bits(100));w(ACTOR+0x104,bits(100))
u.mem_write(VECTOR,struct.pack('<3f',0,0,1500))
def native_cull(percent):
 scale(percent);u.reg_write(a.UC_ARM_REG_S0,bits(1500))
 u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
 for reg,v in zip(registers,(C,ACTOR,VECTOR)):u.reg_write(reg,v)
 u.emu_start(0x31d150,STOP,count=1000000)
 return u.reg_read(a.UC_ARM_REG_R0),u.mem_read(ACTOR+0x120,1)[0]
check(native_cull(100)==(0,2),'distant actor remains natively culled at minimum')
check(native_cull(200)==(1,0),'same actor visible with extended distance')
check(native_cull(100)==(0,2) and r(ACTOR+0xfc)==bits(1000),'slider restoration is immediate and never accumulates')
# Wrappers preserve every live register/FPSCR except their displaced VFP load.
for name,resume,source,offset,dest in [('mod_distance_actor_hook',0x461a1c,ACTOR,0xfc,2),('mod_distance_submodel_hook',0x31d154,ACTOR,0xfc,1),('mod_distance_projection_hook',0x471c5c,C+0x188,0x18,5),('mod_distance_projection_alt_hook',0x471cd4,C+0x188,0x18,5)]:
 scale(250);w(source+offset,bits(2000));
 for i,reg in enumerate(registers):u.reg_write(reg,0x12340000+i)
 if dest==1:u.reg_write(a.UC_ARM_REG_R1,source)
 else:u.reg_write(a.UC_ARM_REG_R4,source)
 u.reg_write(a.UC_ARM_REG_SP,SP)
 for i,reg in enumerate(sregs):u.reg_write(reg,bits(i+1))
 u.reg_write(a.UC_ARM_REG_FPSCR,0x03000000)
 before=[u.reg_read(reg) for reg in registers];fpscr=u.reg_read(a.UC_ARM_REG_FPSCR)
 u.ctl_remove_cache(0x100000,0x680000)
 u.emu_start(symbols[name],resume,count=1000000)
 check(u.reg_read(a.UC_ARM_REG_PC)==resume,'exact native resume '+name)
 check([u.reg_read(reg) for reg in registers]==before and u.reg_read(a.UC_ARM_REG_SP)==SP,'integer/stack preservation '+name)
 check(u.reg_read(a.UC_ARM_REG_FPSCR)==fpscr,'FPSCR preservation '+name)
 check(all(u.reg_read(reg)==(bits(5000) if i==dest else bits(i+1)) for i,reg in enumerate(sregs)),'VFP preservation '+name)
 check(r(source+offset)==bits(2000),'native field untouched '+name)
print('ARM_DISTANCE_NATIVE_CULLING_PROJECTION_SCALING_BASELINE_RESTORATION_AND_ALL_HOOK_REGISTERS_OK')
