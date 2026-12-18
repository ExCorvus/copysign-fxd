// amd_read_fxd: the ray-tracing library's reads of memory by GPU address, written as AMD's public Direct3D 12 shader
// (first a test writer outside the repository, 2026-12-06, ExCorvus: "let's recompile a translation"; brought into
// door/ with the plan's shader step on 2026-12-07, ExCorvus: "build it"). The reads are written as AMD's public shader
// intrinsic LoadDwordAtAddr (GPUOpen AGS 6.3.1, ags_lib/hlsl/ags_shader_intrinsics_dx12.hlsl): for each dword, two
// compare-exchange operations on the special view u0 in register space 2147420894, phase 0 with the address's low and
// high words, phase 1 with the offset; the second gives the dword. AMD's driver compiles that pair to the card's own
// read at the address (checked with AMD's Radeon GPU Analyzer on gfx1201, 2026-12-06 23:30).
// - xbox.global_load_dword / dwordx2 / x3 / x4_with_cache and xbox.s_load_dword_with_cache (i32 356 to 359 / 364,
//   i64 address, i32, i32): one to four dwords at the address, +0, +4, +8, +12. A result of two to four dwords has to
//   be read only with extractvalue lines; each such line then reads its dword.
// - The writes and the atomics at an address are not written: they stay as they are (AMD's extension has none).
// The module needs shader model 6.6 (module_head_fxd writes it): the special view is bound with createHandleFromBinding.

#pragma once

#include <map>
#include <string>

namespace door
{
struct AmdReadFxd
{
    std::map<std::string, unsigned> written; // read calls written, by function name
    std::map<std::string, unsigned> not_yet; // read calls not written, by function name
    std::map<std::string, unsigned> left;    // writes and atomics at an address, left as they are
    unsigned results_read = 0;               // extractvalue lines that now read a dword
    bool view_added = false;                 // the special view is in the module's resources
    std::string not_yet_words;               // why, one per line
};

AmdReadFxd amd_read_fxd(std::string &module_text);
} // namespace door
