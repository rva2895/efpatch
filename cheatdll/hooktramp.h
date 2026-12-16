#pragma once

// Shared prologue-replay trampoline installer. Copies the first `stolen`
// bytes of the target function into executable scratch, patches the entry
// with a rel32 jmp to `hook`, and returns the scratch address that replays
// the original prologue and falls through into the original body. The
// scratch block is allocated once (fixed hint inside the exe's low 2 GB
// region keeps every rel32 jump encodable in the 32-bit process).
//
// `stolen` is re-checked at runtime with a small instruction-length decoder
// against the opcode set the verified engine prologues use; anything else -
// most importantly control flow, or an entry already patched with an E9 by
// another module - is refused (returns nullptr). Used by the rendertiming
// measurement hooks and the presentasync feature hooks alike.
void* hooktramp_install(std::uintptr_t target, void* hook, std::size_t stolen);
