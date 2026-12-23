"""Actual pinned ARM song hooks; native audio/allocation/save/graphics mocked.
No Citra access. Run after tools/build.py.
"""
import runpy,struct,ctypes
from pathlib import Path
x=runpy.run_path(str(Path(__file__).with_name('test_sprint_arm.py')))
globals().update({k:x[k]for k in ['u','a','w','h','r','byte','defaults','symbols','SP','C','P','check']})
from unicorn import UC_HOOK_CODE
class Song(ctypes.LittleEndianStructure):
 _fields_=[(n,ctypes.c_uint32)for n in 'kind song scene room form action day time target_id target_params'.split()]+[('target_home',ctypes.c_uint32*3),('target_variant',ctypes.c_uint32),('target_flag',ctypes.c_uint32)]
class Received(ctypes.LittleEndianStructure):
 _fields_=[('peer_lo',ctypes.c_uint32),('peer_hi',ctypes.c_uint32),('sequence',ctypes.c_uint32),('event',Song)]
class Bus(ctypes.LittleEndianStructure):
 _fields_=[(n,ctypes.c_uint32)for n in 'enabled origin_lo origin_hi outgoing_write outgoing_read incoming_write incoming_read'.split()]+[('outgoing',Song*16),('incoming',Received*16)]+[(n,ctypes.c_uint32)for n in 'cycle_seq c0 c1 c2 applied ignored overflow last_kind last_result'.split()]
SB=0x5e7400;SEL=SB+ctypes.sizeof(Bus);ACT=C+0x8000;STOP=0x251d4c
flags=set();spawns=[];calls=[];next_actor=ACT+0x1000;message_result=None

def ret(uc,value=0):uc.reg_write(a.UC_ARM_REG_R0,value);uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
def pop(uc,regs,value=0):
 sp=uc.reg_read(a.UC_ARM_REG_SP);data=struct.unpack('<'+'I'*len(regs),uc.mem_read(sp,4*len(regs)))
 for reg,v in zip(regs,data):uc.reg_write(reg,v)
 uc.reg_write(a.UC_ARM_REG_SP,sp+4*len(regs));ret(uc,value)
def mock(uc,pc,size,data):
 global next_actor
 r0=uc.reg_read(a.UC_ARM_REG_R0);r1=uc.reg_read(a.UC_ARM_REG_R1)
 if pc==0x3738d4:
  sp=uc.reg_read(a.UC_ARM_REG_SP);stack=struct.unpack('<4I',uc.mem_read(sp+52,16));aid=uc.reg_read(a.UC_ARM_REG_R2)
  actor=next_actor;next_actor+=0x300;h(actor,aid);h(actor+0x1c,stack[2]);w(actor+0x13c,0x100100)
  spawns.append((aid,stack,[uc.reg_read(a.UC_ARM_REG_S0+i)for i in range(3)]))
  pop(uc,[getattr(a,'UC_ARM_REG_R'+str(i))for i in range(12)]+[a.UC_ARM_REG_LR],actor)
 elif pc==0x473efc:
  if message_result is not None:byte(r0+0x2a90,message_result)
  pop(uc,[getattr(a,'UC_ARM_REG_R'+str(i))for i in range(4,12)]+[a.UC_ARM_REG_LR])
 elif pc==0x367c7c:
  calls.append((pc,r0,r1));byte(r0+0x2a90,1);ret(uc)
 elif pc in [0x370d60,0x3717ac,0x375750,0x37573c,0x3725e0]:calls.append((pc,r0,r1));ret(uc)
 elif pc==0x374428:w(r0+0x13c,0);ret(uc)
 elif pc==0x36e864:ret(uc,int(r1 in flags))
 elif pc==0x375c10:flags.add(r1);ret(uc)
 elif pc in [0x375bcc,0x37547c,0x35db20,0x36b0fc,0x36b02c,0x36055c,0x33de98,0x36cf80,0x370778,0x372244]:calls.append((pc,r0,r1));ret(uc)
u.hook_add(UC_HOOK_CODE,mock)
def call(fn,*args):
 u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
 for i,v in enumerate(args):u.reg_write(getattr(a,'UC_ARM_REG_R'+str(i)),v)
 try:u.emu_start(symbols[fn]if isinstance(fn,str)else fn,STOP,count=400000)
 except Exception as e:raise RuntimeError(f'{fn} at {u.reg_read(a.UC_ARM_REG_PC):x}: {e}')from e
 check(u.reg_read(a.UC_ARM_REG_PC)==STOP,'bounded callback returned');check(u.reg_read(a.UC_ARM_REG_SP)==SP,'song trampoline stack balanced')
 return u.reg_read(a.UC_ARM_REG_R0)
def reset(age=1):
 global next_actor,message_result
 defaults(age);w(0x5c8020,C);u.mem_write(C+0x2098,bytes(12*8));w(C+0x20a8,1);w(C+0x20ac,P)
 byte(C+0x4c30,0);w(0x58795c,age);h(C+0x2b7c,0);h(C+0x2b7e,0);h(C+0x2b80,0);h(C+0x2b82,0);h(C+0x2b9e,0);h(0x588f08,0)
 call('song_sync_init');w(SEL,0x1fff);w(SB+Bus.enabled.offset,1);spawns.clear();calls.clear();flags.clear();next_actor=ACT+0x1000;message_result=None
 for i,v in enumerate([0x42c80000,0x43480000,0x43960000]):w(P+0x28+4*i,v)
def event(kind,song,**kw):
 e=Song();e.kind=kind;e.song=song;e.scene=0x51;e.room=0;e.form=1;e.time=0x8000
 for k,v in kw.items():setattr(e,k,v)
 return e
def queue(e):
 n=r(SB+Bus.incoming_write.offset);received=Received();received.peer_lo=99;received.sequence=n+1;received.event=e
 u.mem_write(SB+Bus.incoming.offset+(n%16)*ctypes.sizeof(Received),bytes(received));w(SB+Bus.incoming_write.offset,n+1)
def pump():call('song_sync_tick',C,P)
def outgoing():return r(SB+Bus.outgoing_write.offset)
def sent():return Song.from_buffer_copy(u.mem_read(SB+Bus.outgoing.offset,60))
def actor(aid,params=0):
 u.mem_write(ACT,bytes(0x300));h(ACT,aid);h(ACT+0x1c,params);w(ACT+0x13c,0x100100)
 w(C+0x2098+6*8,1);w(C+0x2098+6*8+4,ACT)
 for i in range(3):w(ACT+8+4*i,0x42c80000+i*0x10000)
def identify(e):
 e.target_id=struct.unpack('<H',u.mem_read(ACT,2))[0];e.target_params=struct.unpack('<H',u.mem_read(ACT+0x1c,2))[0]
 for i in range(3):e.target_home[i]=r(ACT+8+4*i)
 return e
# Warp source never emits before the native YES transition and spawn.
reset();actor(0x8c,15);h(C+0x2b7c,1);h(C+0x2b7e,1);call('song_spawned',ACT,C);check(not outgoing(),'warp confirmation is local only')
h(C+0x2b7e,2);call('song_spawned',ACT,C);check(outgoing()==1 and sent().song==1,'accepted warp published')
for age in [0,1]:
 reset(age);queue(event(1,1));w(0x5043e8,1);pump();check(not spawns and not r(SB+Bus.incoming_read.offset),'pause defers effect')
 w(0x5043e8,0);pump();check(spawns[0][0:2]==(0x8c,(0,0,15,1)),'native post-YES warp actor and four stack arguments')
 check(not outgoing() and r(SB+Bus.applied.offset)==1,'native remote warp does not echo')
 check(any(pc==0x36055c for pc,*_ in calls),'native warp Player action lifecycle requested')
# Sun source: execute real native actor end including its accepted trigger.
reset();actor(0x17e);w(ACT+0x1dc,0);h(0x531ebe,2);byte(0x588ee2,0);h(0x587964,0x8000);call(0x10fbd0,ACT,C)
check(outgoing()==1 and sent().song==9 and sent().action==0,'native Sun trigger commits target night only after effect finishes')
reset();h(0x587964,0x8000);queue(event(2,9,action=0));pump();check(spawns[0][0]==0x17e,'Sun uses native visual effect actor')
remote_actor=ACT+0x1000;w(remote_actor+0x1dc,0);h(0x531ebe,2);byte(0x588ee2,0);call(0x10fbd0,remote_actor,C)
check(not outgoing(),'delayed Sun completion never echoes to sender')
reset();h(0x587964,0xe000);queue(event(2,9,action=0));pump()
check(not spawns and r(SB+Bus.ignored.offset)==1,'already matching Sun phase is not inverted twice')
reset();queue(event(1,1));byte(C+0x22a0,1);pump();check(not spawns and not r(SB+Bus.incoming_read.offset),'cutscene postpones confirmed warp')
byte(C+0x22a0,0);w(SB+Bus.enabled.offset,0);pump();check(not spawns and r(SB+Bus.incoming_read.offset)==1,'disabling option discards pending native effect')
# Native generic song completion, not notes or fanfare start.
reset();byte(C+0x2a90,0x17);h(C+0x2b7c,6);message_result=0;call(0x473ef8,C,0,0)
check(outgoing()==1 and sent().kind==6,'completed Saria song captured')
for song,aid in [(6,0x199),(7,0x198),(8,0x18a),(10,0x18a),(11,0x18b),(12,0x1cb)]:
 reset();queue(event(6,song));pump();check(spawns[0][0]==aid,'native ROM effect table selection')
 check(spawns[0][2]==[0x42c80000,0x43480000,0x43960000],'spawn keeps native floating XYZ ABI')
# Generic tag callback: receiver activates matching local actor without instrument UI.
reset();actor(0x12e,0x400|5);w(ACT+0x1a4,0x288e3c);h(ACT+0x1ac,5);h(ACT+0x1a8,1);h(C+0x2b7e,3);h(C+0x2b82,8)
call(0x288e3c,ACT,C);check(outgoing()==1,'native tag success captured')
e=sent();check(e.target_flag==0,'native function pointers never transmitted')
reset();actor(0x12e,0x400|5);w(ACT+0x1a4,r(0x28900c));h(ACT+0x1ac,5);h(ACT+0x1a8,1);queue(e);pump()
check(5 in flags and not outgoing(),'targeted native tag activates switch without remote prompt')
queue(e);pump();check(r(SB+Bus.ignored.offset)==1,'already completed target ignores peer duplicate')
reset();e.scene=0x52;queue(e);pump();check(not flags and r(SB+Bus.ignored.offset)==1,'different scene never activates tag')
# Full native gossip callback at source and receiver, including position ABI.
reset();actor(0x1b9,5<<8);w(ACT+0x1fc,0x3e339c);byte(ACT+0x201,1);w(ACT+0x98,0);h(C+0x2b7e,4);h(C+0x2b82,11)
call(0x3e339c,ACT,C);check(outgoing()==1 and 5 in flags,'native gossip fairy commit captured')
e=sent();reset();actor(0x1b9,5<<8);w(ACT+0x1fc,0x3e339c);w(ACT+0x98,0x447a0000);queue(e);pump()
check(5 in flags and spawns[0][0]==0x18 and spawns[0][1][2]==7,'remote gossip runs fairy effect on matching actor')
check(r(ACT+0x98)==0x447a0000,'gossip temporary distance restored')
queue(e);pump();check(len(spawns)==1,'native fairy flag prevents duplicate rewards')
# Time blocks use the native action, preserving its delayed visibility/collision.
reset();actor(0x1d1,0x40);w(ACT+0x1bc,0x3f74a0);w(ACT+0x1c0,C+0x7f00);h(C+0x2b7c,10)
u.mem_write(C+0x7f00,bytes.fromhex('0100a0e31eff2fe1')) # native observation reports committed song
call(0x36d10c,ACT,C);check(outgoing()==1,'native time block transition captured at commit, before visual delay')
e=sent();check(e.target_flag==1 and e.target_params==0x40,'time block sends absolute target state without transient pointer')
reset();actor(0x1d1,0x40);w(ACT+0x1bc,0x3f74a0);w(ACT+0x1c0,0x25ab7c);queue(e);pump()
check(struct.unpack('<H',u.mem_read(ACT+0x1c,2))[0]==0x8040 and r(ACT+0x1c0)==0x25ab7c,'remote time block invokes native toggle and restores observer')
check(struct.unpack('<H',u.mem_read(ACT+0x1c4,2))[0]>0 and u.mem_read(ACT+0x1cd,1)[0]==0,'native delayed appearance is preserved')
queue(e);pump();check(r(SB+Bus.ignored.offset)==1,'matching block target never toggles twice')
# Defaults are local for conversational/summon songs, shared for Sun/Storms.
reset();call('song_sync_init');w(SB+Bus.enabled.offset,1)
check(r(SEL)==0xf3f,'native defaults agree with the Hub catalog')
byte(C+0x2a90,0x17);h(C+0x2b7c,6);message_result=0;call(0x473ef8,C,0,0)
check(not outgoing(),'unchecked Saria source never enters network journal')
queue(event(6,7));pump();check(not spawns and r(SB+Bus.ignored.offset)==1,'unchecked Epona received from another client remains local')
w(SEL,r(SEL)|(1<<7));queue(event(6,7));pump();check(spawns[-1][0]==0x198,'selecting Epona enables its native received effect')
# Unchecking a song also removes its already queued, paused effect.
reset();queue(event(2,9,action=0));w(0x5043e8,1);pump();check(not r(SB+Bus.incoming_read.offset),'Sun is deferred during pause')
w(SEL,r(SEL)&~(1<<9));pump();check(r(SB+Bus.incoming_read.offset)==1 and not spawns,'unchecked pending Sun is consumed before gameplay resumes')
w(0x5043e8,0);w(SEL,0x1fff);pump();check(not spawns,'re-enabling never replays a discarded effect')
# Mido consumes Saria's Song through a private NPC callback, not a song tag.
def mido():
 reset();u.mem_write(ACT,bytes(0x600));h(ACT,0x16d);byte(ACT+2,4)
 w(ACT+0x13c,0x1b736c);w(ACT+0x3f4,0x196354);h(ACT+0x1c,0)
 for i in range(3):w(ACT+8+4*i,0x42c80000+i*0x10000)
 w(C+0x2098+4*8,1);w(C+0x2098+4*8+4,ACT);h(C+0x104,0x5b)
 h(0x588844,0);byte(ACT+0x114,1);h(C+0x2b82,6);h(C+0x2b7e,1)
mido();w(P+0x1740,ACT);byte(C+0x2a90,0x17);h(C+0x2b7c,6);message_result=0;call(0x473ef8,C,0,0)
check(not outgoing(),'Saria played to Mido does not also send a generic Saria call')
mido();call(0x196354,ACT,C);check(not outgoing(),'Mido listening never emits an event')
h(C+0x2b7e,4);call(0x196354,ACT,C);check(not outgoing(),'cancelled Mido performance remains local')
w(ACT+0x3f4,0x196354);h(C+0x2b7e,3);call(0x196354,ACT,C)
check(outgoing()==1 and sent().action==5 and sent().target_id==0x16d,'native accepted Mido song is published')
e=sent();check(e.target_flag==1 and e.song==6,'Mido packet carries only stable accepted-song data')
# Receiver starts the same native response and a real Player conversation.
mido();w(ACT+0x3f4,0x105bd0);h(C+0x2b7e,0);byte(ACT+0x114,0)
queue(e);w(0x5043e8,1);pump();check(not r(SB+Bus.incoming_read.offset),'Mido waits through pause')
w(0x5043e8,0);pump()
check(r(SB+Bus.applied.offset)==1 and not outgoing(),'Mido received response applies once without echo')
check(struct.unpack('<H',u.mem_read(ACT+0x116,2))[0]==0x1067,'native success dialogue selected')
check(r(P+0x172c)==ACT and r(P+0x16f8)==ACT,'native dialogue tracks the local NPC')
check(any(pc==0x367c7c and text==0x1067 for pc,ctx,text in calls),'native message opens on receiver')
check(r(P+0x1710)&0x20000040==0x20000040,'native Player conversation flags installed')
check(not struct.unpack('<H',u.mem_read(0x588844,2))[0]&0x400,'passage is not forced before receiver closes dialogue')
check(struct.unpack('<H',u.mem_read(C+0x2b7e,2))[0]==4 and not u.mem_read(ACT+0x114,1)[0],'native recognition consumed and temporary talk range restored')
# The normal NPC post-dialogue action, not a network save write, opens the path.
byte(C+0x2a90,0);h(ACT+0x450,2);call(0x105bd0,ACT,C)
check(struct.unpack('<H',u.mem_read(0x588844,2))[0]&0x400 and r(ACT+0x3f4)==0x3d2ae4,'native dialogue completion opens passage and moves Mido')
w(P+0x1710,0);w(P+0x1714,0);w(P+4,r(P+4)&~0x100)
queue(e);pump();check(r(SB+Bus.ignored.offset)==1,'already opened passage ignores duplicate')
mido();w(SEL,r(SEL)&~(1<<6));h(C+0x2b7e,3);call(0x196354,ACT,C)
check(not outgoing(),'unchecked Saria blocks NPC events at source')
queue(e);pump();check(r(SB+Bus.ignored.offset)==1,'unchecked Saria also blocks received NPC event')
mido();w(ACT+0x3f4,0x105bd0);e.room=1;queue(e);pump()
check(r(SB+Bus.ignored.offset)==1 and not calls,'Mido event never crosses room boundaries')
# The same accepted-NPC adapter handles other listeners, not just Mido.
for aid,song,offset,listen,idle,done,update in [
 (0x98,6,0x3f4,0x194824,0x194994,0x1508c8,0x1af900),
 (0xd9,7,0x3f4,0x1c5338,0x1c53ec,0x152300,0x1da0d4),
 (0x115,6,0x9ac,0x217fb8,0x256ea8,0x234514,0x1de890)]:
 def npc():
  reset();u.mem_write(ACT,bytes(0xc30));h(ACT,aid);byte(ACT+2,4)
  w(ACT+0x13c,update);w(ACT+offset,listen);byte(ACT+0x114,1)
  for i in range(3):w(ACT+8+4*i,0x42c80000+i*0x10000)
  w(C+0x2098+4*8,1);w(C+0x2098+4*8+4,ACT)
  h(C+0x2b82,song);h(C+0x2b7e,3)
 npc();call(listen,ACT,C)
 check(outgoing()==1 and sent().target_id==aid and sent().song==song,'other native NPC acceptance captured')
 extra=sent();check(r(ACT+offset)==done,'native listener enters its own response')
 npc();w(ACT+offset,idle);h(C+0x2b7e,0);queue(extra);pump()
 check(r(SB+Bus.applied.offset)==1 and r(ACT+offset)==done and not outgoing(),'other NPC replay follows native response without echo')
 if aid==0x98:check(u.mem_read(0x588efa,1)[0]==1,'Darunia starts his native cutscene')
 if aid==0xd9:check(struct.unpack('<H',u.mem_read(0x588878,2))[0]&0x4000,'Malon native song flag applied')
 if aid==0x115:check(any(pc==0x367c7c and text==0x102d for pc,ctx,text in calls),'Skull Kid native success dialogue opens')
 npc();w(SEL,r(SEL)&~(1<<song));call(listen,ACT,C)
 check(not outgoing(),'per-song preference covers every NPC listener')
print('OOT_ARM_NPC_FAMILY_MIDO_DARUNIA_MALON_SKULLKID_NATIVE_RESPONSES_OK')
print('OOT_ARM_MIDO_ACCEPTED_SONG_NATIVE_DIALOGUE_PASSAGE_NO_ECHO_AND_SELECTION_OK')
print('OOT_ARM_ACCEPTED_WARPS_SUN_NATIVE_EFFECTS_TARGETED_TAGS_NO_ECHO_AND_GAMEPLAY_GATES_OK')
