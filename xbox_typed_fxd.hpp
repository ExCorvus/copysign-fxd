// xbox_typed_fxd (function xbox door): the program's typed load, xbox.TypedLoad.i32, written with DXIL's own raw buffer
// load on the view the program hands it.
//
// xbox.TypedLoad.i32(i32 138, %dx.types.Handle view, i32 offset, i32 format) gives DXIL's %dx.types.ResRet.i32, the
// shape of DXIL's bufferLoad: a load from a raw view at a byte offset, converted from the format its last operand
// names. The program calls it twice, in one shader of the ray-tracing builder, on a raw view (DXIL's kind 11, u0) that
// the shader's root signature hands over through a descriptor table, always with the format 65, and reads only the
// result's first value.
// 65 is AMD's buffer format in GCN's numbers, the data format in bits 0-3 and the number format in bits 4-6 (AMD's
// public LLVM backend, SIDefines.h: DFMT_8 = 1, NFMT_UINT = 4, NFMT_SHIFT = 4): data format 8 with number format UINT,
// one byte as an unsigned integer. The shader uses the value so: its low four bits, and bit 7. (In RDNA's unified
// numbers 65 is 16_16_16_16_UNORM, and DXGI's 65, the reading of 2026-11-27, is A8_UNORM, a fraction in the fourth
// value; the use fits neither.)
// - Written as Microsoft's compiler writes a byte read from a raw view: the dword that holds the byte is read with
//   rawBufferLoad (mask 1) at the offset with its two low bits clear, shifted right by eight times the offset's two
//   low bits, and its low eight bits kept. Out of the view both give 0. The call's result keeps its name for
//   rawBufferLoad's ResRet; the extractvalue lines that read its first value read the byte.
// - Not yet: other formats and operation numbers, and results read otherwise (another of their values, or the result
//   itself).
// rawBufferLoad needs shader model 6.2 or later (module_head_fxd writes 6.6 for the program's shaders).
//
// Written for whiwhi's door (ExCorvus, 2026-12-04: "do you feel ready to tackle this?").

#pragma once

#include <map>
#include <string>

namespace door
{
struct TypedFxd
{
    // Calls written with DXIL's own raw buffer load, by function name.
    std::map<std::string, unsigned> written;
    // Calls not written yet, by function name; they stay as they were.
    std::map<std::string, unsigned> not_yet;
    // Why they are not written yet, in words, one per line (DXIL's types and names, and numbers, only).
    std::string not_yet_words;
    // Declarations taken out, once no call of them is left.
    unsigned declarations_removed = 0;
    // extractvalue lines of a result's first value that now read the byte.
    unsigned values_read = 0;
};

// Writes, in the module's text, every call of the typed load with DXIL's own raw buffer load.
TypedFxd xbox_typed_fxd(std::string &module_text);
} // namespace door
