"""The title atlas hook must preserve all four native texture arguments.

Regression for the Luma dump at PC 0x2ff940: the three-argument prototype
left the indirect callee address (0x3012b4) in r3, enabling a native branch
which dereferenced an uninitialised allocator pointer at texture + 0x50.
"""
import struct
import sys
from arm_fixture import ROOT, GAME_CODE, read_ips
sys.path.insert(0, str(ROOT / 'build/test-deps'))
from unicorn import Uc, UcError, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_CODE
from unicorn import arm_const as a

luma = '--luma' in sys.argv
build = ROOT / 'build' / ('luma' if luma else '')
folder = 'Luma3DS/luma/titles' if luma else 'Emulator'
dist = ROOT / 'dist/EU' / folder / '0004000000033600'
code = GAME_CODE.read_bytes()
patch = read_ips((dist / 'code.ips').read_bytes())
STOP, OBJECT, FILE, STACK = 0x48149c, 0x08004000, 0x08100000, 0x0800f000

cases = ((False, False, 0, 0), (False, True, 0, 0),
         (False, False, OBJECT+0x100, 1), (True, False, 0, 0), (True, True, 0, 0))
for pause, valid_atlas, allocator, flags in cases:
    u = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
    u.mem_map(0x100000, 0x800000)
    u.mem_write(0x100000, code)
    for offset, data in patch:
        u.mem_write(0x100000+offset, data)
    u.mem_map(0x08000000, 0x10000)
    u.mem_map(FILE, 0x41000)
    # Reused native heap storage: its optional pointer is not initially zero.
    u.mem_write(OBJECT+0x50, struct.pack('<I', 0x10000))
    if valid_atlas:
        for off, value in ((0,0x62787463),(4,0x10048 if pause else 0x40048),(0x14,0x48),
                           (0x24,0x10000 if pause else 0x40000),
                           (0x2c,0x01000100 if pause else 0x01000200),
                           (0x30,0x675b if pause else 0x80336752)):
            u.mem_write(FILE+off, struct.pack('<I', value))
    entered = []

    def native(vm, pc, size, data):
        if pc == 0x3012b4:
            actual = [vm.reg_read(getattr(a, 'UC_ARM_REG_R'+str(i))) for i in range(4)]
            assert actual == [OBJECT, FILE, allocator, flags], \
                f'Native texture constructor arguments changed: {[hex(x) for x in actual]}'
            entered.append(True)
            vm.reg_write(a.UC_ARM_REG_R0, OBJECT)
            vm.reg_write(a.UC_ARM_REG_PC, vm.reg_read(a.UC_ARM_REG_LR))

    u.hook_add(UC_HOOK_CODE, native)
    u.reg_write(a.UC_ARM_REG_SP, STACK)
    for i, value in enumerate((OBJECT, FILE, allocator, flags)):
        u.reg_write(getattr(a, 'UC_ARM_REG_R'+str(i)), value)
    u.reg_write(a.UC_ARM_REG_R4, 12)  # Pause hook's atlas slot, not an allocator.
    # Execute the installed native BL, including the actual hook and atlas paint.
    stop = 0x4812e8 if pause else STOP
    u.emu_start(0x4812e4 if pause else 0x481498, stop, count=50_000_000)
    assert entered and u.reg_read(a.UC_ARM_REG_PC) == stop
    assert u.reg_read(a.UC_ARM_REG_R0) == OBJECT
    assert u.reg_read(a.UC_ARM_REG_SP) == STACK

# Replay the native failing branch from the dump with stale heap contents.
# Only the preceding texture-copy/allocation helpers are stubbed; the branch
# and the invalid read are the original game's instructions.
for flag in (0x3012b4, 0):
    u = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    u.mem_map(0x100000, 0x500000)
    u.mem_write(0x100000, code)
    u.mem_map(0x08000000, 0x10000)
    u.mem_write(OBJECT+0x50, struct.pack('<I', 0x10000))

    def native_setup(vm, pc, size, data):
        if pc in (0x371738, 0x2deb7c):
            vm.reg_write(a.UC_ARM_REG_R0, 0x10000)
            vm.reg_write(a.UC_ARM_REG_PC, vm.reg_read(a.UC_ARM_REG_LR))

    u.hook_add(UC_HOOK_CODE, native_setup)
    u.reg_write(a.UC_ARM_REG_SP, STACK)
    u.reg_write(a.UC_ARM_REG_R0, OBJECT)
    u.reg_write(a.UC_ARM_REG_R1, OBJECT+0x100)
    u.reg_write(a.UC_ARM_REG_R2, flag)
    failed = False
    try:
        u.emu_start(0x2ff8e0, 0x2ff958, count=1000)
    except UcError:
        failed = True
        assert flag and u.reg_read(a.UC_ARM_REG_PC) == 0x2ff940
        assert u.reg_read(a.UC_ARM_REG_R0) == 0x10000
    assert failed == bool(flag), 'Correct zero flag must skip the dump\'s invalid allocator read'

print('ARM_TITLE_TEXTURE_FOUR_ARGUMENT_ABI_AND_CRASH_REPLAY_OK', 'luma' if luma else 'citra')
