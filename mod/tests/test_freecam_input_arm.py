"""Execute the free camera's input step in Unicorn: it reads the C-stick from
the SDK's ir:rst session (the service takes one session only, which the SDK
opens for ZL, ZR and the Hub) without opening a service of its own, and stays
off when the SDK has no such session.
"""
from pathlib import Path
from arm_fixture import map_patched_game, load_relay, read_ips
import struct
import subprocess
import sys
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'build/test-deps'))
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_INTR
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
STOP, STACK, PAD, HID = 0x8000f00, 0x800e000, 0x10000000, 0x10002000
u.mem_map(0x8000000, 0x10000)
u.mem_map(PAD, 0x4000)
u.reg_write(a.UC_ARM_REG_C13_C0_3, 0x8000000)
FC, BUS = 0x5ce000, 0x5c8000 + 0xf30
services = []
u.hook_add(UC_HOOK_INTR, lambda vm, number, data: (services.append(number), vm.emu_stop()))


def w(at, value):
    u.mem_write(at, struct.pack('<I', value))


def r(at, fmt='<I'):
    return struct.unpack(fmt, u.mem_read(at, struct.calcsize(fmt)))[0]


def call(address, *args):
    u.reg_write(a.UC_ARM_REG_SP, STACK)
    u.reg_write(a.UC_ARM_REG_LR, STOP)
    for i, value in enumerate(args):
        u.reg_write(getattr(a, 'UC_ARM_REG_R%d' % i), value)
    u.emu_start(address, STOP, count=100000)


def stick(x, y, index=[0]):
    index[0] = (index[0] + 1) % 8
    w(PAD + 4*(9 + index[0]*4), (x & 0xffff) | (y & 0xffff) << 16)
    w(PAD + 16, index[0])
    call(sym['freecam_before_update'], 0x8100000)
    return r(FC, '<h'), r(FC + 2, '<h')


# The SDK's session, already open: its shared memory, eight samples.
w(sym['g_pad'], PAD)
w(sym['g_opened'], 1)
w(HID + 16, 8)
call(sym['freecam_init'])
assert r(BUS + 8) == 1, 'pending before the first update'
assert stick(40, -25) == (40, -25)
assert not services, 'no service of its own: %r' % services
assert r(FC + 0x20) == 1 and r(BUS + 8) == 0, 'ready'
assert stick(-100, 90) == (-100, 90)
assert stick(0, 0) == (0, 0)

# No session in the SDK: the free camera stays off, the stick reads centred.
w(sym['g_pad'], 0)
call(sym['freecam_init'])
assert stick(40, -25) == (0, 0)
assert not services, 'no service of its own: %r' % services
assert r(FC + 0x20) == 0 and r(BUS + 8) == 0xffffffff, 'not ready'
print('ARM_OOT_FREECAM_SDK_CSTICK_OK')
