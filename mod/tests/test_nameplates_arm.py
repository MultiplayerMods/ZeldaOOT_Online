"""Execute compiled ARM label lifecycle/geometry; native GPU entry points are stubbed."""
from pathlib import Path
import struct,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'build/test-deps'))
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE
from unicorn import arm_const as a
nm=subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe','-n',str(ROOT/'build/mod.elf')],text=True)
symbols={p[-1]:int(p[0],16) for line in nm.splitlines() if len(p:=line.split())==3}
# Copied by whole words: an odd address faults on the console (not in emulators).
if symbols['nameplate_template']%4:raise AssertionError('nameplate template must be word-aligned')
u=Uc(UC_ARCH_ARM,UC_MODE_ARM);u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
u.mem_map(0x100000,0x580000);u.mem_write(0x5d0000,(ROOT/'build/payload.bin').read_bytes())
u.mem_map(0x8000000,0x200000)
u.reg_write(a.UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(a.UC_ARM_REG_FPEXC,0x40000000)
C=0x8000000;P=C+0x10000;POSE=C+0x20000;SP=C+0x30000;STOP=SP+0xff00;BUS=0x655000
allocations=[];initialized=[];freed=[];models=[];destroyed=[];drawn=[]
def w(at,v):u.mem_write(at,struct.pack('<I',v))
def r(at):return struct.unpack('<I',u.mem_read(at,4))[0]
def f(at):return struct.unpack('<f',u.mem_read(at,4))[0]
def check(ok,msg):
 if not ok:raise AssertionError(msg)
def native(uc,addr,size,data):
 r0=uc.reg_read(a.UC_ARM_REG_R0);r1=uc.reg_read(a.UC_ARM_REG_R1)
 if addr==0x35010c:
  raw=C+0x80000+len(allocations)*0x30000;allocations.append((raw,r0));uc.reg_write(a.UC_ARM_REG_R0,raw)
 elif addr==0x320458:w(r0,r1)
 elif addr==0x31ff64:initialized.append(r0)
 elif addr==0x2da0e4:freed.append(r0)
 elif addr==0x3220f4:
  model=C+0x50000+len(models)*0x100;models.append((r0,model));w(r0+0x28,model)
 elif addr==0x350be0:destroyed.append(r0)
 elif addr==0x37266c:pass
 elif addr==0x35e240:drawn.append((r0,[f(r1+i*4) for i in range(12)]))
 else:return
 uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
u.hook_add(UC_HOOK_CODE,native)
def call(name,*args):
 u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
 for reg,val in zip((a.UC_ARM_REG_R0,a.UC_ARM_REG_R1,a.UC_ARM_REG_R2,a.UC_ARM_REG_R3),args):u.reg_write(reg,val)
 for i,val in enumerate(args[4:]):w(SP+i*4,val)
 u.emu_start(symbols[name],STOP,count=5000000)
 check(u.reg_read(a.UC_ARM_REG_PC)==STOP,'bounded ARM return '+name)
FRAME_SIZE=41040;RAW_CAPACITY=0x414+4096*12+12288*2+4

def frame(slot,seq=2,epoch=1,width=4,worst=False,bad_index=False):
 vertices=[(0,0),(256,0),(0,64)]
 indices=[0,1,2]
 if worst:
  vertices=[((i%320)*64,((i//320)%16)*64) for i in range(4096)]
  indices=[i%4096 for i in range(12288)]
 if bad_index:indices[0]=len(vertices)
 data=struct.pack('<7I',seq,slot+1,0,epoch,width,len(vertices),len(indices))+bytes(52)
 data+=b''.join(struct.pack('<hh',*v) for v in vertices)+bytes((4096-len(vertices))*4)
 data+=struct.pack('<'+'H'*len(indices),*indices)+bytes((12288-len(indices))*2)
 check(len(data)==FRAME_SIZE,'shared indexed-mesh ABI')
 u.mem_write(BUS+24+slot*FRAME_SIZE,data)

def draw(slot=0):call('nameplates_draw',slot,P,C,POSE)
call('nameplates_init');check(r(BUS)==0x314d414e and r(BUS+16)==1,'default enabled extension')
u.mem_write(C+0x1b8,struct.pack('<6f',0,10,100,0,10,0));w(P+0x24e0,C+0x40000);w(P+0x178,C+0x41000)
# PoseChannel age, epoch and world coordinates keep the existing wire layout.
w(POSE+8,1);w(POSE+32,1);u.mem_write(POSE+1752,struct.pack('<3f',10,20,30))
for slot in range(3):frame(slot);draw(slot)
check(len(allocations)==6 and len(initialized)==3 and len(drawn)==3,'three independent label resources')
check(drawn[-1][1][3]==10 and drawn[-1][1][7]==70 and drawn[-1][1][11]==30,'child anchor and world position')
raw=[at for at,n in allocations if n==RAW_CAPACITY][0];check(r(raw+0x20)==4 and r(raw+0x3c)==0x438,'indexed triangle uploads aligned private buffers')
w(BUS+20,200);draw();check(len(initialized)==3 and abs(drawn[-1][1][0]-1.2)<0.001,'scale changes without reallocating graphics')
w(BUS+16,0);n=len(drawn);draw();check(len(drawn)==n,'checkbox hides all names')
w(BUS+16,1);w(BUS+12,1);draw();check(len(drawn)==n,'in-flight control snapshot ignored');w(BUS+12,2)
w(POSE+32,2);draw();check(len(drawn)==n,'old peer epoch cannot label a new clone')
frame(0,seq=3,epoch=2);draw();check(len(drawn)==n,'in-flight name ignored')
frame(0,seq=4,epoch=2);w(POSE+8,0);draw();check(drawn[-1][1][7]==90,'adult anchor and fresh epoch')
call('nameplates_remove',0);n=len(destroyed);draw();check(len(initialized)==3 and len(destroyed)==n,'scene teardown recreates only the model')
n=len(drawn);frame(0,seq=6,epoch=2,bad_index=True);draw();check(len(drawn)==n,'invalid vertex index never reaches the GPU')
frame(0,seq=8,epoch=2,width=320,worst=True);draw()
check(r(raw+0x20)==12288 and r(raw+4)<=RAW_CAPACITY,'maximum indexed mesh stays within CPU and index buffers')
check(len(allocations)==6 and len(freed)==1,'name change reuses bounded storage and releases old GPU resource')
for slot in range(3):call('nameplates_remove',slot)
check(len(models)==len(destroyed),'all private skeletons destroyed exactly once')
print('ARM_NAMEPLATES_THREE_SLOTS_AGES_SCALE_SEQCLOCK_EPOCH_LIFETIME_AND_GEOMETRY_BOUNDS_OK')
