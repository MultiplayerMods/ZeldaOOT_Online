#include <modrelay/native.h>
#include "game_data/relay_config_address.h"
#include "rom_fingerprint.h"
#define STARTUP __attribute__((section(".text.bootstrap.guard")))

/* Before any native call: detect accidental version/mod mismatches by hashing
 * original executable instructions, excluding only explicitly patched words.
 * This is a compatibility check, not protection against malicious tampering. */
STARTUP int mod_check_rom(void) {
    return mr_3ds_fingerprint(rom_ranges,sizeof(rom_ranges)/sizeof(rom_ranges[0]))==ROM_FINGERPRINT;
}
STARTUP __attribute__((noreturn)) void mod_reject_rom(void) {
    /* No native calls: the Hub only reads the "incompatible" diagnostic. */
    mr_3ds_reject_game(RELAY_CONFIG_ADDRESS,CONFIG_ID,COMPATIBILITY_KEY);
    for(;;) {
        register uint32_t lo __asm__("r0")=16000000u;
        register uint32_t hi __asm__("r1")=0;
        __asm__ volatile("svc 0x0a" : "+r"(lo), "+r"(hi) :: "r2", "r3", "r12", "lr", "cc", "memory");
    }
}
