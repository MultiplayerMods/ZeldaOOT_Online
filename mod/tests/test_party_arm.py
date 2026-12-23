"""Run the built four-player visual ARM code without accessing Citra.
Native model allocation/draw/material functions are mocked; slot ownership,
validation, smoothing, root callbacks and teardown execute the compiled payload.
Requires the same Unicorn installation as test_sprint_arm.py.
"""
from pathlib import Path
from arm_fixture import map_patched_game, load_relay
import struct, subprocess, sys
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'build/test-deps'))
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE
from unicorn import arm_const as a
nm=subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe','-n',str(ROOT/'build/mod.elf')],text=True)
symbols={p[-1]:int(p[0],16) for line in nm.splitlines() if len(p:=line.split())==3}
u=Uc(UC_ARCH_ARM,UC_MODE_ARM);u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
map_patched_game(u);load_relay(u)
u.mem_write(0x5d0000,(ROOT/'build/payload.bin').read_bytes())
C=0x8000000;P=C+0x10000;SP=C+0x3f000;STOP=C+0x3ff00;M=C+0x40000
u.mem_map(C,0x80000)
u.reg_write(a.UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(a.UC_ARM_REG_FPEXC,0x40000000)
def check(ok,message):
    if not ok:raise AssertionError(message)
def w(at,value):u.mem_write(at,struct.pack('<I',value))
def r(at):return struct.unpack('<I',u.mem_read(at,4))[0]
def byte(at,value):u.mem_write(at,bytes([value]))
def half(at,value):u.mem_write(at,struct.pack('<H',value))
def f(x):return struct.unpack('<I',struct.pack('<f',x))[0]
def floating(at):return struct.unpack('<f',u.mem_read(at,4))[0]
def state(i):return 0x604000+i*0x6000
def bus(i):return 0x5c8000 if not i else 0x600000+(i-1)*3724
RELAY=0x622000
def inbox(i):return RELAY+32+(i+1)*(16+1836)
def mailbox(i,seq,peer,frame=b''):
    u.mem_write(inbox(i),struct.pack('<4I',seq,len(frame),peer,1 if frame else 0)+frame)
created=[];destroyed=[];drawn=[]
def native(uc,address,size,data):
    r0=uc.reg_read(a.UC_ARM_REG_R0)
    if address==0x3413ec:
        model=M+0x1000*(len(created)+1);created.append((r0,model));w(r0+0x28,model)
    elif address==0x350be0:destroyed.append(r0)
    elif address==0x2bb71c:uc.reg_write(a.UC_ARM_REG_R0,27)
    elif address==0x4c6880:uc.reg_write(a.UC_ARM_REG_R0,1)
    elif address in (0x37266c,0x36932c):pass
    elif address==0x35e240:
        actor=r(uc.reg_read(a.UC_ARM_REG_SP));drawn.append((r0,actor,floating(actor+0x28)))
    else:return
    uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
u.hook_add(UC_HOOK_CODE,native)
def call(name,*args):
    u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
    for reg,val in zip((a.UC_ARM_REG_R0,a.UC_ARM_REG_R1,a.UC_ARM_REG_R2,a.UC_ARM_REG_R3),args):u.reg_write(reg,val)
    u.emu_start(symbols[name],STOP,count=1000000)
    check(u.reg_read(a.UC_ARM_REG_PC)==STOP,'ARM call completed: '+name)
def pose(i,seq=2,x=None,scene=0x51,age=1,epoch=None):
    values=[0]*459
    values[:10]=[seq,1,age,25,scene,r(0x5c8004),3,seq,epoch or i+1,1]
    x=float(10+i*30) if x is None else x
    for j in range(25):
        for k in (0,5,10):values[10+j*13+k]=f(1)
    for base in (426,442):
        for k in (0,5,10):values[base+k]=f(1)
    values[429]=f(x);values[438]=f(x);values[441]=1;values[449]=f(i+2)
    values[454]=27;values[455]=1<<i
    mailbox(i,seq,i+1,struct.pack('<459I',*values))
def render():
    drawn.clear();call('visual_observe',C,P)
    call('visual_before_draw',P+0x254,C+0x60000)
def setup(age):
    u.mem_write(0x5c8000,bytes(3724))
    call('visual_init');call('horse_init');w(0x5c8004,100);w(0x58795c,age);half(C+0x104,0x51);byte(P+3,0)
    w(P+0x27c,M);w(M+0x14,M+0x100);w(M+0x168,27)
    w(P+0x24dc,M+0x200);w(P+0x24e0,M+0x300);w(P+0x2cc,C+0x50000);byte(P+0x2c8,25)
    w(M+0x16c,M+0x400)
    call('visual_observe',C,P)
for age in (1,0):
    setup(age)
    check(r(RELAY)==0x4c52444d and r(RELAY+28)==0x3e,'ModRelay publishes all auxiliary lanes')
    for i in range(3):pose(i,age=age)
    render();check(len(drawn)==3,'three native clone draws for age '+str(age))
    actors=[d[1] for d in drawn];skels=[d[0] for d in drawn]
    check(len(set(actors))==3 and len(set(skels))==3,'private actors and skeletons')
    check([d[2] for d in drawn]==[10.,40.,70.],'independent world positions')
    for i in range(3):
        call('remote_root_override',C,1,C+0x61000,actors[i])
        check(floating(C+0x61000+28)==i+2,'root callback routes to its own pose')
    # Only slot 1 moves. Even a regular sample is approached continuously.
    w(0x5c8004,102);pose(1,seq=4,x=55,age=age);render()
    check([d[2] for d in drawn]==[10.,40.,70.],'new sample preserves the current position')
    w(0x5c8004,104);pose(1,seq=6,x=60,age=age);render()
    check(drawn[0][2]==10 and 40<drawn[1][2]<55 and drawn[2][2]==70,'regular samples interpolate per player')
    w(0x5c8004,110);render()
    w(0x5c8004,112);render()
    check(drawn[1][2]==60,'playback holds the last known endpoint')
    w(0x5c8004,114);pose(1,seq=10,x=75,age=age);render()
    check(60<=drawn[1][2]<75,'a late sample cannot jump directly to its endpoint')
    w(0x5c8004,116);render()
    first_recovery=drawn[1][2]
    w(0x5c8004,118);render()
    check(60<first_recovery<75 and first_recovery<=drawn[1][2]<=75,'playback continues during recovery')
    w(0x5c8004,124);render()
    w(0x5c8004,126);render()
    check(drawn[1][2]==75,'recovery reaches the exact sample without another packet')
    # Other scene, timeout, and departure each remove exactly one clone.
    pose(1,seq=16,scene=0x52,age=age);render();check(len(drawn)==2,'scene mismatch removes one clone')
    mailbox(2,4,0);render();check(len(drawn)==1 and drawn[0][1]==actors[0],'departure preserves remaining clone')
    w(0x5c8004,158);call('visual_observe',C,P);render();check(not drawn,'stale pose expires even without source draw')
    for i in range(3):pose(i,seq=18,age=age,epoch=20+i)
    render();check(len(drawn)==3,'three fresh sources recreate independently')
    released=len(destroyed);call('visual_player_destroy',P);check(len(destroyed)-released==3,'player destruction releases all clones')
    drawn.clear();call('visual_before_draw',P+0x254,C+0x60000);check(not drawn,'destroyed source cannot draw stale clones')
check(len(created)==len(destroyed),'each created native model destroyed once')
print('ARM_FOUR_PLAYER_MODELS_ROOTS_SMOOTHING_SCENES_TIMEOUTS_AND_BOTH_AGES_OK')
