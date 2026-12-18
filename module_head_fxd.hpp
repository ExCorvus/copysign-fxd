// module_head_fxd (function xbox door): the head of a module written the way Windows' DXIL says it.
//
// The program's shaders come with a head of their own: their target is named 'dxil-ms-xb2', and they carry the note
// 'xbox.compiler.options', pairs of an option's name and its value, both strings. Windows' DXIL names the target
// 'dxil-ms-dx' and says each option in its own form:
// - __XBOX_ENABLE_WAVE32 = "1" is the lane count: DXIL's entry property tag 11 with !{i32 32}, the way Microsoft's
//   compiler writes [WaveSize(32)], from shader model 6.6 on. The module is said as 6.6 (dx.shaderModel, dx.version
//   1.6, dx.valver at least 1.6), and its handles are made the 6.6 way: each createHandle becomes
//   createHandleFromBinding with the resource's range from dx.resources, followed by annotateHandle with the
//   resource's properties, as Microsoft's compiler writes them for the same resource.
// - A note without it (or with "0") leaves the shader the console's own lane count. On the PC that is the vendor's
//   form, one lane count for the run, written the same way: AMD's 64 by default, NVIDIA's 32 when the caller says so
//   (the file %LOCALAPPDATA%\whiwhi\lanes-nvidia, the same switch as the fork's door). So every shader says one lane
//   count and the driver chooses none (ExCorvus, 2026-12-01: "a switch between amd and nvidia, on the console that
//   happens by default"; 2026-12-04: "it needs a switch because the game expects 1 yes, not 2").
// - __XBOX_INLINE_SOURCE is Microsoft's compiler's -Qsource_in_debug_module: the source in the PDB beside the shader.
//   It has no place in the program.
// Once every option of the note has its Windows form written, the note goes, with its nodes.
//
// It works on a module in LLVM's text form, the form Microsoft's disassembler prints (IDxcCompiler::Disassemble) and
// Microsoft's assembler reads (IDxcAssembler::AssembleToContainer). It needs nothing but the text.
//
// Written for whiwhi's door (ExCorvus, 2026-12-04: "Yes, write it"; "the xbox inline source has an equivalent").

#pragma once

#include <string>

namespace door
{
struct HeadFxd
{
    // The target name 'dxil-ms-xb2' written as 'dxil-ms-dx'.
    bool target_written = false;
    // The note 'xbox.compiler.options': whether the module carries it, and whether it was taken out.
    bool note_found = false;
    bool note_taken_out = false;
    // The note asks for 32 lanes (__XBOX_ENABLE_WAVE32 = "1"), and whether a lane count was written: tag 11 with 32,
    // or with the vendor's form where the note asks for none, the module said as shader model 6.6, its handles made the
    // 6.6 way.
    bool wave32_asked = false;
    bool lanes_written = false;
    // The lane count written: 32 or 64; 0 when none.
    unsigned lanes = 0;
    // Whether the module was raised to shader model 6.6 (it said an earlier one).
    bool model_raised = false;
    // Handles made the 6.6 way: createHandle -> createHandleFromBinding and annotateHandle.
    unsigned handles_written = 0;
    // What is not written yet, in words, one per line, with DXIL's own numbers and names only (none of the module's
    // own text). While anything is listed for the lanes, the module keeps its shader model, its handles and the note.
    std::string not_yet;
};

// Writes the head of the module's text in Windows' form. `vendor_lanes` is the vendor's form for a shader whose note
// asks for no lane count: 64 (AMD, the default) or 32 (NVIDIA); 0 writes none and leaves the choice to the driver.
HeadFxd module_head_fxd(std::string &module_text, unsigned vendor_lanes = 64);
} // namespace door
