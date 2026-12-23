"""Exercise the built polling hook, including hostile SVC register clobbers."""
from pathlib import Path
import struct
import subprocess
import sys
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'build/test-deps'))
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_INTR
from unicorn import arm_const as a

nm = subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe',
                             str(ROOT / 'build/mod.elf')], text=True)
entry = next(int(line.split()[0], 16) for line in nm.splitlines()
             if line.split()[-1:] == ['movie_wait_hook'])
for flags, should_sleep in [(0x20000000, True), (0x60000000, False),
                            (0x80000000, False), (0xa8000000, True)]:
    u = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
    u.mem_map(0x490000, 0x10000)
    u.mem_map(0x5c0000, 0x20000)
    u.mem_write(0x5d0000, (ROOT / 'build/payload.bin').read_bytes())
    u.reg_write(a.UC_ARM_REG_CPSR, flags | 0x10)
    regs = [getattr(a, 'UC_ARM_REG_R' + str(i)) for i in range(13)]
    regs += [a.UC_ARM_REG_SP, a.UC_ARM_REG_LR]
    values = list(range(0x1100, 0x110d)) + [0x5ce000, 0x494bfc]
    for reg, value in zip(regs, values):
        u.reg_write(reg, value)
    calls = []
    def svc(uc, interrupt, data):
        pc = uc.reg_read(a.UC_ARM_REG_PC)
        assert struct.unpack('<I', uc.mem_read(pc - 4, 4))[0] == 0xef00000a
        assert uc.reg_read(a.UC_ARM_REG_R0) == 1000000
        assert uc.reg_read(a.UC_ARM_REG_R1) == 0
        assert uc.reg_read(a.UC_ARM_REG_SP) % 8 == 0
        calls.append(interrupt)
        for reg in [a.UC_ARM_REG_R0, a.UC_ARM_REG_R1, a.UC_ARM_REG_R2,
                    a.UC_ARM_REG_R3, a.UC_ARM_REG_R12, a.UC_ARM_REG_LR]:
            uc.reg_write(reg, 0xdeadbeef)
        uc.reg_write(a.UC_ARM_REG_CPSR, 0xf0000010)
    u.hook_add(UC_HOOK_INTR, svc)
    u.emu_start(entry, 0x494c04, count=100)
    assert u.reg_read(a.UC_ARM_REG_PC) == 0x494c04
    assert [u.reg_read(reg) for reg in regs] == values
    assert u.reg_read(a.UC_ARM_REG_CPSR) & 0xf8000000 == flags
    assert len(calls) == int(should_sleep)
    assert struct.unpack('<I', u.mem_read(0x5cf080, 4))[0] == int(should_sleep)
print('ARM_MOVIE_WAIT_REGISTERS_FLAGS_STACK_EXIT_AND_SLEEP_OK')
