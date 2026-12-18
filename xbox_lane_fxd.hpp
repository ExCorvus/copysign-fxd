// xbox_lane_fxd (function xbox door): the program's nine lane functions written with DXIL's own wave operations.
//
// The program's shaders call functions of their own for AMD's lane instructions, with DXIL's place for the number of
// the operation first. Windows' DXIL says each with its own wave operations, as AMD's public LLVM backend defines the
// instructions and our vkd3d fork reads the functions (dxil-spirv, opcodes_llvm_builtins.cpp):
// - xbox.GetLaneID (i32 64): this lane's number: WaveGetLaneIndex.
// - xbox.ReadLane.i32 (i32 51, i32 value, i32 lane): V_READLANE_B32, the value of the lane named, its number taken
//   in the low bits the lane count holds (bits 4-0 with 32 lanes, 5-0 with 64): WaveReadLaneAt; a lane number other
//   than a constant below 32 is masked with WaveGetLaneCount - 1.
// - xbox.MakeUniform.i32 / .i64 (i32 50, value): V_READFIRSTLANE_B32, the value of the first active lane:
//   WaveReadLaneFirst.
// - xbox.LaneSwizzle.i32 (i32 53, i32 value, i32 pattern): DS_SWIZZLE_B32 with a constant pattern in bit-mask mode
//   (bit 15 clear): within each group of 32 lanes the value of lane ((lane & and) | or) ^ xor, the masks in bits 0-4,
//   5-9 and 10-14, and 0 where that lane is not active: WaveReadLaneAt of that lane, and its bit in
//   WaveActiveBallot(true).
// - xbox.Ballot64 (i32 25, i32 condition): the 64-bit mask {low, high} of the active lanes whose condition is not 0:
//   WaveActiveBallot. Its result becomes DXIL's own %dx.types.fouri32, whose first two words are the mask; its readers
//   (extractvalue, MBCNT64, S_BCNT1_U64) read those.
// - xbox.MBCNT64 (i32 107, {i32, i32} mask): V_MBCNT_LO/HI_U32_B32, the number of mask bits below this lane:
//   Countbits of the two words, each masked below the lane.
// - xbox.S_BCNT1_U64 (i32 130, {i32, i32} value): S_BCNT1_I32_B64, the number of set bits: Countbits of both words.
// - xbox.WaveMin_U32 (i32 113, i32 value): the smallest value over the active lanes: WaveActiveOp, Min unsigned.
// None of them assumes 32 or 64 lanes. DXIL's wave operations flag is added to the shader's flags where it is missing,
// and the 64-bit operations flag where the 64-bit read of the first lane needs it.
//
// The pairs are read element by element: from a written Ballot64, a constant as it is written, a pair made by
// insertvalue from what it was made of, any other pair with extractvalue. The insertvalue lines no longer used are
// taken out, and the unnamed values are numbered again, in their order.
//
// Runs after xbox_arithmetic_fxd: a V_CNDMASK_B32 written there reads a Ballot64's mask with extractvalue, and those
// reads become reads of the ballot's own words.
//
// Written for whiwhi's door (ExCorvus, 2026-12-04: "can you continue?", the step after the eleven arithmetic
// functions).

#pragma once

#include <map>
#include <string>

namespace door
{
struct LaneFxd
{
    // Calls written with DXIL's own wave operations, by function name.
    std::map<std::string, unsigned> written;
    // Calls not written yet, by function name; they stay as they were.
    std::map<std::string, unsigned> not_yet;
    // Why they are not written yet, in words, one per line (DXIL's types and names only).
    std::string not_yet_words;
    // Declarations taken out, once no call of them is left.
    unsigned declarations_removed = 0;
    // extractvalue lines of a Ballot64 result that now read DXIL's own ballot.
    unsigned ballot_reads = 0;
    // Pair operands read element by element without extractvalue, and those read with extractvalue.
    unsigned pairs_read = 0;
    unsigned pairs_extracted = 0;
    // Lines that made pairs, taken out because nothing uses them any more.
    unsigned pair_lines_removed = 0;
    // Whether DXIL's wave operations flag, and its 64-bit operations flag, were added to the shader's flags.
    bool wave_flag_added = false;
    bool int64_flag_added = false;
};

// Writes, in the module's text, every call of the nine functions with DXIL's own wave operations.
LaneFxd xbox_lane_fxd(std::string &module_text);
} // namespace door
