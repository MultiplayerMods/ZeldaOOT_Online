"""Execute the built ARM hooks and native gameplay/velocity helpers in Unicorn.
Install unicorn==2.1.4 in build/test-deps or the selected Python environment.
Only sin/cos are stubbed to .6/.8; actual game code handles gravity and gates.
No Citra process or live game is accessed by this test.
"""
import math
from pathlib import Path
from arm_fixture import map_patched_game, read_ips
import struct
import subprocess
import sys
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'build/test-deps'))
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE,UC_HOOK_MEM_WRITE
from unicorn import arm_const as a

def check(ok,message):
    if not ok:raise AssertionError(message)
def fbits(x):return struct.unpack('<I',struct.pack('<f',x))[0]
def asfloat(x):return struct.unpack('<f',struct.pack('<I',x))[0]
nm=subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe','-n',str(ROOT/'build/mod.elf')],text=True)
symbols={p[-1]:int(p[0],16) for line in nm.splitlines() if len(p:=line.split())==3}
u=Uc(UC_ARCH_ARM,UC_MODE_ARM)
u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
map_patched_game(u)
C=0x8000000;P=0x8100000;SP=0x820f000;STATIC=0x8009000
u.mem_map(C,0x10000);u.mem_map(P,0x10000);u.mem_map(0x8200000,0x10000);u.mem_map(0x10002000,0x1000)
# Apply the generated IPS as Citra does, so tests also execute actual patched
# native call sites rather than only invoking replacement hooks directly.
patch=(ROOT/'dist/EU/Emulator/0004000000033600/code.ips').read_bytes()
for offset, data in read_ips(patch): u.mem_write(0x100000 + offset, data)
u.reg_write(a.UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(a.UC_ARM_REG_FPEXC,0x40000000)
def w(at,value):u.mem_write(at,struct.pack('<I',value))
def byte(at,value):u.mem_write(at,bytes([value]))
def h(at,value):u.mem_write(at,struct.pack('<H',value))
def r(at):return struct.unpack('<I',u.mem_read(at,4))[0]
def fw(at,value):w(at,fbits(value))
def fr(at):return asfloat(r(at))
def trig(uc,address,size,data):
    if address in (0x2cfca0,0x338f60):
        value=.6 if address==0x2cfca0 else .8
        uc.reg_write(a.UC_ARM_REG_S0,fbits(value));uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
u.hook_add(UC_HOOK_CODE,trig)
writes=[]
def written(uc,access,address,size,value,data):writes.append((address,size))
u.hook_add(UC_HOOK_MEM_WRITE,written)

def defaults(age=0):
    w(0x5e6200,1)
    w(C+0x20ac,P);w(C+0x20a8,1);h(C+0x104,0x51);byte(C+0x101,2)
    for at in (C+0x22a0,C+0x5c2d,C+0x5401,C+0x2a90,0x588efa):byte(at,0)
    for at in (0x588e3c,0x5043e8,0x588ed8,P+0x1710,P+0x134):w(at,0)
    for at in (P+0x12bc,P+0x172a,P+0x1749):byte(at,0)
    h(P,0);byte(P+2,2);w(P+0x13c,0x1e1b54);w(P+0x1708,0x4ba378);w(0x58795c,age)
    w(0x10002010,0);w(0x10002028,1)
    fw(P+0x221c,5);fw(P+0x6c,5);fw(P+0x64,2);fw(P+0x70,-1);fw(P+0x74,-20)
    w(0x51b2f4,STATIC);h(STATIC+0x110,3)

def registers():
    u.reg_write(a.UC_ARM_REG_CPSR,0xa0000013)
    for i in range(13):u.reg_write(getattr(a,'UC_ARM_REG_R'+str(i)),0x1100+i)
    u.reg_write(a.UC_ARM_REG_SP,SP)
    for i in range(16):u.reg_write(getattr(a,'UC_ARM_REG_D'+str(i)),0x3ff000003f000000+i)
    u.reg_write(a.UC_ARM_REG_FPSCR,0)

def velocity(expected):
    registers();u.reg_write(a.UC_ARM_REG_R0,P);u.reg_write(a.UC_ARM_REG_R4,P);u.reg_write(a.UC_ARM_REG_R10,C)
    u.reg_write(a.UC_ARM_REG_LR,0x251d4c);writes.clear()
    native_y=max(fr(P+0x64)+fr(P+0x70),fr(P+0x74))
    u.emu_start(0x251d48,0x251d4c,count=100000)
    check(math.isclose(fr(P+0x60),3*expected,abs_tol=1e-5),'X velocity factor')
    check(math.isclose(fr(P+0x68),4*expected,abs_tol=1e-5),'Z velocity factor')
    check(math.isclose(fr(P+0x64),native_y,abs_tol=1e-5),'vertical speed/gravity unchanged')
    check(fr(P+0x221c)==5 and fr(P+0x6c)==5,'native speed fields never modified')
    check(not any(at<=P+0x6c<at+size or at<=P+0x221c<at+size for at,size in writes),'no hidden temporary speed write')
    check(u.reg_read(a.UC_ARM_REG_SP)==SP,'velocity hook balances stack')

def animation(expected):
    registers();u.reg_write(a.UC_ARM_REG_R5,P);u.reg_write(a.UC_ARM_REG_R9,C)
    u.reg_write(a.UC_ARM_REG_S16,fbits(2));u.reg_write(a.UC_ARM_REG_S17,fbits(7))
    before={getattr(a,'UC_ARM_REG_R'+str(i)):u.reg_read(getattr(a,'UC_ARM_REG_R'+str(i))) for i in range(1,13)}
    vfp={getattr(a,'UC_ARM_REG_D'+str(i)):u.reg_read(getattr(a,'UC_ARM_REG_D'+str(i))) for i in range(16) if i!=8}
    flags=u.reg_read(a.UC_ARM_REG_CPSR);writes.clear()
    u.emu_start(symbols['mod_sprint_animation_hook'],0x2dd910,count=100000)
    check(asfloat(u.reg_read(a.UC_ARM_REG_S16))==2*expected,'animation delta factor')
    check(asfloat(u.reg_read(a.UC_ARM_REG_S17))==7,'neighboring VFP register preserved')
    check(all(u.reg_read(reg)==value for reg,value in before.items()),'animation integer registers preserved')
    check(all(u.reg_read(reg)==value for reg,value in vfp.items()),'other VFP registers preserved')
    check(u.reg_read(a.UC_ARM_REG_CPSR)==flags and u.reg_read(a.UC_ARM_REG_FPSCR)==0,'flags and FPSCR preserved')
    check(u.reg_read(a.UC_ARM_REG_SP)==SP,'animation hook balances stack')
    check(not any(P<=at<P+0x10000 for at,size in writes),'no persistent player animation/sprint fields written')
    check(u.reg_read(a.UC_ARM_REG_R0)==u.mem_read(P+0x1a7,1)[0],'displaced instruction replayed')

# Verify actual native startup defaults and optional extension header.
u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,0x251d4c)
u.emu_start(symbols['sprint_init'],0x251d4c,count=100000)
check(r(0x5e6200)==1,'native sprint defaults enabled')
for age in (0,1):
    defaults(age);velocity(1.5);animation(1.5)
    velocity(1.5);animation(1.5) # native recomputation: no exponential buildup
    cases=[('checkbox off',lambda:w(0x5e6200,0)),
        ('release A',lambda:w(0x10002028,0)),
        ('roll',lambda:w(P+0x1708,0x492a5c)),
        ('cinematic player action',lambda:byte(P+0x12bc,1)),
        ('global cinematic',lambda:byte(C+0x22a0,1)),
        ('pause',lambda:w(0x5043e8,1)),
        ('leaving scene',lambda:byte(C+0x5c2d,20)),
        ('loading room',lambda:byte(C+0x5401,1)),
        ('replaced player',lambda:w(C+0x20ac,P+0x4000)),
        ('pending initialization',lambda:w(P+0x134,0x100100)),
        ('invalid HID index',lambda:w(0x10002010,8)),
        ('title/demo',lambda:w(0x588e3c,1)),
        ('dialogue/ocarina',lambda:byte(C+0x2a90,1))]
    for name,mutate in cases:
        defaults(age);velocity(1.5);animation(1.5);mutate();velocity(1);animation(1)
    defaults(age);w(P+0x1708,0x492a5c);velocity(1);animation(1)
    w(P+0x1708,0x4ba378);velocity(1.5);animation(1.5)
print('ARM_SPRINT_BOTH_AGES_ROLL_RELEASE_CUTSCENE_ZONE_NO_PERSISTENCE_REGISTERS_OK')

# Run the entire native phase routine through the installed IPS hook. This
# checks that a released button restores the ORIGINAL delta on the next call,
# including native phase wrap, rather than leaving a multiplied rate behind.
for age in (0,1):
    defaults(age);fw(P+0x2254,0)
    for held,expected in [(1,4.5),(0,7.5)]:
        w(0x10002028,held);registers();u.reg_write(a.UC_ARM_REG_R0,P);u.reg_write(a.UC_ARM_REG_R1,C)
        u.reg_write(a.UC_ARM_REG_S0,fbits(2));u.reg_write(a.UC_ARM_REG_LR,0x251d4c)
        u.emu_start(0x2dd8b0,0x251d4c,count=100000)
        check(fr(P+0x2254)==expected,'full native phase resumes its own delta after A release')
    fw(P+0x2254,28);w(0x10002028,1);registers()
    u.reg_write(a.UC_ARM_REG_R0,P);u.reg_write(a.UC_ARM_REG_R1,C)
    u.reg_write(a.UC_ARM_REG_S0,fbits(2));u.reg_write(a.UC_ARM_REG_LR,0x251d4c)
    u.emu_start(0x2dd8b0,0x251d4c,count=100000)
    check(fr(P+0x2254)==3.5,'full native animation phase wraps normally under sprint')
print('ARM_SPRINT_FULL_NATIVE_PHASE_AND_RELEASE_OK')
