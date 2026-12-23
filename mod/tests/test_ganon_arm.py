"""Compare synchronized boss transitions against the pinned game's ARM damage
routines. Resource/audio/animation services are mocked; the original collision,
phase and death-state branches execute. No emulator process is accessed.
"""
from pathlib import Path
from arm_fixture import GAME_CODE
import struct,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'build/test-deps'))
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE
from unicorn import arm_const as a
u=Uc(UC_ARCH_ARM,UC_MODE_ARM);u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
u.mem_map(0x100000,0x500000)
u.mem_write(0x100000,GAME_CODE.read_bytes())
u.mem_write(0x5d0000,(ROOT/'build/payload.bin').read_bytes())
nm=subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe','-n',str(ROOT/'build/mod.elf')],text=True)
symbols={p[-1]:int(p[0],16)for line in nm.splitlines()if len(p:=line.split())==3}
C=0x8000000;P=0x8100000;SP=0x820f000;CL=C+0x5000;HIT=C+0x6000;OUT=C+0x7000;END=0x251d4c
for at in [C,P,0x8200000]:u.mem_map(at,0x10000)
u.reg_write(a.UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(a.UC_ARM_REG_FPEXC,0x40000000)
def check(ok,msg):
 if not ok:raise AssertionError(msg)
def w(at,v):u.mem_write(at,struct.pack('<I',v))
def h(at,v):u.mem_write(at,struct.pack('<H',v))
def byte(at,v):u.mem_write(at,bytes([v]))
def r(at):return int.from_bytes(u.mem_read(at,4),'little')
def b(at):return u.mem_read(at,1)[0]
ready=True
animations=[]
def mock(uc,pc,size,data):
 result=None
 if pc==0x363c10:result=3
 elif pc==0x373074:result=int(ready)
 elif pc==0x36ae14:result=30
 elif pc==0x3656fc:result=2
 elif pc==0x374a58:
  animations.append((uc.reg_read(a.UC_ARM_REG_R1),uc.reg_read(a.UC_ARM_REG_S0)));result=0
 elif pc in [0x375bcc,0x37547c,0x3655d0,0x3741e4,0x375f90,0x375ed8,0x48963c,0x365560,0x3757a8,0x33af2c]:result=0
 elif pc in [0x3738a8,0x371e50,0x3759d0]:
  uc.reg_write(a.UC_ARM_REG_S0,0);result=0
 if result is not None:
  uc.reg_write(a.UC_ARM_REG_R0,result);uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
u.hook_add(UC_HOOK_CODE,mock)
def call(fn,*args):
 u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,END)
 for i,v in enumerate(args):u.reg_write(getattr(a,'UC_ARM_REG_R'+str(i)),v)
 try:u.emu_start(symbols[fn]if isinstance(fn,str)else fn,END,count=500000)
 except Exception as error:raise RuntimeError(f'{fn} at {u.reg_read(a.UC_ARM_REG_PC):x}: {error}')from error
 check(u.reg_read(a.UC_ARM_REG_PC)==END,f'{fn} returned')
 check(u.reg_read(a.UC_ARM_REG_SP)==SP,f'{fn} stack balanced')
 return u.reg_read(a.UC_ARM_REG_R0)
def reset():
 u.mem_write(C,bytes(0x10000));u.mem_write(P,bytes(0x10000));w(P+0xb3c,CL)
 w(0x514fa8,C+0x9000);w(C+0x20ac,P+0x2000);w(0x588d28,0)
 w(C+0x5c28,C+0x8000)
 animations.clear()
 call('enemy_ganon_reset')
def state(offsets):return [bytes(u.mem_read(P+off,n))for off,n in offsets]
GOFF=[(0xb7,1),(0x888,4),(0x88c,4),(0x8a4,2),(0xa98,2),(0xa10,1)]
for phase,hp in [(0,22),(1,2)]:
 reset();byte(P+0xa30,phase);byte(P+0xb7,hp);w(P+0x888,0x3e5ff0)
 byte(CL+0x4c6,2);w(CL+0x4d4,HIT);w(HIT,0x200)
 call(0x213614,P,C);native=state(GOFF);native_event=r(0x588d28);native_animation=list(animations)
 reset();byte(P+0xa30,phase);byte(P+0xb7,hp);w(P+0x888,0x3e5ff0)
 if not phase:call('enemy_health_ganon_write',0x17a,P,52)
 else:
  check(call('enemy_health_ganon_write',0x17a,P,0)==0xffffffff,'fatal write deferred')
  check(b(P+0xb7)==2,'HP remains live until death prepared')
  check(call('enemy_death_ganon',0x17a,P,C)==1,'final phase accepts native death')
 check(state(GOFF)==native,f'Ganon phase {phase} transition matches native damage')
 check(r(0x588d28)==native_event,'native event bit preserved')
 check(animations==native_animation==[(7,0xc0a00000)],'Ganon VFP animation morph matches native -5')
reset();byte(P+0xb7,25);w(P+0x888,0x3e5ff0)
check(call('enemy_health_ganon_read',0x17a,P,OUT)==1 and r(OUT)==57,'legitimate initial HP25 is not confused with a native reset')
call('enemy_health_ganon_write',0x17a,P,56)
check(b(P+0xb7)==24 and r(P+0x888)==0x3e5ff0,'one-point damage and odd initial HP synchronize normally')
call('enemy_health_ganon_write',0x17a,P,52)
byte(P+0xb7,25);w(P+0x888,0x3e5ff0)
check(call('enemy_health_ganon_read',0x17a,P,OUT)==1 and r(OUT)==52,'native reset25 is phase-one completion')
call('enemy_health_ganon_write',0x17a,P,0)
check(b(P+0xb7)==25 and r(P+0x888)==0x3e5ff0,'remote death never repeats pre-sword knockdown')
check(call('enemy_death_ganon',0x17a,P,C)==0,'final death waits for Master Sword phase')
for hp in [23,21,19]:
 byte(P+0xb7,hp)
 check(call('enemy_health_ganon_read',0x17a,P,OUT)==1 and r(OUT)==52,'post-reset local hits preserve completed phase')
 call('enemy_health_ganon_write',0x17a,P,0);call('enemy_death_ganon',0x17a,P,C)
 check(b(P+0xb7)==hp and r(P+0x888)==0x3e5ff0,'pending remote death never repeatedly knocks down post-reset Ganon')
byte(P+0xa30,1);check(call('enemy_death_ganon',0x17a,P,C)==1,'pending final death resumes after sword recovery')
reset();byte(P+0xb7,30);w(P+0x888,0x3e5ff0)
check(call('enemy_health_ganon_read',0x17a,P,OUT)==1 and r(OUT)==62,'new visit clears previous phase progress')
reset();byte(P+0xb7,20);byte(P+0xa30,1);w(P+0x888,0x19846c);h(P+0xa98,11);h(P+0xa9a,2)
check(call('enemy_health_ganon_read',0x17a,P,OUT)==0xffffffff,'sword-recovery camera is unready')
check(call('enemy_death_ganon',0x17a,P,C)==0 and b(P+0xb7)==20,'active sword-recovery camera never interrupted')
# Native Ganondorf fatal damage branch and synchronized setup.
DOFF=[(0xb7,1),(0xac0,4),(0x1000,2),(0xffc,4),(0xac4,1),(0x1a4,4),(0xaf8,4),(0xe84,4),(0xaf0,2)]
reset();byte(P+0xb7,2);w(P+0xac0,0x10c160);h(P+0xaee,3)
byte(P+0xf9d,2);w(P+0xfc8,HIT);w(HIT,0x9000200)
call(0x1fdcb8,P,C);native=state(DOFF);native_animation=list(animations)
reset();byte(P+0xb7,2);w(P+0xac0,0x124ac8)
ready=False;check(call('enemy_death_ganon',0xe8,P,C)==0 and b(P+0xb7)==2,'unloaded death resource defers without zero HP')
ready=True;check(call('enemy_death_ganon',0xe8,P,C)==1,'loaded resource accepts Ganondorf native death')
check(state(DOFF)==native,'Ganondorf fatal setup matches original ARM branch')
check(animations==native_animation==[(2,0)],'Ganondorf VFP animation morph matches native zero')
reset();byte(P+0xb7,40);w(P+0xac0,0x17bf98)
check(call('enemy_health_ganon_read',0xe8,P,OUT)==0xffffffff,'Ganondorf intro is unready')
check(call('enemy_death_ganon',0xe8,P,C)==0 and b(P+0xb7)==40,'Ganondorf intro cannot be replaced by death')
print('Ganondorf/Ganon native ARM transition comparisons passed')
