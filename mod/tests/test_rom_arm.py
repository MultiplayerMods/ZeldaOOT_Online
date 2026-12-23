"""Exercise the installed ARM startup, including a changed native instruction."""
from pathlib import Path
from arm_fixture import GAME_CODE, key_hash, map_patched_game, read_ips
import sys
import struct
import subprocess

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'build/test-deps'))
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_CODE, UC_HOOK_INTR
from unicorn import arm_const as a

luma = "--luma" in sys.argv
build = ROOT / "build" / ("luma" if luma else "")
dist = (ROOT / "dist" / "EU" / ("Luma3DS/luma/titles" if luma else "Emulator")
        / "0004000000033600")

symbols={p[2]:int(p[0],16) for line in subprocess.check_output(
    ['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe','-n',str(build/'mod.elf')],text=True).splitlines()
    if len(p:=line.split())==3}
code=GAME_CODE.read_bytes()
patch=(dist/'code.ips').read_bytes()

def machine(changed=False):
    u=Uc(UC_ARCH_ARM,UC_MODE_ARM)
    u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
    if luma:
        header = (dist/'exheader.bin').read_bytes()
        data_size, bss_size = struct.unpack_from('<II', header, 0x38)
        data_address, = struct.unpack_from('<I', header, 0x30)
        u.mem_map(0x100000, data_address + ((data_size + bss_size + 0xfff) & ~0xfff) - 0x100000)
        u.mem_write(0x100000, code)
    else:
        map_patched_game(u)
    u.mem_map(0x8000000,0x10000)
    u.reg_write(a.UC_ARM_REG_C13_C0_3, 0x8000000)
    for off, data in read_ips(patch):
        if luma:
            assert 0x100000 + off + len(data) <= data_address + data_size
        u.mem_write(0x100000+off,data)
    if luma:
        # Luma's code set starts with .data and BSS mapped read/write.
        u.mem_protect(0x4f9000, data_address + data_size + bss_size - 0x4f9000, 3)
    if changed:
        u.mem_write(0x100028,bytes([code[0x28]^1])+code[0x29:0x2c])
    u.reg_write(a.UC_ARM_REG_SP,0x800f000)
    u.reg_write(a.UC_ARM_REG_CPSR,0xa0000013)
    for i in range(13):u.reg_write(getattr(a,'UC_ARM_REG_R'+str(i)),0x1100+i)
    return u

# The code ranges Luma builds make executable, in whole pages (linker.ld).
def map_symbol(name):
    line = next(l for l in (build/'mod.map').read_text().splitlines() if l.split()[1:2] == [name])
    return int(line.split()[0], 16)
code_ranges = [(0x5d0000, 0x10000), (0x678000, map_symbol('mod_relay_code_size')),
               (0x760000, map_symbol('mr_imgui_code_size'))] if luma else []

# On the valid ROM, the real entry reaches original_init with preserved inputs.
def allow_luma_code(uc, number, data):
    pc = uc.reg_read(a.UC_ARM_REG_PC)
    svc = uc.mem_read(pc-4, 1)[0]
    if svc == 0x27:
        assert uc.reg_read(a.UC_ARM_REG_R1) == 0xffff8001
        uc.reg_write(a.UC_ARM_REG_R1, 0x3000)
    elif svc == 0x70:
        assert uc.reg_read(a.UC_ARM_REG_R0) == 0x3000
        address = uc.reg_read(a.UC_ARM_REG_R1)
        size = uc.reg_read(a.UC_ARM_REG_R3)
        assert (address, size) in code_ranges
        assert [uc.reg_read(r) for r in (a.UC_ARM_REG_R2, a.UC_ARM_REG_R4, a.UC_ARM_REG_R5)] == [0, 6, 5]
        uc.mem_protect(address, size, 5)
    else:
        assert svc == 0x23 and uc.reg_read(a.UC_ARM_REG_R0) == 0x3000
    uc.reg_write(a.UC_ARM_REG_R0, 0)

u=machine()
if luma: u.hook_add(UC_HOOK_INTR, allow_luma_code)
u.emu_start(0x100000,0x100028,count=12000000)
assert u.reg_read(a.UC_ARM_REG_PC)==0x100028
assert u.reg_read(a.UC_ARM_REG_SP)==0x800f000
assert u.reg_read(a.UC_ARM_REG_CPSR)&0xf0000000==0xa0000000
assert all(u.reg_read(getattr(a,'UC_ARM_REG_R'+str(i)))==0x1100+i for i in range(13))

# Return from original_init and stub only the kernel's thread/log calls. The
# full new bootstrap, including the far ARM payload and guest buses, must fit
# inside the memory range declared by the patched ExHeader.
u=machine()
services=[]
def original_init(uc, address, size, data):
    uc.reg_write(a.UC_ARM_REG_PC, uc.reg_read(a.UC_ARM_REG_LR))
def kernel(uc, number, data):
    pc=uc.reg_read(a.UC_ARM_REG_PC)
    services.append(uc.mem_read(pc-4,1)[0])
    if luma and services[-1] in (0x27, 0x70, 0x23):
        allow_luma_code(uc, number, data)
    else:
        uc.reg_write(a.UC_ARM_REG_R0,0xffffffff if services[-1]==0x2d else 0)
        uc.reg_write(a.UC_ARM_REG_R1,1)
u.hook_add(UC_HOOK_CODE,original_init,begin=0x100028,end=0x100028)
u.hook_add(UC_HOOK_INTR,kernel)
u.emu_start(0x100000,0x100004,count=12000000)
assert u.reg_read(a.UC_ARM_REG_PC)==0x100004
assert services==([0x27,*[0x70]*len(code_ranges),0x23] if luma else [])+[0x2d,0x08,0x3d]
assert struct.unpack('<I',u.mem_read(0x61b000,4))[0]==0x4c52444d
for lane in (0x622000,0x6dc000,0x6dd000,0x6df000,0x6e0000,0x6e3000):
    assert struct.unpack('<2I',u.mem_read(lane,8))==(0x4c52444d,0x31535542)

if luma:
    u = machine()
    called = []
    def refuse_protection(uc, number, data):
        svc = uc.mem_read(uc.reg_read(a.UC_ARM_REG_PC)-4, 1)[0]
        called.append(svc)
        if svc == 0x70:
            uc.reg_write(a.UC_ARM_REG_R0, 0xffffffff)
        elif svc == 0x03:
            uc.emu_stop()
        elif svc != 0x3d:
            allow_luma_code(uc, number, data)
    u.hook_add(UC_HOOK_INTR, refuse_protection)
    u.emu_start(0x100000,0x100028,count=12000000)
    assert called == [0x27,0x70,0x23,0x3d,0x03]

# With the system services answering, startup publishes the console's user name.
u=machine()
tls=0x8000080
def profile_kernel(uc, number, data):
    svc=uc.mem_read(uc.reg_read(a.UC_ARM_REG_PC)-4,1)[0]
    if luma and svc in (0x27, 0x70):
        return allow_luma_code(uc, number, data)
    handle=uc.reg_read(a.UC_ARM_REG_R0)
    if svc==0x2d:
        uc.reg_write(a.UC_ARM_REG_R1,0x30)
    elif svc==0x32 and handle==0x30:
        command,=struct.unpack('<I',uc.mem_read(tls,4))
        if command==0x50100:
            assert uc.mem_read(tls+4,5)==b'cfg:u'
            uc.mem_write(tls+12,struct.pack('<I',0x31))
        uc.mem_write(tls+4,bytes(4))
    elif svc==0x32 and handle==0x31:
        assert struct.unpack('<4I',uc.mem_read(tls,16))==(0x10082,0x1c,0xa0000,0x1cc)
        name,=struct.unpack('<I',uc.mem_read(tls+16,4))
        uc.mem_write(name,'Léo'.encode('utf-16-le')+bytes(2))
        uc.mem_write(tls+4,bytes(4))
    uc.reg_write(a.UC_ARM_REG_R0,0)
    # The console's kernel returns with these scratch registers overwritten.
    for register in (a.UC_ARM_REG_R2,a.UC_ARM_REG_R3,a.UC_ARM_REG_R12)+(() if svc==0x2d else (a.UC_ARM_REG_R1,)):
        uc.reg_write(register,0xdeadbeef)
u.hook_add(UC_HOOK_CODE,original_init,begin=0x100028,end=0x100028)
u.hook_add(UC_HOOK_INTR,profile_kernel)
u.emu_start(0x100000,0x100004,count=12000000)
config=bytes(u.mem_read(0x61b000,0x5a20))
slot=next(32+i*68 for i in range(struct.unpack_from('<I',config,16)[0])
          if struct.unpack_from('<I',config,32+i*68)[0]==key_hash('profile.system_nickname'))
assert config[slot+20:slot+68].split(b'\0')[0]=='Léo'.encode(), 'System nickname must reach the profile slot'
print('ARM_SYSTEM_NICKNAME_PUBLISHED_AT_STARTUP_OK')

# The chat block (modrelay/chat.h) sits at the end of ImGui's range, and the
# bus tells the Hub DLL to look for it.
assert any(struct.unpack_from('<I',config,32+i*68)[0]==key_hash('modrelay.chat')
           for i in range(struct.unpack_from('<I',config,16)[0])), 'Chat announced in the bus'
chat=bytes(u.mem_read(0x81a000,24))
assert struct.unpack_from('<3I',chat)==(0x4c52444d,0x54414843,1), 'Chat block at its address'
assert 0x81a000+struct.unpack_from('<I',chat,12)[0]<=0x820000, 'Chat block within its reserve'
assert struct.unpack_from('<I',chat,16)[0]==struct.unpack_from('<I',config,20)[0], 'Chat block names the mod'
print('ARM_CHAT_BLOCK_AT_STARTUP_OK')

# A name chosen in the Hub (the PC Hub's command, or the game's Hub) replaces
# the system's; a blank one brings the system's back.
def slot_of(key):
    count=struct.unpack('<I',u.mem_read(0x61b000+16,4))[0]
    return next(0x61b000+32+i*68 for i in range(count)
                if struct.unpack('<I',u.mem_read(0x61b000+32+i*68,4))[0]==key_hash(key))
custom=slot_of('profile.custom_nickname')
command=custom+struct.unpack('<I',u.mem_read(custom+8,4))[0]
def choose(name,sequence):
    u.mem_write(command+4,name.encode().ljust(48,b'\0'))
    u.mem_write(command,struct.pack('<I',sequence))
    u.reg_write(a.UC_ARM_REG_SP,0x800e000)
    u.reg_write(a.UC_ARM_REG_LR,0x8000000)
    u.emu_start(symbols['modrelay_config_tick'],0x8000000,count=2000000)
    system=slot_of('profile.system_nickname')
    return bytes(u.mem_read(system+20,48)).split(b'\0')[0].decode()
assert choose('  Saria\x01 ',2)=='  Saria ', 'The chosen name is announced, cleaned'
assert choose('   ',4)=='Léo', 'A blank name brings the system name back'
print('ARM_CUSTOM_NICKNAME_OK')

# Link drawn: the Hub reads it in diagnostic.pose_valid (its "Prêt à jouer"),
# and the game stays compatible. The slots are numbered in their order of
# definition: one more (the chat's) once shifted every diagnostic.
def applied(key):
    return struct.unpack('<I',u.mem_read(slot_of(key)+20,4))[0]
for valid in (1,0):
    u.mem_write(0x5c800c,struct.pack('<I',valid))
    u.reg_write(a.UC_ARM_REG_SP,0x800e000)
    u.reg_write(a.UC_ARM_REG_LR,0x8000000)
    u.emu_start(symbols['modrelay_diagnostics_publish'],0x8000000,count=2000000)
    assert applied('diagnostic.pose_valid')==valid, 'Pose state in its own slot'
    assert applied('diagnostic.game_compatible')==1, 'The game stays compatible'
print('ARM_POSE_VALID_DIAGNOSTIC_OK')

# One changed native instruction must reject BEFORE original_init and mod_init.
u=machine(True);sleeps=[]
def interrupt(uc,number,data):
    sleeps.append(number)
    uc.emu_stop()
u.hook_add(UC_HOOK_INTR,interrupt)
u.emu_start(0x100000,0,count=12000000)
assert sleeps, 'rejection reached its direct SVC sleep'
assert not any(u.mem_read(0x5c8000,0x1000)), 'Incompatible ROM leaves the shared block untouched'
config=bytes(u.mem_read(0x61b000,152))
assert struct.unpack_from('<6I',config)==(0x4c52444d,0x47464359,2,23072,1,key_hash('zelda-oot-3ds'))
assert struct.unpack_from('<2I',config,32)==(key_hash('diagnostic.game_compatible'),1)
assert struct.unpack_from('<I',config,52)[0]==0
assert not any(u.mem_read(0x622000,32)), 'Incompatible ROM exposes no gameplay lane'
assert not any(u.mem_read(0x5d0000+0x10000,0x1000)), 'native subsystem state untouched'
print('ARM_ROM_STARTUP_VALID_AND_INCOMPATIBLE_BEFORE_NATIVE_INIT_OK')
# Exercise the state-3 hook's decisions with the game menu's
# globals and button hit-testing. Only sound and physical controls are stubbed.
u = machine()
if luma:
    startup_hook = u.hook_add(UC_HOOK_INTR, allow_luma_code)
    u.emu_start(0x100000, 0x100028, count=12000000)
    u.hook_del(startup_hook)
u.reg_write(a.UC_ARM_REG_FPEXC, 0x40000000)

def word(address, value=None):
    if value is None:
        return struct.unpack('<I', u.mem_read(address, 4))[0]
    u.mem_write(address, struct.pack('<I', value))

buttons = {'press': 0, 'direction': 0}
def menu_call(uc, address, size, data):
    value = {0x33b5ec: buttons['press'], 0x33b5d0: buttons['direction']}.get(address, 0)
    uc.reg_write(a.UC_ARM_REG_R0, value)
    uc.reg_write(a.UC_ARM_REG_PC, uc.reg_read(a.UC_ARM_REG_LR))

for routine in (0x33b5ec, 0x33b5d0, 0x37547c):
    u.hook_add(UC_HOOK_CODE, menu_call, begin=routine, end=routine)

# Discover the atlas-ready flag from the loader itself when explicitly
# providing a valid header and palette, so the test follows layout changes.
texture = 0x8100000
u.mem_map(texture, 0x41000)
for off, value in ((0,0x62787463), (4,0x40048), (0x14,0x48),
                   (0x24,0x40000), (0x2c,0x01000200), (0x30,0x80336752)):
    word(texture + off, value)
u.hook_add(UC_HOOK_CODE, menu_call, begin=0x3012b4, end=0x3012b4)
u.reg_write(a.UC_ARM_REG_R1, texture)
u.reg_write(a.UC_ARM_REG_LR, 0x8000000)
u.emu_start(symbols['oot_title_load_atlas'], 0x8000000, count=10000000)

# The hook runs after the game commits its heap and before it initializes
# its allocator. Both allocator sizes must exclude the same reserved tail.
word(0x54ab30, 0x01ea5000)
u.reg_write(a.UC_ARM_REG_R4, 0x01ea5000)
u.reg_write(a.UC_ARM_REG_R5, 0x017c5000)
u.reg_write(a.UC_ARM_REG_LR, 0x8000000)
u.emu_start(symbols['oot_reserve_native_heap'], 0x8000000, count=1000)
# Keyboard page, SOC buffer and ImGui's GPU memory.
reserve = 0x161000
assert word(0x710004) == 0x08000000 + 0x01ea5000 - reserve
assert u.reg_read(a.UC_ARM_REG_R0) == 0x01ea5000 - reserve
assert u.reg_read(a.UC_ARM_REG_R5) == 0x017c5000 - reserve

word(0x504fac, 0xffffffff)
word(0x504fb0, 3)
word(0x504fb4, 2)

def input_frame():
    u.reg_write(a.UC_ARM_REG_LR, 0x8000000)
    u.emu_start(symbols['oot_title_input'], 0x8000000, count=1000000)
    return u.reg_read(a.UC_ARM_REG_R0)

def touch(x, y, held=0, pressed=0, released=0):
    u.mem_write(0x50bb3a, struct.pack('<5H', x, y, held, pressed, released))

buttons['direction'] = 0x80
assert input_frame() == 1 and word(0x504fb4) == 3
buttons['direction'] = 0
touch(50, 66, held=1, pressed=1)
assert input_frame() == 0, 'Native save tap must pass through with Connection focused'
touch(250, 218, held=1, pressed=1)
assert input_frame() == 1 and word(0x504fac) == 4
touch(250, 218, released=1)
assert input_frame() == 1 and word(0x504fac) == 0xffffffff
touch(50, 66, held=1, pressed=1)
assert input_frame() == 0
touch(0, 0)
buttons['direction'] = 0x40
assert input_frame() == 0, 'Up uses the native decrement from Connection to the last save'
print('ARM_TITLE_CONNECTION_SINGLE_FOCUS_AND_TOUCH_HANDOFF_OK')

# A Hub session (the PC Hub owns the link) keeps the button: it opens the
# game's Hub, where nothing connects.
config_words = bytes(u.mem_read(0x61b000, 64))
u.mem_write(0x61b000, struct.pack('<5I', 0x4c52444d, 0x47464359, 2, 23072, 1))
u.mem_write(0x61b000 + 32, struct.pack('<I', key_hash('profile.session')))
u.mem_write(0x61b000 + 52, struct.pack('<I', 7))
u.reg_write(a.UC_ARM_REG_LR, 0x8000000)
u.emu_start(symbols['oot_hub_session'], 0x8000000, count=10000)
assert u.reg_read(a.UC_ARM_REG_R0) == 7, 'The Hub session is seen'
word(0x504fb4, 2)
buttons['direction'] = 0x80
assert input_frame() == 1 and word(0x504fb4) == 3, 'The button is reached during a Hub session'
buttons['direction'] = 0
u.mem_write(0x61b000, config_words)
print('ARM_TITLE_CONNECTION_DURING_HUB_SESSION_OK')

# The save prompt paints its labels into the common menu atlas. Only slot 12
# with the expected ETC1A4 header is touched, and only inside the Multiplayer band.
atlas = 0x8200000
u.mem_map(atlas, 0x11000)
pixels = bytes((i * 37 + (i >> 8)) & 0xff for i in range(0x10000))
def load_save_atlas(slot, size=0x10048):
    u.mem_write(atlas, bytes(0x48) + pixels)
    for off, value in ((0,0x62787463), (4,size), (0x14,0x48),
                       (0x24,0x10000), (0x2c,0x01000100), (0x30,0x675b)):
        word(atlas + off, value)
    for reg, value in ((a.UC_ARM_REG_R0, 0), (a.UC_ARM_REG_R1, atlas), (a.UC_ARM_REG_R4, slot),
                       (a.UC_ARM_REG_LR, 0x8000000)):
        u.reg_write(reg, value)
    u.emu_start(symbols['oot_save_atlas_hook'], 0x8000000, count=50000000)
    return bytes(u.mem_read(atlas + 0x48, 0x10000))
def atlas_block(x, y):
    return (((y // 8) * 32 + x // 8) * 4 + (y // 4 & 1) * 2 + (x // 4 & 1)) * 16
assert load_save_atlas(11) == pixels and load_save_atlas(12, 0x20048) == pixels
painted = load_save_atlas(12)
bands = {atlas_block(160 + x, 176 + y) for x in range(0, 96, 4) for y in range(0, 16, 4)}
assert {i for i in range(0, 0x10000, 16) if painted[i:i+16] != pixels[i:i+16]} <= bands
edge, native = atlas_block(160, 176), atlas_block(0, 184)
assert painted[edge:edge+16] == pixels[native:native+16], 'Text-free edge keeps the native stone'
text = atlas_block(160 + 40, 176 + 4)
assert painted[text:text+8] == b'\xff' * 8 and painted[text+12] & 0xfe == 0xfe

# Drive the save prompt hook with the game's own touch test. The native
# update, the cursor and the sound are stubbed.
menu, layout, arrays = 0x50a508, 0x8211000, 0x8212000
u.mem_map(layout, 0x8000)
u.mem_write(layout, struct.pack('<I2f5I', 78, 256.0, 256.0, arrays, arrays + 0x1000,
                                arrays + 0x2000, arrays + 0x3000, arrays + 0x5000))
u.mem_write(arrays + 71 * 48, struct.pack('<12f', 220, 204, 0, 316, 204, 0, 220, 236, 0, 316, 236, 0))
u.mem_write(arrays + 0x5000, struct.pack('<2f', 400.0, 0.0) * 78)
u.mem_write(arrays + 0x5000 + 15 * 8, struct.pack('<2f', 0.0, 16.0))
u.mem_write(menu, bytes(0x40))
word(menu + 8, layout); word(menu + 0x18, 0x1234); word(menu + 0x24, 1); word(menu + 0x28, 2)
native_updates, cursor = [], []
def native_update(uc, address, size, data):
    native_updates.append(word(menu + 0x38))
    uc.reg_write(a.UC_ARM_REG_PC, uc.reg_read(a.UC_ARM_REG_LR))
def cursor_call(uc, address, size, data):
    cursor.append((address, uc.reg_read(a.UC_ARM_REG_R0),
                   struct.unpack('<2f', struct.pack('<2I', uc.reg_read(a.UC_ARM_REG_S0), uc.reg_read(a.UC_ARM_REG_S1)))))
    uc.reg_write(a.UC_ARM_REG_PC, uc.reg_read(a.UC_ARM_REG_LR))
u.hook_add(UC_HOOK_CODE, native_update, begin=0x4392c8, end=0x4392c8)
for routine in (0x2f7af4, 0x2f79b4):
    u.hook_add(UC_HOOK_CODE, cursor_call, begin=routine, end=routine)
def offset(quad):
    return struct.unpack('<2f', u.mem_read(arrays + 0x5000 + quad * 8, 8))
def save_frame(direction=0):
    buttons['direction'] = direction
    native_updates.clear(); cursor.clear()
    u.reg_write(a.UC_ARM_REG_LR, 0x8000000)
    u.emu_start(symbols['oot_save_menu_update'], 0x8000000, count=5000000)
touch(0, 0)
save_frame(0x10)
assert native_updates == [0] and not cursor, 'Right on the top row stays native'
assert offset(68) == offset(71) == offset(72) == offset(73) == (0.0, 16.0)
assert offset(74) == offset(75) == (400.0, 0.0)
assert struct.unpack('<2f', u.mem_read(arrays + 72 * 48, 8)) == (220.0, 212.0)
word(menu + 0x38, 1)
save_frame(0x10)
assert not native_updates, 'Right from Options focuses Connection'
assert cursor == [(0x2f7af4, 0x1234, (216.0, 200.0)), (0x2f79b4, 0x1234, (90.0, 26.0))]
save_frame(0x20)
assert not native_updates and not cursor, 'Left returns to Options'
save_frame(0x10)
save_frame(0x40)
assert native_updates == [1] and word(menu + 0x34) == 1 and not cursor, 'Up hands over to the native row'
word(menu + 0x38, 0)
touch(260, 220, held=1, pressed=1)
save_frame()
assert not native_updates and word(menu + 0x38) == 1 and cursor
assert offset(72) == (0.0, 18.0) and offset(68) == offset(75) == (0.0, 16.0), 'Held face sinks and glows'
touch(0, 0)
save_frame()
save_frame()
assert native_updates == [1] and offset(72) == (0.0, 16.0) and offset(75) == (400.0, 0.0)
word(menu + 0x24, 15); word(menu + 0x2c, 3)
save_frame()
assert offset(68) == offset(71) == offset(73) == (400.0, 0.0)
assert struct.unpack('<2f', u.mem_read(arrays + 71 * 48, 8)) == (220.0, 204.0), 'Options gets its quads back'
assert not any(u.mem_read(arrays + 72 * 48, 96))
word(menu + 0x28, 3); word(menu + 0x2c, 0)
save_frame()
assert offset(68) == offset(72) == (400.0, 0.0), 'The frame that opens the options screen stays hidden'
print('ARM_SAVE_MENU_CONNECTION_LABELS_FOCUS_AND_TOUCH_OK')

# Exercise the physical APT session lifetime. Opening a new service uses the
# same TLS buffer as the pending APT command, so verify the complete request.
tls = 0x8000080
apt_lock, srv, apt = 0x20, 0x21, 0x22
request = (0x000c0104, 0x300, 0x401, 2, 32, 0, 0, 0x80002, 0x8002000)
calls = []
session_limit = 0

def apt_kernel(uc, number, data):
    svc = u.mem_read(u.reg_read(a.UC_ARM_REG_PC)-4, 1)[0]
    handle = u.reg_read(a.UC_ARM_REG_R0)
    global session_limit
    if svc not in (0x0a, 0x28):  # Retry pacing: sleep and deadline clock.
        calls.append((svc, handle))
    if svc == 0x32 and handle == srv:
        assert word(tls) == 0x50100
        assert u.mem_read(tls + 4, 5) == b'APT:U'
        if session_limit:
            # NS has not released the previous APT:U session yet.
            session_limit -= 1
            word(tls + 4, 0xd0401834)
        else:
            word(tls + 4, 0)
            word(tls + 12, apt)
    elif svc == 0x32 and handle == apt:
        if word(tls) == request[0]:
            assert struct.unpack('<9I', u.mem_read(tls, 36)) == request
        elif word(tls) == 0xf0100:
            assert struct.unpack('<4I', u.mem_read(tls + 4, 16)) == (1, 0x401, 1, 0x300)
            word(tls + 8, 1)
        else:
            assert word(tls) == 0xe0080
            assert word(tls + 8) == 0x1000
            assert word(tls + 0x100) == 0x04000002
            word(tls + 8, 0x401)
            word(tls + 12, 3)
            word(tls + 16, 0)
            word(tls + 24, 0x23)
        word(tls + 4, 0)
    elif svc == 0x28:
        u.reg_write(a.UC_ARM_REG_R1, 0)
    u.reg_write(a.UC_ARM_REG_R0, 0)


u.hook_add(UC_HOOK_INTR, apt_kernel)
for _ in range(2):
    u.mem_write(tls, struct.pack('<9I', *request))
    u.reg_write(a.UC_ARM_REG_R0, srv)
    u.reg_write(a.UC_ARM_REG_R1, apt_lock)
    u.reg_write(a.UC_ARM_REG_LR, 0x8000000)
    u.emu_start(symbols['call_apt'], 0x8000000, count=1000)
    assert u.reg_read(a.UC_ARM_REG_R0) == 0
assert calls == [(0x24, apt_lock), (0x32, srv), (0x32, apt), (0x23, apt), (0x14, apt_lock)] * 2
print('ARM_APT_SESSION_CLOSED_BETWEEN_REQUESTS_OK')

calls.clear()
session_limit = 2
u.mem_write(tls, struct.pack('<9I', *request))
u.reg_write(a.UC_ARM_REG_R0, srv)
u.reg_write(a.UC_ARM_REG_R1, apt_lock)
u.reg_write(a.UC_ARM_REG_LR, 0x8000000)
u.emu_start(symbols['call_apt'], 0x8000000, count=2000)
assert u.reg_read(a.UC_ARM_REG_R0) == 0 and session_limit == 0
assert calls == [(0x24, apt_lock), (0x32, srv), (0x32, srv), (0x32, srv), (0x32, apt),
                 (0x23, apt), (0x14, apt_lock)]
print('ARM_APT_SESSION_LIMIT_RETRIED_UNTIL_SLOT_FREE_OK')

parameter = 0x8002000
returned_handle = 0x8004000
entry = next(value for name, value in symbols.items() if name.startswith('waitParameter'))
# GCC propagates the common applet ID and receive capacity.
sp = u.reg_read(a.UC_ARM_REG_SP)
u.mem_write(sp, struct.pack('<4I', 0, 3, returned_handle, 0))
for reg, value in ((a.UC_ARM_REG_R0, srv), (a.UC_ARM_REG_R1, apt_lock),
                   (a.UC_ARM_REG_R2, 3), (a.UC_ARM_REG_R3, parameter),
                   (a.UC_ARM_REG_LR, 0x8000000)):
    u.reg_write(reg, value)
u.emu_start(entry, 0x8000000, count=1000)
assert word(returned_handle) == 0x23
assert (0x23, 0x23) not in calls, 'Capture handle must stay open for GSP'
assert word(tls + 0x100) == 0
print('ARM_APT_CAPTURE_RESPONSE_ACCEPTS_FULL_STATIC_BUFFER_OK')
