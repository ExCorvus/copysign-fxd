// llvm.copysign.fxd (function xbox door): llvm.copysign written the way Windows' DXIL says it.
//
// Every float form in one pass: half (f16), float (f32), double (f64), vectors of each (v2f32, v4f16 ...), and
// LLVM's f8 spelling (ExCorvus's side project). Each call is written with DXIL's own operations: the bits of the
// first value without their sign bit, joined with the sign bit of the second value (bitcast, and, or), in the whole
// number of the same width (i16, i32, i64, i8; a vector of it for a vector). That is copysign as IEEE 754 defines
// it, bit for bit, including signed zeros, infinities and NaNs with their payloads. A call whose answer nobody takes
// is left out (copysign has no other effect). The f32 lines are the same lines as the first writer's.
//
// It works on a module in LLVM's text form, the form Microsoft's disassembler prints (IDxcCompiler::Disassemble)
// and Microsoft's assembler reads (IDxcAssembler::AssembleToContainer). It needs nothing but the text.
//
// Written for whiwhi's door (ExCorvus, 2026-12-04: "we need to create a new llvm.copysign function for our door,
// right?... can we call it llvm.copysign.fxd (function xbox door)?").

#pragma once

#include <string>

namespace door
{
struct CopysignFxd
{
    // f32 calls written with DXIL's own operations (the first writer's own count, same meaning).
    unsigned written = 0;
    // Calls still carrying @llvm.copysign.* after the pass; their lines are listed one per line.
    unsigned not_yet = 0;
    std::string not_yet_lines;
    // Whether the declaration of llvm.copysign.f32 was taken out (once no call of it is left).
    bool declaration_removed = false;

    // The other forms, counted separately so the f32 fields keep their meaning.
    unsigned half_written = 0;
    unsigned double_written = 0;
    unsigned f8_written = 0;
    unsigned vector_written = 0;
    // Calls whose answer nobody takes, left out.
    unsigned unused_removed = 0;
    bool half_declaration_removed = false;
    bool double_declaration_removed = false;
    bool f8_declaration_removed = false;
    // Every llvm.copysign declaration taken out, of any form.
    unsigned declarations_removed = 0;
};

// Writes every llvm.copysign call in the module's text. The public function name and signature are unchanged.
CopysignFxd llvm_copysign_fxd(std::string &module_text);
} // namespace door
