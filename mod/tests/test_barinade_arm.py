"""Compare Barinade's remote fatal setup against the original EUR ARM branch.
Does not access Citra. Native audio/camera/room-completion calls are recorded.
"""
from pathlib import Path
from arm_fixture import GAME_CODE
import struct,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'build/test-deps'))
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE
from unicorn import arm_const as a
ELF=Path(sys.argv[1]) if len(sys.argv)>1 else ROOT/'build/mod.elf'
RAW=Path(sys.argv[2]) if len(sys.argv)>2 else ROOT/'build/payload.bin'
nm=subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe','-n',str(ELF)],text=True)
symbols={p[-1]:int(p[0],16) for line in nm.splitlines() if len(p:=line.split())==3}
u=Uc(UC_ARCH_ARM,UC_MODE_ARM);u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
u.mem_map(0x100000,0x500000)
u.mem_write(0x100000,GAME_CODE.read_bytes())
u.mem_write(0x5d0000,RAW.read_bytes())
C=0x8000000;P=0x8100000;FX=0x8300000;SP=0x820f000;STOP=0x4c9900
for at in (C,P,FX,0x8200000):u.mem_map(at,0x10000)
u.reg_write(a.UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(a.UC_ARM_REG_FPEXC,0x40000000)
def w(at,v):u.mem_write(at,struct.pack('<I',v&0xffffffff))
def h(at,v):u.mem_write(at,struct.pack('<H',v))
def b(at,v):u.mem_write(at,bytes([v]))
def r(at):return int.from_bytes(u.mem_read(at,4),'little')
def reg(i,v):u.reg_write(getattr(a,'UC_ARM_REG_R'+str(i)),v)
calls=[]
def mock(uc,pc,size,data):
 if pc in (0x36ef10,0x3655d0,0x36ec14,0x375b70):
  calls.append((pc,uc.reg_read(a.UC_ARM_REG_R0),uc.reg_read(a.UC_ARM_REG_R1),
                uc.reg_read(a.UC_ARM_REG_S0) if pc==0x36ef10 else 0))
  uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
u.hook_add(UC_HOOK_CODE,mock)
def reset(phase=17,hp=1):
 u.mem_write(P,bytes(0x2000));u.mem_write(C,bytes(0x10000));u.mem_write(FX,bytes(0x10000))
 h(P+0x1c,0xffff);w(P+4,0xff);w(P+0xf90,0x396c58);w(P+0xfac,0x3f800000)
 b(0x516b14,phase);b(0x516b17,hp);b(0x516b15,13);w(0x516b24,FX);b(C+0x4c30,255)
 calls.clear();u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
def call(fn,*args):
 u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
 for i,v in enumerate(args):reg(i,v)
 u.emu_start(symbols[fn],STOP,count=200000)
 assert u.reg_read(a.UC_ARM_REG_PC)==STOP
 assert u.reg_read(a.UC_ARM_REG_SP)==SP
 return u.reg_read(a.UC_ARM_REG_R0)
def snapshot():
 return ([bytes(u.mem_read(P+off,size)) for off,size in
          ((4,4),(0xf90,4),(0xf9c,4),(0xffa,2),(0xfac,4),(0x6c,4))],
         bytes(u.mem_read(0x516b14,4)),bytes(u.mem_read(FX+0x7d08,1)),list(calls))
# Start at the original post-damage threshold branch with an exact-zero
# native round. Registers correspond to the original function prologue.
reset();reg(0,0);reg(1,0);reg(4,P);reg(5,P+0xf00);reg(7,C);reg(10,P+0xc00);reg(11,0x516b0c)
u.reg_write(a.UC_ARM_REG_S18,0);u.reg_write(a.UC_ARM_REG_S21,0x3f800000)
u.emu_start(0x396e48,0x396ee4,count=200000);native=snapshot()
reset();assert call('enemy_death_barinade',0xba,P,C)==1
assert snapshot()==native,'remote death setup differs from native fatal ARM branch'
assert call('enemy_death_barinade',0xba,P,C)==1 and len(calls)==4,'death is idempotent'
# Earlier objectives are untouched and never interpreted as standard HP.
for phase in (0,3,9,14):
 reset(phase);before=bytes(u.mem_read(P,0x2000)),bytes(u.mem_read(0x516b14,4))
 assert call('enemy_health_barinade_read',0xba,P,C)==0xffffffff
 assert call('enemy_health_barinade_write',0xba,P,0)==0xffffffff
 assert call('enemy_death_barinade',0xba,P,C)==0
 assert before==(bytes(u.mem_read(P,0x2000)),bytes(u.mem_read(0x516b14,4)))
reset(15,4);assert call('enemy_health_barinade_read',0xba,P,C)==1 and r(C)==12
assert call('enemy_health_barinade_write',0xba,P,0)==0xffffffff
assert u.mem_read(0x516b14,1)==b'\x10' and r(P+0xf9c)==(-255&0xffffffff)
assert call('enemy_death_barinade',0xba,P,C)==0,'cannot skip another vulnerable window'
assert call('enemy_health_barinade_write',0xba,P,0)==0xffffffff
assert u.mem_read(0x516b14,1)==b'\x10','one native round per vulnerable window'
w(P+0xf9c,0);assert call('enemy_health_barinade_write',0xba,P,0)==0xffffffff
assert u.mem_read(0x516b14,1)==b'\x11'
w(P+0xf9c,0);assert call('enemy_health_barinade_write',0xba,P,0)==1
assert call('enemy_death_barinade',0xba,P,C)==1
print('Barinade: native fatal-branch parity, local objectives, bounded rounds and idempotence passed.')
