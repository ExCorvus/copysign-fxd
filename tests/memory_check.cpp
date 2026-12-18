// The check of xbox_memory_fxd outside the game, with Microsoft's own tools and Windows' own Direct3D 12. No game data:
// the module it works on is written in this file. Built by door\build.cmd, run with "door\build.cmd memcheck".
//
// The program's memory is played here by one buffer of 1 MB on the card, at its GPU virtual address B. The window over
// it has a raw view every 64 KB (a step of 16 bits, so that the addresses reach several views), at the descriptor
// table's places 3 to 18; each view is 128 KB long (the last one 64 KB, to the buffer's end). At the runtime the step is
// 31 bits, a view every 2 GB.
//
// The module calls the twelve functions in the program's own form (its values unnamed, its head as the program's
// shaders come), with addresses as the program makes them: from the root constants (64-bit values read as rows of the
// constant buffer), from a table of pointers in the memory (two words made into one address), and from a loaded word.
// Thread t:
//   loads one dword at A + 4t, two at A + 8(t % 1000), three at A + 12(t % 1000), four at A + 0xFFF8 - 16(t % 64)
//   (for t % 64 = 0 across the first 64 KB step), one with the scalar load at A + 20, one through the table's pointer
//   (t % 16) at + 4(t % 32), and one at A + (the first word & 0xFFFC);
//   adds 1 to the word at X and takes 1 from the word at X + 4 (atomic, the words before them kept);
//   takes the float maximum and minimum of a float of its own into bin t % 16 at X + 0x100 and X + 0x200;
//   stores sixteen words at O + 64t: what it loaded, the words before its subtraction and its addition, and a
//   constant, with stores of four, three and one dword;
//   stores the constant { 11, 22, 33 } at X + 0x400 + 12(t % 16) and four zeros at X + 0x500 + 16(t % 8).
// The floats of the bins: bins 0-3 the zeros of both signs and NaNs of both signs; 4-7 denormals of both signs and
// zeros; 8-11 ordinary numbers of both signs and a NaN; 12-15 the infinities, the largest numbers of both signs and a
// NaN.
//
// 1. The module read back as text by Microsoft's disassembler, its head written by module_head_fxd and the twelve
//    functions by xbox_memory_fxd with the window, made again and signed.
// 2. Windows' own Direct3D 12 with the Agility SDK's runtime in .\D3D12\ runs it on the card over 4,096 threads, with
//    the window's views in a shader-visible view table and a root signature that lets the shader take them from
//    there.
// 3. The whole buffer is compared with the instructions as AMD defines them: loads and stores of dwords; the
//    integer atomics give back the word before them (the 4,096 words before the additions are 7 to 4,102 in some
//    order); the float maximum and minimum in the order of floats, -0 below +0, a NaN value changing nothing.
//
// Exit code 0 when all of it holds.

#define NOMINMAX
#include "microsoft_tools.hpp"
#include "module_head_fxd.hpp"
#include "xbox_arithmetic_fxd.hpp"
#include "xbox_lane_fxd.hpp"
#include "xbox_memory_fxd.hpp"

#include <windows.h>

#include <initguid.h>

#include <d3d12.h>
#include <dxgi1_6.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace
{
constexpr UINT kAgilityVersion = 621;
constexpr uint32_t kThreads = 4096;
constexpr uint32_t kSize = 1u << 20;   // the buffer that plays the program's memory
constexpr uint32_t kA = 0x00000;       // what the threads load
constexpr uint32_t kT = 0x30000;       // the table of pointers
constexpr uint32_t kO = 0x40000;       // what the threads store, 64 bytes each
constexpr uint32_t kX = 0xF0000;       // the atomics and the constant stores
constexpr uint32_t kStepBits = 16;     // a view every 64 KB
constexpr uint32_t kFirstView = 3;     // at the view table's places 3 to 18
constexpr uint32_t kViews = kSize >> kStepBits;
// The root-view form (WHIWHI_DOOR_ROOT_VIEWS set): six root views in space 0x5756 and the window table as root
// constants at b0 in the same space. Window 0 is a view for the graphics side only, as the weave lays it on Windows'
// own Direct3D 12: it starts 4 GiB above the buffer (V = B + 4 GiB) and root view 0 is its page table, one word for
// each 64 KB page, the buffer's address of the page it shows divided by 64 KB. The pointers in the root constants
// name the view (V + offset), so every one of them goes through the page table to the buffer; the pointers stored in
// the memory name the buffer itself. Windows 1 to 4 lie over the buffer, 256 KB each; window 5 is left empty.
constexpr uint32_t kRootViews = 6;
constexpr uint32_t kRootSpace = 0x5756;
constexpr uint32_t kWindowBytes = 0x40000;
constexpr uint64_t kViewAbove = 1ull << 32;
bool g_views_form = false;

const char *const kModule = R"(target datalayout = "e-m:e-p:32:32-i1:32-i8:32-i16:32-i32:32-i64:64-f16:32-f32:32-f64:64-n8:16:32:64"
target triple = "dxil-ms-xb2"

%dx.types.Handle = type { i8* }
%dx.types.CBufRet.i64 = type { i64, i64 }
%struct.Root = type { [16 x i32] }

define void @main() {
  %1 = call %dx.types.Handle @dx.op.createHandle(i32 57, i8 2, i32 0, i32 0, i1 false)
  %2 = call %dx.types.CBufRet.i64 @dx.op.cbufferLoadLegacy.i64(i32 59, %dx.types.Handle %1, i32 0)
  %3 = extractvalue %dx.types.CBufRet.i64 %2, 0
  %4 = extractvalue %dx.types.CBufRet.i64 %2, 1
  %5 = call %dx.types.CBufRet.i64 @dx.op.cbufferLoadLegacy.i64(i32 59, %dx.types.Handle %1, i32 1)
  %6 = extractvalue %dx.types.CBufRet.i64 %5, 0
  %7 = extractvalue %dx.types.CBufRet.i64 %5, 1
  %8 = call i32 @dx.op.threadId.i32(i32 93, i32 0)
  %9 = zext i32 %8 to i64
  %10 = shl i64 %9, 2
  %11 = add i64 %3, %10
  %12 = call i32 @xbox.global_load_dword_with_cache(i32 356, i64 %11, i32 undef, i32 undef)
  %13 = urem i32 %8, 1000
  %14 = zext i32 %13 to i64
  %15 = shl i64 %14, 3
  %16 = add i64 %3, %15
  %17 = call { i32, i32 } @xbox.global_load_dwordx2_with_cache(i32 357, i64 %16, i32 undef, i32 undef)
  %18 = extractvalue { i32, i32 } %17, 0
  %19 = extractvalue { i32, i32 } %17, 1
  %20 = mul i64 %14, 12
  %21 = add i64 %3, %20
  %22 = call { i32, i32, i32 } @xbox.global_load_dwordx3_with_cache(i32 358, i64 %21, i32 undef, i32 undef)
  %23 = extractvalue { i32, i32, i32 } %22, 0
  %24 = extractvalue { i32, i32, i32 } %22, 1
  %25 = extractvalue { i32, i32, i32 } %22, 2
  %26 = and i32 %8, 63
  %27 = zext i32 %26 to i64
  %28 = shl i64 %27, 4
  %29 = sub i64 65528, %28
  %30 = add i64 %3, %29
  %31 = call { i32, i32, i32, i32 } @xbox.global_load_dwordx4_with_cache(i32 359, i64 %30, i32 undef, i32 undef)
  %32 = extractvalue { i32, i32, i32, i32 } %31, 0
  %33 = extractvalue { i32, i32, i32, i32 } %31, 1
  %34 = extractvalue { i32, i32, i32, i32 } %31, 2
  %35 = extractvalue { i32, i32, i32, i32 } %31, 3
  %36 = add i64 %3, 20
  %37 = call i32 @xbox.s_load_dword_with_cache(i32 364, i64 %36, i32 undef, i32 undef)
  %38 = and i32 %8, 15
  %39 = zext i32 %38 to i64
  %40 = shl i64 %39, 3
  %41 = add i64 %6, %40
  %42 = call { i32, i32 } @xbox.global_load_dwordx2_with_cache(i32 357, i64 %41, i32 undef, i32 undef)
  %43 = extractvalue { i32, i32 } %42, 0
  %44 = extractvalue { i32, i32 } %42, 1
  %45 = zext i32 %43 to i64
  %46 = zext i32 %44 to i64
  %47 = shl i64 %46, 32
  %48 = or i64 %47, %45
  %49 = and i32 %8, 31
  %50 = zext i32 %49 to i64
  %51 = shl i64 %50, 2
  %52 = add i64 %48, %51
  %53 = call i32 @xbox.global_load_dword_with_cache(i32 356, i64 %52, i32 undef, i32 undef)
  %54 = and i32 %12, 65532
  %55 = zext i32 %54 to i64
  %56 = add i64 %55, %3
  %57 = call i32 @xbox.global_load_dword_with_cache(i32 356, i64 %56, i32 undef, i32 undef)
  %58 = add i64 %7, 0
  %59 = call i32 @xbox.global_atomic_add(i32 355, i64 %58, i32 1)
  %60 = add i64 %7, 4
  %61 = call i32 @xbox.global_atomic_sub(i32 367, i64 %60, i32 1)
  %62 = add i32 %8, 2048
  %63 = zext i32 %62 to i64
  %64 = shl i64 %63, 2
  %65 = add i64 %3, %64
  %66 = call i32 @xbox.global_load_dword_with_cache(i32 356, i64 %65, i32 undef, i32 undef)
  %67 = bitcast i32 %66 to float
  %68 = shl i64 %39, 2
  %69 = add i64 %7, 256
  %70 = add i64 %69, %68
  %71 = call float @xbox.global_atomic_fmax(i32 369, i64 %70, float %67)
  %72 = add i64 %7, 512
  %73 = add i64 %72, %68
  %74 = call float @xbox.global_atomic_fmin(i32 368, i64 %73, float %67)
  %75 = shl i64 %9, 6
  %76 = add i64 %4, %75
  %77 = insertvalue { i32, i32, i32, i32 } undef, i32 %12, 0
  %78 = insertvalue { i32, i32, i32, i32 } %77, i32 %18, 1
  %79 = insertvalue { i32, i32, i32, i32 } %78, i32 %19, 2
  %80 = insertvalue { i32, i32, i32, i32 } %79, i32 %23, 3
  call void @xbox.global_store_dwordx4_with_cache(i32 363, i64 %76, { i32, i32, i32, i32 } %80, i32 undef, i32 undef)
  %81 = add i64 %76, 16
  %82 = insertvalue { i32, i32, i32, i32 } undef, i32 %24, 0
  %83 = insertvalue { i32, i32, i32, i32 } %82, i32 %25, 1
  %84 = insertvalue { i32, i32, i32, i32 } %83, i32 %32, 2
  %85 = insertvalue { i32, i32, i32, i32 } %84, i32 %33, 3
  call void @xbox.global_store_dwordx4_with_cache(i32 363, i64 %81, { i32, i32, i32, i32 } %85, i32 undef, i32 undef)
  %86 = add i64 %76, 32
  %87 = insertvalue { i32, i32, i32, i32 } undef, i32 %34, 0
  %88 = insertvalue { i32, i32, i32, i32 } %87, i32 %35, 1
  %89 = insertvalue { i32, i32, i32, i32 } %88, i32 %37, 2
  %90 = insertvalue { i32, i32, i32, i32 } %89, i32 %53, 3
  call void @xbox.global_store_dwordx4_with_cache(i32 363, i64 %86, { i32, i32, i32, i32 } %90, i32 undef, i32 undef)
  %91 = add i64 %76, 48
  %92 = insertvalue { i32, i32, i32 } undef, i32 %57, 0
  %93 = insertvalue { i32, i32, i32 } %92, i32 %61, 1
  %94 = insertvalue { i32, i32, i32 } %93, i32 305419896, 2
  call void @xbox.global_store_dwordx3_with_cache(i32 362, i64 %91, { i32, i32, i32 } %94, i32 undef, i32 undef)
  %95 = add i64 %76, 60
  call void @xbox.global_store_dword_with_cache(i32 360, i64 %95, i32 %59, i32 undef, i32 undef)
  %96 = mul i64 %39, 12
  %97 = add i64 %7, 1024
  %98 = add i64 %97, %96
  call void @xbox.global_store_dwordx3_with_cache(i32 362, i64 %98, { i32, i32, i32 } { i32 11, i32 22, i32 33 }, i32 undef, i32 undef)
  %99 = and i32 %8, 7
  %100 = zext i32 %99 to i64
  %101 = shl i64 %100, 4
  %102 = add i64 %7, 1280
  %103 = add i64 %102, %101
  call void @xbox.global_store_dwordx4_with_cache(i32 363, i64 %103, { i32, i32, i32, i32 } zeroinitializer, i32 undef, i32 undef)
  ret void
}

declare i32 @dx.op.threadId.i32(i32, i32) #0

declare %dx.types.Handle @dx.op.createHandle(i32, i8, i32, i32, i1) #1

declare %dx.types.CBufRet.i64 @dx.op.cbufferLoadLegacy.i64(i32, %dx.types.Handle, i32) #1

declare i32 @xbox.global_load_dword_with_cache(i32, i64, i32, i32) #2

declare { i32, i32 } @xbox.global_load_dwordx2_with_cache(i32, i64, i32, i32) #2

declare { i32, i32, i32 } @xbox.global_load_dwordx3_with_cache(i32, i64, i32, i32) #2

declare { i32, i32, i32, i32 } @xbox.global_load_dwordx4_with_cache(i32, i64, i32, i32) #2

declare i32 @xbox.s_load_dword_with_cache(i32, i64, i32, i32) #2

declare void @xbox.global_store_dword_with_cache(i32, i64, i32, i32, i32) #2

declare void @xbox.global_store_dwordx3_with_cache(i32, i64, { i32, i32, i32 }, i32, i32) #2

declare void @xbox.global_store_dwordx4_with_cache(i32, i64, { i32, i32, i32, i32 }, i32, i32) #2

declare i32 @xbox.global_atomic_add(i32, i64, i32) #2

declare i32 @xbox.global_atomic_sub(i32, i64, i32) #2

declare float @xbox.global_atomic_fmax(i32, i64, float) #2

declare float @xbox.global_atomic_fmin(i32, i64, float) #2

attributes #0 = { nounwind readnone }
attributes #1 = { nounwind readonly }
attributes #2 = { nounwind }

!llvm.ident = !{!0}
!dx.version = !{!1}
!dx.valver = !{!2}
!dx.shaderModel = !{!3}
!dx.resources = !{!4}
!dx.entryPoints = !{!7}
!xbox.compiler.options = !{!10, !11}

!0 = !{!"whiwhi door: a hand-made check module"}
!1 = !{i32 1, i32 5}
!2 = !{i32 1, i32 8}
!3 = !{!"cs", i32 6, i32 5}
!4 = !{null, null, !5, null}
!5 = !{!6}
!6 = !{i32 0, %struct.Root* undef, !"", i32 0, i32 0, i32 1, i32 64, null}
!7 = !{void ()* @main, !"main", null, !4, !8}
!8 = !{i32 0, i64 1048576, i32 4, !9}
!9 = !{i32 64, i32 1, i32 1}
!10 = !{!"__XBOX_INLINE_SOURCE", !"1"}
!11 = !{!"__XBOX_ENABLE_WAVE32", !"1"}
)";

uint32_t mixed(uint32_t v)
{
    v ^= v >> 16;
    v *= 0x7feb352du;
    v ^= v >> 15;
    v *= 0x846ca68bu;
    v ^= v >> 16;
    return v;
}

// The float bits of thread t, by its bin t % 16 and its round t / 16.
uint32_t float_of(uint32_t t)
{
    static const uint32_t zeros[] = {0x00000000u, 0x80000000u, 0x7FC00000u, 0xFFC12345u};
    static const uint32_t denormals[] = {0x00000001u, 0x80000001u, 0x00000000u, 0x80000000u, 0x00000003u, 0x80000002u};
    static const uint32_t numbers[] = {0xC0700000u, 0x40200000u, 0xBF800000u, 0x3F800000u,
                                       0x7FC00000u, 0x12345678u, 0x92345678u};
    static const uint32_t large[] = {0x7F800000u, 0xFF800000u, 0x7F7FFFFFu, 0xFF7FFFFFu, 0xFFC12345u, 0x40490FDBu};
    const uint32_t bin = t % 16;
    const uint32_t round = t / 16;
    if (bin < 4)
        return zeros[round % 4];
    if (bin < 8)
        return denormals[round % 6];
    if (bin < 12)
        return numbers[round % 7];
    return large[round % 6];
}

bool is_nan(uint32_t bits)
{
    return (bits & 0x7F800000u) == 0x7F800000u && (bits & 0x007FFFFFu) != 0;
}

// The order of floats, -0 below +0, as an unsigned key (NaNs are not given one).
uint32_t order_key(uint32_t bits)
{
    return (bits & 0x80000000u) ? ~bits : (bits | 0x80000000u);
}

// The memory before the run (words), for the buffer's GPU virtual address `base`.
std::vector<uint32_t> memory_before(uint64_t base)
{
    std::vector<uint32_t> words(kSize / 4);
    for (uint32_t i = 0; i < words.size(); ++i)
        words[i] = mixed(i + 0x5EEDu);
    for (uint32_t t = 0; t < kThreads; ++t)
        words[(kA / 4) + 2048 + t] = float_of(t);
    for (uint32_t k = 0; k < 16; ++k)
    {
        const uint64_t pointer = base + kA + 0x1000ull * k;
        words[kT / 4 + 2 * k] = static_cast<uint32_t>(pointer);
        words[kT / 4 + 2 * k + 1] = static_cast<uint32_t>(pointer >> 32);
    }
    words[kX / 4] = 7;
    words[kX / 4 + 1] = 5000;
    for (uint32_t b = 0; b < 16; ++b)
    {
        words[(kX + 0x100) / 4 + b] = b < 4 ? 0x80000000u : 0xF149F2CAu; // -0, -1e30
        words[(kX + 0x200) / 4 + b] = b < 4 ? 0x00000000u : 0x7149F2CAu; // +0, +1e30
    }
    return words;
}

// The memory after the run, as AMD's instructions define it; the words the atomics gave back, which come in an order
// of their own, are checked apart and left out here (`apart`).
std::vector<uint32_t> memory_after(const std::vector<uint32_t> &before, std::vector<bool> &apart)
{
    std::vector<uint32_t> after = before;
    apart.assign(before.size(), false);
    const auto w = [&](uint64_t byte) { return before[static_cast<size_t>(byte / 4)]; };
    for (uint32_t t = 0; t < kThreads; ++t)
    {
        const uint32_t m = t % 1000;
        const uint64_t a6 = kA + 0xFFF8u - 16u * (t % 64);
        const uint32_t v0 = w(kA + 4ull * t);
        const uint32_t k = t % 16;
        const uint64_t q = 0x1000ull * k; // the table's pointer, from the buffer's start
        uint32_t *o = &after[(kO + 64ull * t) / 4];
        o[0] = v0;
        o[1] = w(kA + 8ull * m);
        o[2] = w(kA + 8ull * m + 4);
        o[3] = w(kA + 12ull * m);
        o[4] = w(kA + 12ull * m + 4);
        o[5] = w(kA + 12ull * m + 8);
        o[6] = w(a6);
        o[7] = w(a6 + 4);
        o[8] = w(a6 + 8);
        o[9] = w(a6 + 12);
        o[10] = w(kA + 20);
        o[11] = w(q + 4ull * (t % 32));
        o[12] = w(kA + (v0 & 0xFFFCu));
        o[13] = 0; // the word before the subtraction: apart
        apart[(kO + 64ull * t) / 4 + 13] = true;
        o[14] = 0x12345678u;
        o[15] = 0; // the word before the addition: apart
        apart[(kO + 64ull * t) / 4 + 15] = true;
    }
    after[kX / 4] = 7 + kThreads;
    after[kX / 4 + 1] = 5000 - kThreads;
    for (uint32_t b = 0; b < 16; ++b)
    {
        uint32_t high = before[(kX + 0x100) / 4 + b];
        uint32_t low = before[(kX + 0x200) / 4 + b];
        for (uint32_t t = b; t < kThreads; t += 16)
        {
            const uint32_t f = float_of(t);
            if (is_nan(f))
                continue;
            if (order_key(f) > order_key(high))
                high = f;
            if (order_key(f) < order_key(low))
                low = f;
        }
        after[(kX + 0x100) / 4 + b] = high;
        after[(kX + 0x200) / 4 + b] = low;
    }
    for (uint32_t k = 0; k < 16; ++k)
    {
        after[(kX + 0x400) / 4 + 3 * k] = 11;
        after[(kX + 0x400) / 4 + 3 * k + 1] = 22;
        after[(kX + 0x400) / 4 + 3 * k + 2] = 33;
    }
    for (uint32_t k = 0; k < 32; ++k)
        after[(kX + 0x500) / 4 + k] = 0;
    return after;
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
    ID3D12Resource *memory = nullptr;
    ID3D12DescriptorHeap *heap = nullptr;
    ID3D12Resource *pages = nullptr; // the view's page table (the root-view form)
};

bool open_card(Card &card)
{
    HMODULE d3d12 = LoadLibraryW(L"d3d12.dll");
    HMODULE dxgi = LoadLibraryW(L"dxgi.dll");
    if (!d3d12 || !dxgi)
        return false;
    auto get_interface = reinterpret_cast<PFN_D3D12_GET_INTERFACE>(GetProcAddress(d3d12, "D3D12GetInterface"));
    auto create_device = reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(GetProcAddress(d3d12, "D3D12CreateDevice"));
    auto serialize = reinterpret_cast<PFN_D3D12_SERIALIZE_VERSIONED_ROOT_SIGNATURE>(
        GetProcAddress(d3d12, "D3D12SerializeVersionedRootSignature"));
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
    D3D12_FEATURE_DATA_D3D12_OPTIONS options = {};
    card.device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &options, sizeof(options));
    std::printf("   the device is on %ls; resource binding tier %d\n", adapter_desc.Description,
                static_cast<int>(options.ResourceBindingTier));

    // The root signature: sixteen root constants at b0 (the program's own kind of root parameter), and the shader may
    // take its views from the view table by their places.
    D3D12_ROOT_PARAMETER1 parameters[2 + kRootViews] = {};
    D3D12_ROOT_PARAMETER1 &parameter = parameters[0];
    parameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameter.Constants.ShaderRegister = 0;
    parameter.Constants.RegisterSpace = 0;
    parameter.Constants.Num32BitValues = 16;
    parameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    // The root-view form: the window table (4 words a view) and the root views, after the program's own.
    parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameters[1].Constants.ShaderRegister = 0;
    parameters[1].Constants.RegisterSpace = kRootSpace;
    parameters[1].Constants.Num32BitValues = 4 * kRootViews;
    for (uint32_t i = 0; i < kRootViews; ++i)
    {
        parameters[2 + i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
        parameters[2 + i].Descriptor.ShaderRegister = i;
        parameters[2 + i].Descriptor.RegisterSpace = kRootSpace;
        parameters[2 + i].Descriptor.Flags = D3D12_ROOT_DESCRIPTOR_FLAG_DATA_VOLATILE;
    }
    D3D12_VERSIONED_ROOT_SIGNATURE_DESC root_desc = {};
    root_desc.Version = D3D_ROOT_SIGNATURE_VERSION_1_1;
    root_desc.Desc_1_1.NumParameters = g_views_form ? 2 + kRootViews : 1;
    root_desc.Desc_1_1.pParameters = parameters;
    root_desc.Desc_1_1.Flags = D3D12_ROOT_SIGNATURE_FLAG_CBV_SRV_UAV_HEAP_DIRECTLY_INDEXED;
    ID3DBlob *root_blob = nullptr;
    ID3DBlob *root_error = nullptr;
    hr = serialize(&root_desc, &root_blob, &root_error);
    if (SUCCEEDED(hr))
        hr = card.device->CreateRootSignature(0, root_blob->GetBufferPointer(), root_blob->GetBufferSize(),
                                              IID_PPV_ARGS(&card.root));
    std::printf("   the root signature (16 root constants, views from the table by their places): 0x%08lx\n",
                static_cast<unsigned long>(hr));
    release(root_blob);
    release(root_error);
    if (FAILED(hr))
        return false;
    D3D12_COMMAND_QUEUE_DESC queue_desc = {};
    queue_desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    if (FAILED(card.device->CreateCommandQueue(&queue_desc, IID_PPV_ARGS(&card.queue))))
        return false;

    // The buffer that plays the program's memory, and the window's views over it.
    card.memory = make_buffer(card.device, D3D12_HEAP_TYPE_DEFAULT, kSize, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
                              D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_DESCRIPTOR_HEAP_DESC heap_desc = {};
    heap_desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heap_desc.NumDescriptors = kFirstView + kViews;
    heap_desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (!card.memory || FAILED(card.device->CreateDescriptorHeap(&heap_desc, IID_PPV_ARGS(&card.heap))))
        return false;
    if (g_views_form)
    {
        // The view's page table: memory the processor writes and the card reads, as the weave makes it.
        D3D12_HEAP_PROPERTIES custom = {};
        custom.Type = D3D12_HEAP_TYPE_CUSTOM;
        custom.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_WRITE_COMBINE;
        custom.MemoryPoolPreference = D3D12_MEMORY_POOL_L0;
        D3D12_RESOURCE_DESC desc = {};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width = (kSize >> 16) * 4;
        desc.Height = 1;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.SampleDesc.Count = 1;
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        void *words = nullptr;
        if (FAILED(card.device->CreateCommittedResource(&custom, D3D12_HEAP_FLAG_NONE, &desc,
                                                        D3D12_RESOURCE_STATE_COMMON, nullptr,
                                                        IID_PPV_ARGS(&card.pages))) ||
            FAILED(card.pages->Map(0, nullptr, &words)))
            return false;
        const uint64_t base = card.memory->GetGPUVirtualAddress();
        for (uint32_t i = 0; i < (kSize >> 16); ++i)
            static_cast<uint32_t *>(words)[i] = static_cast<uint32_t>((base + (static_cast<uint64_t>(i) << 16)) >> 16);
        card.pages->Unmap(0, nullptr);
    }
    const UINT step = card.device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    D3D12_CPU_DESCRIPTOR_HANDLE place = card.heap->GetCPUDescriptorHandleForHeapStart();
    for (uint32_t k = 0; k < kViews; ++k)
    {
        const uint64_t first = (static_cast<uint64_t>(k) << kStepBits) / 4;
        const uint64_t words = std::min<uint64_t>((2ull << kStepBits) / 4, kSize / 4 - first);
        D3D12_UNORDERED_ACCESS_VIEW_DESC view = {};
        view.Format = DXGI_FORMAT_R32_TYPELESS;
        view.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
        view.Buffer.FirstElement = first;
        view.Buffer.NumElements = static_cast<UINT>(words);
        view.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;
        D3D12_CPU_DESCRIPTOR_HANDLE at = place;
        at.ptr += static_cast<SIZE_T>(kFirstView + k) * step;
        card.device->CreateUnorderedAccessView(card.memory, nullptr, &view, at);
    }
    return true;
}

bool run(Card &card, IDxcBlob *container, const std::vector<uint32_t> &before, std::vector<uint32_t> &read_back)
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
    ID3D12Resource *upload = make_buffer(device, D3D12_HEAP_TYPE_UPLOAD, kSize, D3D12_RESOURCE_FLAG_NONE,
                                         D3D12_RESOURCE_STATE_GENERIC_READ);
    ID3D12Resource *readback = make_buffer(device, D3D12_HEAP_TYPE_READBACK, kSize, D3D12_RESOURCE_FLAG_NONE,
                                           D3D12_RESOURCE_STATE_COPY_DEST);
    void *mapped = nullptr;
    if (!upload || !readback || FAILED(upload->Map(0, nullptr, &mapped)))
        return false;
    std::memcpy(mapped, before.data(), kSize);
    upload->Unmap(0, nullptr);
    ID3D12CommandAllocator *allocator = nullptr;
    ID3D12GraphicsCommandList *list = nullptr;
    ID3D12Fence *fence = nullptr;
    if (FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) ||
        FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, pipeline,
                                         IID_PPV_ARGS(&list))) ||
        FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))))
        return false;
    list->CopyBufferRegion(card.memory, 0, upload, 0, kSize);
    D3D12_RESOURCE_BARRIER barrier = {};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = card.memory;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    list->ResourceBarrier(1, &barrier);
    ID3D12DescriptorHeap *heaps[] = {card.heap};
    list->SetDescriptorHeaps(1, heaps);
    list->SetComputeRootSignature(card.root);
    const uint64_t base = card.memory->GetGPUVirtualAddress();
    const uint64_t named = g_views_form ? base + kViewAbove : base; // the root constants name the view
    const uint64_t pointers[4] = {named + kA, named + kO, named + kT, named + kX};
    uint32_t constants[16] = {};
    std::memcpy(constants, pointers, sizeof(pointers));
    list->SetComputeRoot32BitConstants(0, 16, constants, 0);
    if (g_views_form)
    {
        uint32_t table[4 * kRootViews] = {};
        // Window 0: the view, with its page table as root view 0.
        table[0] = static_cast<uint32_t>(named);
        table[1] = static_cast<uint32_t>(named >> 32);
        table[2] = kSize;
        table[3] = 0;
        list->SetComputeRootUnorderedAccessView(2, card.pages->GetGPUVirtualAddress());
        for (uint32_t i = 1; i < kRootViews; ++i)
        {
            const bool used = i - 1 < kSize / kWindowBytes;
            const uint64_t start = used ? base + (i - 1) * kWindowBytes : 0;
            table[4 * i] = static_cast<uint32_t>(start);
            table[4 * i + 1] = static_cast<uint32_t>(start >> 32);
            table[4 * i + 2] = used ? kWindowBytes : 0;
            list->SetComputeRootUnorderedAccessView(2 + i, used ? start : base);
        }
        list->SetComputeRoot32BitConstants(1, 4 * kRootViews, table, 0);
    }
    list->Dispatch(kThreads / 64, 1, 1);
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    list->ResourceBarrier(1, &barrier);
    list->CopyBufferRegion(readback, 0, card.memory, 0, kSize);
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
    if (finished && SUCCEEDED(readback->Map(0, nullptr, &mapped)))
    {
        read_back.assign(static_cast<const uint32_t *>(mapped), static_cast<const uint32_t *>(mapped) + kSize / 4);
        readback->Unmap(0, nullptr);
    }
    release(fence);
    release(list);
    release(allocator);
    release(readback);
    release(upload);
    release(pipeline);
    return finished && !read_back.empty();
}

// Compares a region of words; prints its count and up to three differences. Returns how many differ.
unsigned compare_region(const char *name, const std::vector<uint32_t> &got, const std::vector<uint32_t> &want,
                        const std::vector<bool> &apart, uint32_t from, uint32_t to)
{
    unsigned same = 0, different = 0, shown = 0;
    std::string differences;
    for (uint32_t i = from / 4; i < to / 4; ++i)
    {
        if (apart[i])
            continue;
        if (got[i] == want[i])
        {
            same++;
            continue;
        }
        different++;
        if (shown++ < 3)
        {
            char line[96];
            std::snprintf(line, sizeof(line), " (byte 0x%05x: 0x%08x, AMD's 0x%08x)", i * 4, got[i], want[i]);
            differences += line;
        }
    }
    std::printf("   %-58s %6u the same%s%s\n", name, same, different ? ", DIFFERENT:" : "", differences.c_str());
    return different;
}
} // namespace

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    AddVectoredExceptionHandler(1, name_the_fault);
    g_views_form = GetEnvironmentVariableW(L"WHIWHI_DOOR_ROOT_VIEWS", nullptr, 0) > 0;
    std::printf("[door] xbox_memory_fxd, checked outside the game with Microsoft's tools and Windows' own Direct3D 12\n");
    Microsoft tools;
    if (!load_microsoft(tools))
        return 2;
    std::string words;

    Card card;
    std::printf("1. the card:\n");
    if (!open_card(card))
        return 7;
    const uint64_t base = card.memory->GetGPUVirtualAddress();

    // The module, written with the window over the buffer.
    IDxcBlob *as_it_comes = assemble(tools, kModule, words);
    if (!as_it_comes)
    {
        std::printf("2. Microsoft's assembler: %s\n", words.c_str());
        return 4;
    }
    std::string text = disassemble(tools, as_it_comes);
    release(as_it_comes);
    const door::HeadFxd head = door::module_head_fxd(text);
    door::MemoryWindow window;
    window.base = base;
    window.first_view = kFirstView;
    window.step_bits = kStepBits;
    const door::MemoryFxd memory = g_views_form
                                       ? door::xbox_memory_fxd(text, door::MemoryRootViews{kRootViews, kRootSpace})
                                       : door::xbox_memory_fxd(text, window);
    if (g_views_form)
        std::printf("   the root-view form: %u root views in space 0x%x, windows of %u KB; used: %s\n", kRootViews,
                    kRootSpace, kWindowBytes >> 10, memory.root_views_used ? "yes" : "NO");
    unsigned written = 0;
    for (const auto &n : memory.written)
        written += n.second;
    std::printf("2. the module calling the twelve functions as the program's shaders do: module_head_fxd: the lane "
                "count %u, %u handle(s); xbox_memory_fxd: %u call(s) written (",
                head.lanes, head.handles_written, written);
    bool first = true;
    for (const auto &n : memory.written)
    {
        std::printf("%s%s %u", first ? "" : ", ", n.first.c_str(), n.second);
        first = false;
    }
    std::printf("); load results read %u; stored values read %u, with extractvalue %u; value lines taken out %u; "
                "declarations taken out %u; the pool flag %s\n",
                memory.results_read, memory.values_read, memory.values_extracted, memory.value_lines_removed,
                memory.declarations_removed, memory.heap_flag_added ? "added" : "not added");
    for (const auto &n : memory.not_yet)
        std::printf("   not written yet: %s %u\n", n.first.c_str(), n.second);
    if (!memory.not_yet_words.empty())
        std::printf("%s", memory.not_yet_words.c_str());
    // WHIWHI_MEMORY_TEXT names a file for the written text, to read it afterwards (the module is this file's own).
    wchar_t keep[MAX_PATH] = {};
    const DWORD keep_length = GetEnvironmentVariableW(L"WHIWHI_MEMORY_TEXT", keep, MAX_PATH);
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

    // On the card, and the whole buffer against AMD's definitions.
    std::printf("3. Windows' own Direct3D 12, %u threads, the window's %u views from the table's place %u:\n", kThreads,
                kViews, kFirstView);
    const std::vector<uint32_t> before = memory_before(base);
    std::vector<uint32_t> got;
    const bool ran = run(card, windows_form, before, got);
    release(windows_form);
    if (!ran)
        return 8;
    std::vector<bool> apart;
    const std::vector<uint32_t> want = memory_after(before, apart);
    std::printf("4. the buffer against AMD's definitions:\n");
    unsigned different = 0;
    different += compare_region("what is only read (the loads' words, the table)", got, want, apart, 0, kO);
    different += compare_region("the stores of four, three and one dword (loaded words)", got, want, apart, kO, kO + 0x40000);
    different += compare_region("the rest that is only read", got, want, apart, kO + 0x40000, kX);
    different += compare_region("the atomic addition and subtraction (the words after)", got, want, apart, kX, kX + 8);
    different += compare_region("the float maximum, 16 bins", got, want, apart, kX + 0x100, kX + 0x140);
    different += compare_region("the float minimum, 16 bins", got, want, apart, kX + 0x200, kX + 0x240);
    different += compare_region("the constant { 11, 22, 33 } and the zeros stored", got, want, apart, kX + 0x400,
                                kX + 0x580);
    different += compare_region("the atomics' region between (1 of 4)", got, want, apart, kX + 8, kX + 0x100);
    different += compare_region("the atomics' region between (2 of 4)", got, want, apart, kX + 0x140, kX + 0x200);
    different += compare_region("the atomics' region between (3 of 4)", got, want, apart, kX + 0x240, kX + 0x400);
    different += compare_region("the atomics' region between (4 of 4)", got, want, apart, kX + 0x580, kSize);
    // The words the atomics gave back: 7 to 4,102 before the additions, 5,000 down to 905 before the subtractions, each
    // once.
    std::vector<uint32_t> before_add, before_sub;
    for (uint32_t t = 0; t < kThreads; ++t)
    {
        before_sub.push_back(got[(kO + 64u * t) / 4 + 13]);
        before_add.push_back(got[(kO + 64u * t) / 4 + 15]);
    }
    std::sort(before_add.begin(), before_add.end());
    std::sort(before_sub.begin(), before_sub.end());
    bool add_once = true, sub_once = true;
    for (uint32_t i = 0; i < kThreads; ++i)
    {
        add_once = add_once && before_add[i] == 7 + i;
        sub_once = sub_once && before_sub[i] == 905 + i;
    }
    std::printf("   the words before the additions: 7 to 4,102, each once: %s; before the subtractions: 5,000 down to "
                "905, each once: %s\n",
                add_once ? "yes" : "NO", sub_once ? "yes" : "NO");
    std::printf("   %u word(s) different from AMD's definition\n", different);
    const bool holds = valid && memory.not_yet.empty() &&
                       (g_views_form ? memory.root_views_used : memory.heap_flag_added) && different == 0 && add_once &&
                       sub_once;
    std::printf("%s\n", holds ? "it holds" : "it does not hold");
    return holds ? 0 : 1;
}
