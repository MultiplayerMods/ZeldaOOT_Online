"""Execute the patched game's getters for the touch buttons I and II in Unicorn:
ZL and ZR use I and II as the touch does, a press lasts one frame, the touch
still works, the Hub keeps ZL and ZR for itself while it is open, and the
comfort option turns them off. The game's own GetItemOnButton (0x2c3970) then
gives I's item.
"""
from pathlib import Path
from arm_fixture import map_patched_game, load_relay, read_ips, key_hash
import struct
import subprocess
import sys
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'build/test-deps'))
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_CODE, UC_HOOK_INTR
from unicorn import arm_const as a

nm = subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe', '-n', str(ROOT/'build/mod.elf')],
                             text=True)
sym = {p[-1]: int(p[0], 16) for line in nm.splitlines() if len(p := line.split()) == 3}
u = Uc(UC_ARCH_ARM, UC_MODE_ARM)
u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
map_patched_game(u)
load_relay(u)
for offset, data in read_ips((ROOT/'dist/EU/Emulator/0004000000033600/code.ips').read_bytes()):
    u.mem_write(0x100000 + offset, data)
u.reg_write(a.UC_ARM_REG_C1_C0_2, 0xf << 20)
u.reg_write(a.UC_ARM_REG_FPEXC, 0x40000000)
STOP, STACK, PAD, CONTEXT = 0x8000f00, 0x800e000, 0x10000000, 0x8100000
u.mem_map(0x8000000, 0x10000)
u.mem_map(PAD, 0x1000)
u.mem_map(CONTEXT, 0x10000)
TOUCH, SAVE = 0x50af34, 0x587958
ZL, ZR = 1 << 14, 1 << 15


def w(at, value):
    u.mem_write(at, struct.pack('<I', value))


def call(address, *args):
    u.reg_write(a.UC_ARM_REG_SP, STACK)
    u.reg_write(a.UC_ARM_REG_LR, STOP)
    for i, value in enumerate(args):
        u.reg_write(getattr(a, 'UC_ARM_REG_R%d' % i), value)
    u.emu_start(address, STOP, count=100000)
    return u.reg_read(a.UC_ARM_REG_R0)


hub = [0]


def hub_hook(vm, address, size, data):
    if address == sym['mr_game_hub_is_open']:
        vm.reg_write(a.UC_ARM_REG_R0, hub[0])
        vm.reg_write(a.UC_ARM_REG_PC, vm.reg_read(a.UC_ARM_REG_LR))


u.hook_add(UC_HOOK_CODE, hub_hook, begin=sym['mr_game_hub_is_open'], end=sym['mr_game_hub_is_open'])
# ir:rst as opened: the newest of eight samples, then four words per sample.
w(sym['g_pad'], PAD)
w(sym['g_opened'], 1)
GETTERS = {'I pressed': 0x349504, 'II pressed': 0x3494f4, 'I held': 0x2c3960, 'II held': 0x2c3950}


def frame(buttons, index=[0]):
    index[0] = (index[0] + 1) % 8
    w(PAD + 4*(6 + index[0]*4), buttons)
    w(PAD + 16, index[0])
    call(sym['oot_item_buttons_frame'])
    return {name: call(address) for name, address in GETTERS.items()}


def expect(state, **values):
    wanted = {name: values.get(name.replace(' ', '_'), 0) for name in GETTERS}
    assert state == wanted, (state, wanted)


expect(frame(0))
expect(frame(ZL), I_pressed=1, I_held=1)
expect(frame(ZL), I_held=1)
expect(frame(ZL | ZR), I_held=1, II_pressed=1, II_held=1)
expect(frame(0))
# The touch buttons still answer, with or without ZL and ZR.
for field in (0x3c, 0x40, 0x44, 0x48):
    w(TOUCH + field, 1)
expect(frame(0), I_pressed=1, II_pressed=1, I_held=1, II_held=1)
for field in (0x3c, 0x40, 0x44, 0x48):
    w(TOUCH + field, 0)
# The open Hub turns its tabs with ZL and ZR: no item. Pressed while it is
# open and held on once it closes, they hold I and II without a new press.
hub[0] = 1
expect(frame(ZL | ZR))
hub[0] = 0
expect(frame(ZL | ZR), I_held=1, II_held=1)
expect(frame(0))

# The comfort option, on by default: off, ZL and ZR leave I and II alone. The
# system services refuse; the configuration keeps its defaults.
CONFIG = 0x61b000
u.reg_write(a.UC_ARM_REG_C13_C0_3, 0x8000000)
u.hook_add(UC_HOOK_INTR, lambda vm, number, data: vm.reg_write(a.UC_ARM_REG_R0, 0xffffffff))
call(sym['modrelay_config_init'])
option = next(CONFIG + 32 + i*68 for i in range(struct.unpack('<I', u.mem_read(CONFIG + 16, 4))[0])
              if struct.unpack('<I', u.mem_read(CONFIG + 32 + i*68, 4))[0] == key_hash('comfort.item_buttons'))
# The game's Hub's language (modrelay/language.h), English until the player chooses.
language = [CONFIG + 32 + i*68 for i in range(struct.unpack('<I', u.mem_read(CONFIG + 16, 4))[0])
            if struct.unpack('<I', u.mem_read(CONFIG + 32 + i*68, 4))[0] == key_hash('profile.hub_language')]
assert len(language) == 1 and struct.unpack('<I', u.mem_read(language[0] + 20, 4))[0] == 0, 'The Hub in English by default'
# The remote Hub's block (modrelay/remote.h), after the chat in its reserve.
REMOTE = 0x81f000
assert any(struct.unpack('<I', u.mem_read(CONFIG + 32 + i*68, 4))[0] == key_hash('modrelay.remote')
           for i in range(struct.unpack('<I', u.mem_read(CONFIG + 16, 4))[0])), 'The bus names the remote Hub block'
assert struct.unpack('<4I', u.mem_read(REMOTE, 16)) == (0x4c52444d, 0x45544d52, 1, 972), 'Remote Hub block at its address'
expect(frame(ZL), I_pressed=1, I_held=1)
w(option + 20, 0)
expect(frame(0))
expect(frame(ZL | ZR))
w(TOUCH + 0x44, 1)
expect(frame(ZL), I_held=1)
w(TOUCH + 0x44, 0)
w(option + 20, 1)
expect(frame(ZL), I_held=1)
expect(frame(0))

# The game's GetItemOnButton: I's item (buttonItems[3]) once ZL is held,
# nothing otherwise; usable while the interface's restriction byte is not 0xff.
u.mem_write(CONTEXT + 0x5c75, b'\0')
u.mem_write(SAVE + 0x1000 + 0x572, b'\0')
u.mem_write(SAVE + 0x83, b'\x0f')
frame(0)
assert call(0x2c3970, CONTEXT, 3) == 0xff, 'I unused: no item'
frame(ZL)
assert call(0x2c3970, CONTEXT, 3) == 0x0f, 'ZL held: the item on I'
print('ARM_OOT_ITEM_BUTTONS_ZL_ZR_OK')
