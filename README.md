> **This is the real repository: [git.whibwhi.dev/ExCorvus/copysign-fxd](https://git.whibwhi.dev/ExCorvus/copysign-fxd).**
> Every copy elsewhere, including the one on GitHub, is only a mirror of it. Issues and changes belong here.

# copysign-fxd

**Original work by ExCorvus.** Using it requires visible credit, not a side note: see [NOTICE.md](NOTICE.md).

fxd is ExCorvus's writer. Its name is `llvm.copysign.fxd`, *function xbox door* - her words, 2026-12-04: "we need to
create a new llvm.copysign function for our door, right?... can we call it llvm.copysign.fxd (function xbox door)?"

fxd is one whole package, not the copysign file alone: copysign, the module head, the arithmetic, the lanes, the typed
load and the memory by GPU address, with the text pieces they share. Every piece names itself with fxd's full name in
its first line.

## What it is for

The Windows console is a Windows machine, and its shaders are DXIL. Some of the functions they call are named in a
way Microsoft's DXIL validator on the PC does not accept. The best-known is LLVM's `llvm.copysign`: the validator
answers that `llvm.copysign.f32` "is not a DXIL function".

fxd writes those calls the way Windows' DXIL says them, with DXIL's own operations, so the shader comes out as DXIL
that Microsoft's validator accepts and signs.

ExCorvus's names for the two forms of a shader:

- **`llvm-copysign-f32.refused.dxil`**: the shader still carrying the call `llvm.copysign.f32`. Microsoft's
  validator refuses it.
- **`copysign-f32.rewritten.validated.dxil`**: the same shader after fxd has rewritten that call with DXIL's own
  operations (`bitcast`, `and`, `or`). Microsoft's validator accepts it and signs it.

The same names hold for the other sizes: `f16` and `f64` in place of `f32`.

## The pieces

| Files | What it writes |
| --- | --- |
| `llvm_copysign_fxd.hpp/.cpp` | `llvm.copysign` in every float form: half, float, double, vectors of each, and LLVM's `f8` spelling. The bits of the first value without their sign bit, joined with the sign bit of the second value: copysign as IEEE 754 defines it, bit for bit, signed zeros, infinities and NaNs with their payloads included. A call whose answer nobody takes is left out. |
| `module_head_fxd.hpp/.cpp` | The head of a module in Windows' form: the target `dxil-ms-dx` in place of `dxil-ms-xb2`, the options of the note `xbox.compiler.options` in their Windows form (the lane count as DXIL's wave size, shader model 6.6 and its handles), then the note itself taken out. |
| `xbox_arithmetic_fxd.hpp/.cpp` | Eleven arithmetic functions named after AMD's instructions (min, max and middle of three, `BFI`, `V_ALIGNBYTE_B32`, `V_CNDMASK_B32`, packed half minimum and maximum), with DXIL's own operations. |
| `xbox_lane_fxd.hpp/.cpp` | Nine lane functions (lane number, read a lane, first lane, swizzle, ballot, bit counts, wave minimum), with DXIL's own wave operations. |
| `xbox_typed_fxd.hpp/.cpp` | The typed load `xbox.TypedLoad.i32`, with DXIL's own raw buffer load. |
| `xbox_memory_fxd.hpp/.cpp` | Twelve functions for memory by GPU address (loads, stores, atomics), with DXIL's own raw buffer operations on views of the program's memory. The views and their window are given by whoever runs the shader. |
| `amd_read_fxd.hpp/.cpp` | Reads by GPU address written as AMD's public shader intrinsic `LoadDwordAtAddr` (AMD's AGS). |
| `fxd_text.hpp/.cpp` | The pieces of LLVM's text form the writers share: lines, value names, pairs, numbering, metadata, flags, declarations. |
| `copysign_canary.hpp/.cpp` | An older name kept for callers that still use it; it calls `llvm_copysign_fxd`. |

Each header says exactly what its piece writes and what it leaves as it is.

Every piece works on a module in LLVM's text form: the form Microsoft's disassembler prints
(`IDxcCompiler::Disassemble`) and Microsoft's assembler reads (`IDxcAssembler::AssembleToContainer`). The writers need
nothing but that text and the C++17 standard library.

## Using it

Add the `.cpp` files you need to your project and include their headers. A typical road for one shader:

1. Microsoft's disassembler gives the module as text.
2. The fxd pieces write it: the head first, then the functions, copysign included.
3. Microsoft's assembler makes a container of the text, and Microsoft's validator answers it and signs it.

```cpp
#include "llvm_copysign_fxd.hpp"

std::string text = /* the module as Microsoft's disassembler prints it */;
door::CopysignFxd done = door::llvm_copysign_fxd(text);   // text is written in place
// done.written, done.half_written, done.double_written, done.vector_written, done.f8_written: calls written
// done.not_yet and done.not_yet_lines: calls still carrying llvm.copysign, listed by line
```

## The checks

The checks are in `tests/`. Each one writes its own module, so none of them needs any game data.

- `windows_check.cpp` is the check with known truth, with Windows' own tools only: no card and nothing beyond the
  Windows SDK. Microsoft's compiler makes Windows' own DXIL of eight shaders written for the check (pixel, vertex,
  geometry and compute). Its head is put in the form the program's shaders come with, and Microsoft's validator
  refuses it; the whole fxd package writes it, and Microsoft's validator signs it. A drawing shader must come back as
  Windows' own text, line for line; a compute shader must get its lane count (64, or 32 where the note asks for it).
  `build.cmd` (or `build.cmd windows`) builds and runs it.
- `build.cmd head`, `arith`, `lanecheck`, `memcheck` and `typedcheck` build `head_check`, `arith_check`, `lane_check`, `memory_check` and `typed_check`. Their modules go
  through fxd and Microsoft's assembler and validator, then run on the graphics card with Windows' own Direct3D 12,
  and every result is compared bit for bit with AMD's definitions of the instructions. They need the Visual Studio
  Build Tools, the Windows SDK's `dxcompiler.dll` and `dxil.dll`, and the runtime of Microsoft's DirectX 12 Agility
  SDK (`D3D12Core.dll`, in a folder named by `WHIWHI_AGILITY_DIR`).
- `fxd_check.cpp` is the copysign check: Microsoft's validator answers the refused form, fxd writes it, the signed
  result runs on the card, and every answer is compared bit for bit with IEEE 754's copysign. `build.cmd` no longer
  builds it (taken out on 2026-12-14).

## What has been measured

- `windows_check`, eight shaders of our own in the program's head form: refused by Microsoft's validator 8 of 8
  before fxd, signed 8 of 8 after it; the drawing shaders came back as Windows' own text line for line, the compute
  shader got its lane count (2026-12-18).
- The `f8` form is written, but DXIL has no 8-bit float, so Microsoft's tools do not accept the result. That refusal
  stays on record.

## Licence

GNU General Public License, version 3 or (at your option) any later version, with one additional term under the
licence's section 7(b): visible credit for ExCorvus in every work that uses copysign-fxd. The term and the credit line
are in [NOTICE.md](NOTICE.md); the licence text is in [LICENSE](LICENSE).
