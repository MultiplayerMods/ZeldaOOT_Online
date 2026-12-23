"""Rendering-only Epona ARM integration. GPU/allocations/archive I/O mocked.
Native root constructor, material getters/setters and built hooks execute.
"""
from pathlib import Path
from arm_fixture import map_patched_game,read_ips
import struct,subprocess,sys
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'build/test-deps'))
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE
from unicorn import arm_const as a
u=Uc(UC_ARCH_ARM,UC_MODE_ARM);u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
map_patched_game(u)
patch=(ROOT/'dist/EU/Emulator/0004000000033600/code.ips').read_bytes()
for offset,data in read_ips(patch):u.mem_write(0x100000+offset,data)
nm=subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe','-n',str(ROOT/'build/mod.elf')],text=True)
sym={p[-1]:int(p[0],16)for l in nm.splitlines()if len(p:=l.split())==3}
C=0x8000000;P=C+0x10000;H=C+0x20000;CM=C+0x30000;SP=C+0x7f000;STOP=C+0x7ff00;HB=0x628000
u.mem_map(C,0x80000);u.reg_write(a.UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(a.UC_ARM_REG_FPEXC,0x40000000)
def w(at,v):u.mem_write(at,struct.pack('<I',v))
def h(at,v):u.mem_write(at,struct.pack('<H',v))
def b(at,v):u.mem_write(at,bytes([v]))
def r(at):return struct.unpack('<I',u.mem_read(at,4))[0]
def f(v):return struct.unpack('<I',struct.pack('<f',v))[0]
def check(v,s):
 if not v:raise AssertionError(s)
def ret(uc,value=0):uc.reg_write(a.UC_ARM_REG_R0,value);uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
created=[];destroyed=[];drawn=[];freed=[];archives=[]
def setup_model(m,meshes=4):
 w(m+0x14,m+0x100);w(m+0x168,meshes);w(m+0x16c,m+0x300)
 u.mem_write(m+0x300,b'\1'*4)
 material=m+0x400;w(m+0x10,material);w(material,CM);w(material+4,m+0x800)
 for j in range(3):
  for k,v in enumerate([.498039,.498039,.498039,1]):w(m+0x800+j*0x124+0x10+k*4,f(v))
def mock(uc,pc,size,data):
 x=uc.reg_read(a.UC_ARM_REG_R0);y=uc.reg_read(a.UC_ARM_REG_R1);sp=uc.reg_read(a.UC_ARM_REG_SP)
 if pc==0x32e21c:
  archives.append(x);w(x,1);check(y==0x27,'receiver loads the nearby normal horse asset');h(x+4,0x27);w(x+8,CM+0x800);w(x+12,0x1000);ret(uc)
 elif pc==0x358ef8:ret(uc,CM)
 elif pc==0x3220f4:
  args=struct.unpack('<4I',uc.mem_read(sp,16));check(args[1]==0xffffffff,'no native animation load on visual clone')
  m=C+0x40000+len(created)*0x2000;created.append((x,m));setup_model(m,1);w(x+0x28,m);b(x+0x74,24);w(x+0x78,args[2]);w(x+0x7c,args[3]);ret(uc)
 elif pc==0x350be0:destroyed.append(x);ret(uc)
 elif pc==0x45fdc0:
  check(len(destroyed)==len(created),'all models destroyed before archive release');freed.append(y);ret(uc)
 elif pc==0x2bb71c:ret(uc,1)
 elif pc in [0x37266c,0x36932c]:ret(uc)
 elif pc==0x35e244:
  # Displaced native push r4-r9,lr ran. This tests the actual shared draw hook.
  drawn.append((x,uc.reg_read(a.UC_ARM_REG_R1),r(sp+28)))
  vals=struct.unpack('<7I',uc.mem_read(sp,28))
  for reg,v in zip([getattr(a,'UC_ARM_REG_R'+str(i))for i in range(4,10)]+[a.UC_ARM_REG_LR],vals):uc.reg_write(reg,v)
  uc.reg_write(a.UC_ARM_REG_SP,sp+28);ret(uc)
 elif pc==0x14a5ac:
  vals=struct.unpack('<9I',uc.mem_read(sp,36))
  for reg,v in zip([getattr(a,'UC_ARM_REG_R'+str(i))for i in range(4,12)]+[a.UC_ARM_REG_LR],vals):uc.reg_write(reg,v)
  uc.reg_write(a.UC_ARM_REG_SP,sp+36);ret(uc)
u.hook_add(UC_HOOK_CODE,mock)
def call(name,*args):
 u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
 for i,v in enumerate(args):u.reg_write(getattr(a,'UC_ARM_REG_R'+str(i)),v)
 try:u.emu_start(sym[name]if isinstance(name,str)else name,STOP,count=1000000)
 except Exception as e:raise RuntimeError(f'{name}: PC={u.reg_read(a.UC_ARM_REG_PC):x} {e}')from e
 check(u.reg_read(a.UC_ARM_REG_PC)==STOP,'call returned');check(u.reg_read(a.UC_ARM_REG_SP)==SP,'stack balanced')
def identity(at,x=0):
 u.mem_write(at,bytes(48))
 for k in [0,5,10]:w(at+k*4,f(1))
 w(at+12,f(x))
# Real native CMB manager shape checked by the private skeleton initializer.
w(CM+0x18,CM+0x40);w(CM+0x40,CM+0x80);w(CM+0x88,24)
w(CM+8,CM+0x50);w(CM+0x50,CM+0x90);w(CM+0x98,3)
call('horse_init');w(0x5c8004,100);h(C+0x104,0x51);w(P+0x178,C+0x100);w(0x58795c,0)
h(H,0x14);b(H+0x1b0,0);w(H+0x13c,0x14a5a8);w(C+0x20a0,1);w(C+0x20a4,H)
w(H+0x1ec,CM+0x1000);setup_model(CM+0x1000);b(H+0x238,25);w(H+0x23c,H+0x24c)
for i in range(25):
 identity(H+0x24c+i*52);w(H+0x24c+i*52+48,0xa000+i)
for k in [0,1,2]:w(H+0x54+k*4,f(.01));w(H+0x28+k*4,f(100*(k+1)))
w(H+0xc4,f(12.5));call('horse_observe',C,P);call(0x14a5a8,H,C)
check(r(HB+0+4)==1 and r(HB+0+12)==25,'actual native HorseUpdate hook captures25bones without source draw')
source=bytes(u.mem_read(HB+0,1836));before=bytes(u.mem_read(H,0x1098))
for i in range(3):
 at=HB+0+1836*(i+1);u.mem_write(at,source);w(at,10+i*2);w(at+28,10+i*2);w(at+32,20+i);w(at+36,i+1);w(HB+0+1836*4+i*4,1)
# Own horse is gone and local Link is a child: no borrowed local horse resources.
w(C+0x20a0,0);w(C+0x20a4,0);call('horse_observe',C,P);w(0x58795c,1)
call('horse_before_skeleton',P+0x254,C+0x60000)
check(len(created)==3 and len(drawn)==3 and len(archives)==1,'three independent horses created from one owned archive without local Epona')
check(bytes(u.mem_read(H,0x1098))==before,'local Epona actor and model untouched')
for sk,m in created:
 joints=r(sk+0x78)
 check(r(joints+14*52+48)==0xa00f and r(joints+23*52+48)==0xa018,'24 normal joints remap Epona bones while preserving opaque words')
 mat=r(m+0x10);check(u.mem_read(r(mat+4),1)==b'\0','native normal-horse materials retain their original texture/color state')
# No update callbacks, physics, audio or actor registration are required.
check(len(set(sk for sk,_ in created))==3,'each peer owns its skeleton')
# Odd network write keeps the previous coherent horse visible.
w(HB+0+1836,11);drawn.clear();call('horse_before_skeleton',P+0x254,C+0x60000);check(len(drawn)==3,'overlapping write does not blink')
w(HB+0+1836,12);w(HB+0+1836*4+4,0);drawn.clear();call('horse_observe',C,P);call('horse_before_skeleton',P+0x254,C+0x60000);check(len(drawn)==2,'peer absence removes only its horse')
# A scene transition destroys every model before its borrowed resource archive.
h(C+0x104,0x52);call('horse_observe',C,P);check(len(destroyed)==len(created) and len(freed)==1,'scene transition releases models then archive exactly once')
print('ARM_THREE_HORSES_OWNED_RESOURCE_CAPTURE_NATIVE_ROOT_NATIVE_NORMAL_TEXTURE_AND_25_TO_24_BONES_NO_LOCAL_HORSE_CROSS_AGE_AND_TEARDOWN_OK')
