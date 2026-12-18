// The check of xbox_arithmetic_fxd outside the game, with Microsoft's own tools and Windows' own Direct3D 12. No game
// data: the modules it works on are written in this file. Built by door\build.cmd, run with "door\build.cmd arith".
//
// The main module calls the eleven functions in the program's own form: each with its number of the operation first,
// the pairs of V_CNDMASK_B32 and V_PK_* as constants, as made by insertvalue, and as a V_PK result (a chain), the
// V_PK results read with extractvalue; its values unnamed, the way Microsoft's disassembler prints the program's
// modules; its head as the program's shaders come (target 'dxil-ms-xb2', shader model 6.5, the note asking for 32
// lanes). Lane n of thread t reads x, y, z, w at 16t of t0 and writes twenty values at 80t of u0: its lane number,
// BFI(x, y, z), Min3/Max3/Med3_F32 of x, y, z as floats, Min3/Max3/Med3_U32, V_ALIGNBYTE_B32(x, y, z),
// V_CNDMASK_B32 with a constant mask and constant values and with the mask {w, x} and the values {y, z},
// V_PK_MIN_F16 and V_PK_MAX_F16 of the halves of x and y, V_PK_MIN_F16 of that maximum and the halves of z,
// Med3_F32(x, 0, 1) (the program's clamp form), BFI with a constant mask, Med3_F32 of x, y, z and of x, 0, 1 marked
// precise (as 60 of the program's calls are), and Med3_F32 of x, -1, 0.5 and of x, 1, 0.
//
// 1. A second, small module with V_CNDMASK_B32 and no wave operation: written, Microsoft's validator accepts its
//    shader flags only with DXIL's wave operations flag, which the writing adds.
// 2. The main module: Microsoft's validator on it as it comes; then read back as text by Microsoft's disassembler,
//    its head written by module_head_fxd, its eleven functions by xbox_arithmetic_fxd, made again and signed.
// 3. Windows' own Direct3D 12 with the Agility SDK's runtime in .\D3D12\ runs it on the card over 4,096 threads: every
//    combination of three of sixteen bit patterns (zeros of both signs, ordinary values, infinities, NaNs with
//    payloads, denormals, the largest float, and patterns whose halves are half floats of those kinds).
// 4. Every value is compared, bit for bit, with the instruction as AMD defines it (its public LLVM backend): float
//    minimum and maximum as IEEE minNum and maxNum with -0 below +0, V_MED3_F32 as above, the rest exactly. A NaN
//    result counts as the same when both are NaN; results that differ only by denormals flushed to zero are counted
//    apart (the card's own denormal mode).
// 5. For comparison, the same written module with the lane count 64 (V_CNDMASK_B32 then reads the mask's high half
//    for lanes 32 to 63).
//
// Exit code 0 when 1 to 4 hold.

#define NOMINMAX
#include "microsoft_tools.hpp"
#include "module_head_fxd.hpp"
#include "xbox_arithmetic_fxd.hpp"

#include <windows.h>

#include <initguid.h>

#include <d3d12.h>
#include <dxgi1_6.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <regex>
#include <string>
#include <vector>

namespace
{
constexpr UINT kAgilityVersion = 621;
constexpr uint32_t kThreads = 4096;
constexpr uint32_t kOutputs = 20;

const char *const kModule = R"(target datalayout = "e-m:e-p:32:32-i1:32-i8:32-i16:32-i32:32-i64:64-f16:32-f32:32-f64:64-n8:16:32:64"
target triple = "dxil-ms-xb2"

%dx.types.Handle = type { i8* }
%dx.types.ResRet.i32 = type { i32, i32, i32, i32, i32 }
%struct.ByteAddressBuffer = type { i32 }
%struct.RWByteAddressBuffer = type { i32 }

define void @main() {
  %1 = call %dx.types.Handle @dx.op.createHandle(i32 57, i8 1, i32 0, i32 0, i1 false)
  %2 = call %dx.types.Handle @dx.op.createHandle(i32 57, i8 0, i32 0, i32 0, i1 false)
  %3 = call i32 @dx.op.threadId.i32(i32 93, i32 0)
  %4 = shl i32 %3, 4
  %5 = call %dx.types.ResRet.i32 @dx.op.rawBufferLoad.i32(i32 139, %dx.types.Handle %2, i32 %4, i32 undef, i8 15, i32 4)
  %6 = extractvalue %dx.types.ResRet.i32 %5, 0
  %7 = extractvalue %dx.types.ResRet.i32 %5, 1
  %8 = extractvalue %dx.types.ResRet.i32 %5, 2
  %9 = extractvalue %dx.types.ResRet.i32 %5, 3
  %10 = bitcast i32 %6 to float
  %11 = bitcast i32 %7 to float
  %12 = bitcast i32 %8 to float
  %13 = call i32 @dx.op.waveGetLaneIndex(i32 111)
  %14 = call i32 @xbox.BFI(i32 23, i32 %6, i32 %7, i32 %8)
  %15 = call float @xbox.Min3_F32(i32 8, float %10, float %11, float %12)
  %16 = call float @xbox.Max3_F32(i32 9, float %10, float %11, float %12)
  %17 = call float @xbox.Med3_F32(i32 10, float %10, float %11, float %12)
  %18 = call i32 @xbox.Min3_U32(i32 14, i32 %6, i32 %7, i32 %8)
  %19 = call i32 @xbox.Max3_U32(i32 15, i32 %6, i32 %7, i32 %8)
  %20 = call i32 @xbox.Med3_U32(i32 16, i32 %6, i32 %7, i32 %8)
  %21 = call i32 @xbox.V_ALIGNBYTE_B32(i32 332, i32 %6, i32 %7, i32 %8)
  %22 = call i32 @xbox.V_CNDMASK_B32(i32 170, { i32, i32 } { i32 1431655765, i32 -1431655766 }, { i32, i32 } { i32 111, i32 222 })
  %23 = insertvalue { i32, i32 } undef, i32 %9, 0
  %24 = insertvalue { i32, i32 } %23, i32 %6, 1
  %25 = insertvalue { i32, i32 } undef, i32 %7, 0
  %26 = insertvalue { i32, i32 } %25, i32 %8, 1
  %27 = call i32 @xbox.V_CNDMASK_B32(i32 170, { i32, i32 } %24, { i32, i32 } %26)
  %28 = trunc i32 %6 to i16
  %29 = lshr i32 %6, 16
  %30 = trunc i32 %29 to i16
  %31 = bitcast i16 %28 to half
  %32 = bitcast i16 %30 to half
  %33 = trunc i32 %7 to i16
  %34 = lshr i32 %7, 16
  %35 = trunc i32 %34 to i16
  %36 = bitcast i16 %33 to half
  %37 = bitcast i16 %35 to half
  %38 = trunc i32 %8 to i16
  %39 = lshr i32 %8, 16
  %40 = trunc i32 %39 to i16
  %41 = bitcast i16 %38 to half
  %42 = bitcast i16 %40 to half
  %43 = insertvalue { half, half } undef, half %31, 0
  %44 = insertvalue { half, half } %43, half %32, 1
  %45 = insertvalue { half, half } undef, half %36, 0
  %46 = insertvalue { half, half } %45, half %37, 1
  %47 = insertvalue { half, half } undef, half %41, 0
  %48 = insertvalue { half, half } %47, half %42, 1
  %49 = call { half, half } @xbox.V_PK_MIN_F16(i32 223, { half, half } %44, { half, half } %46)
  %50 = call { half, half } @xbox.V_PK_MAX_F16(i32 224, { half, half } %44, { half, half } %46)
  %51 = call { half, half } @xbox.V_PK_MIN_F16(i32 223, { half, half } %50, { half, half } %48)
  %52 = extractvalue { half, half } %49, 0
  %53 = extractvalue { half, half } %49, 1
  %54 = extractvalue { half, half } %50, 0
  %55 = extractvalue { half, half } %50, 1
  %56 = extractvalue { half, half } %51, 0
  %57 = extractvalue { half, half } %51, 1
  %58 = bitcast half %52 to i16
  %59 = zext i16 %58 to i32
  %60 = bitcast half %53 to i16
  %61 = zext i16 %60 to i32
  %62 = shl i32 %61, 16
  %63 = or i32 %62, %59
  %64 = bitcast half %54 to i16
  %65 = zext i16 %64 to i32
  %66 = bitcast half %55 to i16
  %67 = zext i16 %66 to i32
  %68 = shl i32 %67, 16
  %69 = or i32 %68, %65
  %70 = bitcast half %56 to i16
  %71 = zext i16 %70 to i32
  %72 = bitcast half %57 to i16
  %73 = zext i16 %72 to i32
  %74 = shl i32 %73, 16
  %75 = or i32 %74, %71
  %76 = call float @xbox.Med3_F32(i32 10, float %10, float 0.000000e+00, float 1.000000e+00)
  %77 = call i32 @xbox.BFI(i32 23, i32 16711935, i32 %7, i32 %8)
  %78 = call float @xbox.Med3_F32(i32 10, float %10, float %11, float %12), !dx.precise !14
  %79 = call float @xbox.Med3_F32(i32 10, float %10, float 0.000000e+00, float 1.000000e+00), !dx.precise !14
  %80 = call float @xbox.Med3_F32(i32 10, float %10, float -1.000000e+00, float 5.000000e-01)
  %81 = call float @xbox.Med3_F32(i32 10, float %10, float 1.000000e+00, float 0.000000e+00)
  %82 = bitcast float %15 to i32
  %83 = bitcast float %16 to i32
  %84 = bitcast float %17 to i32
  %85 = bitcast float %76 to i32
  %86 = bitcast float %78 to i32
  %87 = bitcast float %79 to i32
  %88 = bitcast float %80 to i32
  %89 = bitcast float %81 to i32
  %90 = mul i32 %3, 80
  %91 = add i32 %90, 16
  %92 = add i32 %90, 32
  %93 = add i32 %90, 48
  %94 = add i32 %90, 64
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %1, i32 %90, i32 undef, i32 %13, i32 %14, i32 %82, i32 %83, i8 15, i32 4)
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %1, i32 %91, i32 undef, i32 %84, i32 %18, i32 %19, i32 %20, i8 15, i32 4)
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %1, i32 %92, i32 undef, i32 %21, i32 %22, i32 %27, i32 %63, i8 15, i32 4)
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %1, i32 %93, i32 undef, i32 %69, i32 %75, i32 %85, i32 %77, i8 15, i32 4)
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %1, i32 %94, i32 undef, i32 %86, i32 %87, i32 %88, i32 %89, i8 15, i32 4)
  ret void
}

declare i32 @dx.op.threadId.i32(i32, i32) #0

declare i32 @dx.op.waveGetLaneIndex(i32) #1

declare %dx.types.Handle @dx.op.createHandle(i32, i8, i32, i32, i1) #1

declare %dx.types.ResRet.i32 @dx.op.rawBufferLoad.i32(i32, %dx.types.Handle, i32, i32, i8, i32) #1

declare void @dx.op.rawBufferStore.i32(i32, %dx.types.Handle, i32, i32, i32, i32, i32, i32, i8, i32) #2

declare i32 @xbox.BFI(i32, i32, i32, i32) #0

declare float @xbox.Min3_F32(i32, float, float, float) #0

declare float @xbox.Max3_F32(i32, float, float, float) #0

declare float @xbox.Med3_F32(i32, float, float, float) #0

declare i32 @xbox.Min3_U32(i32, i32, i32, i32) #0

declare i32 @xbox.Max3_U32(i32, i32, i32, i32) #0

declare i32 @xbox.Med3_U32(i32, i32, i32, i32) #0

declare i32 @xbox.V_ALIGNBYTE_B32(i32, i32, i32, i32) #2

declare i32 @xbox.V_CNDMASK_B32(i32, { i32, i32 }, { i32, i32 }) #0

declare { half, half } @xbox.V_PK_MIN_F16(i32, { half, half }, { half, half }) #0

declare { half, half } @xbox.V_PK_MAX_F16(i32, { half, half }, { half, half }) #0

attributes #0 = { nounwind readnone }
attributes #1 = { nounwind readonly }
attributes #2 = { nounwind }

!llvm.ident = !{!0}
!dx.version = !{!1}
!dx.valver = !{!2}
!dx.shaderModel = !{!3}
!dx.resources = !{!4}
!dx.entryPoints = !{!9}
!xbox.compiler.options = !{!12, !13}

!0 = !{!"whiwhi door: a hand-made check module"}
!1 = !{i32 1, i32 5}
!2 = !{i32 1, i32 8}
!3 = !{!"cs", i32 6, i32 5}
!4 = !{!5, !7, null, null}
!5 = !{!6}
!6 = !{i32 0, %struct.ByteAddressBuffer* undef, !"", i32 0, i32 0, i32 1, i32 11, i32 0, null}
!7 = !{!8}
!8 = !{i32 0, %struct.RWByteAddressBuffer* undef, !"", i32 0, i32 0, i32 1, i32 11, i1 false, i1 false, i1 false, null}
!9 = !{void ()* @main, !"main", null, !4, !10}
!10 = !{i32 0, i64 8912944, i32 4, !11}
!11 = !{i32 64, i32 1, i32 1}
!12 = !{!"__XBOX_INLINE_SOURCE", !"1"}
!13 = !{!"__XBOX_ENABLE_WAVE32", !"1"}
!14 = !{i32 1}
)";

const char *const kFlagModule = R"(target datalayout = "e-m:e-p:32:32-i1:32-i8:32-i16:32-i32:32-i64:64-f16:32-f32:32-f64:64-n8:16:32:64"
target triple = "dxil-ms-xb2"

%dx.types.Handle = type { i8* }
%struct.RWByteAddressBuffer = type { i32 }

define void @main() {
  %1 = call %dx.types.Handle @dx.op.createHandle(i32 57, i8 1, i32 0, i32 0, i1 false)
  %2 = call i32 @dx.op.threadId.i32(i32 93, i32 0)
  %3 = call i32 @xbox.V_CNDMASK_B32(i32 170, { i32, i32 } { i32 1431655765, i32 -1431655766 }, { i32, i32 } { i32 111, i32 222 })
  %4 = shl i32 %2, 2
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %1, i32 %4, i32 undef, i32 %3, i32 undef, i32 undef, i32 undef, i8 1, i32 4)
  ret void
}

declare i32 @dx.op.threadId.i32(i32, i32) #0

declare %dx.types.Handle @dx.op.createHandle(i32, i8, i32, i32, i1) #1

declare void @dx.op.rawBufferStore.i32(i32, %dx.types.Handle, i32, i32, i32, i32, i32, i32, i8, i32) #2

declare i32 @xbox.V_CNDMASK_B32(i32, { i32, i32 }, { i32, i32 }) #0

attributes #0 = { nounwind readnone }
attributes #1 = { nounwind readonly }
attributes #2 = { nounwind }

!llvm.ident = !{!0}
!dx.version = !{!1}
!dx.valver = !{!2}
!dx.shaderModel = !{!3}
!dx.resources = !{!4}
!dx.entryPoints = !{!7}

!0 = !{!"whiwhi door: a hand-made check module"}
!1 = !{i32 1, i32 5}
!2 = !{i32 1, i32 8}
!3 = !{!"cs", i32 6, i32 5}
!4 = !{null, !5, null, null}
!5 = !{!6}
!6 = !{i32 0, %struct.RWByteAddressBuffer* undef, !"", i32 0, i32 0, i32 1, i32 11, i1 false, i1 false, i1 false, null}
!7 = !{void ()* @main, !"main", null, !4, !8}
!8 = !{i32 0, i64 16, i32 4, !9}
!9 = !{i32 64, i32 1, i32 1}
)";

// The sixteen bit patterns the threads' x, y and z are taken from.
const uint32_t kPatterns[16] = {
    0x00000000u, // +0; halves +0, +0
    0x80000000u, // -0; halves +0, -0
    0x3F800000u, // 1
    0xBF800000u, // -1
    0x40490FDBu, // pi; the low two bits 3 (a byte shift of 3)
    0x7F800000u, // +inf
    0xFF800000u, // -inf
    0x7FC00000u, // a quiet NaN
    0xFFC12345u, // a quiet NaN with the sign and a payload; the low two bits 1
    0x00000001u, // the smallest denormal; halves: the smallest half denormal, +0
    0x807FFFFFu, // the largest negative denormal; halves: a half NaN, a negative half denormal
    0x7F7FFFFFu, // the largest float
    0x3C00BC02u, // halves -1.00195, 1; the low two bits 2
    0x7C00FC00u, // halves -inf, +inf
    0x8000C000u, // halves -2, -0
    0x12345678u, // ordinary; halves 103.5, 0.000757
};

const char *const kNames[kOutputs] = {
    "the lane number",  "xbox.BFI",          "xbox.Min3_F32",     "xbox.Max3_F32",
    "xbox.Med3_F32",    "xbox.Min3_U32",     "xbox.Max3_U32",     "xbox.Med3_U32",
    "xbox.V_ALIGNBYTE_B32", "xbox.V_CNDMASK_B32 (constants)", "xbox.V_CNDMASK_B32 (a mask of values)",
    "xbox.V_PK_MIN_F16", "xbox.V_PK_MAX_F16", "xbox.V_PK_MIN_F16 of a V_PK_MAX_F16", "xbox.Med3_F32 (x, 0, 1)",
    "xbox.BFI (a constant mask)", "xbox.Med3_F32, precise", "xbox.Med3_F32 (x, 0, 1), precise",
    "xbox.Med3_F32 (x, -1, 0.5)", "xbox.Med3_F32 (x, 1, 0)"};

struct Input
{
    uint32_t x, y, z, w;
};

Input input_of(uint32_t thread)
{
    return {kPatterns[thread & 15], kPatterns[(thread >> 4) & 15], kPatterns[(thread >> 8) & 15],
            thread * 2654435761u};
}

// --- AMD's instructions, as its public LLVM backend defines them ---

bool nan32(uint32_t b)
{
    return (b & 0x7F800000u) == 0x7F800000u && (b & 0x007FFFFFu) != 0;
}

float float_of(uint32_t b)
{
    float f;
    std::memcpy(&f, &b, 4);
    return f;
}

// V_MIN_F32 and V_MAX_F32: IEEE minNum and maxNum, -0 below +0; two NaNs give a NaN.
uint32_t min32(uint32_t a, uint32_t b)
{
    if (nan32(a))
        return nan32(b) ? 0x7FC00000u : b;
    if (nan32(b))
        return a;
    if (float_of(a) < float_of(b))
        return a;
    if (float_of(b) < float_of(a))
        return b;
    return (a & 0x80000000u) ? a : b;
}

uint32_t max32(uint32_t a, uint32_t b)
{
    if (nan32(a))
        return nan32(b) ? 0x7FC00000u : b;
    if (nan32(b))
        return a;
    if (float_of(a) > float_of(b))
        return a;
    if (float_of(b) > float_of(a))
        return b;
    return (a & 0x80000000u) ? b : a;
}

// V_MED3_F32: with a NaN among the three, their minimum; otherwise the largest compared bit for bit with a, then b.
uint32_t med3_32(uint32_t a, uint32_t b, uint32_t c)
{
    if (nan32(a) || nan32(b) || nan32(c))
        return min32(min32(a, b), c);
    const uint32_t largest = max32(max32(a, b), c);
    if (largest == a)
        return max32(b, c);
    if (largest == b)
        return max32(a, c);
    return max32(a, b);
}

uint32_t flushed32(uint32_t b)
{
    return ((b & 0x7F800000u) == 0 && (b & 0x007FFFFFu) != 0) ? (b & 0x80000000u) : b;
}

bool nan16(uint32_t h)
{
    return (h & 0x7C00u) == 0x7C00u && (h & 0x03FFu) != 0;
}

double half_of(uint32_t h)
{
    const int exponent = static_cast<int>((h >> 10) & 0x1F);
    const double mantissa = static_cast<double>(h & 0x3FF);
    double value = exponent == 0 ? std::ldexp(mantissa, -24)
                                 : (exponent == 31 ? HUGE_VAL : std::ldexp(mantissa + 1024.0, exponent - 25));
    return (h & 0x8000u) ? -value : value;
}

uint32_t min16(uint32_t a, uint32_t b)
{
    if (nan16(a))
        return nan16(b) ? 0x7E00u : b;
    if (nan16(b))
        return a;
    if (half_of(a) < half_of(b))
        return a;
    if (half_of(b) < half_of(a))
        return b;
    return (a & 0x8000u) ? a : b;
}

uint32_t max16(uint32_t a, uint32_t b)
{
    if (nan16(a))
        return nan16(b) ? 0x7E00u : b;
    if (nan16(b))
        return a;
    if (half_of(a) > half_of(b))
        return a;
    if (half_of(b) > half_of(a))
        return b;
    return (a & 0x8000u) ? b : a;
}

uint32_t flushed16(uint32_t h)
{
    return ((h & 0x7C00u) == 0 && (h & 0x03FFu) != 0) ? (h & 0x8000u) : h;
}

uint32_t packed(uint32_t (*op)(uint32_t, uint32_t), uint32_t a, uint32_t b)
{
    return op(a & 0xFFFFu, b & 0xFFFFu) | (op(a >> 16, b >> 16) << 16);
}

uint32_t packed_flushed(uint32_t (*op)(uint32_t, uint32_t), uint32_t a, uint32_t b)
{
    return flushed16(op(flushed16(a & 0xFFFFu), flushed16(b & 0xFFFFu))) |
           (flushed16(op(flushed16(a >> 16), flushed16(b >> 16))) << 16);
}

// What thread `thread` on lane `lane` writes, as AMD defines the instructions; `flush` with denormals flushed to zero.
void expected_values(uint32_t thread, uint32_t lane, bool flush, uint32_t out[kOutputs])
{
    const Input in = input_of(thread);
    const uint32_t x = in.x, y = in.y, z = in.z, w = in.w;
    const auto f = [flush](uint32_t v) { return flush ? flushed32(v) : v; };
    out[0] = lane;
    out[1] = (x & y) | (~x & z);
    out[2] = f(min32(min32(f(x), f(y)), f(z)));
    out[3] = f(max32(max32(f(x), f(y)), f(z)));
    out[4] = f(med3_32(f(x), f(y), f(z)));
    out[5] = std::min(std::min(x, y), z);
    out[6] = std::max(std::max(x, y), z);
    out[7] = std::max(std::min(x, y), std::min(std::max(x, y), z));
    const uint32_t shift = (z & 3u) * 8u;
    out[8] = shift == 0 ? y : (y >> shift) | (x << (32u - shift));
    const uint32_t constant_word = lane < 32 ? 0x55555555u : 0xAAAAAAAAu;
    out[9] = ((constant_word >> (lane & 31)) & 1u) ? 222u : 111u;
    const uint32_t word = lane < 32 ? w : x;
    out[10] = ((word >> (lane & 31)) & 1u) ? z : y;
    const auto pk = [flush](uint32_t (*op)(uint32_t, uint32_t), uint32_t a, uint32_t b) {
        return flush ? packed_flushed(op, a, b) : packed(op, a, b);
    };
    out[11] = pk(min16, x, y);
    out[12] = pk(max16, x, y);
    out[13] = pk(min16, out[12], z);
    out[14] = f(med3_32(f(x), 0x00000000u, 0x3F800000u));
    out[15] = (0x00FF00FFu & y) | (~0x00FF00FFu & z);
    out[16] = out[4];
    out[17] = out[14];
    out[18] = f(med3_32(f(x), 0xBF800000u, 0x3F000000u));
    out[19] = f(med3_32(f(x), 0x3F800000u, 0x00000000u));
}

bool is_float_output(unsigned k)
{
    return k == 2 || k == 3 || k == 4 || k >= 14;
}

bool is_half_output(unsigned k)
{
    return k == 11 || k == 12 || k == 13;
}

// Whether two results are the same: bit for bit, or both NaN (of the float or of each half).
bool same(unsigned k, uint32_t got, uint32_t expected, bool &as_nan)
{
    as_nan = false;
    if (got == expected)
        return true;
    if (is_float_output(k) && nan32(got) && nan32(expected))
        return as_nan = true;
    if (is_half_output(k))
    {
        for (int h = 0; h < 2; ++h)
        {
            const uint32_t a = (got >> (16 * h)) & 0xFFFFu;
            const uint32_t b = (expected >> (16 * h)) & 0xFFFFu;
            if (a != b && !(nan16(a) && nan16(b)))
                return false;
        }
        return as_nan = true;
    }
    return false;
}

struct Tally
{
    unsigned exact = 0;
    unsigned as_nan = 0;
    unsigned flushed = 0;
    unsigned different = 0;
};

// Compares a run's values; prints the first differences.
unsigned compare(const std::vector<uint32_t> &got, std::vector<Tally> &tally)
{
    tally.assign(kOutputs, Tally());
    unsigned different = 0;
    unsigned shown = 0;
    for (uint32_t t = 0; t < kThreads; ++t)
    {
        const uint32_t *values = got.data() + static_cast<size_t>(t) * kOutputs;
        uint32_t expected[kOutputs];
        uint32_t expected_flushed[kOutputs];
        expected_values(t, values[0], false, expected);
        expected_values(t, values[0], true, expected_flushed);
        for (unsigned k = 0; k < kOutputs; ++k)
        {
            bool as_nan = false;
            if (same(k, values[k], expected[k], as_nan))
            {
                (as_nan ? tally[k].as_nan : tally[k].exact)++;
                continue;
            }
            if ((is_float_output(k) || is_half_output(k)) && same(k, values[k], expected_flushed[k], as_nan))
            {
                tally[k].flushed++;
                continue;
            }
            tally[k].different++;
            different++;
            if (shown++ < 12)
            {
                const Input in = input_of(t);
                std::printf("   DIFFERENT: %s, thread %u, lane %u: x=0x%08X y=0x%08X z=0x%08X w=0x%08X: the card "
                            "0x%08X, AMD's definition 0x%08X\n",
                            kNames[k], t, values[0], in.x, in.y, in.z, in.w, values[k], expected[k]);
            }
        }
    }
    return different;
}

void print_tally(const std::vector<Tally> &tally)
{
    for (unsigned k = 1; k < kOutputs; ++k)
    {
        std::printf("   %-40s %4u the same", kNames[k], tally[k].exact);
        if (tally[k].as_nan)
            std::printf(", %u NaN as NaN", tally[k].as_nan);
        if (tally[k].flushed)
            std::printf(", %u with denormals flushed", tally[k].flushed);
        if (tally[k].different)
            std::printf(", %u DIFFERENT", tally[k].different);
        std::printf("\n");
    }
}

LONG CALLBACK name_the_fault(EXCEPTION_POINTERS *exception)
{
    const DWORD code = exception->ExceptionRecord->ExceptionCode;
    if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION && code != EXCEPTION_PRIV_INSTRUCTION)
        return EXCEPTION_CONTINUE_SEARCH;
    const void *address = exception->ExceptionRecord->ExceptionAddress;
    HMODULE module = nullptr;
    wchar_t name[MAX_PATH] = L"(no library)";
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCWSTR>(address), &module))
        GetModuleFileNameW(module, name, MAX_PATH);
    std::printf("   a fault 0x%08lx in %ls at +0x%llx\n", static_cast<unsigned long>(code), name,
                static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(address) -
                                                reinterpret_cast<uintptr_t>(module)));
    ExitProcess(9);
}

using door_check::assemble;
using door_check::disassemble;
using door_check::load_microsoft;
using door_check::Microsoft;
using door_check::release;
using door_check::validate;

ID3D12Resource *make_buffer(ID3D12Device *device, D3D12_HEAP_TYPE heap, UINT64 size, D3D12_RESOURCE_FLAGS flags,
                            D3D12_RESOURCE_STATES state)
{
    D3D12_HEAP_PROPERTIES properties = {};
    properties.Type = heap;
    D3D12_RESOURCE_DESC desc = {};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = size;
    desc.Height = 1;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    desc.Flags = flags;
    ID3D12Resource *buffer = nullptr;
    device->CreateCommittedResource(&properties, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr, IID_PPV_ARGS(&buffer));
    return buffer;
}

struct Card
{
    ID3D12Device *device = nullptr;
    ID3D12RootSignature *root = nullptr;
    ID3D12CommandQueue *queue = nullptr;
    ID3D12Resource *input = nullptr;
};

bool open_card(Card &card)
{
    HMODULE d3d12 = LoadLibraryW(L"d3d12.dll");
    HMODULE dxgi = LoadLibraryW(L"dxgi.dll");
    if (!d3d12 || !dxgi)
        return false;
    auto get_interface = reinterpret_cast<PFN_D3D12_GET_INTERFACE>(GetProcAddress(d3d12, "D3D12GetInterface"));
    auto create_device = reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(GetProcAddress(d3d12, "D3D12CreateDevice"));
    auto serialize =
        reinterpret_cast<PFN_D3D12_SERIALIZE_ROOT_SIGNATURE>(GetProcAddress(d3d12, "D3D12SerializeRootSignature"));
    auto create_factory =
        reinterpret_cast<HRESULT(WINAPI *)(UINT, REFIID, void **)>(GetProcAddress(dxgi, "CreateDXGIFactory2"));
    if (!get_interface || !create_device || !serialize || !create_factory)
        return false;
    ID3D12SDKConfiguration *configuration = nullptr;
    HRESULT hr = get_interface(CLSID_D3D12SDKConfiguration, IID_PPV_ARGS(&configuration));
    if (SUCCEEDED(hr))
        hr = configuration->SetSDKVersion(kAgilityVersion, ".\\D3D12\\");
    std::printf("   Windows' Direct3D 12 told the Agility SDK's runtime %u in .\\D3D12\\: 0x%08lx\n", kAgilityVersion,
                static_cast<unsigned long>(hr));
    release(configuration);
    IDXGIFactory6 *factory = nullptr;
    IDXGIAdapter1 *adapter = nullptr;
    if (FAILED(create_factory(0, IID_PPV_ARGS(&factory))) ||
        FAILED(factory->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&adapter))))
        return false;
    DXGI_ADAPTER_DESC1 adapter_desc = {};
    adapter->GetDesc1(&adapter_desc);
    hr = create_device(adapter, D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&card.device));
    release(adapter);
    release(factory);
    if (FAILED(hr))
        return false;
    D3D12_FEATURE_DATA_D3D12_OPTIONS4 options4 = {};
    card.device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS4, &options4, sizeof(options4));
    std::printf("   the device is on %ls; native 16-bit shader operations: %s\n", adapter_desc.Description,
                options4.Native16BitShaderOpsSupported ? "yes" : "no");

    D3D12_ROOT_PARAMETER parameters[2] = {};
    parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    parameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
    parameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC root_desc = {2, parameters, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE};
    ID3DBlob *root_blob = nullptr;
    ID3DBlob *root_error = nullptr;
    hr = serialize(&root_desc, D3D_ROOT_SIGNATURE_VERSION_1, &root_blob, &root_error);
    if (SUCCEEDED(hr))
        hr = card.device->CreateRootSignature(0, root_blob->GetBufferPointer(), root_blob->GetBufferSize(),
                                              IID_PPV_ARGS(&card.root));
    release(root_blob);
    release(root_error);
    if (FAILED(hr))
        return false;
    D3D12_COMMAND_QUEUE_DESC queue_desc = {};
    queue_desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    if (FAILED(card.device->CreateCommandQueue(&queue_desc, IID_PPV_ARGS(&card.queue))))
        return false;
    std::vector<uint32_t> inputs(4 * kThreads);
    for (uint32_t t = 0; t < kThreads; ++t)
    {
        const Input in = input_of(t);
        inputs[4 * t] = in.x;
        inputs[4 * t + 1] = in.y;
        inputs[4 * t + 2] = in.z;
        inputs[4 * t + 3] = in.w;
    }
    card.input = make_buffer(card.device, D3D12_HEAP_TYPE_UPLOAD, inputs.size() * 4, D3D12_RESOURCE_FLAG_NONE,
                             D3D12_RESOURCE_STATE_GENERIC_READ);
    void *mapped = nullptr;
    if (!card.input || FAILED(card.input->Map(0, nullptr, &mapped)))
        return false;
    std::memcpy(mapped, inputs.data(), inputs.size() * 4);
    card.input->Unmap(0, nullptr);
    return true;
}

bool run(Card &card, IDxcBlob *container, std::vector<uint32_t> &read_back)
{
    ID3D12Device *device = card.device;
    D3D12_COMPUTE_PIPELINE_STATE_DESC pipeline_desc = {};
    pipeline_desc.pRootSignature = card.root;
    pipeline_desc.CS.pShaderBytecode = container->GetBufferPointer();
    pipeline_desc.CS.BytecodeLength = container->GetBufferSize();
    ID3D12PipelineState *pipeline = nullptr;
    HRESULT hr = device->CreateComputePipelineState(&pipeline_desc, IID_PPV_ARGS(&pipeline));
    std::printf("   the compute pipeline: 0x%08lx\n", static_cast<unsigned long>(hr));
    if (FAILED(hr))
        return false;
    const UINT64 size = static_cast<UINT64>(kThreads) * kOutputs * 4;
    ID3D12Resource *output = make_buffer(device, D3D12_HEAP_TYPE_DEFAULT, size,
                                         D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
                                         D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    ID3D12Resource *readback = make_buffer(device, D3D12_HEAP_TYPE_READBACK, size, D3D12_RESOURCE_FLAG_NONE,
                                           D3D12_RESOURCE_STATE_COPY_DEST);
    ID3D12CommandAllocator *allocator = nullptr;
    ID3D12GraphicsCommandList *list = nullptr;
    ID3D12Fence *fence = nullptr;
    if (!output || !readback ||
        FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) ||
        FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, pipeline,
                                         IID_PPV_ARGS(&list))) ||
        FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))))
        return false;
    list->SetComputeRootSignature(card.root);
    list->SetComputeRootShaderResourceView(0, card.input->GetGPUVirtualAddress());
    list->SetComputeRootUnorderedAccessView(1, output->GetGPUVirtualAddress());
    list->Dispatch(kThreads / 64, 1, 1);
    D3D12_RESOURCE_BARRIER barrier = {};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = output;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    list->ResourceBarrier(1, &barrier);
    list->CopyBufferRegion(readback, 0, output, 0, size);
    list->Close();
    ID3D12CommandList *lists[] = {list};
    card.queue->ExecuteCommandLists(1, lists);
    HANDLE done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    card.queue->Signal(fence, 1);
    fence->SetEventOnCompletion(1, done);
    const DWORD waited = WaitForSingleObject(done, 10000);
    CloseHandle(done);
    hr = device->GetDeviceRemovedReason();
    std::printf("   the run: %s, the device 0x%08lx\n", waited == WAIT_OBJECT_0 ? "finished" : "did not finish in 10 s",
                static_cast<unsigned long>(hr));
    const bool finished = waited == WAIT_OBJECT_0 && SUCCEEDED(hr);
    void *mapped = nullptr;
    if (finished && SUCCEEDED(readback->Map(0, nullptr, &mapped)))
    {
        read_back.assign(static_cast<const uint32_t *>(mapped),
                         static_cast<const uint32_t *>(mapped) + static_cast<size_t>(kThreads) * kOutputs);
        readback->Unmap(0, nullptr);
    }
    release(fence);
    release(list);
    release(allocator);
    release(readback);
    release(output);
    release(pipeline);
    return finished && !read_back.empty();
}

// The written text with its lane count said as `count`: for comparison only.
bool lanes_variant(const std::string &text, unsigned count, std::string &variant)
{
    static const std::regex lanes_node(R"(^!([0-9]+) = !\{i32 32\}$)");
    std::string number;
    unsigned matches = 0;
    size_t start = 0;
    while (start < text.size())
    {
        size_t end = text.find('\n', start);
        if (end == std::string::npos)
            end = text.size();
        const std::string line = text.substr(start, end - start);
        std::smatch match;
        if (std::regex_match(line, match, lanes_node))
        {
            number = match[1].str();
            matches++;
        }
        start = end + 1;
    }
    if (matches != 1)
        return false;
    variant = text;
    const std::string line = "\n!" + number + " = !{i32 32}\n";
    const size_t at = variant.find(line);
    if (at == std::string::npos)
        return false;
    variant.replace(at, line.size(), "\n!" + number + " = !{i32 " + std::to_string(count) + "}\n");
    return true;
}

void print_arithmetic(const door::ArithmeticFxd &arithmetic)
{
    unsigned written = 0;
    for (const auto &n : arithmetic.written)
        written += n.second;
    std::printf("   xbox_arithmetic_fxd: %u call(s) written with DXIL's own operations (", written);
    bool first = true;
    for (const auto &n : arithmetic.written)
    {
        std::printf("%s%s %u", first ? "" : ", ", n.first.c_str(), n.second);
        first = false;
    }
    std::printf("); pairs read %u, with extractvalue %u; pair lines taken out %u; declarations taken out %u; the wave "
                "operations flag %s\n",
                arithmetic.pairs_read, arithmetic.pairs_extracted, arithmetic.pair_lines_removed,
                arithmetic.declarations_removed, arithmetic.wave_flag_added ? "added" : "not added");
    for (const auto &n : arithmetic.not_yet)
        std::printf("   not written yet: %s %u\n", n.first.c_str(), n.second);
    if (!arithmetic.not_yet_words.empty())
        std::printf("%s", arithmetic.not_yet_words.c_str());
}
} // namespace

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    AddVectoredExceptionHandler(1, name_the_fault);
    std::printf("[door] xbox_arithmetic_fxd, checked outside the game with Microsoft's tools and Windows' own Direct3D "
                "12\n");
    Microsoft tools;
    if (!load_microsoft(tools))
        return 2;
    std::string words;

    // 1. The small module: the shader flags.
    IDxcBlob *flag_container = assemble(tools, kFlagModule, words);
    std::string flag_text = flag_container ? disassemble(tools, flag_container) : std::string();
    release(flag_container);
    if (flag_text.empty())
    {
        std::printf("1. the small module: %s\n", words.c_str());
        return 3;
    }
    door::module_head_fxd(flag_text);
    const door::ArithmeticFxd flag_written = door::xbox_arithmetic_fxd(flag_text);
    IDxcBlob *flag_windows = assemble(tools, flag_text, words);
    const bool flag_valid = flag_windows && validate(tools, flag_windows, words);
    std::printf("1. a module with V_CNDMASK_B32 and no wave operation, written: the wave operations flag %s; "
                "Microsoft's validator: %s\n",
                flag_written.wave_flag_added ? "added" : "not added", flag_valid ? "valid, and signed" : words.c_str());
    release(flag_windows);

    // 2. The main module.
    IDxcBlob *as_it_comes = assemble(tools, kModule, words);
    if (!as_it_comes)
    {
        std::printf("2. Microsoft's assembler: %s\n", words.c_str());
        return 4;
    }
    const bool valid_as_it_comes = validate(tools, as_it_comes, words, false);
    std::printf("2. the module calling the eleven functions as the program's shaders do: Microsoft's validator: %s\n",
                valid_as_it_comes ? "valid" : "");
    if (!valid_as_it_comes)
        std::printf("%s\n", words.c_str());
    std::string text = disassemble(tools, as_it_comes);
    release(as_it_comes);
    const door::HeadFxd head = door::module_head_fxd(text);
    std::printf("   module_head_fxd: the target name %s, 32 lanes %s, %u handle(s), the note %s\n",
                head.target_written ? "written" : "not written", head.lanes_written ? "written" : "not written",
                head.handles_written, head.note_taken_out ? "taken out" : "kept");
    const door::ArithmeticFxd arithmetic = door::xbox_arithmetic_fxd(text);
    print_arithmetic(arithmetic);
    // WHIWHI_ARITH_TEXT names a file for the written text, to read it afterwards (the module is this file's own).
    wchar_t keep[MAX_PATH] = {};
    const DWORD keep_length = GetEnvironmentVariableW(L"WHIWHI_ARITH_TEXT", keep, MAX_PATH);
    if (keep_length > 0 && keep_length < MAX_PATH)
    {
        FILE *file = nullptr;
        if (_wfopen_s(&file, keep, L"wb") == 0 && file)
        {
            std::fwrite(text.data(), 1, text.size(), file);
            std::fclose(file);
        }
    }
    IDxcBlob *windows_form = assemble(tools, text, words);
    if (!windows_form)
    {
        std::printf("   Microsoft's assembler: %s\n", words.c_str());
        return 5;
    }
    const bool valid = validate(tools, windows_form, words);
    std::printf("   Microsoft's assembler made %zu bytes; Microsoft's validator: %s\n", windows_form->GetBufferSize(),
                valid ? "valid, and signed" : words.c_str());
    if (!valid)
        return 6;

    // 3. and 4. On the card, every value against AMD's definition.
    std::printf("3. Windows' own Direct3D 12, %u threads:\n", kThreads);
    Card card;
    if (!open_card(card))
        return 7;
    std::vector<uint32_t> got;
    if (!run(card, windows_form, got))
        return 8;
    std::map<uint32_t, unsigned> lanes;
    for (uint32_t t = 0; t < kThreads; ++t)
        lanes[got[static_cast<size_t>(t) * kOutputs]]++;
    std::printf("4. lane numbers 0 to %u (the note asks for 32 lanes); the values against AMD's definition:\n",
                lanes.empty() ? 0u : lanes.rbegin()->first);
    std::vector<Tally> tally;
    const unsigned different = compare(got, tally);
    print_tally(tally);
    const bool holds = flag_valid && flag_written.wave_flag_added && valid && different == 0 &&
                       !lanes.empty() && lanes.rbegin()->first == 31;

    // 5. For comparison: 64 lanes.
    std::string variant;
    if (lanes_variant(text, 64, variant))
    {
        IDxcBlob *wide = assemble(tools, variant, words);
        if (wide && validate(tools, wide, words))
        {
            std::printf("5. for comparison, the same written module with the lane count 64:\n");
            std::vector<uint32_t> wide_got;
            if (run(card, wide, wide_got))
            {
                std::map<uint32_t, unsigned> wide_lanes;
                for (uint32_t t = 0; t < kThreads; ++t)
                    wide_lanes[wide_got[static_cast<size_t>(t) * kOutputs]]++;
                const unsigned wide_different = compare(wide_got, tally);
                std::printf("   lane numbers 0 to %u; %u value(s) different from AMD's definition\n",
                            wide_lanes.empty() ? 0u : wide_lanes.rbegin()->first, wide_different);
                print_tally(tally);
            }
        }
        release(wide);
    }
    release(windows_form);
    std::printf("%s\n", holds ? "it holds" : "it does not hold");
    return holds ? 0 : 1;
}
