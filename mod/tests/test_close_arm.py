"""Closing the game ends the network session before its close routine continues."""
import struct
import subprocess
import sys
from arm_fixture import ROOT, load_relay, map_patched_game, read_ips

sys.path.insert(0, str(ROOT / 'build/test-deps'))
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_CODE, UC_HOOK_INTR, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE, UC_MEM_WRITE
from unicorn import arm_const as a

CONN, CLOSE, CONTINUE, STOP, SP = 0x710000, 0x301f34, 0x301f38, 0x80ff000, 0x80fe000
symbols = {p[2]: int(p[0], 16) for line in subprocess.check_output(
    ['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe', '-n', str(ROOT / 'build/mod.elf')], text=True).splitlines()
    if len(p := line.split()) == 3}

u = Uc(UC_ARCH_ARM, UC_MODE_ARM)
u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
map_patched_game(u)
patch = (ROOT / 'dist/EU/Emulator/0004000000033600/code.ips').read_bytes()
for offset, data in read_ips(patch): u.mem_write(0x100000 + offset, data)
load_relay(u)
u.mem_map(0x8000000, 0x100000)
u.reg_write(a.UC_ARM_REG_C13_C0_3, 0x8090000)
u.reg_write(a.UC_ARM_REG_C1_C0_2, 0xf << 20); u.reg_write(a.UC_ARM_REG_FPEXC, 0x40000000)


def w(address, value): u.mem_write(address, struct.pack('<I', value))
def r(address): return struct.unpack('<I', u.mem_read(address, 4))[0]


sleeps = []
def svc(uc, intno, data):
    if uc.mem_read(uc.reg_read(a.UC_ARM_REG_PC) - 4, 1)[0] == 0x0a:
        sleeps.append(1); uc.emu_stop()
    uc.reg_write(a.UC_ARM_REG_R0, 0)
u.hook_add(UC_HOOK_INTR, svc)
u.hook_add(UC_HOOK_CODE, lambda uc, pc, size, data: uc.emu_stop(), begin=CONTINUE, end=CONTINUE)

assert r(CLOSE) >> 24 == 0xea, 'close routine branches to the hook'
assert symbols['oot_close_application_hook'] == r(CLOSE) % 0x1000000 * 4 + CLOSE + 8 - (0x4000000 if r(CLOSE) & 0x800000 else 0)

# Find the link fields from what the close reads and writes: whether a
# thread polls the link, then the exit request and its acknowledgement.
reads, writes = [], []
def record(uc, access, address, size, value, data):
    if CONN <= address < CONN + 0x40000: (writes if access == UC_MEM_WRITE else reads).append(address)
def watched_close():
    reads.clear(); writes.clear()
    watch = u.hook_add(UC_HOOK_MEM_READ | UC_HOOK_MEM_WRITE, record)
    u.reg_write(a.UC_ARM_REG_SP, SP); u.reg_write(a.UC_ARM_REG_LR, STOP)
    u.emu_start(symbols['oot_connection_exit'], STOP, count=10_000)
    u.hook_del(watch)
watched_close()
THREAD = reads[0]
assert not writes, 'no session: nothing requested'
w(THREAD, 0x1234)
watched_close()
EXIT_REQUEST = writes[0]
EXITED = next(address for address in reads if address != THREAD)
assert EXIT_REQUEST != EXITED and r(EXIT_REQUEST) == 1
w(THREAD, 0); w(EXIT_REQUEST, 0)


def close_routine():
    sleeps.clear()
    u.reg_write(a.UC_ARM_REG_SP, SP); u.reg_write(a.UC_ARM_REG_LR, 0x1234)
    for i, value in enumerate((11, 22, 33)): u.reg_write(a.UC_ARM_REG_R0 + i, value)
    u.emu_start(CLOSE, STOP, count=200_000)
    while u.reg_read(a.UC_ARM_REG_PC) != CONTINUE:
        u.emu_start(u.reg_read(a.UC_ARM_REG_PC), STOP, count=200_000)
    assert [u.reg_read(a.UC_ARM_REG_R0 + i) for i in range(3)] == [11, 22, 33]
    assert u.reg_read(a.UC_ARM_REG_SP) == SP - 32 and r(SP - 4) == 0x1234 and r(SP - 32) == 11
    return len(sleeps)


assert close_routine() == 0 and r(EXIT_REQUEST) == 0, 'no session: close continues at once'
w(THREAD, 0x1234); w(EXITED, 1)
assert close_routine() == 0 and r(EXIT_REQUEST) == 1, 'session closed by the network thread: no wait'
w(EXIT_REQUEST, 0); w(EXITED, 0)
assert close_routine() == 50 and r(EXIT_REQUEST) == 1, 'stuck network thread: bounded wait'
print('ARM_CLOSE_ENDS_NETWORK_SESSION_FIRST_OK')
