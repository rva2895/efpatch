// hooktramp.cpp - the shared prologue-replay trampoline installer (see
// hooktramp.h). The instruction-length decoder and the installer were
// verified against battlegrounds_x2.lst; the refusal diagnostics go to the
// render-timing log via presentasync_log (the log file's owner).

#include "stdafx.h"

#include <Windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "hooktramp.h"
#include "presentasync.h"

namespace {

std::uint8_t* g_scratch = nullptr;
std::size_t g_scratchUsed = 0;

// Prologue instruction decoder. Validates that `stolen` bytes decode into
// complete instructions from the small opcode set the verified engine
// prologues use (pushes, register moves, stack adjustments, the SEH fs:
// pair). Returns false for anything else - most importantly control flow -
// so a stale length can never corrupt a hook.
std::size_t DecodePrologue(const std::uint8_t* bytes, std::size_t max_len) {
    std::size_t pos = 0;
    while (pos < max_len) {
        std::size_t i = pos;
        while (i < max_len && bytes[i] == 0x64) ++i;   // fs: prefix (SEH prologues)
        if (i >= max_len) return 0;
        const std::uint8_t op = bytes[i++];
        std::size_t len = 0;
        if (op >= 0x50 && op <= 0x57) len = 0;                       // push r32
        else if (op == 0x6A) len = 1;                                // push imm8
        else if (op == 0x68) len = 4;                                // push imm32
        else if (op == 0x3D) len = 4;                                // cmp eax, imm32
        else if (op == 0xA1 || op == 0xA3) len = 4;                  // mov eax/moffs
        else if (op >= 0xB8 && op <= 0xBF) len = 4;                  // mov r32, imm32
        else if (op == 0x81 || op == 0x83 || op == 0xC7
                 || (op >= 0x00 && op <= 0x05)
                 || (op >= 0x30 && op <= 0x3B)
                 || (op >= 0x84 && op <= 0x8B)) {                    // modrm forms
            if (i >= max_len) return 0;
            const std::uint8_t modrm = bytes[i++];
            const std::uint8_t mod = modrm >> 6;
            const std::uint8_t rm = modrm & 7;
            std::size_t tail = 0;
            if (op == 0x81) tail = 4;                                // imm32
            else if (op == 0x83) tail = 1;                           // imm8
            else if (op == 0xC7) tail = 4;                           // mov r/m, imm32
            if (mod != 3) {
                if (rm == 4) {                                       // SIB byte follows
                    if (i >= max_len) return 0;
                    const std::uint8_t sib = bytes[i++];
                    if (mod == 0 && (sib & 7) == 5) tail += 4;       // [scaled-index] base -1+disp32
                } else if (mod == 0 && rm == 5) {
                    tail += 4;                                       // [disp32]
                }
                if (mod == 1) tail += 1;                             // disp8
                else if (mod == 2) tail += 4;                        // disp32
            }
            // mod == 3: register form, no tail
            len = tail;
        } else if (op == 0xC1) {                                     // shift r/m, imm8
            if (i >= max_len) return 0;
            const std::uint8_t modrm = bytes[i++];
            const std::uint8_t mod = modrm >> 6;
            const std::uint8_t rm = modrm & 7;
            std::size_t tail = 1;                                    // imm8
            if (mod != 3) {
                if (rm == 4) {
                    if (i >= max_len) return 0;
                    const std::uint8_t sib = bytes[i++];
                    if (mod == 0 && (sib & 7) == 5) tail += 4;
                } else if (mod == 0 && rm == 5) {
                    tail += 4;                                       // [disp32]
                }
                if (mod == 1) tail += 1;                             // disp8
                else if (mod == 2) tail += 4;                        // disp32
            }
            len = tail;
        } else if (op == 0xFF) {                                     // group 5
            if (i >= max_len) return 0;
            const std::uint8_t modrm = bytes[i++];
            if (((modrm >> 3) & 7) != 2) return 0;                   // only call [r/m]:
                                                                     // absolute indirect,
                                                                     // safe to relocate;
                                                                     // jmp/inc/dec/push
                                                                     // forms are refused
            const std::uint8_t mod = modrm >> 6;
            const std::uint8_t rm = modrm & 7;
            std::size_t tail = 0;
            if (mod != 3) {
                if (rm == 4) {
                    if (i >= max_len) return 0;
                    const std::uint8_t sib = bytes[i++];
                    if (mod == 0 && (sib & 7) == 5) tail += 4;
                } else if (mod == 0 && rm == 5) {
                    tail += 4;                                       // [disp32]
                }
                if (mod == 1) tail += 1;                             // disp8
                else if (mod == 2) tail += 4;                        // disp32
            }
            len = tail;
        } else {
            return 0;   // unknown opcode in a prologue: refuse the hook
        }
        const std::size_t instr_len = (i - pos) + len;
        if (pos + instr_len > max_len) return 0;
        pos += instr_len;
    }
    return pos == max_len ? max_len : 0;
}

} // namespace

void* hooktramp_install(std::uintptr_t target, void* hook, std::size_t stolen) {
    if (!g_scratch) {
        // Fixed hint inside the exe's low 2 GB region keeps every rel32
        // jump encodable (the process is 32-bit); a hint also keeps the
        // block away from the module load area.
        g_scratch = static_cast<std::uint8_t*>(VirtualAlloc(
            reinterpret_cast<void*>(0x22000000), 0x10000,
            MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (!g_scratch)
            g_scratch = static_cast<std::uint8_t*>(VirtualAlloc(
                nullptr, 0x10000, MEM_COMMIT | MEM_RESERVE,
                PAGE_EXECUTE_READWRITE));
        if (!g_scratch) {
            presentasync_log("[RT] VirtualAlloc for trampolines failed, hooks disabled\r\n");
            return nullptr;
        }
    }
    const std::uint8_t* prologue = reinterpret_cast<const std::uint8_t*>(target);
    // The entry patch is a 5-byte E9 - stolen MUST be >= 5, or the patch
    // overruns the stolen region into the first byte of the NEXT instruction
    // (the stolen>5 NOP fixup below does not cover it, and the trampoline's
    // jmp-back lands on the corrupted byte). Refuse instead.
    if (stolen < 5) {
        char line[128]{};
        std::snprintf(line, sizeof(line),
                      "[RT] refusing trampoline at %08X: stolen %zu < 5-byte jmp\r\n",
                      static_cast<unsigned>(target), stolen);
        presentasync_log(line);
        return nullptr;
    }
    if (DecodePrologue(prologue, stolen) != stolen) {
        char line[160]{};
        if (prologue[0] == 0xE9) {
            // already hooked with a relative jump by another patch (efpatch's
            // own modules run first) - name the jump target so the collision
            // is self-explaining in the log
            const std::int32_t rel = *reinterpret_cast<const std::int32_t*>(prologue + 1);
            std::snprintf(line, sizeof(line),
                          "[RT] refusing trampoline at %08X: pre-hooked (E9 -> %08X)\r\n",
                          static_cast<unsigned>(target),
                          static_cast<unsigned>(target + 5 + rel));
        } else {
            std::snprintf(line, sizeof(line),
                          "[RT] refusing trampoline at %08X: prologue does not decode into %u bytes\r\n",
                          static_cast<unsigned>(target), static_cast<unsigned>(stolen));
        }
        presentasync_log(line);
        return nullptr;
    }
    std::uint8_t* code = g_scratch + g_scratchUsed;
    g_scratchUsed += stolen + 5;
    const std::intptr_t backRel = static_cast<std::intptr_t>(target + stolen)
        - static_cast<std::intptr_t>(reinterpret_cast<std::uintptr_t>(code) + stolen + 5);
    const std::intptr_t hookRel = static_cast<std::intptr_t>(
        reinterpret_cast<std::uintptr_t>(hook) - (target + 5));
    if (backRel < -0x7FFFFFFF || backRel > 0x7FFFFFFF
        || hookRel < -0x7FFFFFFF || hookRel > 0x7FFFFFFF) {
        char line[128]{};
        std::snprintf(line, sizeof(line),
                      "[RT] refusing trampoline at %08X: rel32 jump out of range\r\n",
                      static_cast<unsigned>(target));
        presentasync_log(line);
        return nullptr;
    }
    std::memcpy(code, prologue, stolen);
    // jump back into the original body after the stolen bytes
    code[stolen] = 0xE9;
    std::memcpy(code + stolen + 1, &backRel, 4);
    // entry -> hook, remainder of the stolen range NOPed
    const std::uint8_t patch[5] = {
        0xE9,
        static_cast<std::uint8_t>(hookRel),
        static_cast<std::uint8_t>(hookRel >> 8),
        static_cast<std::uint8_t>(hookRel >> 16),
        static_cast<std::uint8_t>(hookRel >> 24),
    };
    WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(target), patch, 5, NULL);
    if (stolen > 5)
        writeNops(static_cast<DWORD>(target + 5), stolen - 5);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(target), stolen);
    return code;
}
