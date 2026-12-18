// The check of module_head_fxd outside the game, with Microsoft's own tools and Windows' own Direct3D 12. No game
// data: the module it works on is written in this file. Built by door\build.cmd, run with "door\build.cmd head".
//
// The module is the text Microsoft's compiler (Windows SDK) makes of the hand-made shader below at shader model 6.5,
// its head then written the way the program's shaders come: the target 'dxil-ms-xb2', DXIL 1.5 for validator 1.8,
// and the note 'xbox.compiler.options' with __XBOX_INLINE_SOURCE and __XBOX_ENABLE_WAVE32. Its resources are of the
// kinds the ray-tracing builder's shaders declare, and beyond them a range of raw buffers picked per lane:
//
//   cbuffer Constants : register(b1) { uint4 first; uint second; };
//   ByteAddressBuffer raw_in : register(t2);
//   StructuredBuffer<uint2> structured_in : register(t5, space1);
//   RWByteAddressBuffer raw_out : register(u3);
//   RWByteAddressBuffer raw_many[4] : register(u4);
//   globallycoherent RWStructuredBuffer<uint> coherent_out : register(u0, space2);
//   RWStructuredBuffer<uint4> structured_out : register(u1, space2);
//   [numthreads(64, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
//       uint i = id.x; uint lanes = WaveGetLaneCount(); uint a = raw_in.Load(i * 4); uint2 b = structured_in[i];
//       raw_out.Store4(i * 16, uint4(lanes, a, b.x + b.y, first.x + second));
//       raw_many[NonUniformResourceIndex(i & 3)].Store(i * 4, i + 1);
//       coherent_out[i] = lanes * 1000 + i; structured_out[i] = uint4(i, lanes, a, 7); }
//
// 1. Microsoft's assembler and validator on the module as it comes; the validator's words are printed.
// 2. Microsoft's disassembler prints it as text, the way the door gets the program's DXIL; module_head_fxd writes its
//    head in Windows' form; Microsoft's assembler and validator make the container again and sign it. The handles
//    the signed container holds, and the lane counts its pipeline part names, are printed.
// 3. Windows' own Direct3D 12, with the Agility SDK's runtime in .\D3D12\ beside this program, makes the compute
//    pipeline on the high-performance graphics card and runs one group of 64 threads, each resource bound where the
//    module declares it.
// 4. Every value is compared with what the shader writes: the lane count (32, as the note asks), the values read
//    through each handle, and the buffer of the range each lane picked.
// 5. For comparison, the same written module with the lane count 64, and with none (the driver's own choice).
//
// Exit code 0 when 2 to 4 hold.

#include "microsoft_tools.hpp"
#include "module_head_fxd.hpp"

#include <windows.h>

#include <initguid.h>

#include <d3d12.h>
#include <dxgi1_6.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <regex>
#include <string>
#include <vector>

namespace
{
// The Agility SDK's runtime version (package Microsoft.Direct3D.D3D12 1.621.0, D3D12_SDK_VERSION in its d3d12.h).
constexpr UINT kAgilityVersion = 621;
constexpr uint32_t kThreads = 64;

const char *const kModule = R"(target datalayout = "e-m:e-p:32:32-i1:32-i8:32-i16:32-i32:32-i64:64-f16:32-f32:32-f64:64-n8:16:32:64"
target triple = "dxil-ms-xb2"

%dx.types.Handle = type { i8* }
%dx.types.ResRet.i32 = type { i32, i32, i32, i32, i32 }
%dx.types.CBufRet.i32 = type { i32, i32, i32, i32 }
%struct.ByteAddressBuffer = type { i32 }
%"class.StructuredBuffer<vector<unsigned int, 2> >" = type { <2 x i32> }
%struct.RWByteAddressBuffer = type { i32 }
%"class.RWStructuredBuffer<unsigned int>" = type { i32 }
%"class.RWStructuredBuffer<vector<unsigned int, 4> >" = type { <4 x i32> }
%Constants = type { <4 x i32>, i32 }

define void @main() {
  %1 = call %dx.types.Handle @dx.op.createHandle(i32 57, i8 1, i32 3, i32 1, i1 false)
  %2 = call %dx.types.Handle @dx.op.createHandle(i32 57, i8 1, i32 2, i32 0, i1 false)
  %3 = call %dx.types.Handle @dx.op.createHandle(i32 57, i8 1, i32 0, i32 3, i1 false)
  %4 = call %dx.types.Handle @dx.op.createHandle(i32 57, i8 0, i32 1, i32 5, i1 false)
  %5 = call %dx.types.Handle @dx.op.createHandle(i32 57, i8 0, i32 0, i32 2, i1 false)
  %6 = call %dx.types.Handle @dx.op.createHandle(i32 57, i8 2, i32 0, i32 1, i1 false)
  %7 = call i32 @dx.op.threadId.i32(i32 93, i32 0)
  %8 = call i32 @dx.op.waveGetLaneCount(i32 112)
  %9 = shl i32 %7, 2
  %10 = call %dx.types.ResRet.i32 @dx.op.rawBufferLoad.i32(i32 139, %dx.types.Handle %5, i32 %9, i32 undef, i8 1, i32 4)
  %11 = extractvalue %dx.types.ResRet.i32 %10, 0
  %12 = call %dx.types.ResRet.i32 @dx.op.rawBufferLoad.i32(i32 139, %dx.types.Handle %4, i32 %7, i32 0, i8 3, i32 4)
  %13 = extractvalue %dx.types.ResRet.i32 %12, 0
  %14 = extractvalue %dx.types.ResRet.i32 %12, 1
  %15 = add i32 %13, %14
  %16 = call %dx.types.CBufRet.i32 @dx.op.cbufferLoadLegacy.i32(i32 59, %dx.types.Handle %6, i32 0)
  %17 = extractvalue %dx.types.CBufRet.i32 %16, 0
  %18 = call %dx.types.CBufRet.i32 @dx.op.cbufferLoadLegacy.i32(i32 59, %dx.types.Handle %6, i32 1)
  %19 = extractvalue %dx.types.CBufRet.i32 %18, 0
  %20 = add i32 %19, %17
  %21 = shl i32 %7, 4
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %3, i32 %21, i32 undef, i32 %8, i32 %11, i32 %15, i32 %20, i8 15, i32 4)
  %22 = and i32 %7, 3
  %23 = add i32 %7, 1
  %24 = add i32 %22, 4
  %25 = call %dx.types.Handle @dx.op.createHandle(i32 57, i8 1, i32 1, i32 %24, i1 true)
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %25, i32 %9, i32 undef, i32 %23, i32 undef, i32 undef, i32 undef, i8 1, i32 4)
  %26 = mul i32 %8, 1000
  %27 = add i32 %26, %7
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %2, i32 %7, i32 0, i32 %27, i32 undef, i32 undef, i32 undef, i8 1, i32 4)
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %1, i32 %7, i32 0, i32 %7, i32 %8, i32 %11, i32 7, i8 15, i32 4)
  ret void
}

declare i32 @dx.op.threadId.i32(i32, i32) #0

declare i32 @dx.op.waveGetLaneCount(i32) #0

declare %dx.types.ResRet.i32 @dx.op.rawBufferLoad.i32(i32, %dx.types.Handle, i32, i32, i8, i32) #1

declare void @dx.op.rawBufferStore.i32(i32, %dx.types.Handle, i32, i32, i32, i32, i32, i32, i8, i32) #2

declare %dx.types.CBufRet.i32 @dx.op.cbufferLoadLegacy.i32(i32, %dx.types.Handle, i32) #1

declare %dx.types.Handle @dx.op.createHandle(i32, i8, i32, i32, i1) #1

attributes #0 = { nounwind readnone }
attributes #1 = { nounwind readonly }
attributes #2 = { nounwind }

!llvm.ident = !{!0}
!dx.version = !{!1}
!dx.valver = !{!2}
!dx.shaderModel = !{!3}
!dx.resources = !{!4}
!dx.entryPoints = !{!18}
!xbox.compiler.options = !{!21, !22}

!0 = !{!"whiwhi door: a hand-made check module"}
!1 = !{i32 1, i32 5}
!2 = !{i32 1, i32 8}
!3 = !{!"cs", i32 6, i32 5}
!4 = !{!5, !9, !16, null}
!5 = !{!6, !7}
!6 = !{i32 0, %struct.ByteAddressBuffer* undef, !"", i32 0, i32 2, i32 1, i32 11, i32 0, null}
!7 = !{i32 1, %"class.StructuredBuffer<vector<unsigned int, 2> >"* undef, !"", i32 1, i32 5, i32 1, i32 12, i32 0, !8}
!8 = !{i32 1, i32 8}
!9 = !{!10, !11, !12, !14}
!10 = !{i32 0, %struct.RWByteAddressBuffer* undef, !"", i32 0, i32 3, i32 1, i32 11, i1 false, i1 false, i1 false, null}
!11 = !{i32 1, [4 x %struct.RWByteAddressBuffer]* undef, !"", i32 0, i32 4, i32 4, i32 11, i1 false, i1 false, i1 false, null}
!12 = !{i32 2, %"class.RWStructuredBuffer<unsigned int>"* undef, !"", i32 2, i32 0, i32 1, i32 12, i1 true, i1 false, i1 false, !13}
!13 = !{i32 1, i32 4}
!14 = !{i32 3, %"class.RWStructuredBuffer<vector<unsigned int, 4> >"* undef, !"", i32 2, i32 1, i32 1, i32 12, i1 false, i1 false, i1 false, !15}
!15 = !{i32 1, i32 16}
!16 = !{!17}
!17 = !{i32 0, %Constants* undef, !"", i32 0, i32 1, i32 1, i32 20, null}
!18 = !{void ()* @main, !"main", null, !4, !19}
!19 = !{i32 0, i64 524304, i32 4, !20}
!20 = !{i32 64, i32 1, i32 1}
!21 = !{!"__XBOX_INLINE_SOURCE", !"1"}
!22 = !{!"__XBOX_ENABLE_WAVE32", !"1"}
)";

// The inputs: the constant buffer's first.x and second, and what lane i finds in t2 and in t5 (space 1).
constexpr uint32_t kFirst = 40000;
constexpr uint32_t kSecond = 50000;
uint32_t raw_in_value(uint32_t i)
{
    return 1000 + i;
}
uint32_t structured_in_x(uint32_t i)
{
    return 2000 + i;
}
uint32_t structured_in_y(uint32_t i)
{
    return 3000 + i;
}

// The four written buffers' places in the read-back buffer.
constexpr UINT64 kRawOut = 0;                               // u3: a uint4 per lane
constexpr UINT64 kMany = kRawOut + kThreads * 16;           // u4 to u7: four views of 64 values each
constexpr UINT64 kCoherent = kMany + 4 * kThreads * 4;      // u0, space 2: a uint per lane
constexpr UINT64 kStructuredOut = kCoherent + kThreads * 4; // u1, space 2: a uint4 per lane
constexpr UINT64 kReadBack = kStructuredOut + kThreads * 16;

// A fault inside a library is named with the library and the place in it, and the check ends there.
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

ID3D12Resource *upload_buffer(ID3D12Device *device, const void *data, UINT64 size)
{
    ID3D12Resource *buffer =
        make_buffer(device, D3D12_HEAP_TYPE_UPLOAD, size, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_GENERIC_READ);
    void *mapped = nullptr;
    if (buffer && SUCCEEDED(buffer->Map(0, nullptr, &mapped)))
    {
        std::memcpy(mapped, data, static_cast<size_t>(size));
        buffer->Unmap(0, nullptr);
    }
    return buffer;
}

struct Card
{
    ID3D12Device *device = nullptr;
    ID3D12RootSignature *root = nullptr;
    ID3D12CommandQueue *queue = nullptr;
    ID3D12Resource *constants = nullptr;
    ID3D12Resource *raw_in = nullptr;
    ID3D12Resource *structured_in = nullptr;
};

// Windows' own Direct3D 12 with the Agility SDK's runtime beside this program: the device, a root signature that
// binds every resource where the module declares it, and the inputs.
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
    {
        std::printf("   the device: 0x%08lx\n", static_cast<unsigned long>(hr));
        return false;
    }
    wchar_t core_path[MAX_PATH] = {};
    HMODULE core = GetModuleHandleW(L"D3D12Core.dll");
    if (core)
        GetModuleFileNameW(core, core_path, MAX_PATH);
    const UINT *core_version = core ? reinterpret_cast<const UINT *>(GetProcAddress(core, "D3D12SDKVersion")) : nullptr;
    std::printf("   the device is on %ls; the runtime in use is %ls (version %u)\n", adapter_desc.Description, core_path,
                core_version ? *core_version : 0u);
    D3D12_FEATURE_DATA_SHADER_MODEL model = {D3D_SHADER_MODEL_6_6};
    const bool model_answered =
        SUCCEEDED(card.device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &model, sizeof(model)));
    D3D12_FEATURE_DATA_D3D12_OPTIONS1 options1 = {};
    card.device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS1, &options1, sizeof(options1));
    std::printf("   the card takes shader model 6.6: %s; its lane counts: %u to %u\n",
                model_answered && model.HighestShaderModel >= D3D_SHADER_MODEL_6_6 ? "yes" : "no",
                options1.WaveLaneCountMin, options1.WaveLaneCountMax);

    // b1; t2; t5 in space 1; u3; the range u4 to u7 through a table; u0 and u1 in space 2.
    D3D12_DESCRIPTOR_RANGE range = {};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
    range.NumDescriptors = 4;
    range.BaseShaderRegister = 4;
    range.RegisterSpace = 0;
    range.OffsetInDescriptorsFromTableStart = 0;
    D3D12_ROOT_PARAMETER parameters[7] = {};
    const D3D12_ROOT_PARAMETER_TYPE types[7] = {
        D3D12_ROOT_PARAMETER_TYPE_CBV, D3D12_ROOT_PARAMETER_TYPE_SRV, D3D12_ROOT_PARAMETER_TYPE_SRV,
        D3D12_ROOT_PARAMETER_TYPE_UAV, D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE, D3D12_ROOT_PARAMETER_TYPE_UAV,
        D3D12_ROOT_PARAMETER_TYPE_UAV};
    const UINT registers[7][2] = {{1, 0}, {2, 0}, {5, 1}, {3, 0}, {0, 0}, {0, 2}, {1, 2}};
    for (UINT p = 0; p < 7; ++p)
    {
        parameters[p].ParameterType = types[p];
        parameters[p].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
        if (types[p] == D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE)
        {
            parameters[p].DescriptorTable.NumDescriptorRanges = 1;
            parameters[p].DescriptorTable.pDescriptorRanges = &range;
        }
        else
        {
            parameters[p].Descriptor.ShaderRegister = registers[p][0];
            parameters[p].Descriptor.RegisterSpace = registers[p][1];
        }
    }
    D3D12_ROOT_SIGNATURE_DESC root_desc = {7, parameters, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE};
    ID3DBlob *root_blob = nullptr;
    ID3DBlob *root_error = nullptr;
    hr = serialize(&root_desc, D3D_ROOT_SIGNATURE_VERSION_1, &root_blob, &root_error);
    if (SUCCEEDED(hr))
        hr = card.device->CreateRootSignature(0, root_blob->GetBufferPointer(), root_blob->GetBufferSize(),
                                              IID_PPV_ARGS(&card.root));
    std::printf("   the root signature: 0x%08lx\n", static_cast<unsigned long>(hr));
    release(root_blob);
    release(root_error);
    if (FAILED(hr))
        return false;

    D3D12_COMMAND_QUEUE_DESC queue_desc = {};
    queue_desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    if (FAILED(card.device->CreateCommandQueue(&queue_desc, IID_PPV_ARGS(&card.queue))))
        return false;

    uint32_t constants[64] = {kFirst, 1, 2, 3, kSecond}; // first = (40000, 1, 2, 3), second = 50000; 256 bytes
    std::vector<uint32_t> raw_in(kThreads);
    std::vector<uint32_t> structured_in(2 * kThreads);
    for (uint32_t i = 0; i < kThreads; ++i)
    {
        raw_in[i] = raw_in_value(i);
        structured_in[2 * i] = structured_in_x(i);
        structured_in[2 * i + 1] = structured_in_y(i);
    }
    card.constants = upload_buffer(card.device, constants, sizeof(constants));
    card.raw_in = upload_buffer(card.device, raw_in.data(), raw_in.size() * 4);
    card.structured_in = upload_buffer(card.device, structured_in.data(), structured_in.size() * 4);
    return card.constants && card.raw_in && card.structured_in;
}

// One run of a container: its pipeline, one group of 64 threads, and what the four written buffers hold afterwards.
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

    const D3D12_RESOURCE_FLAGS uav = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    const D3D12_RESOURCE_STATES unordered = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    ID3D12Resource *raw_out = make_buffer(device, D3D12_HEAP_TYPE_DEFAULT, kMany - kRawOut, uav, unordered);
    ID3D12Resource *many = make_buffer(device, D3D12_HEAP_TYPE_DEFAULT, kCoherent - kMany, uav, unordered);
    ID3D12Resource *coherent = make_buffer(device, D3D12_HEAP_TYPE_DEFAULT, kStructuredOut - kCoherent, uav, unordered);
    ID3D12Resource *structured = make_buffer(device, D3D12_HEAP_TYPE_DEFAULT, kReadBack - kStructuredOut, uav, unordered);
    ID3D12Resource *readback = make_buffer(device, D3D12_HEAP_TYPE_READBACK, kReadBack, D3D12_RESOURCE_FLAG_NONE,
                                           D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_DESCRIPTOR_HEAP_DESC heap_desc = {D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 4,
                                            D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
    ID3D12DescriptorHeap *heap = nullptr;
    ID3D12CommandAllocator *allocator = nullptr;
    ID3D12GraphicsCommandList *list = nullptr;
    ID3D12Fence *fence = nullptr;
    if (!raw_out || !many || !coherent || !structured || !readback ||
        FAILED(device->CreateDescriptorHeap(&heap_desc, IID_PPV_ARGS(&heap))) ||
        FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) ||
        FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, pipeline,
                                         IID_PPV_ARGS(&list))) ||
        FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))))
        return false;

    // The range u4 to u7: four raw views, each of 64 values of the one buffer.
    const UINT step = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    const D3D12_CPU_DESCRIPTOR_HANDLE start = heap->GetCPUDescriptorHandleForHeapStart();
    for (UINT k = 0; k < 4; ++k)
    {
        D3D12_UNORDERED_ACCESS_VIEW_DESC view = {};
        view.Format = DXGI_FORMAT_R32_TYPELESS;
        view.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
        view.Buffer.FirstElement = static_cast<UINT64>(k) * kThreads;
        view.Buffer.NumElements = kThreads;
        view.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;
        D3D12_CPU_DESCRIPTOR_HANDLE at = start;
        at.ptr += static_cast<SIZE_T>(k) * step;
        device->CreateUnorderedAccessView(many, nullptr, &view, at);
    }

    ID3D12DescriptorHeap *heaps[] = {heap};
    list->SetDescriptorHeaps(1, heaps);
    list->SetComputeRootSignature(card.root);
    list->SetComputeRootConstantBufferView(0, card.constants->GetGPUVirtualAddress());
    list->SetComputeRootShaderResourceView(1, card.raw_in->GetGPUVirtualAddress());
    list->SetComputeRootShaderResourceView(2, card.structured_in->GetGPUVirtualAddress());
    list->SetComputeRootUnorderedAccessView(3, raw_out->GetGPUVirtualAddress());
    list->SetComputeRootDescriptorTable(4, heap->GetGPUDescriptorHandleForHeapStart());
    list->SetComputeRootUnorderedAccessView(5, coherent->GetGPUVirtualAddress());
    list->SetComputeRootUnorderedAccessView(6, structured->GetGPUVirtualAddress());
    list->Dispatch(1, 1, 1);
    ID3D12Resource *written[4] = {raw_out, many, coherent, structured};
    const UINT64 places[4] = {kRawOut, kMany, kCoherent, kStructuredOut};
    const UINT64 sizes[4] = {kMany - kRawOut, kCoherent - kMany, kStructuredOut - kCoherent, kReadBack - kStructuredOut};
    D3D12_RESOURCE_BARRIER barriers[4] = {};
    for (int b = 0; b < 4; ++b)
    {
        barriers[b].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barriers[b].Transition.pResource = written[b];
        barriers[b].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barriers[b].Transition.StateBefore = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
        barriers[b].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    }
    list->ResourceBarrier(4, barriers);
    for (int b = 0; b < 4; ++b)
        list->CopyBufferRegion(readback, places[b], written[b], 0, sizes[b]);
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
        read_back.assign(static_cast<const uint32_t *>(mapped), static_cast<const uint32_t *>(mapped) + kReadBack / 4);
        readback->Unmap(0, nullptr);
    }

    release(fence);
    release(list);
    release(allocator);
    release(heap);
    release(readback);
    release(structured);
    release(coherent);
    release(many);
    release(raw_out);
    release(pipeline);
    return finished && read_back.size() == kReadBack / 4;
}

// The values the shader writes, against what the card wrote. `lanes` gets the lane count lane 0 wrote; every other
// value is compared with it in place of the lane count.
unsigned wrong_values(const std::vector<uint32_t> &got, uint32_t &lanes)
{
    const uint32_t *raw_out = got.data() + kRawOut / 4;
    const uint32_t *many = got.data() + kMany / 4;
    const uint32_t *coherent = got.data() + kCoherent / 4;
    const uint32_t *structured = got.data() + kStructuredOut / 4;
    lanes = raw_out[0];
    unsigned wrong = 0;
    const auto expect = [&wrong](uint32_t value, uint32_t expected) { wrong += value == expected ? 0u : 1u; };
    for (uint32_t i = 0; i < kThreads; ++i)
    {
        expect(raw_out[4 * i], lanes);
        expect(raw_out[4 * i + 1], raw_in_value(i));
        expect(raw_out[4 * i + 2], structured_in_x(i) + structured_in_y(i));
        expect(raw_out[4 * i + 3], kFirst + kSecond);
        for (uint32_t k = 0; k < 4; ++k)
            expect(many[k * kThreads + i], (i & 3) == k ? i + 1 : 0);
        expect(coherent[i], lanes * 1000 + i);
        expect(structured[4 * i], i);
        expect(structured[4 * i + 1], lanes);
        expect(structured[4 * i + 2], raw_in_value(i));
        expect(structured[4 * i + 3], 7);
    }
    return wrong;
}

constexpr unsigned kValues = kThreads * 13;

// The written text with its lane count said as `count`, or with none (count 0): for comparison only.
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
    if (count)
    {
        const std::string line = "\n!" + number + " = !{i32 32}\n";
        const size_t at = variant.find(line);
        if (at == std::string::npos)
            return false;
        variant.replace(at, line.size(), "\n!" + number + " = !{i32 " + std::to_string(count) + "}\n");
        return true;
    }
    const std::string tag = ", i32 11, !" + number + "}";
    const size_t at = variant.find(tag);
    if (at == std::string::npos || variant.find(tag, at + 1) != std::string::npos)
        return false;
    variant.replace(at, tag.size(), "}");
    return true;
}

// Prints the lines of a text that hold one of the words.
void print_lines_with(const std::string &text, const std::vector<const char *> &words)
{
    size_t start = 0;
    while (start < text.size())
    {
        size_t end = text.find('\n', start);
        if (end == std::string::npos)
            end = text.size();
        const std::string line = text.substr(start, end - start);
        for (const char *word : words)
        {
            if (line.find(word) != std::string::npos)
            {
                std::printf("   | %s\n", line.c_str());
                break;
            }
        }
        start = end + 1;
    }
}

// Assembles, validates and signs a text, runs it on the card and compares the values; for comparison only.
void compare_with(Microsoft &tools, Card &card, const std::string &text, const char *what)
{
    std::string words;
    IDxcBlob *container = assemble(tools, text, words);
    if (!container)
    {
        std::printf("   %s: Microsoft's assembler: %s\n", what, words.c_str());
        return;
    }
    if (!validate(tools, container, words))
    {
        std::printf("   %s: Microsoft's validator: %s\n", what, words.c_str());
        release(container);
        return;
    }
    std::printf("   %s: valid, and signed\n", what);
    std::vector<uint32_t> got;
    if (run(card, container, got))
    {
        uint32_t lanes = 0;
        const unsigned wrong = wrong_values(got, lanes);
        std::printf("   %s: the card ran it with %u lanes; %u of %u values as the shader writes them\n", what, lanes,
                    kValues - wrong, kValues);
    }
    release(container);
}
} // namespace

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    AddVectoredExceptionHandler(1, name_the_fault);
    std::printf("[door] module_head_fxd, checked outside the game with Microsoft's tools and Windows' own Direct3D 12\n");
    Microsoft tools;
    if (!load_microsoft(tools))
        return 2;

    // 1. The module with the head the program's shaders come with.
    std::string words;
    IDxcBlob *as_it_comes = assemble(tools, kModule, words);
    if (!as_it_comes)
    {
        std::printf("1. Microsoft's assembler: %s\n", words.c_str());
        return 3;
    }
    const bool valid_as_it_comes = validate(tools, as_it_comes, words, false);
    std::printf("1. the module with the head the program's shaders come with: Microsoft's assembler made %zu bytes; "
                "Microsoft's validator: %s\n",
                as_it_comes->GetBufferSize(), valid_as_it_comes ? "valid" : "");
    if (!valid_as_it_comes)
        std::printf("%s\n", words.c_str());

    // 2. Read back as text, its head written in Windows' form, made and signed again.
    std::string text = disassemble(tools, as_it_comes);
    release(as_it_comes);
    if (text.empty())
    {
        std::printf("2. Microsoft's disassembler gave no text\n");
        return 4;
    }
    const door::HeadFxd head = door::module_head_fxd(text);
    std::printf("2. module_head_fxd: the target name %s; 32 lanes %s%s, the module %s, %u handle(s) made the 6.6 "
                "way; the note %s\n",
                head.target_written ? "written" : "not written", head.wave32_asked ? "asked" : "not asked",
                head.lanes_written ? " and written" : "", head.model_raised ? "said as 6.6" : "kept at its model",
                head.handles_written, head.note_taken_out ? "taken out" : (head.note_found ? "kept" : "not found"));
    if (!head.not_yet.empty())
        std::printf("   not written yet:\n%s", head.not_yet.c_str());
    // WHIWHI_HEAD_TEXT names a file for the written text, to read it afterwards (the module is this file's own).
    wchar_t keep[MAX_PATH] = {};
    const DWORD keep_length = GetEnvironmentVariableW(L"WHIWHI_HEAD_TEXT", keep, MAX_PATH);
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
    std::printf("   the signed container, read back by Microsoft's disassembler:\n");
    print_lines_with(disassemble(tools, windows_form),
                     {"WaveLaneCount", "target triple", "createHandleFromBinding(i32 217", "annotateHandle(i32 216"});

    // 3. Windows' own Direct3D 12.
    std::printf("3. Windows' own Direct3D 12:\n");
    Card card;
    if (!open_card(card))
        return 7;
    std::vector<uint32_t> got;
    if (!run(card, windows_form, got))
        return 8;

    // 4. Every value against what the shader writes.
    uint32_t lanes = 0;
    const unsigned wrong = wrong_values(got, lanes);
    std::printf("4. the card ran it with %u lanes (the note asks for 32); %u of %u values as the shader writes them\n",
                lanes, kValues - wrong, kValues);
    const bool holds = head.target_written && head.lanes_written && head.note_taken_out && lanes == 32 && wrong == 0;

    // 5. For comparison: the lane count said as 64, and none.
    std::printf("5. for comparison, the same written module:\n");
    std::string variant;
    if (lanes_variant(text, 64, variant))
        compare_with(tools, card, variant, "with the lane count 64");
    if (lanes_variant(text, 0, variant))
        compare_with(tools, card, variant, "with no lane count (the driver's own choice)");

    release(windows_form);
    std::printf("%s\n", holds ? "it holds" : "it does not hold");
    return holds ? 0 : 1;
}
