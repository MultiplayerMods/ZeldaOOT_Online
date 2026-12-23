"""The settings file across two game sessions, on the built mod: a name chosen
in the game's Hub is saved in the save data, and the next session announces
it again. The kernel answers srv:, cfg:u and fs:USER as a console does."""
from pathlib import Path
from arm_fixture import GAME_CODE, key_hash, map_patched_game, read_ips
import sys
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'build/test-deps'))
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_CODE, UC_HOOK_INTR
from unicorn import arm_const as a

build = ROOT / 'build'
dist = ROOT / 'dist/EU/Emulator/0004000000033600'
symbols = {p[2]: int(p[0], 16) for line in subprocess.check_output(
    ['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe', '-n', str(build / 'mod.elf')], text=True).splitlines()
    if len(p := line.split()) == 3}
CONFIG, SLOT, TLS, STACK, RETURN = 0x61b000, 68, 0x8000080, 0x800e000, 0x8000000
SRV, CFG, FS, FILE = 0x30, 0x31, 0x40, 0x50
NOT_FOUND = 0xc8804478


class Console:
    """The services a session uses, with the save data's files."""

    def __init__(self, files, commit_works=True):
        self.files, self.commit_works = files, commit_works
        self.open, self.writes, self.commits = None, 0, 0

    def word(self, uc, index, value=None):
        if value is None:
            return struct.unpack('<I', uc.mem_read(TLS + index * 4, 4))[0]
        uc.mem_write(TLS + index * 4, struct.pack('<I', value))

    def request(self, uc, handle):
        command = self.word(uc, 0) >> 16
        result = 0
        if handle == SRV and command == 5:
            name = bytes(uc.mem_read(TLS + 4, 8)).split(b'\0')[0]
            self.word(uc, 3, {b'cfg:u': CFG, b'fs:USER': FS}.get(name, 0x3f))
        elif handle == CFG and command == 1:
            uc.mem_write(self.word(uc, 4), 'Léo'.encode('utf-16-le') + bytes(2))
        elif handle == FS and command == 0x80c:
            self.word(uc, 2, 7)
            self.word(uc, 3, 0)
        elif handle == FS and command == 0x802:
            path = bytes(uc.mem_read(self.word(uc, 9), self.word(uc, 5))).split(b'\0')[0].decode()
            if path in self.files or self.word(uc, 6) & 4:
                self.files.setdefault(path, b'')
                self.open = path
                self.word(uc, 3, FILE)
            else:
                result = NOT_FOUND
        elif handle == FS and command == 0x80d:
            self.commits += 1
            # Citra has no ControlArchive: it answers that it is unimplemented.
            result = 0 if self.commit_works else 0xd900182f
        elif handle == FILE and command == 0x802:
            data = self.files[self.open][self.word(uc, 1):][:self.word(uc, 3)]
            uc.mem_write(self.word(uc, 5), data)
            self.word(uc, 2, len(data))
        elif handle == FILE and command == 0x805:
            self.files[self.open] = self.files[self.open][:self.word(uc, 1)].ljust(self.word(uc, 1), b'\0')
        elif handle == FILE and command == 0x803:
            offset, size = self.word(uc, 1), self.word(uc, 3)
            data = bytes(uc.mem_read(self.word(uc, 6), size))
            old = self.files[self.open]
            self.files[self.open] = old[:offset].ljust(offset, b'\0') + data + old[offset + size:]
            self.writes += 1
            self.word(uc, 2, size)
        self.word(uc, 1, result)

    def kernel(self, uc, number, data):
        svc = uc.mem_read(uc.reg_read(a.UC_ARM_REG_PC) - 4, 1)[0]
        r0, r1 = 0, 1
        if svc == 0x2d:
            r1 = SRV
        elif svc == 0x32:
            self.request(uc, uc.reg_read(a.UC_ARM_REG_R0))
        uc.reg_write(a.UC_ARM_REG_R0, r0)
        uc.reg_write(a.UC_ARM_REG_R1, r1)


def session(console):
    u = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
    map_patched_game(u)
    u.mem_map(RETURN, 0x10000)
    u.reg_write(a.UC_ARM_REG_C13_C0_3, RETURN)
    for off, data in read_ips((dist / 'code.ips').read_bytes()):
        u.mem_write(0x100000 + off, data)
    u.reg_write(a.UC_ARM_REG_SP, 0x800f000)
    u.reg_write(a.UC_ARM_REG_CPSR, 0xa0000013)

    def original_init(uc, address, size, data):
        uc.reg_write(a.UC_ARM_REG_PC, uc.reg_read(a.UC_ARM_REG_LR))
    u.hook_add(UC_HOOK_CODE, original_init, begin=0x100028, end=0x100028)
    u.hook_add(UC_HOOK_INTR, console.kernel)
    u.emu_start(0x100000, 0x100004, count=12000000)
    return u


def call(u, name, *args, stack=b''):
    for i, value in enumerate(args):
        u.reg_write(getattr(a, 'UC_ARM_REG_R%d' % i), value)
    u.reg_write(a.UC_ARM_REG_SP, STACK)
    u.mem_write(STACK, stack)
    u.reg_write(a.UC_ARM_REG_LR, RETURN)
    u.emu_start(symbols[name], RETURN, count=4000000)
    return u.reg_read(a.UC_ARM_REG_R0)


def frames(u, count):
    """What mod_capture_game does with the settings each frame."""
    for _ in range(count):
        call(u, 'modrelay_config_tick')
        call(u, 'oot_connection_poll')
        call(u, 'modrelay_diagnostics_publish')


def slot_of(u, key):
    count = struct.unpack('<I', u.mem_read(CONFIG + 16, 4))[0]
    return next(CONFIG + 32 + i * SLOT for i in range(count)
                if struct.unpack('<I', u.mem_read(CONFIG + 32 + i * SLOT, 4))[0] == key_hash(key))


def text(u, key):
    return bytes(u.mem_read(slot_of(u, key) + 20, 48)).split(b'\0')[0].decode()


def choose_in_game_hub(u, name):
    """mr_option_set(custom, value): the value's first 12 bytes in r1-r3, the rest on the stack."""
    value = name.encode().ljust(48, b'\0')
    words = struct.unpack('<3I', value[:12])
    assert call(u, 'mr_option_set', slot_of(u, 'profile.custom_nickname'), *words, stack=value[12:]) & 0xff


for commit_works in (True, False):
    console = Console({}, commit_works)
    u = session(console)
    frames(u, 5)
    assert text(u, 'profile.system_nickname') == 'Léo', 'The console name at first'
    choose_in_game_hub(u, 'Saria')
    frames(u, 2)
    assert text(u, 'profile.system_nickname') == 'Saria', 'The chosen name is announced'
    frames(u, 120)
    assert '/modrelay.bin' in console.files and console.writes, 'The settings file is written'

    # The next session, with the same save data.
    console = Console(console.files, commit_works)
    u = session(console)
    frames(u, 10)
    assert text(u, 'profile.system_nickname') == 'Saria', 'The chosen name comes back'
    print('ARM_SETTINGS_NAME_KEPT_OK' + ('' if commit_works else '_WITHOUT_COMMIT'))
