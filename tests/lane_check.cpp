// The check of xbox_lane_fxd outside the game, with Microsoft's own tools and Windows' own Direct3D 12. No game data:
// the modules it works on are written in this file. Built by door\build.cmd, run with "door\build.cmd lanecheck".
//
// The main module calls the nine lane functions in the program's own form, each with its number of the operation
// first; its values unnamed, the way Microsoft's disassembler prints the program's modules; its head as the program's
// shaders come (target 'dxil-ms-xb2', shader model 6.5, the note asking for 32 lanes). Thread t reads x, y, z, w at
// 16t of t0 and writes forty values at 160t of u0:
//   0, 1    its lane number and the lane count, by DXIL's own operations (to know each thread's wave and lane);
//   2       GetLaneID;
//   3-6     ReadLane of x at lane 31, of y at MakeUniform(z) + 5, of z at MakeUniform(w >> 26), of w at lane 40
//           (the lane number as a constant, and made of MakeUniform, as the program's shaders have it);
//   7       MakeUniform.i32 of x; 8 MakeUniform.i64 of 0 (the program's form); 9, 10 MakeUniform.i64 of x:y;
//   11-18   LaneSwizzle of x with the program's five patterns (AMD's broadcasts within groups of 2, 4, 8, 16 and 32
//           lanes) and with three more that use the or and xor masks;
//   19-22   Ballot64 of x & 1, read with extractvalue, by MBCNT64 and by S_BCNT1_U64;
//   23      V_CNDMASK_B32 with the mask Ballot64 of y & 48 (the eleven arithmetic functions' writer reads it);
//   24-26   MBCNT64 of a constant pair and of a pair made by insertvalue; S_BCNT1_U64 of a pair made by insertvalue;
//   27      WaveMin_U32 of y;
//   28      the program's prefix sum: five swizzles within 32 lanes, then ReadLane of lane 31 for lanes 32 to 63;
//   29-38   in a branch that the threads whose number is not a multiple of 4 take, so that a quarter of the lanes is
//           not active: LaneSwizzle of x (xor 1: some lanes read one that is not active), Ballot64 of y & 1 read with
//           extractvalue, MBCNT64 and S_BCNT1_U64 of it, MakeUniform.i32, WaveMin_U32, ReadLane at 31, two broadcasts;
//           the other threads write 0xDEADBEEF there.
//
// 1. A small module with GetLaneID and MakeUniform.i64 that says neither DXIL's wave operations flag nor its 64-bit
//    one: written, Microsoft's validator accepts it only with both, which the writing adds.
// 2. The main module read back as text by Microsoft's disassembler, its head written by module_head_fxd, the
//    V_CNDMASK_B32 by xbox_arithmetic_fxd and the nine lane functions by xbox_lane_fxd, made again and signed.
// 3. Windows' own Direct3D 12 with the Agility SDK's runtime in .\D3D12\ runs it on the card over 4,096 threads, in
//    each lane form there is: the note asking for 32 lanes; the note asking for none, in the vendor's form for AMD
//    (64 lanes, the default) and for NVIDIA (32 lanes).
// 4. Every value is compared with the instructions as AMD defines them (its ISA guides, its public LLVM backend),
//    worked out here wave by wave with the lanes the card reports.
//
// Exit code 0 when all of it holds.

#define NOMINMAX
#include "microsoft_tools.hpp"
#include "module_head_fxd.hpp"
#include "xbox_arithmetic_fxd.hpp"
#include "xbox_lane_fxd.hpp"

#include <windows.h>

#include <initguid.h>

#include <d3d12.h>
#include <dxgi1_6.h>

#include <algorithm>
#include <bitset>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace
{
constexpr UINT kAgilityVersion = 621;
constexpr uint32_t kThreads = 4096;
constexpr uint32_t kOutputs = 40;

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
  %10 = call i32 @dx.op.waveGetLaneIndex(i32 111)
  %11 = call i32 @dx.op.waveGetLaneCount(i32 112)
  %12 = call i32 @xbox.GetLaneID(i32 64)
  %13 = call i32 @xbox.ReadLane.i32(i32 51, i32 %6, i32 31)
  %14 = call i32 @xbox.MakeUniform.i32(i32 50, i32 %8)
  %15 = add i32 %14, 5
  %16 = call i32 @xbox.ReadLane.i32(i32 51, i32 %7, i32 %15)
  %17 = lshr i32 %9, 26
  %18 = call i32 @xbox.MakeUniform.i32(i32 50, i32 %17)
  %19 = call i32 @xbox.ReadLane.i32(i32 51, i32 %8, i32 %18)
  %20 = call i32 @xbox.ReadLane.i32(i32 51, i32 %9, i32 40)
  %21 = call i32 @xbox.MakeUniform.i32(i32 50, i32 %6)
  %22 = call i64 @xbox.MakeUniform.i64(i32 50, i64 0)
  %23 = trunc i64 %22 to i32
  %24 = zext i32 %6 to i64
  %25 = shl i64 %24, 32
  %26 = zext i32 %7 to i64
  %27 = or i64 %25, %26
  %28 = call i64 @xbox.MakeUniform.i64(i32 50, i64 %27)
  %29 = trunc i64 %28 to i32
  %30 = lshr i64 %28, 32
  %31 = trunc i64 %30 to i32
  %32 = call i32 @xbox.LaneSwizzle.i32(i32 53, i32 %6, i32 30)
  %33 = call i32 @xbox.LaneSwizzle.i32(i32 53, i32 %6, i32 60)
  %34 = call i32 @xbox.LaneSwizzle.i32(i32 53, i32 %6, i32 120)
  %35 = call i32 @xbox.LaneSwizzle.i32(i32 53, i32 %6, i32 240)
  %36 = call i32 @xbox.LaneSwizzle.i32(i32 53, i32 %6, i32 480)
  %37 = call i32 @xbox.LaneSwizzle.i32(i32 53, i32 %6, i32 1055)
  %38 = call i32 @xbox.LaneSwizzle.i32(i32 53, i32 %6, i32 5212)
  %39 = call i32 @xbox.LaneSwizzle.i32(i32 53, i32 %6, i32 31744)
  %40 = and i32 %6, 1
  %41 = icmp ne i32 %40, 0
  %42 = zext i1 %41 to i32
  %43 = call { i32, i32 } @xbox.Ballot64(i32 25, i32 %42)
  %44 = extractvalue { i32, i32 } %43, 0
  %45 = extractvalue { i32, i32 } %43, 1
  %46 = call i32 @xbox.MBCNT64(i32 107, { i32, i32 } %43)
  %47 = call i32 @xbox.S_BCNT1_U64(i32 130, { i32, i32 } %43)
  %48 = and i32 %7, 48
  %49 = call { i32, i32 } @xbox.Ballot64(i32 25, i32 %48)
  %50 = insertvalue { i32, i32 } undef, i32 %8, 0
  %51 = insertvalue { i32, i32 } %50, i32 %9, 1
  %52 = call i32 @xbox.V_CNDMASK_B32(i32 170, { i32, i32 } %49, { i32, i32 } %51)
  %53 = call i32 @xbox.MBCNT64(i32 107, { i32, i32 } { i32 -252645136, i32 252645135 })
  %54 = insertvalue { i32, i32 } undef, i32 %9, 0
  %55 = insertvalue { i32, i32 } %54, i32 %6, 1
  %56 = call i32 @xbox.MBCNT64(i32 107, { i32, i32 } %55)
  %57 = insertvalue { i32, i32 } undef, i32 %7, 0
  %58 = insertvalue { i32, i32 } %57, i32 %8, 1
  %59 = call i32 @xbox.S_BCNT1_U64(i32 130, { i32, i32 } %58)
  %60 = call i32 @xbox.WaveMin_U32(i32 113, i32 %7)
  %61 = and i32 %6, 65535
  %62 = and i32 %12, 1
  %63 = icmp ne i32 %62, 0
  %64 = call i32 @xbox.LaneSwizzle.i32(i32 53, i32 %61, i32 30)
  %65 = select i1 %63, i32 %64, i32 0
  %66 = add i32 %61, %65
  %67 = and i32 %12, 2
  %68 = icmp ne i32 %67, 0
  %69 = call i32 @xbox.LaneSwizzle.i32(i32 53, i32 %66, i32 60)
  %70 = select i1 %68, i32 %69, i32 0
  %71 = add i32 %66, %70
  %72 = and i32 %12, 4
  %73 = icmp ne i32 %72, 0
  %74 = call i32 @xbox.LaneSwizzle.i32(i32 53, i32 %71, i32 120)
  %75 = select i1 %73, i32 %74, i32 0
  %76 = add i32 %71, %75
  %77 = and i32 %12, 8
  %78 = icmp ne i32 %77, 0
  %79 = call i32 @xbox.LaneSwizzle.i32(i32 53, i32 %76, i32 240)
  %80 = select i1 %78, i32 %79, i32 0
  %81 = add i32 %76, %80
  %82 = and i32 %12, 16
  %83 = icmp ne i32 %82, 0
  %84 = call i32 @xbox.LaneSwizzle.i32(i32 53, i32 %81, i32 480)
  %85 = select i1 %83, i32 %84, i32 0
  %86 = add i32 %81, %85
  %87 = icmp ugt i32 %12, 31
  %88 = call i32 @xbox.ReadLane.i32(i32 51, i32 %86, i32 31)
  %89 = select i1 %87, i32 %88, i32 0
  %90 = add i32 %86, %89
  %91 = and i32 %3, 3
  %92 = icmp ne i32 %91, 0
  br i1 %92, label %93, label %106

; <label>:93
  %94 = call i32 @xbox.LaneSwizzle.i32(i32 53, i32 %6, i32 1055)
  %95 = and i32 %7, 1
  %96 = call { i32, i32 } @xbox.Ballot64(i32 25, i32 %95)
  %97 = extractvalue { i32, i32 } %96, 0
  %98 = extractvalue { i32, i32 } %96, 1
  %99 = call i32 @xbox.MBCNT64(i32 107, { i32, i32 } %96)
  %100 = call i32 @xbox.S_BCNT1_U64(i32 130, { i32, i32 } %96)
  %101 = call i32 @xbox.MakeUniform.i32(i32 50, i32 %6)
  %102 = call i32 @xbox.WaveMin_U32(i32 113, i32 %7)
  %103 = call i32 @xbox.ReadLane.i32(i32 51, i32 %8, i32 31)
  %104 = call i32 @xbox.LaneSwizzle.i32(i32 53, i32 %6, i32 480)
  %105 = call i32 @xbox.LaneSwizzle.i32(i32 53, i32 %6, i32 30)
  br label %106

; <label>:106
  %107 = phi i32 [ %94, %93 ], [ -559038737, %0 ]
  %108 = phi i32 [ %97, %93 ], [ -559038737, %0 ]
  %109 = phi i32 [ %98, %93 ], [ -559038737, %0 ]
  %110 = phi i32 [ %99, %93 ], [ -559038737, %0 ]
  %111 = phi i32 [ %100, %93 ], [ -559038737, %0 ]
  %112 = phi i32 [ %101, %93 ], [ -559038737, %0 ]
  %113 = phi i32 [ %102, %93 ], [ -559038737, %0 ]
  %114 = phi i32 [ %103, %93 ], [ -559038737, %0 ]
  %115 = phi i32 [ %104, %93 ], [ -559038737, %0 ]
  %116 = phi i32 [ %105, %93 ], [ -559038737, %0 ]
  %117 = mul i32 %3, 160
  %118 = add i32 %117, 16
  %119 = add i32 %117, 32
  %120 = add i32 %117, 48
  %121 = add i32 %117, 64
  %122 = add i32 %117, 80
  %123 = add i32 %117, 96
  %124 = add i32 %117, 112
  %125 = add i32 %117, 128
  %126 = add i32 %117, 144
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %1, i32 %117, i32 undef, i32 %10, i32 %11, i32 %12, i32 %13, i8 15, i32 4)
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %1, i32 %118, i32 undef, i32 %16, i32 %19, i32 %20, i32 %21, i8 15, i32 4)
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %1, i32 %119, i32 undef, i32 %23, i32 %29, i32 %31, i32 %32, i8 15, i32 4)
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %1, i32 %120, i32 undef, i32 %33, i32 %34, i32 %35, i32 %36, i8 15, i32 4)
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %1, i32 %121, i32 undef, i32 %37, i32 %38, i32 %39, i32 %44, i8 15, i32 4)
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %1, i32 %122, i32 undef, i32 %45, i32 %46, i32 %47, i32 %52, i8 15, i32 4)
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %1, i32 %123, i32 undef, i32 %53, i32 %56, i32 %59, i32 %60, i8 15, i32 4)
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %1, i32 %124, i32 undef, i32 %90, i32 %107, i32 %108, i32 %109, i8 15, i32 4)
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %1, i32 %125, i32 undef, i32 %110, i32 %111, i32 %112, i32 %113, i8 15, i32 4)
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %1, i32 %126, i32 undef, i32 %114, i32 %115, i32 %116, i32 0, i8 15, i32 4)
  ret void
}

declare i32 @dx.op.threadId.i32(i32, i32) #0

declare i32 @dx.op.waveGetLaneIndex(i32) #1

declare i32 @dx.op.waveGetLaneCount(i32) #0

declare %dx.types.Handle @dx.op.createHandle(i32, i8, i32, i32, i1) #1

declare %dx.types.ResRet.i32 @dx.op.rawBufferLoad.i32(i32, %dx.types.Handle, i32, i32, i8, i32) #1

declare void @dx.op.rawBufferStore.i32(i32, %dx.types.Handle, i32, i32, i32, i32, i32, i32, i8, i32) #2

declare i32 @xbox.GetLaneID(i32) #0

declare i32 @xbox.ReadLane.i32(i32, i32, i32) #2

declare i32 @xbox.MakeUniform.i32(i32, i32) #2

declare i64 @xbox.MakeUniform.i64(i32, i64) #2

declare i32 @xbox.LaneSwizzle.i32(i32, i32, i32) #2

declare { i32, i32 } @xbox.Ballot64(i32, i32) #2

declare i32 @xbox.MBCNT64(i32, { i32, i32 }) #0

declare i32 @xbox.S_BCNT1_U64(i32, { i32, i32 }) #0

declare i32 @xbox.WaveMin_U32(i32, i32) #2

declare i32 @xbox.V_CNDMASK_B32(i32, { i32, i32 }, { i32, i32 }) #0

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
!10 = !{i32 0, i64 1572880, i32 4, !11}
!11 = !{i32 64, i32 1, i32 1}
!12 = !{!"__XBOX_INLINE_SOURCE", !"1"}
!13 = !{!"__XBOX_ENABLE_WAVE32", !"1"}
)";

const char *const kFlagModule = R"(target datalayout = "e-m:e-p:32:32-i1:32-i8:32-i16:32-i32:32-i64:64-f16:32-f32:32-f64:64-n8:16:32:64"
target triple = "dxil-ms-xb2"

%dx.types.Handle = type { i8* }
%struct.RWByteAddressBuffer = type { i32 }

define void @main() {
  %1 = call %dx.types.Handle @dx.op.createHandle(i32 57, i8 1, i32 0, i32 0, i1 false)
  %2 = call i32 @dx.op.threadId.i32(i32 93, i32 0)
  %3 = call i32 @xbox.GetLaneID(i32 64)
  %4 = call i64 @xbox.MakeUniform.i64(i32 50, i64 0)
  %5 = trunc i64 %4 to i32
  %6 = add i32 %3, %5
  %7 = shl i32 %2, 2
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %1, i32 %7, i32 undef, i32 %6, i32 undef, i32 undef, i32 undef, i8 1, i32 4)
  ret void
}

declare i32 @dx.op.threadId.i32(i32, i32) #0

declare %dx.types.Handle @dx.op.createHandle(i32, i8, i32, i32, i1) #1

declare void @dx.op.rawBufferStore.i32(i32, %dx.types.Handle, i32, i32, i32, i32, i32, i32, i8, i32) #2

declare i32 @xbox.GetLaneID(i32) #0

declare i64 @xbox.MakeUniform.i64(i32, i64) #2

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

const char *const kNames[kOutputs] = {
    "the lane number (DXIL's own)",
    "the lane count (DXIL's own)",
    "xbox.GetLaneID",
    "xbox.ReadLane.i32 (x, 31)",
    "xbox.ReadLane.i32 (y, MakeUniform(z) + 5)",
    "xbox.ReadLane.i32 (z, MakeUniform(w >> 26))",
    "xbox.ReadLane.i32 (w, 40)",
    "xbox.MakeUniform.i32 (x)",
    "xbox.MakeUniform.i64 (0)",
    "xbox.MakeUniform.i64 (x:y), low",
    "xbox.MakeUniform.i64 (x:y), high",
    "xbox.LaneSwizzle.i32 (x, 30)",
    "xbox.LaneSwizzle.i32 (x, 60)",
    "xbox.LaneSwizzle.i32 (x, 120)",
    "xbox.LaneSwizzle.i32 (x, 240)",
    "xbox.LaneSwizzle.i32 (x, 480)",
    "xbox.LaneSwizzle.i32 (x, 1055)",
    "xbox.LaneSwizzle.i32 (x, 5212)",
    "xbox.LaneSwizzle.i32 (x, 31744)",
    "xbox.Ballot64 (x & 1), low word",
    "xbox.Ballot64 (x & 1), high word",
    "xbox.MBCNT64 of that ballot",
    "xbox.S_BCNT1_U64 of that ballot",
    "xbox.V_CNDMASK_B32 (Ballot64 (y & 48), {z, w})",
    "xbox.MBCNT64 (a constant pair)",
    "xbox.MBCNT64 ({w, x} by insertvalue)",
    "xbox.S_BCNT1_U64 ({y, z} by insertvalue)",
    "xbox.WaveMin_U32 (y)",
    "the program's prefix sum",
    "lanes not active: xbox.LaneSwizzle.i32 (x, 1055)",
    "lanes not active: xbox.Ballot64 (y & 1), low word",
    "lanes not active: xbox.Ballot64 (y & 1), high word",
    "lanes not active: xbox.MBCNT64 of that ballot",
    "lanes not active: xbox.S_BCNT1_U64 of that ballot",
    "lanes not active: xbox.MakeUniform.i32 (x)",
    "lanes not active: xbox.WaveMin_U32 (y)",
    "lanes not active: xbox.ReadLane.i32 (z, 31)",
    "lanes not active: xbox.LaneSwizzle.i32 (x, 480)",
    "lanes not active: xbox.LaneSwizzle.i32 (x, 30)",
    "(zero)"};

struct Input
{
    uint32_t x, y, z, w;
};

uint32_t mixed(uint32_t v)
{
    v ^= v >> 16;
    v *= 0x7feb352du;
    v ^= v >> 15;
    v *= 0x846ca68bu;
    v ^= v >> 16;
    return v;
}

Input input_of(uint32_t thread)
{
    return {mixed(4 * thread + 1), mixed(4 * thread + 2), mixed(4 * thread + 3), mixed(4 * thread + 4)};
}

// --- AMD's instructions, as its ISA guides and public LLVM backend define them ---

uint32_t ones(uint64_t v)
{
    return static_cast<uint32_t>(std::bitset<64>(v).count());
}

// DS_SWIZZLE_B32 in bit-mask mode: within each group of 32 lanes, lane ((lane & and) | or) ^ xor is read; 0 where that
// lane is not active.
uint32_t swizzle(const std::vector<uint32_t> &v, uint64_t active, uint32_t lane, uint32_t pattern)
{
    const uint32_t and_mask = pattern & 31u;
    const uint32_t or_mask = (pattern >> 5) & 31u;
    const uint32_t xor_mask = (pattern >> 10) & 31u;
    const uint32_t read = ((((lane & 31u) & and_mask) | or_mask) ^ xor_mask) + (lane & 32u);
    return ((active >> read) & 1u) ? v[read] : 0u;
}

// V_MBCNT_LO_U32_B32 and V_MBCNT_HI_U32_B32 together: the bits of the 64-bit mask below the lane.
uint32_t below(uint32_t lo, uint32_t hi, uint32_t lane)
{
    const uint64_t mask = (static_cast<uint64_t>(hi) << 32) | lo;
    return ones(mask & ((1ull << lane) - 1ull));
}

// The forty values of every thread, wave by wave, for waves of `n` lanes.
void expected(uint32_t n, std::vector<uint32_t> &want)
{
    want.assign(static_cast<size_t>(kThreads) * kOutputs, 0);
    const uint32_t patterns[8] = {30, 60, 120, 240, 480, 1055, 5212, 31744};
    for (uint32_t first = 0; first < kThreads; first += n)
    {
        std::vector<uint32_t> x(n), y(n), z(n), w(n);
        uint64_t all = 0, part = 0, b1 = 0, b2 = 0, db = 0;
        uint32_t min_all = ~0u, min_part = ~0u, first_part = n;
        for (uint32_t lane = 0; lane < n; ++lane)
        {
            const Input in = input_of(first + lane);
            x[lane] = in.x;
            y[lane] = in.y;
            z[lane] = in.z;
            w[lane] = in.w;
            const uint64_t bit = 1ull << lane;
            all |= bit;
            const bool in_part = (first + lane) % 4 != 0;
            part |= in_part ? bit : 0;
            b1 |= (in.x & 1u) ? bit : 0;
            b2 |= (in.y & 48u) ? bit : 0;
            db |= (in_part && (in.y & 1u)) ? bit : 0;
            min_all = std::min(min_all, in.y);
            if (in_part)
            {
                min_part = std::min(min_part, in.y);
                first_part = std::min(first_part, lane);
            }
        }
        uint32_t sum = 0;
        for (uint32_t lane = 0; lane < n; ++lane)
        {
            uint32_t *o = &want[static_cast<size_t>(first + lane) * kOutputs];
            sum += x[lane] & 0xFFFFu;
            o[0] = lane;
            o[1] = n;
            o[2] = lane;
            // V_READLANE_B32 takes the lane number's bits 4-0 with 32 lanes, 5-0 with 64.
            o[3] = x[31u & (n - 1)];
            o[4] = y[(z[0] + 5u) & (n - 1)];
            o[5] = z[(w[0] >> 26) & (n - 1)];
            o[6] = w[40u & (n - 1)];
            // V_READFIRSTLANE_B32: the first active lane.
            o[7] = x[0];
            o[8] = 0;
            o[9] = y[0];
            o[10] = x[0];
            for (uint32_t k = 0; k < 8; ++k)
                o[11 + k] = swizzle(x, all, lane, patterns[k]);
            o[19] = static_cast<uint32_t>(b1);
            o[20] = static_cast<uint32_t>(b1 >> 32);
            o[21] = below(static_cast<uint32_t>(b1), static_cast<uint32_t>(b1 >> 32), lane);
            o[22] = ones(b1);
            // V_CNDMASK_B32: the second value where the lane's bit is set.
            o[23] = ((b2 >> lane) & 1u) ? w[lane] : z[lane];
            o[24] = below(0xF0F0F0F0u, 0x0F0F0F0Fu, lane);
            o[25] = below(w[lane], x[lane], lane);
            o[26] = ones(y[lane]) + ones(z[lane]);
            o[27] = min_all;
            o[28] = sum;
            if ((part >> lane) & 1u)
            {
                o[29] = swizzle(x, part, lane, 1055);
                o[30] = static_cast<uint32_t>(db);
                o[31] = static_cast<uint32_t>(db >> 32);
                o[32] = below(static_cast<uint32_t>(db), static_cast<uint32_t>(db >> 32), lane);
                o[33] = ones(db);
                o[34] = x[first_part];
                o[35] = min_part;
                o[36] = z[31];
                o[37] = swizzle(x, part, lane, 480);
                o[38] = swizzle(x, part, lane, 30);
            }
            else
            {
                for (uint32_t k = 29; k <= 38; ++k)
                    o[k] = 0xDEADBEEFu;
            }
            o[39] = 0;
        }
    }
}

// Compares, value by value; prints each value's count and up to three differences. Returns how many differ.
unsigned compare(const std::vector<uint32_t> &got, uint32_t n)
{
    std::vector<uint32_t> want;
    expected(n, want);
    unsigned different = 0;
    for (uint32_t k = 0; k < kOutputs; ++k)
    {
        unsigned same = 0;
        std::string first_differences;
        unsigned shown = 0;
        for (uint32_t t = 0; t < kThreads; ++t)
        {
            const size_t at = static_cast<size_t>(t) * kOutputs + k;
            if (got[at] == want[at])
            {
                same++;
                continue;
            }
            if (shown++ < 3)
            {
                char line[96];
                std::snprintf(line, sizeof(line), " (thread %u: 0x%08x, AMD's 0x%08x)", t, got[at], want[at]);
                first_differences += line;
            }
        }
        different += kThreads - same;
        std::printf("   %-48s %4u the same%s%s\n", kNames[k], same, same == kThreads ? "" : ", DIFFERENT:",
                    first_differences.c_str());
    }
    return different;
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
    D3D12_FEATURE_DATA_D3D12_OPTIONS1 options1 = {};
    card.device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS1, &options1, sizeof(options1));
    std::printf("   the device is on %ls; wave operations: %s, lanes %u to %u\n", adapter_desc.Description,
                options1.WaveOps ? "yes" : "no", options1.WaveLaneCountMin, options1.WaveLaneCountMax);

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

void print_lanes(const door::LaneFxd &lanes)
{
    unsigned written = 0;
    for (const auto &n : lanes.written)
        written += n.second;
    std::printf("   xbox_lane_fxd: %u call(s) written with DXIL's own wave operations (", written);
    bool first = true;
    for (const auto &n : lanes.written)
    {
        std::printf("%s%s %u", first ? "" : ", ", n.first.c_str(), n.second);
        first = false;
    }
    std::printf("); ballot words read %u; pairs read %u, with extractvalue %u; pair lines taken out %u; declarations "
                "taken out %u; the wave operations flag %s, the 64-bit operations flag %s\n",
                lanes.ballot_reads, lanes.pairs_read, lanes.pairs_extracted, lanes.pair_lines_removed,
                lanes.declarations_removed, lanes.wave_flag_added ? "added" : "not added",
                lanes.int64_flag_added ? "added" : "not added");
    for (const auto &n : lanes.not_yet)
        std::printf("   not written yet: %s %u\n", n.first.c_str(), n.second);
    if (!lanes.not_yet_words.empty())
        std::printf("%s", lanes.not_yet_words.c_str());
}

// The main module without the note's option __XBOX_ENABLE_WAVE32: a shader that asks for no lane count.
std::string without_wave32(const std::string &module)
{
    std::string text = module;
    const std::string named = "!xbox.compiler.options = !{!12, !13}";
    const std::string node = "!13 = !{!\"__XBOX_ENABLE_WAVE32\", !\"1\"}\n";
    const size_t at = text.find(named);
    const size_t node_at = text.find(node);
    if (at == std::string::npos || node_at == std::string::npos)
        return std::string();
    text.replace(text.find(node), node.size(), "");
    text.replace(text.find(named), named.size(), "!xbox.compiler.options = !{!12}");
    return text;
}

// One lane form: the module written (its head with `vendor` as the vendor's form), made, signed, run and compared.
bool check_form(Microsoft &tools, Card &card, const std::string &module, unsigned vendor, const char *title,
                unsigned lanes_meant)
{
    std::string words;
    std::printf("%s\n", title);
    IDxcBlob *as_it_comes = assemble(tools, module, words);
    if (!as_it_comes)
    {
        std::printf("   Microsoft's assembler: %s\n", words.c_str());
        return false;
    }
    std::string text = disassemble(tools, as_it_comes);
    release(as_it_comes);
    const door::HeadFxd head = door::module_head_fxd(text, vendor);
    std::printf("   module_head_fxd: the target name %s, the lane count %u %s, %u handle(s), the note %s\n",
                head.target_written ? "written" : "not written", head.lanes,
                head.lanes_written ? "written" : "not written", head.handles_written,
                head.note_taken_out ? "taken out" : "kept");
    const door::ArithmeticFxd arithmetic = door::xbox_arithmetic_fxd(text);
    unsigned arithmetic_written = 0;
    for (const auto &n : arithmetic.written)
        arithmetic_written += n.second;
    std::printf("   xbox_arithmetic_fxd: %u call(s) written, pairs read with extractvalue %u\n", arithmetic_written,
                arithmetic.pairs_extracted);
    const door::LaneFxd lanes = door::xbox_lane_fxd(text);
    print_lanes(lanes);
    // WHIWHI_LANES_TEXT names a file for the written text, to read it afterwards (the module is this file's own).
    wchar_t keep[MAX_PATH] = {};
    const DWORD keep_length = GetEnvironmentVariableW(L"WHIWHI_LANES_TEXT", keep, MAX_PATH);
    if (keep_length > 0 && keep_length < MAX_PATH && lanes_meant == 32 && vendor == 64)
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
        return false;
    }
    const bool valid = validate(tools, windows_form, words);
    std::printf("   Microsoft's assembler made %zu bytes; Microsoft's validator: %s\n", windows_form->GetBufferSize(),
                valid ? "valid, and signed" : words.c_str());
    if (!valid)
    {
        release(windows_form);
        return false;
    }
    std::vector<uint32_t> got;
    const bool ran = run(card, windows_form, got);
    release(windows_form);
    if (!ran)
        return false;
    // The waves: each thread's lane number and the lane count, by DXIL's own operations.
    uint32_t n = got[1];
    bool waves_in_order = n == 32 || n == 64;
    for (uint32_t t = 0; t < kThreads && waves_in_order; ++t)
        waves_in_order = got[static_cast<size_t>(t) * kOutputs] == t % n && got[static_cast<size_t>(t) * kOutputs + 1] == n;
    std::printf("   the card ran it with %u lanes (meant: %u); the threads' lanes in order: %s\n", n, lanes_meant,
                waves_in_order ? "yes" : "no");
    if (!waves_in_order)
        return false;
    const unsigned different = compare(got, n);
    std::printf("   %u value(s) different from AMD's definition\n", different);
    return different == 0 && n == lanes_meant && lanes.not_yet.empty();
}
} // namespace

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    AddVectoredExceptionHandler(1, name_the_fault);
    std::printf("[door] xbox_lane_fxd, checked outside the game with Microsoft's tools and Windows' own Direct3D 12\n");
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
    const door::LaneFxd flag_written = door::xbox_lane_fxd(flag_text);
    IDxcBlob *flag_windows = assemble(tools, flag_text, words);
    const bool flag_valid = flag_windows && validate(tools, flag_windows, words);
    std::printf("1. a module with GetLaneID and MakeUniform.i64, saying neither flag, written: the wave operations flag "
                "%s, the 64-bit operations flag %s; Microsoft's validator: %s\n",
                flag_written.wave_flag_added ? "added" : "not added",
                flag_written.int64_flag_added ? "added" : "not added", flag_valid ? "valid, and signed" : words.c_str());
    release(flag_windows);
    const bool flags_hold = flag_valid && flag_written.wave_flag_added && flag_written.int64_flag_added;

    // 2. to 4. The main module in each lane form.
    std::printf("2. the module calling the nine functions as the program's shaders do, on the card over %u threads:\n",
                kThreads);
    Card card;
    if (!open_card(card))
        return 7;
    const std::string module = kModule;
    const std::string module_none = without_wave32(module);
    if (module_none.empty())
        return 4;
    const bool form32 = check_form(tools, card, module, 64, "3. the note asks for 32 lanes:", 32);
    const bool form_amd =
        check_form(tools, card, module_none, 64, "4. the note asks for none; the vendor's form AMD (64 lanes):", 64);
    const bool form_nvidia =
        check_form(tools, card, module_none, 32, "5. the note asks for none; the vendor's form NVIDIA (32 lanes):", 32);
    const bool holds = flags_hold && form32 && form_amd && form_nvidia;
    std::printf("%s\n", holds ? "it holds" : "it does not hold");
    return holds ? 0 : 1;
}
