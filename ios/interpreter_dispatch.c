/* Interpreter-only dispatch tables for the iOS build.
 *
 * src/gen/ is derived from the player's ROM and is never committed, so CI
 * cannot link recompiled code. The previous CI build used
 * SNESRECOMP_SETUP_HOST, whose SnesInit() refuses to boot a guest at all --
 * on iOS that was a black screen, because the desktop Generate & rebuild
 * wizard it points at does not exist there.
 *
 * This build instead links empty dispatch tables WITHOUT defining
 * SNESRECOMP_SETUP_HOST, so SnesInit() boots and every guest instruction
 * runs on the interpreter tier. That is the same tier that already ran
 * 99.9869% of S-CPU cycles in the local generated build (only 4 AOT roots
 * existed), so this is the playable path, not a stub: the ROM the player
 * imports is executed for real, just without the handful of AOT variants.
 * A private build with src/gen/ present (KI_INTERPRETER_ONLY=OFF) links
 * the generated code instead.
 */
#include <string.h>

#include "cpu_state.h"
#include "program_module.h"
#include "snesrecomp_rom_identity.h" /* generated from rom_identity.txt */

/* Zero known function boundaries: every dispatch lookup misses and the
 * interpreter tier executes the instruction. One sentinel row keeps each
 * array non-empty, mirroring what the emitter writes for an empty game. */
const DispatchEntry g_dispatch_table[] = {
    { 0xFFFFFFFFu, { NULL, NULL, NULL, NULL }, 0 },
};
const unsigned g_dispatch_table_count = 0u;

const AotResumeEntry g_aot_resume_table[] = {
    { 0xFFFFFFFFu, 0, NULL },
};
const unsigned g_aot_resume_count = 0u;

const RamRoutineGuard g_ram_routine_guards[] = {
    { 0xFFFFFFFFu, 0u, 0u },
};
const unsigned g_ram_routine_guard_count =
    (unsigned)(sizeof(g_ram_routine_guards) / sizeof(g_ram_routine_guards[0]));

static SnesProgramModule g_interpreter_module;

static int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

SNES_PROGRAM_MODULE_CONSTRUCTOR(ki_register_interpreter_module) {
    g_interpreter_module.id = "main";
    g_interpreter_module.symbol_prefix = "";
    g_interpreter_module.dispatch = g_dispatch_table;
    g_interpreter_module.dispatch_count = g_dispatch_table_count;
    g_interpreter_module.guards = g_ram_routine_guards;
    g_interpreter_module.guard_count = g_ram_routine_guard_count;
    g_interpreter_module.resumes = g_aot_resume_table;
    g_interpreter_module.resume_count = g_aot_resume_count;
    g_interpreter_module.rom_size = 4194304u;
    const char *hex = SNESRECOMP_ROM_EXPECTED_SHA256;
    if (hex && strlen(hex) == 64) {
        for (int i = 0; i < 32; i++) {
            int hi = hex_value(hex[i * 2]);
            int lo = hex_value(hex[i * 2 + 1]);
            if (hi < 0 || lo < 0) break;
            g_interpreter_module.rom_sha256[i] = (uint8_t)((hi << 4) | lo);
        }
    }
    snes_program_module_register(&g_interpreter_module);
}
