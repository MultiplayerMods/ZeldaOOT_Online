"""Run two OoT3D ARM guests through the ModRelay mailboxes without Citra."""

import struct
import subprocess
import sys

from arm_fixture import ROOT, key_hash, load_relay, map_patched_game

sys.path.insert(0, str(ROOT / 'build/test-deps'))
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_INTR
from unicorn import arm_const as arm


MAIN = 0x5c8000
CONFIG = 0x61b000
NAMES = 0x655000
HORSE = 0x628000
CLOCK = 0x5e6000
ENEMIES = 0x618000
SONGS = 0x5e7400
POSE_LANE = 0x622000
NAME_LANE = 0x6dc000
HORSE_LANE = 0x6dd000
CLOCK_LANE = 0x6df000
ENEMY_LANE = 0x6e0000
SONG_LANE = 0x6e3000
SP = 0x800f000
STOP = 0x800ff00
SLOT_BYTES = 68

nm = subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe', '-n',
                              str(ROOT / 'build/mod.elf')], text=True)
symbols = {parts[-1]: int(parts[0], 16) for line in nm.splitlines()
           if len(parts := line.split()) == 3}


def values(*data):
    return struct.pack('<' + 'I' * len(data), *data)


def pose(x=0x41200000):
    data = [0] * 459
    data[:10] = [2, 1, 1, 25, 0x51, 0, 3, 2, 1, 1]
    for limb in range(25):
        for diagonal in (0, 5, 10):
            data[10 + limb * 13 + diagonal] = 0x3f800000
    for base in (426, 442):
        for diagonal in (0, 5, 10):
            data[base + diagonal] = 0x3f800000
    data[429] = data[438] = x
    data[441] = 1
    data[454:456] = [27, 1]
    return values(*data)


class Game:
    def __init__(self, token, name):
        self.cpu = Uc(UC_ARCH_ARM, UC_MODE_ARM)
        self.cpu.ctl_set_cpu_model(arm.UC_CPU_ARM_1176)
        # The fixture has no 3DS services. Simulate srv: being unavailable.
        self.cpu.mem_map(0x8100000, 0x1000)
        self.cpu.reg_write(arm.UC_ARM_REG_C13_C0_3, 0x8100000)
        self.cpu.hook_add(UC_HOOK_INTR, lambda cpu, *_: cpu.reg_write(arm.UC_ARM_REG_R0, 0xffffffff))
        map_patched_game(self.cpu)
        self.cpu.mem_map(0x8000000, 0x10000)
        self.cpu.mem_write(0x5d0000, (ROOT / 'build/payload.bin').read_bytes())
        load_relay(self.cpu)
        self.inbox_revisions = {}
        for fn in ('visual_init', 'horse_init', 'time_sync_init', 'enemies_init', 'song_sync_init',
                   'modrelay_config_init', 'relay_sync_init'):
            self.call(fn)
        self.write(MAIN + 4, 100)
        self.request('profile.session', values(token))
        self.request('profile.nickname', name.encode() + b'\0')
        self.request('sync.time', values(1))
        self.request('sync.enemies', values(1))
        self.call('modrelay_config_tick')
        self.call('relay_sync_receive')
        self.call('relay_sync_publish')

    def call(self, name, *args):
        self.cpu.reg_write(arm.UC_ARM_REG_SP, SP)
        self.cpu.reg_write(arm.UC_ARM_REG_LR, STOP)
        for index, arg in enumerate(args):
            self.cpu.reg_write(getattr(arm, f'UC_ARM_REG_R{index}'), arg)
        self.cpu.emu_start(symbols[name], STOP, count=1_000_000)
        assert self.cpu.reg_read(arm.UC_ARM_REG_PC) == STOP, name

    def word(self, address):
        return struct.unpack('<I', self.cpu.mem_read(address, 4))[0]

    def write(self, address, *data):
        self.cpu.mem_write(address, values(*data))

    def request(self, key, payload):
        for i in range(self.word(CONFIG + 16)):
            slot = CONFIG + 32 + i * SLOT_BYTES
            if self.word(slot) == key_hash(key):
                command = slot + self.word(slot + 8)
                self.cpu.mem_write(command + 4, payload.ljust(48, b'\0'))
                self.write(command, self.word(command) + 2)
                return
        raise AssertionError(f'Missing configuration slot: {key}')

    def deliver(self, lane, peer, payload=b'', slot=0, kind=1):
        capacity = self.word(lane + 24)
        assert len(payload) <= capacity
        mailbox = lane + 32 + (slot + 1) * (capacity + 16)
        revision = self.inbox_revisions.get(mailbox, 0) + 2
        self.inbox_revisions[mailbox] = revision
        packet = values(revision, len(payload), peer, kind if payload else 0) + payload
        if lane == POSE_LANE:
            history = lane + 32 + (4 + slot * 3 + (revision // 2) % 3) * (capacity + 16)
            self.cpu.mem_write(history, packet)
        self.cpu.mem_write(mailbox, packet)

    def outgoing(self, lane):
        size = self.word(lane + 36)
        return bytes(self.cpu.mem_read(lane + 48, size))

    def process(self):
        self.call('modrelay_config_tick')
        self.call('visual_observe', 0, 0)
        self.call('relay_sync_receive')
        self.call('relay_sync_publish')


source = Game(111, 'Joueur É')
remote = Game(222, 'Joueur 2')
late_joiner = Game(333, 'Joueur 3')
for a, b, peer in ((source, remote, 22), (remote, source, 11), (late_joiner, source, 11)):
    a.deliver(POSE_LANE, peer, pose())
    a.deliver(NAME_LANE, peer, b.outgoing(NAME_LANE))
    a.deliver(SONG_LANE, peer, b.outgoing(SONG_LANE))
    a.process()

name_frame = NAMES + 24
assert remote.word(name_frame + 4) == 11
assert remote.word(name_frame + 20) > 3 and remote.word(name_frame + 24) > 3
assert bytes(remote.cpu.mem_read(name_frame + 28, 10)).startswith('Joueur É'.encode())
revision = remote.word(name_frame)
remote.process()
assert remote.word(name_frame) == revision, 'Stable names reuse their geometry'

remote.deliver(POSE_LANE, 11, pose(), kind=0x00ffffff)
remote.process()
position = MAIN + 1888 + 438 * 4
assert remote.word(position) == 0x42700000, 'Loopback adds 50 to world X'
remote.deliver(POSE_LANE, 11, pose())
remote.process()
assert remote.word(position) == 0x41200000, 'Ordinary poses retain world X'
remote.deliver(POSE_LANE, 11, pose(0x41a00000))
remote.deliver(POSE_LANE, 11, pose(0x41f00000))
remote.process()
assert remote.word(position) == 0x41a00000, 'The first pose of a burst survives'
remote.process()
assert remote.word(position) == 0x41f00000, 'The second pose is applied on the next update'
for _ in range(12):
    remote.deliver(POSE_LANE, 11, pose(0x41a00000))
remote.deliver(POSE_LANE, 11)
remote.process()
assert remote.word(MAIN + 44) == 0, 'A departure bypasses the backlog'
remote.deliver(POSE_LANE, 11, pose())
remote.process()

# The receiver stamps frames with its own heartbeat, not the sender's clock.
remote.deliver(HORSE_LANE, 11, pose())
remote.cpu.mem_write(0x587964, struct.pack('<H', 0xff00))
remote.deliver(CLOCK_LANE, 11, values(2, 1, 1, 0x100, 1, 5, 1, 111))
enemy = values(2, 1, 0x51, 0, 1, 1, 111, 222, 1, 0, 0, 5, 0, 0, 2, 0, 0, 0, 0)
remote.deliver(ENEMY_LANE, 11, enemy.ljust(2380, b'\0'))
remote.process()
assert remote.word(HORSE + 0 + 4 * 1836) == 1
assert remote.word(HORSE + 0 + 1836 + 20) == 100
assert remote.word(CLOCK + 44 + 12) == 0x100
assert remote.word(ENEMIES + 20 + 2380 + 44) == 100

song_event = values(2, 9, 0x51, 0, 1, 1, 0, 0x4000, 0, 0, 0, 0, 0, 0, 0)
source.cpu.mem_write(SONGS + 28, song_event)
source.write(SONGS + 12, 1)
source.call('relay_sync_publish')
history = source.outgoing(SONG_LANE)
remote.deliver(SONG_LANE, 11, history)
remote.process()
assert remote.word(SONGS + 20) == 1
source.deliver(SONG_LANE, 22, remote.outgoing(SONG_LANE))
source.process()
remote.deliver(SONG_LANE, 11, history)
remote.process()
assert remote.word(SONGS + 20) == 1, 'A repeated packet never replays a song'
late_joiner.deliver(SONG_LANE, 11, history)
late_joiner.process()
assert late_joiner.word(SONGS + 20) == 0, 'Late joiners skip songs emitted before joining'

for index in range(1, 17):
    source.cpu.mem_write(SONGS + 28 + (index % 16) * len(song_event), song_event)
source.write(SONGS + 12, 17)
source.call('relay_sync_publish')
source.cpu.mem_write(SONGS + 28 + len(song_event), song_event)
source.write(SONGS + 12, 18)
source.call('relay_sync_publish')
assert source.word(SONGS + 16) == 17, 'The oldest unacknowledged event cannot be overwritten'
remote.deliver(SONG_LANE, 11, source.outgoing(SONG_LANE))
remote.process()
assert remote.word(SONGS + 20) == 16, 'The receiver only acknowledges queued events'
source.deliver(SONG_LANE, 22, remote.outgoing(SONG_LANE))
source.process()
assert source.word(SONGS + 16) == 18, 'Acknowledgements release capacity for pending events'
remote.write(SONGS + 24, 16)
remote.deliver(SONG_LANE, 11, source.outgoing(SONG_LANE))
remote.process()
assert remote.word(SONGS + 20) == 18, 'Queued songs resume in order without duplicates'

remote.deliver(POSE_LANE, 0)
remote.process()
assert not remote.word(name_frame + 4)
assert not remote.word(HORSE + 0 + 4 * 1836)
assert not remote.word(CLOCK + 44)
assert not remote.word(ENEMIES + 20 + 2380)
print('ARM_MODRELAY_NAMES_EQUIPMENT_CLOCK_ENEMIES_RELIABLE_SONGS_AND_DEPARTURE_OK')

# Independent local consent in both directions, including a sender which
# was enabled before opting out (the relay retains its latest snapshot).
for sending in (0,1):
 for accepting in (0,1):
  a,b=Game(501,'A'),Game(502,'B')
  b.deliver(POSE_LANE,11,pose());b.process()
  a.request('sync.time',values(sending));b.request('sync.time',values(accepting))
  a.write(MAIN+4,1000);a.write(CLOCK+12,2,1,1,0x9000,0,1000,1,501)
  a.process()
  packet=a.outgoing(CLOCK_LANE)
  if not sending:assert packet in (b'',bytes(32)),'disabled sender publishes no clock data'
  b.cpu.mem_write(0x587964,struct.pack('<H',0x5000));b.deliver(CLOCK_LANE,11,packet);b.process()
  assert bool(b.word(CLOCK+44))==bool(sending and accepting),'both source and receiver must opt in'
  before=a.word(CLOCK_LANE+32);a.write(MAIN+4,2000);a.call('relay_sync_publish')
  if not sending:assert a.word(CLOCK_LANE+32)==before,'disabled source stops publishing time'
print('ARM_OOT_TIME_FOUR_SOURCE_RECEIVER_OPTION_COMBINATIONS_OK')

# No old reliable song data after a global or individual opt-out.
a=Game(601,'A')
a.cpu.mem_write(SONGS+28,song_event);a.write(SONGS+12,1);a.call('relay_sync_publish')
assert struct.unpack_from('<3I',a.outgoing(SONG_LANE))[2]==1
a.request('song.sun',values(0));a.process()
assert struct.unpack_from('<3I',a.outgoing(SONG_LANE))[2]==0,'unchecked song removed from pending wire history'
assert not any(a.outgoing(SONG_LANE)[36:]),'unchecked event bytes are removed from the fixed-size wire payload'
a.request('song.sun',values(1));a.process()
a.cpu.mem_write(SONGS+28+len(song_event),song_event);a.write(SONGS+12,2);a.call('relay_sync_publish')
assert struct.unpack_from('<3I',a.outgoing(SONG_LANE))[2]==1
a.request('sync.songs',values(0));a.process()
assert struct.unpack_from('<3I',a.outgoing(SONG_LANE))[2]==0,'global song opt-out cancels old history'
assert not any(a.outgoing(SONG_LANE)[36:]),'disabled song packet contains no event data'
print('ARM_OOT_SONG_GLOBAL_AND_PER_SONG_HISTORY_CANCELLED_OK')

for sending in (0,1):
 for accepting in (0,1):
  a,b=Game(701,'A'),Game(702,'B')
  b.deliver(POSE_LANE,11,pose());b.process()
  a.request('sync.enemies',values(sending));b.request('sync.enemies',values(accepting))
  a.cpu.mem_write(ENEMIES+20,enemy.ljust(2380,b'\0'));a.write(MAIN+4,1000);a.process()
  packet=a.outgoing(ENEMY_LANE)
  if not sending:assert packet==bytes(2380),'disabled sender cancels its enemy snapshot'
  b.deliver(ENEMY_LANE,11,packet);b.process()
  assert bool(b.word(ENEMIES+20+2380))==bool(sending and accepting),'both peers must enable enemy synchronization'
  before=a.word(ENEMY_LANE+32);a.write(MAIN+4,3000);a.call('relay_sync_publish')
  if not sending:assert a.word(ENEMY_LANE+32)==before,'disabled sender stops publishing enemies'
print('ARM_OOT_ENEMY_FOUR_SOURCE_RECEIVER_OPTION_COMBINATIONS_OK')
