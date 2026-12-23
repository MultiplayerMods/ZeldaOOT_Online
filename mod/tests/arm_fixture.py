"""Resolve the pinned OoT3D executable and its devkitARM-built patch."""

import json
import os
import sys
from pathlib import Path
from struct import unpack_from

ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT.parent
GAME = json.loads((PROJECT / 'game.json').read_text(encoding='utf-8'))
GAME_CODE = Path(os.environ.get('OOT3D_GAME_CODE', PROJECT / GAME['gameCode'])) / 'exefs/code.bin'
RELAY_CODE_ADDRESS = 0x678000
IMGUI_ADDRESS = 0x760000
# ModRelay as tools/build.py finds it: MODRELAY_SDK, else beside the repository or a parent.
SDK = Path(os.environ['MODRELAY_SDK']) if os.environ.get('MODRELAY_SDK') else next(
    p / 'ModRelay' for p in PROJECT.parents if (p / 'ModRelay/include/modrelay').is_dir())
sys.path.insert(0, str(SDK / 'backends/3ds'))
from patch import read_ips  # noqa: E402  (re-exported for the tests)


def key_hash(key):
    value = 2166136261
    for byte in key.encode():
        value = ((value ^ byte) * 16777619) & 0xffffffff
    return value


def load_relay(machine):
    machine.mem_write(RELAY_CODE_ADDRESS, (ROOT / 'build/relay.bin').read_bytes())


def map_patched_game(machine):
    code = GAME_CODE.read_bytes()
    header = (ROOT / 'dist/EU/Emulator/0004000000033600/exheader.bin').read_bytes()
    bss_size, = unpack_from('<I', header, 0x3c)
    machine.mem_map(0x100000, (len(code) + bss_size + 0xfff) & ~0xfff)
    machine.mem_write(0x100000, code)
    # ImGui's range also holds the C runtime the mod calls.
    imgui = ROOT / 'build/imgui.bin'
    if imgui.is_file() and imgui.stat().st_size:
        machine.mem_write(IMGUI_ADDRESS, imgui.read_bytes())
