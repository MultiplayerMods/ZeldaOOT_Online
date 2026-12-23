"""Run the Luma ARM overlay with an exhausted simulated process memory quota.

Only the OS memory calls are replaced: the actual mod supplies its dedicated
reserve and the SDK decides whether it can release it and retry linear memory.
"""
from pathlib import Path
import struct
import subprocess
import sys
from arm_fixture import GAME_CODE, read_ips

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'build/test-deps'))
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_CODE
from unicorn import arm_const as a

BUILD = ROOT / 'build/luma'
DIST = ROOT / 'dist/EU/Luma3DS/luma/titles/0004000000033600'
SYMBOLS = {p[2]: int(p[0], 16) for line in subprocess.check_output(
    ['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe', '-n', str(BUILD / 'mod.elf')],
    text=True).splitlines() if len(p := line.split()) == 3}
GPU_BYTES = 0x60000
RESERVE = 0x09B9B000
GPU_RESERVE = RESERVE + 0x101000
STOP = 0x0800F000


def test(reserve=RESERVE, initial_success=False, private=True, release_success=True):
    u = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
    u.mem_map(0x100000, 0x800000)
    u.mem_write(0x100000, GAME_CODE.read_bytes())
    for offset, data in read_ips((DIST / 'code.ips').read_bytes()):
        u.mem_write(0x100000 + offset, data)
    u.mem_map(0x08000000, 0x10000)
    u.reg_write(a.UC_ARM_REG_SP, 0x0800E000)
    u.reg_write(a.UC_ARM_REG_C1_C0_2, 0xF << 20)
    u.reg_write(a.UC_ARM_REG_FPEXC, 0x40000000)
    u.mem_write(0x710004, struct.pack('<I', reserve))
    calls = []

    def word(address):
        return struct.unpack('<I', u.mem_read(address, 4))[0]

    def ret(value):
        u.reg_write(a.UC_ARM_REG_R0, value)
        u.reg_write(a.UC_ARM_REG_PC, u.reg_read(a.UC_ARM_REG_LR))

    def os_call(uc, address, size, data):
        if address == SYMBOLS['svcQueryMemory']:
            assert uc.reg_read(a.UC_ARM_REG_R2) == GPU_RESERVE
            uc.mem_write(uc.reg_read(a.UC_ARM_REG_R0), struct.pack(
                '<4I', GPU_RESERVE, GPU_BYTES, 3, 5 if private else 6))
            ret(0)
        elif address == SYMBOLS['svcControlMemory']:
            args = [uc.reg_read(r) for r in (a.UC_ARM_REG_R1, a.UC_ARM_REG_R2, a.UC_ARM_REG_R3)]
            sp = uc.reg_read(a.UC_ARM_REG_SP)
            op, perm = word(sp), word(sp + 4)
            calls.append((*args, op, perm))
            if op == 0x10003:
                assert args == [0, 0, GPU_BYTES] and perm == 3
                if len(calls) == 1 and not initial_success:
                    ret(0xD86007F3)
                else:
                    # The tested allocation path succeeded. Stop before GPU setup.
                    uc.emu_stop()
            else:
                assert op == 1 and args == [GPU_RESERVE, 0, GPU_BYTES] and perm == 0
                ret(0 if release_success else 0xD8E007F7)

    u.hook_add(UC_HOOK_CODE, os_call)
    u.reg_write(a.UC_ARM_REG_LR, STOP)
    # The init reads the Hub's profile too.
    u.emu_start(SYMBOLS['oot_imgui_init'], STOP, count=5000000)
    # The game's Hub read the embedded profile and draws through ImGui.
    u.reg_write(a.UC_ARM_REG_LR, STOP)
    u.emu_start(SYMBOLS['mr_game_hub_ready'], STOP, count=100)
    assert u.reg_read(a.UC_ARM_REG_R0) & 0xff == 1, 'Hub not initialised'
    u.reg_write(a.UC_ARM_REG_LR, STOP)
    u.emu_start(SYMBOLS['mr_imgui_3ds_present'], STOP, count=200000)
    return calls


assert len(test(initial_success=True)) == 1, 'Extra quota available: no existing pages freed'
assert [c[3] for c in test()] == [0x10003, 1, 0x10003], 'Release only the explicit GPU reserve, then retry'
assert len(test(reserve=0)) == 1, 'No reservation: never free game memory'
assert len(test(reserve=RESERVE + 1)) == 1, 'Unaligned reservation rejected'
assert len(test(private=False)) == 1, 'Shared memory must never be freed'
assert [c[3] for c in test(release_success=False)] == [0x10003, 1], 'Failed release: no second allocation'
print('PASS: Luma ARM ImGui GPU allocation, exhausted quota fallback and reservation ownership checks')
