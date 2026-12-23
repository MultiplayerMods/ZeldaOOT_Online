"""Compare the compiled Bongo adapter with the shipped EUR fatal branch.
Only renderer/audio/camera service calls are stubbed. Original collision HP
subtraction and native fatal setup execute in ARM; no emulator is accessed.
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
C=0x8000000;A=C+0x10000;L=C+0x20000;R=C+0x30000;P=C+0x40000;CAM=C+0x50000;SP=C+0x7f000;STOP=SP+0x100
u.mem_map(C,0x80000)
u.reg_write(r.UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(r.UC_ARM_REG_FPEXC,0x40000000)
def w(a,v):u.mem_write(a,struct.pack('<I',v))
def h(a,v):u.mem_write(a,struct.pack('<H',v))
def b(a,v):u.mem_write(a,bytes([v]))
def word(a):return struct.unpack('<I',u.mem_read(a,4))[0]
def check(ok,msg):
    if not ok:raise AssertionError(msg)
calls=[]
stubs={0x375b70,0x370350,0x37547c,0x375ed8,0x3655d0,0x367d74,
       0x320d7c,0x338654,0x36e980,0x367494,0x374a58,0x3741e4}
def native(uc,pc,size,data):
    if pc not in stubs:return
    if pc!=0x3741e4:
        args=[uc.reg_read(getattr(r,'UC_ARM_REG_R'+str(i))) for i in range(4)]
        n={0x375b70:2,0x370350:2,0x37547c:4,0x375ed8:4,0x3655d0:2,
           0x367d74:1,0x320d7c:3,0x338654:3,0x36e980:3,0x367494:2,0x374a58:2}[pc]
        entry=(pc,tuple(args[:n]))
        if pc in (0x370350,0x374a58):entry+=(uc.reg_read(r.UC_ARM_REG_S0),)
        calls.append(entry)
    if pc==0x367d74:uc.reg_write(r.UC_ARM_REG_R0,2)
    uc.reg_write(r.UC_ARM_REG_PC,uc.reg_read(r.UC_ARM_REG_LR))
u.hook_add(UC_HOOK_CODE,native)
def setup(action=0x204184):
    u.mem_write(C,bytes(0x70000));u.mem_write(0x57cfc0,bytes(0x30))
    for a,p in ((A,0xffff),(L,0),(R,1)):
        h(a,0xe9);h(a+0x1c,p);w(a+0x13c,0x28d1c4 if a==A else 0x28da40)
        w(a+0x22c,action);b(a+0xb7,1);b(a+0xefe,1)
    w(0x5161a4,A);w(0x516200,L);w(0x516204,R)
    w(C+0x20ac,P);w(C+0xa54,CAM);h(C+0xa64,0)
    w(CAM+0x8c,0x3f800000);w(CAM+0x90,0x40000000);w(CAM+0x94,0x40400000)
    b(A+0x128d,3);b(A+0xb9,1);b(A+0xb8,1);w(A+0x12b8,CAM)
    calls.clear()
def run(address,*args):
    u.reg_write(r.UC_ARM_REG_SP,SP);u.reg_write(r.UC_ARM_REG_LR,STOP)
    for i,v in enumerate(args):u.reg_write(getattr(r,'UC_ARM_REG_R'+str(i)),v)
    u.emu_start(address,STOP,count=300000)
    check(u.reg_read(r.UC_ARM_REG_PC)==STOP,'native call returned')
    return u.reg_read(r.UC_ARM_REG_R0)
def snapshot():
    return [bytes(u.mem_read(a+o,n)) for a,o,n in
        [(A,0xb7,1),(A,0x22c,4),(A,0x234,2),(A,0x128d,1),(A,0xefe,1),
         (L,0xbc,2),(L,0x234,2),(L,0x22c,4),(L,0xefe,1),
         (R,0xbc,2),(R,0x234,2),(R,0x22c,4),(R,0xefe,1),
         (0x516178,0,2),(0x57cfc0,0,0x1c),(0x57cf8c,0,12)]]
setup();run(0x29f8a0,A,C);expected=snapshot();expected_calls=calls.copy()
setup();check(run(symbols['enemy_death_bongo'],0xe9,A,C)==1,'remote death accepted')
check(snapshot()==expected,'all native camera/head/hand fatal fields match shipped code')
# Service call order differs only for independent collider filter preparation.
check(sorted(calls)==sorted(expected_calls),'native animation, camera and audio calls including VFP arguments match')
check(word(A+0x22c)==0x21b890,'native death action selected')
n=len(calls);check(run(symbols['enemy_death_bongo'],0xe9,A,C)==0 and len(calls)==n,'death never restarts')
for action in (0x2740ec,0x1e65fc,0x21b890):
    setup(action);check(run(symbols['enemy_death_bongo'],0xe9,A,C)==0 and not calls,'intro/death left alone')
for held in (A,L,R):
    setup();w(P+0x124,held)
    check(run(symbols['enemy_death_bongo'],0xe9,A,C)==0 and not calls,'held Link releases before remote death')
setup(0x119704);check(run(symbols['enemy_death_bongo'],0xe9,A,C)==1,'death from idle combat needs no extra local hit')
print('BONGO_NATIVE_FATAL_PARITY_CAMERA_HANDS_VFP_INTRO_GRAB_AND_NO_EXTRA_HIT_OK')

# Exercise the actual shared-memory -> ledger -> native death path, including
# a pending death arriving during Pause and a subsequent packet interruption.
BUS=0x618000;FRAME=2380;LOCAL=BUS+20;REMOTE=LOCAL+FRAME
setup(0x119704)
h(C+0x104,0x51);b(C+0x4c30,0);w(0x58795c,0);b(C+0x101,2)
w(C+0x20a8,1);w(C+0x209c+9*8,A);w(A+0x144,0x50cd84+0xe9*0x20)
h(P,0);b(P+2,2);w(P+0x13c,0x1e1b54)
w(0x588e3c,0);w(0x5043e8,0);w(0x588ed8,0);b(0x588efa,0)
run(symbols['enemies_init']);w(BUS+0,1);w(BUS+4,101);w(BUS+8,0);w(BUS+12,1<<(51-32))
w(0x5c8004,100)
run(symbols['enemies_spawn'],A,C);run(symbols['enemies_tick'],C,P)
check(word(LOCAL+4)==1 and word(LOCAL+36)==1,'native ledger publishes one boss owner')
frame=bytearray(u.mem_read(LOCAL,FRAME))
def set_remote(offset,value):struct.pack_into('<I',frame,offset,value)
set_remote(24,202);set_remote(28,101);set_remote(32,word(LOCAL+20))
set_remote(76+28,0);u.mem_write(REMOTE,bytes(frame))
w(0x5043e8,1);calls.clear();run(symbols['enemies_tick'],C,P)
check(bytes(u.mem_read(A+0xb7,1))==b'\1' and not calls,'pause retains remote minimum without native side effects')
u.mem_write(REMOTE,bytes(FRAME));w(0x5043e8,0)
run(symbols['enemies_tick'],C,P)
check(word(A+0x22c)==0x21b890 and word(BUS+9544)==1,'pending death resumes once after packet loss without a local hit')
n=len(calls);run(symbols['enemies_tick'],C,P)
check(len(calls)==n and word(BUS+9544)==1,'following native tick does not restart the cutscene')
# A new scene discards the accepted death and its phase latch.
h(C+0x104,0x52);w(A+0x22c,0x119704);b(A+0xb7,1)
run(symbols['enemies_spawn'],A,C);run(symbols['enemies_tick'],C,P)
check(word(LOCAL+76+28)==1 and word(A+0x22c)==0x119704,'new room visit cannot inherit a previous boss death')
print('BOSS_ACTUAL_LEDGER_REMOTE_ZERO_PAUSE_PACKET_LOSS_IDEMPOTENCE_AND_NEW_VISIT_OK')
