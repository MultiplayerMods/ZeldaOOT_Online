"""Enemy synchronization v5 on OoT3D: lives of a spawn point.
The compiled ledger runs in ARM. Health and death adapters are stubbed so the
test isolates the shared runtime: a remote death, a native respawn that an old
remote zero cannot kill, a peer's newer life and its later death.
"""
from pathlib import Path
from arm_fixture import GAME_CODE
import struct, subprocess, sys
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'build/test-deps'))
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE
from unicorn import arm_const as r
nm=subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe','-n',str(ROOT/'build/mod.elf')],text=True)
symbols={p[-1]:int(p[0],16) for line in nm.splitlines() if len(p:=line.split())==3}
u=Uc(UC_ARCH_ARM,UC_MODE_ARM);u.ctl_set_cpu_model(r.UC_CPU_ARM_1176)
u.mem_map(0x100000,0x580000)
u.mem_write(0x100000,GAME_CODE.read_bytes())
u.mem_write(0x5d0000,(ROOT/'build/payload.bin').read_bytes())
C=0x8000000;A=C+0x10000;A2=C+0x20000;P=C+0x40000;SP=C+0x7f000;STOP=SP+0x100
u.mem_map(C,0x80000)
u.reg_write(r.UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(r.UC_ARM_REG_FPEXC,0x40000000)
BUS=0x618000;FRAME=2380;LOCAL=BUS+20;REMOTE=LOCAL+FRAME;DEATHS=BUS+20+4*FRAME+4
ENTRY=76;HEALTH=ENTRY+28;GENERATION=ENTRY+32;KEESE=0x13
def w(a,v):u.mem_write(a,struct.pack('<I',v))
def h(a,v):u.mem_write(a,struct.pack('<H',v))
def b(a,v):u.mem_write(a,bytes([v]))
def word(a):return struct.unpack('<I',u.mem_read(a,4))[0]
def check(ok,msg):
    if not ok:raise AssertionError(msg)
deaths=[]
zero={symbols[n] for n in ('enemy_health_boss_read','enemy_health_extra_read','enemy_health_ordinary_read',
                           'enemy_health_boss_write','enemy_health_extra_write')}
def stub(uc,pc,size,data):
    if pc==symbols['enemy_death_ordinary']:deaths.append(uc.reg_read(r.UC_ARM_REG_R1));result=1
    elif pc in zero:result=0
    else:return
    uc.reg_write(r.UC_ARM_REG_R0,result);uc.reg_write(r.UC_ARM_REG_PC,uc.reg_read(r.UC_ARM_REG_LR))
u.hook_add(UC_HOOK_CODE,stub)
def run(address,*args):
    u.reg_write(r.UC_ARM_REG_SP,SP);u.reg_write(r.UC_ARM_REG_LR,STOP)
    for i,v in enumerate(args):u.reg_write(getattr(r,'UC_ARM_REG_R'+str(i)),v)
    u.emu_start(address,STOP,count=3000000)
    check(u.reg_read(r.UC_ARM_REG_PC)==STOP,'native call returned')
def actor(a,health):
    u.mem_write(a,bytes(0x200));h(a,KEESE);b(a+3,0);w(a+0x144,0x50cd84+KEESE*0x20);b(a+0xb7,health)
    for i,v in enumerate((0x41200000,0x41a00000,0x41f00000)):w(a+8+i*4,v)
    w(C+0x209c+5*8,a)
def tick():run(symbols['enemies_tick'],C,P)
def remote(generation,health):
    frame=bytearray(u.mem_read(LOCAL,FRAME))
    for offset,value in ((24,202),(28,101),(32,word(LOCAL+20)),(HEALTH,health),(GENERATION,generation)):
        struct.pack_into('<I',frame,offset,value)
    w(REMOTE,0);u.mem_write(REMOTE,bytes(frame))

u.mem_write(C,bytes(0x70000));h(C+0x104,0x10);b(C+0x4c30,0);w(0x58795c,0);w(0x5c8004,100)
run(symbols['enemies_init']);w(BUS+0,1);w(BUS+4,101);w(BUS+8,1<<5);w(BUS+12,0)
actor(A,2);run(symbols['enemies_spawn'],A,C);tick()
check(word(LOCAL+4)==1 and word(LOCAL+36)==1,'one Keese published')
check(word(LOCAL+HEALTH)==2 and word(LOCAL+GENERATION)==1,'first life at native health')

remote(1,0);tick()
check(deaths==[A] and word(DEATHS)==1,'remote death of the first life applied once')
tick();check(deaths==[A],'no repeated death')

b(A+0xb7,0);run(symbols['enemies_kill'],A)
actor(A2,2);run(symbols['enemies_spawn'],A2,C);tick()
check(word(LOCAL+GENERATION)==2 and word(LOCAL+HEALTH)==2,'native respawn starts the second life')
tick();check(deaths==[A] and bytes(u.mem_read(A2+0xb7,1))==b'\2','an old remote zero cannot kill the new life')

remote(3,1);tick()
check(word(LOCAL+GENERATION)==3 and word(LOCAL+HEALTH)==1,'a peer ahead joins its newer life')
check(bytes(u.mem_read(A2+0xb7,1))==b'\1','the newer life minimum is applied')
remote(3,0);tick()
check(deaths==[A,A2] and word(DEATHS)==2,'the newer life dies when the peer kills it')
print('ARM_OOT_ENEMY_LIVES_REMOTE_DEATH_RESPAWN_NEWER_LIFE_OK')
