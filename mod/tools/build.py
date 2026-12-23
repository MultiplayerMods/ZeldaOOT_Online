"""Build IPS patches for Citra and Luma3DS from the pinned OoT3D executable."""
import argparse
import hashlib
import json
import re
import shutil
from pathlib import Path
import struct
import subprocess
import os
import sys

ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT.parent


def find_sdk():
    """ModRelay: MODRELAY_SDK, else a ModRelay folder beside this repository or one of its parents."""
    if os.environ.get('MODRELAY_SDK'):
        return Path(os.environ['MODRELAY_SDK'])
    for parent in PROJECT.parents:
        if (parent / 'ModRelay/include/modrelay').is_dir():
            return parent / 'ModRelay'
    raise SystemExit('ModRelay introuvable : clonez-le a cote de ce depot ou indiquez-le dans MODRELAY_SDK.')


SDK = find_sdk()
COMMON = PROJECT / 'Common'  # engine code shared with Majora's Mask 3D (git submodule)
if not (COMMON / 'include').is_dir():
    raise SystemExit('Common est vide : lancez git submodule update --init.')
sys.path.insert(0, str(SDK / 'backends/3ds'))
from patch import apply_ips, arm_branch, blob_records, encode_ips
from exheader import allow_service, configure_luma, fingerprint
from imgui_build import compile_imgui, linker_sections
sys.path.insert(0, str(SDK / 'tools'))
from embed_profile import profile_blob
from contract_keys import KEYS
from licenses import copy_licenses
sys.path.insert(0, str(SDK / 'backends/recomp'))
from modrelay_recomp.ctr import make_patch as make_recomp_patch

PROFILE_ADDRESS = 0x6f0000

GAME = json.loads((PROJECT / 'game.json').read_text(encoding='utf-8'))
MOD_ID = json.loads((PROJECT / 'mod.json').read_text(encoding='utf-8-sig'))['id']
SOURCE_SHA256 = GAME['sourceSha256']
CAVE_OFFSET = 0x3c99b0
CAVE_ADDRESS = 0x4c99b0
CAVE_SIZE = 0x650
GAME_HOOK_ADDRESS = 0x4523b0
GAME_HOOK_OFFSET = GAME_HOOK_ADDRESS - 0x100000
PAYLOAD_ADDRESS = 0x5d0000
PAYLOAD_LIMIT = 0x10000
RELAY_CODE_ADDRESS = 0x678000
RELAY_CODE_LIMIT = 0x64000
RELAY_STATE_START = 0x6dc000
RELAY_STATE_END = 0x6e8000
BSS_EXTENSION = 0x190000
# ImGui with the game's Hub: its code, its data, then its zone (imgui_overlay.c).
IMGUI_ADDRESS = 0x760000
# The chat follows (src/hub.h: OOT_CHAT_ADDRESS).
IMGUI_LIMIT = 0xba000
IMGUI_ZONE_END = 0x900000
NATIVE_BSS_END = 0x750000


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--devkitarm', default='C:/devkitPro/devkitARM')
    parser.add_argument('--game-code', type=Path, default=PROJECT / GAME['gameCode'])
    parser.add_argument('--platform', choices=('citra', 'luma'), default='citra')
    # --dist holds Emulator/Luma3DS/Recomp, --build the intermediate files.
    game_version = json.loads((PROJECT / 'mod.json').read_text(encoding='utf-8-sig'))['gameVersion']
    parser.add_argument('--dist', type=Path, default=ROOT / 'dist' / game_version)
    parser.add_argument('--build', type=Path, default=ROOT / 'build')
    args = parser.parse_args()
    luma = args.platform == 'luma'
    code = (args.game_code / 'exefs/code.bin').read_bytes()
    header = (args.game_code / 'exheader.bin').read_bytes()
    if hashlib.sha256(code).hexdigest() != SOURCE_SHA256:
        raise SystemExit('Executable different du dump valide. Aucun patch produit.')
    if struct.unpack_from('<Q', header, 0x200)[0] != int(GAME['titleId'],16):
        raise SystemExit('ExHeader incompatible : version EUR attendue.')
    if code[:4] != bytes.fromhex('080000eb') or any(code[CAVE_OFFSET:CAVE_OFFSET+CAVE_SIZE]):
        raise SystemExit('Point entree ou espace injection incompatible.')
    if code[GAME_HOOK_OFFSET-4:GAME_HOOK_OFFSET+4] != bytes.fromhex('f0412de90070a0e1'):
        raise SystemExit('Prologue Play_Update incompatible.')
    guards={0x2d84c4:bytes.fromhex('f04f2de90060a0e1'),
            0x35e240:bytes.fromhex('f0432de9'),0x19262c:bytes.fromhex('f0472de9'),
            0x3255f0:bytes.fromhex('f0472de9'),
            0x4a31e0:bytes.fromhex('f0412de9'),0x374428:bytes.fromhex('0010a0e3'),
            0x2d644c:bytes.fromhex('f0412de9'),
            0x251d48:bytes.fromhex('713704eb'),0x2dd90c:bytes.fromhex('a701d5e5')}
    song_hooks={0x194824:('song_darunia_hook',0xe92d4ff0), 0x1c5338:('song_malon_hook',0xe92d4070), 0x217fb8:('song_skullkid_hook',0xe92d4ff0), 0x196354:('song_mido_hook',0xe92d41f0), 0x473ef8:('song_message_hook',0xe92d4ff0), 0x10fbd0:('song_sun_hook',0xe92d4010), 0x3e339c:('song_gossip_hook',0xe92d4070), 0x274acc:('song_tag_hook',0xe92d4ff0), 0x288e3c:('song_tag_switch_hook',0xe92d4ff0), 0x36d10c:('song_block_hook',0xe92d4070), 0x3738d0:('song_spawn_hook',0xe92d4fff)}
    horse_hooks={0x14a5a8:('horse_update_hook',0xe92d4ff0),0x1d97f8:('horse_destroy_hook',0xe92d4070)}
    distance_hooks={0x461a18:('mod_distance_actor_hook',0xed941a3f),0x31d150:('mod_distance_submodel_hook',0xedd10a3f),0x471c58:('mod_distance_projection_hook',0xedd42a06),0x471cd0:('mod_distance_projection_alt_hook',0xedd42a06)}
    # The touch buttons I and II's getters (pressed, pressed, held, held): ZL and ZR as well.
    item_hooks={0x349504:('oot_item_i_pressed',0xe59f0004),0x3494f4:('oot_item_ii_pressed',0xe59f0004),
                0x2c3960:('oot_item_i_held',0xe59f0004),0x2c3950:('oot_item_ii_held',0xe59f0004)}
    native_hooks={**song_hooks,**horse_hooks,**distance_hooks,**item_hooks}
    # The Visions menu patch makes the movie worker yield between polls. Only
    # the emulator build needs it. The console keeps the native loop.
    if not luma:
        native_hooks[0x494c00]=('movie_wait_hook',0xe320f000)
    title_calls={0x481498:('oot_title_load_atlas',0xebf9ff85),
                 0x43380c:('oot_title_layout',0xebfb1882),
                 0x433738:('oot_title_cursor_hook',0xeb00465a),
                 0x416128:('oot_reserve_native_heap',0xeb000105),
                 0x416b48:('oot_keep_network_scheduler',0xeb001401),
                 0x4812e4:('oot_save_atlas_hook',0xebf9fff2),
                 0x425298:('oot_save_menu_update',0xeb00500a),
                 0x41c010:('oot_title_apt_hook',0xe12fff31)}
    # The frame end's call running its command list, for ImGui on the bottom screen.
    title_calls[0x3fd37c]=('oot_frame_hook',0xebfc4bb8)
    # The touch update's read, so a touch on ImGui does not reach the game.
    title_calls[0x4289fc]=('oot_touch_hook',0xeb0038ad)
    # The pad read, so the game does not move while ImGui holds the pad.
    title_calls[0x41a8c8]=('oot_pad_hook',0xeb002287)
    native_hooks.update({0x42fe54:('oot_title_input_hook',0xe596000c),
                         0x2ee468:('oot_title_clear_hook',0xe92d41f0),
                         0x301f34:('oot_close_application_hook',0xe92d40f7)})
    guards.update({a:struct.pack('<I',v[1]) for a,v in title_calls.items()})
    guards.update({a:struct.pack('<I',v[1]) for a,v in native_hooks.items()})
    assert code[0x488858-0x100000:0x48885c-0x100000]==bytes.fromhex('bc17d0e1')
    for address,expected in guards.items():
        if code[address-0x100000:address-0x100000+len(expected)]!=expected:
            raise SystemExit(f'Prologue incompatible : {address:#x}')
    build = args.build / ('luma' if luma else '')
    metadata = args.dist / ('Luma3DS' if luma else 'Emulator')
    dist = metadata / ('luma/titles' if luma else '') / GAME['titleId'].upper()
    build.mkdir(parents=True, exist_ok=True)
    dist.mkdir(parents=True, exist_ok=True)
    # Check immutable executable text before original_init; exclude patched words.
    text_size=struct.unpack_from('<I',header,0x18)[0]
    assert text_size==0x3c99a8 and text_size%4==0
    patched_words={0, GAME_HOOK_OFFSET, 0x2d84c8-0x100000}
    patched_words.update(a-0x100000 for a in guards if a!=0x2d84c4)
    ranges=[];start=4
    for offset in sorted(patched_words-{0}):
        if start<offset:ranges.append((start,offset))
        start=offset+4
    if start<text_size:ranges.append((start,text_size))
    rom_hash=fingerprint(word for begin,end in ranges for (word,) in struct.iter_unpack('<I',code[begin:end]))
    (build/'rom_fingerprint.h').write_text(
        '#define ROM_FINGERPRINT 0x%08xu\n'%rom_hash+
        '#define CONFIG_ID 0x%08xu\n'%fingerprint(MOD_ID.encode())+
        '#define COMPATIBILITY_KEY 0x%08xu\n'%fingerprint(KEYS['MR_GAME_COMPATIBLE_KEY'].encode())+
        'static const uint32_t rom_ranges[][2] __attribute__((section(".text.bootstrap.ranges")))={\n'+
        ''.join('{0x%xu,0x%xu},\n'%(0x100000+a,0x100000+b) for a,b in ranges)+'};\n',encoding='utf-8')
    tool_dir = Path(args.devkitarm) / 'bin'
    def tool(name):
        path = tool_dir / ('arm-none-eabi-' + name + '.exe')
        if not path.is_file():
            raise SystemExit(f'Outil introuvable : {path}')
        return str(path)
    flags = ['-I'+str(build), '-I'+str(SDK/'include'), '-I'+str(COMMON/'include'), '-march=armv6k', '-marm', '-mfloat-abi=soft', '-ffreestanding',
             '-fno-builtin', '-fno-stack-protector', '-fno-unwind-tables',
             '-fno-asynchronous-unwind-tables', '-ffunction-sections', '-fdata-sections',
             '-Os', '-g', '-Wall', '-Wextra', '-Werror']
    libctru = Path(args.devkitarm).parent / 'libctru'
    flags += ['-I' + str(libctru / 'include'), '-Wa,-I' + str(SDK / 'assets')]
    if luma:
        flags.append('-DOOT_LUMA')
    # The transport carries the chat (modrelay/chat.h), in every object.
    defines = ['MODRELAY_CHAT=1']
    flags += ['-D' + define for define in defines]
    relay_objects = []
    for source in (ROOT/'src/connection.c', SDK/'src/transport.c', SDK/'src/link.c', SDK/'backends/3ds/native.c',
                   SDK/'backends/3ds/link_thread.c', SDK/'backends/3ds/storage.c', SDK/'src/settings.c',
                   SDK/'backends/3ds/nickname.c', ROOT/'src/item_buttons.c'):
        obj = build / (source.stem + '.o')
        subprocess.run([tool('gcc'), *flags, '-c', str(source), '-o', str(obj)], check=True)
        relay_objects.append(str(obj))
    for source in ('relay_sync', 'relay_config'):
        obj = build / f'{source}.o'
        subprocess.run([tool('gcc'), *flags, '-c', str(ROOT / 'src' / f'{source}.c'),
                        '-o', str(obj)], check=True)
        relay_objects.append(str(obj))
    # ImGui and the C library it needs get a range of their own.
    imgui_objects = [*compile_imgui(args.devkitarm, build,
                                    sources={'oot_hub_style': COMMON / 'hub/hub_style.cpp', 'oot_hub_style_c': COMMON / 'hub/hub_style_c.cpp'},
                                    includes=[ROOT / 'src', COMMON / 'include', COMMON / 'hub'], defines=defines),
                     str(ROOT / 'src/imgui_overlay.c')]
    linker_script = (ROOT / 'linker.ld').read_text(encoding='utf-8')
    linker_script = linker_script.replace('MEMORY {\n', 'MEMORY {\n    imgui (rwx) : ORIGIN = 0x%08x, LENGTH = 0x%x\n'
                                          % (IMGUI_ADDRESS, IMGUI_LIMIT), 1)
    linker_script = linker_script.replace('    .text :', linker_sections('imgui') + '    .text :', 1)
    (build / 'linker.ld').write_text(linker_script, encoding='utf-8')
    elf = build / 'mod.elf'
    subprocess.run([tool('gcc'), *flags, '-nostdlib', '-nostartfiles',
                    '-Wl,--build-id=none', '-Wl,--gc-sections',
                    # ImGui's range holds its code and its data together.
                    '-Wl,--no-warn-rwx-segments',
                    '-Wl,-T,' + str(build / 'linker.ld'),
                    '-Wl,-Map,' + str(build / 'mod.map'),
                    str(ROOT / 'src/bootstrap.S'), *([str(SDK / 'backends/3ds/luma.S')] if luma else []), str(ROOT/'src/game_version.c'), str(SDK / 'backends/3ds/startup.c'), str(ROOT/'src/horse.c'), str(ROOT/'src/horse_hooks.S'), str(ROOT/'src/songs.S'), str(ROOT/'src/song_sync.c'), str(ROOT / 'src/main.c'), str(ROOT / 'src/visual.c'), str(ROOT/'src/nameplates.c'), str(ROOT/'src/nameplates.S'), str(SDK/'assets/nameplate_font.S'), str(ROOT/'src/draw_distance.c'),
                    str(ROOT / 'src/freecam.c'), str(ROOT / 'src/freecam_input.c'), *([] if luma else [str(ROOT / 'src/movie_wait.S')]),
                    str(ROOT / 'src/sprint.c'), str(ROOT / 'src/enemies.c'), str(ROOT / 'src/time_sync.c'), str(ROOT / 'src/enemy_death_ordinary.c'),
                    str(ROOT / 'src/enemy_death_extra.c'), str(ROOT / 'src/enemy_death_boss.c'),
                      str(ROOT / 'src/enemy_death_volvagia.c'), str(ROOT / 'src/enemy_death_twinrova.c'),
                      str(ROOT / 'src/enemy_death_ganon.c'), str(ROOT / 'src/enemy_death_bongo.c'),
                      str(ROOT / 'src/enemy_death_barinade.c'),
                      str(ROOT/'src/connection_hooks.S'), *relay_objects, str(SDK / 'backends/3ds/memory.c'), str(SDK / 'src/words.c'),
                      str(SDK / 'backends/3ds/profile.c'),
                    *imgui_objects, str(libctru/'lib/libctru.a'), '-Wl,--start-group', '-lgcc', '-lc', '-lm', '-Wl,--end-group',
                    '-o', str(elf)], cwd=ROOT, check=True)
    subprocess.run([tool('objcopy'), '-O', 'binary', '-j', '.bootstrap', str(elf), str(build/'bootstrap.bin')], check=True)
    subprocess.run([tool('objcopy'), '-O', 'binary', '-j', '.text', str(elf), str(build/'payload.bin')], check=True)
    subprocess.run([tool('objcopy'), '-O', 'binary', '-j', '.modrelay', str(elf), str(build/'relay.bin')], check=True)
    subprocess.run([tool('objcopy'), '-O', 'binary', '-j', '.imgui', '-j', '.imgui_data', str(elf), str(build/'imgui.bin')],
                   check=True)
    imgui_code = (build / 'imgui.bin').read_bytes()
    if not imgui_code or len(imgui_code) > IMGUI_LIMIT:
        raise SystemExit('ImGui absent ou trop grand pour sa reserve.')
    bootstrap=(build/'bootstrap.bin').read_bytes()
    payload = (build / 'payload.bin').read_bytes()
    relay = (build / 'relay.bin').read_bytes()
    if not 0 < len(relay) <= RELAY_CODE_LIMIT:
        raise SystemExit('ModRelay exceeds its ARM code reserve')
    if not 0<len(bootstrap)<=CAVE_SIZE or not 0<len(payload)<=PAYLOAD_LIMIT:
        raise SystemExit('Module trop grand pour la reserve de code.')
    branch = arm_branch(0x100000, CAVE_ADDRESS)
    symbols = subprocess.check_output([tool('nm'), '-n', str(elf)], text=True)
    def symbol(name):
        return next(int(line.split()[0],16) for line in symbols.splitlines() if line.split()[-1:]==[name])
    def branch_to(source,target,link=False):
        return arm_branch(source,target,link=link)
    records = [(0,branch),(GAME_HOOK_OFFSET,branch_to(GAME_HOOK_ADDRESS,symbol('mod_game_hook'))),
        (0x2d84c8-0x100000,branch_to(0x2d84c8,symbol('mod_camera_hook'))),
        (0x35e240-0x100000,branch_to(0x35e240,symbol('mod_draw_hook'))),
        (0x19262c-0x100000,branch_to(0x19262c,symbol('mod_destroy_hook'))),
        (0x3255f0-0x100000,branch_to(0x3255f0,symbol('mod_native_override_hook'))),
        (0x4a31e0-0x100000,branch_to(0x4a31e0,symbol('mod_actor_init_hook'))),
        (0x374428-0x100000,branch_to(0x374428,symbol('mod_actor_kill_hook'))),
        (0x2d644c-0x100000,branch_to(0x2d644c,symbol('mod_actor_destroy_hook'))),
        (0x251d48-0x100000,branch_to(0x251d48,symbol('mod_sprint_velocity_hook'),True)),
        (0x2dd90c-0x100000,branch_to(0x2dd90c,symbol('mod_sprint_animation_hook'))),
        (CAVE_OFFSET,bootstrap)]
    records.extend(blob_records(PAYLOAD_ADDRESS, payload))
    records.extend(blob_records(RELAY_CODE_ADDRESS, relay))
    records.extend(blob_records(IMGUI_ADDRESS, imgui_code))
    records.extend((a-0x100000,branch_to(a,symbol(v[0]))) for a,v in native_hooks.items())
    records.extend((a-0x100000,branch_to(a,symbol(v[0]),True)) for a,v in title_calls.items())
    profile = profile_blob(PROJECT / 'mod.json')
    records.extend(blob_records(PROFILE_ADDRESS, profile))
    patch = encode_ips(records)
    (dist/'code.ips').write_bytes(patch)
    extended_header=bytearray(header)
    # Citra applies IPS after extending the code vector by BSS pages. Executable
    # payload, shared state, clone state and worker stack occupy disjoint ranges.
    original_bss = struct.unpack_from('<I', header, 0x3c)[0]
    struct.pack_into('<I', extended_header, 0x3c, original_bss + BSS_EXTENSION)
    # ImGui's range and zone follow, up to IMGUI_ZONE_END.
    struct.pack_into('<I', extended_header, 0x3c, IMGUI_ZONE_END - len(code) - 0x100000)
    # Check the code, bus and scratch reserves fit the mapped guest range.
    original_end = len(code) + 0x100000 + original_bss
    assert original_end == 0x5c73e8
    assert RELAY_CODE_ADDRESS + RELAY_CODE_LIMIT <= RELAY_STATE_START
    assert RELAY_STATE_END <= PROFILE_ADDRESS
    assert PROFILE_ADDRESS + len(profile) <= 0x710000
    assert 0x750000 <= original_end + BSS_EXTENSION
    assert NATIVE_BSS_END <= IMGUI_ADDRESS
    # Add the one service needed for the C-stick, preserving the title and all
    # existing access entries. No upstream ExHeader or custom SVC is installed.
    allow_service(extended_header, 'ir:rst')
    assert len(extended_header)==len(header)
    assert extended_header[0x200:0x208]==header[0x200:0x208] # retain EUR title ID
    if luma:
        data_address, data_end, address_limit = configure_luma(
            extended_header, max(offset + len(data) for offset, data in records))
        # The file-backed data now runs through ImGui's image; its zone stays BSS.
        assert IMGUI_ADDRESS < data_end <= IMGUI_ADDRESS + IMGUI_LIMIT
        assert data_address < PAYLOAD_ADDRESS and IMGUI_ZONE_END <= address_limit
    else:
        assert extended_header[0x370:0x3e0] == header[0x370:0x3e0]

    (dist/'exheader.bin').write_bytes(extended_header)
    # Independently re-read the IPS and verify only the requested byte ranges change.
    patched, decoded = apply_ips(code, patch)
    assert decoded == records
    expected=bytearray(code)
    for offset,data in records:
        if offset<len(code): expected[offset:offset+len(data)]=data
    assert patched[:len(code)]==expected
    assert sum(a!=b for a,b in zip(expected,code))<=len(bootstrap)+40+4*(len(native_hooks)+len(title_calls))
    disassembly = subprocess.check_output([tool('objdump'), '-d', str(elf)], text=True)
    (build/'mod.disasm.txt').write_text(disassembly, encoding='utf-8')
    manifest = dict(platform=args.platform, mod_version=GAME['version'], title_id=GAME['titleId'], source_sha256=SOURCE_SHA256,
                    runtime_text_fingerprint=hex(rom_hash), runtime_text_size=hex(text_size),
                    payload_address=hex(PAYLOAD_ADDRESS), payload_size=len(payload),bootstrap_size=len(bootstrap),
                    relay_code_address=hex(RELAY_CODE_ADDRESS), relay_code_size=len(relay),
                    game_hook_address=hex(GAME_HOOK_ADDRESS),
                    draw_distance_bus_address='0x5e6300',draw_distance_hooks={hex(a):v[0] for a,v in distance_hooks.items()},
                    nameplate_bus_address='0x655000',nameplate_states_address='0x652000',
                    horse_bus_address='0x628000',horse_states_address='0x630000',
                    horse_hooks={hex(a):v[0] for a,v in horse_hooks.items()},
                    song_bus_address='0x5e7400',song_state_address='0x5e8000',
                    song_hooks={hex(a):v[0] for a,v in song_hooks.items()},
                    sprint_velocity_hook='0x251d48',sprint_animation_hook='0x2dd90c',
                    camera_hook_address='0x2d84c8',freecam_upstream='47d2cf74185438ae0360ec13ab1f7c00f26388ce',
                    protocol_version=int(re.search(r'#define OOT_RELAY_PROTOCOL (\d+)u',(ROOT/'src/game_data/relay_sync.h').read_text()).group(1)),
                    patch_sha256=hashlib.sha256(patch).hexdigest(),
                    exheader_sha256=hashlib.sha256(extended_header).hexdigest(),
                    checks=['Runtime executable fingerprint before native initialization', 'Source hash and entry instruction', 'Empty code cave',
                            'Linker size and writable section guards', 'IPS round-trip and unchanged source ranges'])
    (metadata/'manifest.json').write_text(json.dumps(manifest, indent=2)+'\n', encoding='utf-8')
    # libctru is linked in, the nameplate atlas is baked from Manrope and the
    # free camera is adapted from OoT3D_Standalone_Free_Cam (see its notice).
    licenses = ['libctru-zlib.txt', 'Manrope-OFL-1.1.txt',
                str(ROOT / 'third_party/freecam/NOTICE.md') + '=OoT3D-Free-Cam-NOTICE.md']
    licenses.append('DearImGui-MIT.txt')
    copy_licenses(metadata / 'licenses', licenses)
    if not luma:
        # Recompiled games apply the emulator patch, described for the recompiler.
        profile = json.loads((PROJECT / 'mod.json').read_text(encoding='utf-8-sig'))
        recomp = args.dist / 'Recomp'
        make_recomp_patch(recomp / GAME['titleId'].upper(), code_ips=dist / 'code.ips',
                          exheader=dist / 'exheader.bin', code_sha256=SOURCE_SHA256,
                          mod=dict(name=profile['title'], id=MOD_ID, version=GAME['version']),
                          title_id=GAME['titleId'], game_version=profile.get('gameVersion'), elf=elf)
        copy_licenses(recomp / 'licenses', licenses)
    if luma:
        shutil.copyfile(ROOT/'INSTALL-Luma3DS.md', metadata/'INSTALL.md')
    print(f'OK: {dist / "code.ips"} ({len(payload)} octets de module)')


if __name__ == '__main__':
    main()
