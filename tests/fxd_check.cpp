// The check of llvm.copysign.fxd outside the game, with Microsoft's own tools and Windows' own Direct3D 12. No game
// data: the module it works on is written in this file. Built and run by door\build.cmd.
//
// 1. The module below calls llvm.copysign.f32 the way the Xbox's DXIL does. Microsoft's assembler (dxcompiler.dll of
//    the Windows SDK) makes a container of it, and Microsoft's validator (dxil.dll) answers it; its words are printed.
// 2. Microsoft's disassembler prints that container as text, the way the door gets a program's own DXIL;
//    llvm.copysign.fxd writes the call with DXIL's own operations; Microsoft's assembler and validator make the
//    container again and sign it.
// 3. Windows' own Direct3D 12, with the runtime of Microsoft's Agility SDK in .\D3D12\ beside this program, makes a
//    compute pipeline of it on the high-performance graphics card and runs it on eight pairs of values.
// 4. Every result is compared, bit for bit, with copysign as IEEE 754 defines it: the first value's bits with the
//    second value's sign bit.
//
// Exit code 0 when all of it holds.

#include "llvm_copysign_fxd.hpp"
#include "microsoft_tools.hpp"

#include <windows.h>

#include <initguid.h>

#include <d3d12.h>
#include <dxgi1_6.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace
{
// The Agility SDK's runtime version (package Microsoft.Direct3D.D3D12 1.621.0, D3D12_SDK_VERSION in its d3d12.h).
constexpr UINT kAgilityVersion = 621;

// A compute shader in DXIL's text form: lane n reads two 32-bit values at 8n and 8n+4 of buffer t0 and writes, at 4n
// of buffer u0, llvm.copysign.f32 of the two. It carries llvm.ident, the note of who made the module, as every
// compiler's module does: AMD's Direct3D 12 shader compiler (amdxc64.dll) faults on a module without it, valid and
// signed as it may be (found 2026-12-04 with this check; with the note, in any words, the pipeline is made).
const char *const kModule = R"(target datalayout = "e-m:e-p:32:32-i1:32-i8:32-i16:32-i32:32-i64:64-f16:32-f32:32-f64:64-n8:16:32:64"
target triple = "dxil-ms-dx"

%dx.types.Handle = type { i8* }
%dx.types.ResRet.i32 = type { i32, i32, i32, i32, i32 }
%struct.ByteAddressBuffer = type { i32 }
%struct.RWByteAddressBuffer = type { i32 }

define void @main() {
  %out = call %dx.types.Handle @dx.op.createHandle(i32 57, i8 1, i32 0, i32 0, i1 false)
  %in = call %dx.types.Handle @dx.op.createHandle(i32 57, i8 0, i32 0, i32 0, i1 false)
  %lane = call i32 @dx.op.threadId.i32(i32 93, i32 0)
  %at = shl i32 %lane, 3
  %first = call %dx.types.ResRet.i32 @dx.op.bufferLoad.i32(i32 68, %dx.types.Handle %in, i32 %at, i32 undef)
  %mbits = extractvalue %dx.types.ResRet.i32 %first, 0
  %at2 = or i32 %at, 4
  %second = call %dx.types.ResRet.i32 @dx.op.bufferLoad.i32(i32 68, %dx.types.Handle %in, i32 %at2, i32 undef)
  %sbits = extractvalue %dx.types.ResRet.i32 %second, 0
  %magnitude = bitcast i32 %mbits to float
  %sign = bitcast i32 %sbits to float
  %copied = call float @llvm.copysign.f32(float %magnitude, float %sign)
  %bits = bitcast float %copied to i32
  %to = shl i32 %lane, 2
  call void @dx.op.bufferStore.i32(i32 69, %dx.types.Handle %out, i32 %to, i32 undef, i32 %bits, i32 undef, i32 undef, i32 undef, i8 1)
  ret void
}

declare i32 @dx.op.threadId.i32(i32, i32) #0
declare %dx.types.Handle @dx.op.createHandle(i32, i8, i32, i32, i1) #1
declare %dx.types.ResRet.i32 @dx.op.bufferLoad.i32(i32, %dx.types.Handle, i32, i32) #1
declare void @dx.op.bufferStore.i32(i32, %dx.types.Handle, i32, i32, i32, i32, i32, i32, i8) #2
declare float @llvm.copysign.f32(float, float) #0

attributes #0 = { nounwind readnone }
attributes #1 = { nounwind readonly }
attributes #2 = { nounwind }

!llvm.ident = !{!11}
!dx.version = !{!0}
!dx.valver = !{!1}
!dx.shaderModel = !{!2}
!dx.resources = !{!3}
!dx.entryPoints = !{!8}

!0 = !{i32 1, i32 0}
!1 = !{i32 1, i32 9}
!2 = !{!"cs", i32 6, i32 0}
!3 = !{!4, !6, null, null}
!4 = !{!5}
!5 = !{i32 0, %struct.ByteAddressBuffer* undef, !"", i32 0, i32 0, i32 1, i32 11, i32 0, null}
!6 = !{!7}
!7 = !{i32 0, %struct.RWByteAddressBuffer* undef, !"", i32 0, i32 0, i32 1, i32 11, i1 false, i1 false, i1 false, null}
!8 = !{void ()* @main, !"main", null, !3, !9}
!9 = !{i32 0, i64 16, i32 4, !10}
!10 = !{i32 8, i32 1, i32 1}
!11 = !{!"whiwhi door: a hand-made check module"}
)";

// Eight pairs (magnitude, sign), as bits: ordinary values, both zeros, an infinity, a quiet and a signalling NaN with
// payloads, the smallest denormal.
const uint32_t kPairs[8][2] = {
    {0x40600000u, 0x80000000u}, // 3.5, -0
    {0xC0000000u, 0x3F800000u}, // -2, 1
    {0x00000000u, 0xC0A00000u}, // +0, -5
    {0x7F800000u, 0xBF800000u}, // +inf, -1
    {0x7FC12345u, 0xBF800000u}, // quiet NaN with a payload, -1
    {0xFFA00001u, 0x00000000u}, // signalling NaN with the sign set, +0
    {0x00000001u, 0xBF800000u}, // the smallest denormal, -1
    {0xBF800000u, 0xC0000000u}, // -1, -2
};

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

void transition(ID3D12GraphicsCommandList *list, ID3D12Resource *resource, D3D12_RESOURCE_STATES before,
                D3D12_RESOURCE_STATES after)
{
    D3D12_RESOURCE_BARRIER barrier = {};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = resource;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    barrier.Transition.StateBefore = before;
    barrier.Transition.StateAfter = after;
    list->ResourceBarrier(1, &barrier);
}

// Windows' own Direct3D 12 with the Agility SDK's runtime beside this program: the pipeline made from the container
// and run once on eight lanes. Says what it used and what it got.
bool run_on_windows(const void *code, size_t size, std::vector<uint32_t> &results)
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

    ID3D12Device *device = nullptr;
    hr = create_device(adapter, D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device));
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
    std::printf("   the device is on %ls; the runtime in use is %ls (version %u)\n", adapter_desc.Description,
                core_path, core_version ? *core_version : 0u);

    D3D12_ROOT_PARAMETER parameters[2] = {};
    parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    parameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
    parameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC root_desc = {2, parameters, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE};
    ID3DBlob *root_blob = nullptr;
    ID3DBlob *root_error = nullptr;
    ID3D12RootSignature *root = nullptr;
    hr = serialize(&root_desc, D3D_ROOT_SIGNATURE_VERSION_1, &root_blob, &root_error);
    std::printf("   the root signature written: 0x%08lx\n", static_cast<unsigned long>(hr));
    if (SUCCEEDED(hr))
        hr = device->CreateRootSignature(0, root_blob->GetBufferPointer(), root_blob->GetBufferSize(),
                                         IID_PPV_ARGS(&root));
    std::printf("   the root signature made: 0x%08lx\n", static_cast<unsigned long>(hr));
    release(root_blob);
    release(root_error);
    if (FAILED(hr))
        return false;

    D3D12_COMPUTE_PIPELINE_STATE_DESC pipeline_desc = {};
    pipeline_desc.pRootSignature = root;
    pipeline_desc.CS.pShaderBytecode = code;
    pipeline_desc.CS.BytecodeLength = size;
    ID3D12PipelineState *pipeline = nullptr;
    hr = device->CreateComputePipelineState(&pipeline_desc, IID_PPV_ARGS(&pipeline));
    std::printf("   the compute pipeline: 0x%08lx\n", static_cast<unsigned long>(hr));
    if (FAILED(hr))
        return false;

    const UINT64 input_size = sizeof(kPairs);
    const UINT64 output_size = 8 * sizeof(uint32_t);
    ID3D12Resource *upload = make_buffer(device, D3D12_HEAP_TYPE_UPLOAD, input_size, D3D12_RESOURCE_FLAG_NONE,
                                         D3D12_RESOURCE_STATE_GENERIC_READ);
    ID3D12Resource *input = make_buffer(device, D3D12_HEAP_TYPE_DEFAULT, input_size, D3D12_RESOURCE_FLAG_NONE,
                                        D3D12_RESOURCE_STATE_COPY_DEST);
    ID3D12Resource *output = make_buffer(device, D3D12_HEAP_TYPE_DEFAULT, output_size,
                                         D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
                                         D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    ID3D12Resource *readback = make_buffer(device, D3D12_HEAP_TYPE_READBACK, output_size, D3D12_RESOURCE_FLAG_NONE,
                                           D3D12_RESOURCE_STATE_COPY_DEST);
    if (!upload || !input || !output || !readback)
        return false;
    void *mapped = nullptr;
    upload->Map(0, nullptr, &mapped);
    std::memcpy(mapped, kPairs, sizeof(kPairs));
    upload->Unmap(0, nullptr);

    D3D12_COMMAND_QUEUE_DESC queue_desc = {};
    queue_desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ID3D12CommandQueue *queue = nullptr;
    ID3D12CommandAllocator *allocator = nullptr;
    ID3D12GraphicsCommandList *list = nullptr;
    ID3D12Fence *fence = nullptr;
    if (FAILED(device->CreateCommandQueue(&queue_desc, IID_PPV_ARGS(&queue))) ||
        FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) ||
        FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, pipeline,
                                         IID_PPV_ARGS(&list))) ||
        FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))))
        return false;

    list->CopyBufferRegion(input, 0, upload, 0, input_size);
    transition(list, input, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    list->SetComputeRootSignature(root);
    list->SetComputeRootShaderResourceView(0, input->GetGPUVirtualAddress());
    list->SetComputeRootUnorderedAccessView(1, output->GetGPUVirtualAddress());
    list->Dispatch(1, 1, 1);
    transition(list, output, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
    list->CopyBufferRegion(readback, 0, output, 0, output_size);
    list->Close();
    ID3D12CommandList *lists[] = {list};
    queue->ExecuteCommandLists(1, lists);
    HANDLE done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    queue->Signal(fence, 1);
    fence->SetEventOnCompletion(1, done);
    const DWORD waited = WaitForSingleObject(done, 10000);
    CloseHandle(done);
    hr = device->GetDeviceRemovedReason();
    std::printf("   the run: %s, the device 0x%08lx\n", waited == WAIT_OBJECT_0 ? "finished" : "did not finish in 10 s",
                static_cast<unsigned long>(hr));
    if (waited != WAIT_OBJECT_0 || FAILED(hr))
        return false;

    readback->Map(0, nullptr, &mapped);
    results.assign(static_cast<const uint32_t *>(mapped), static_cast<const uint32_t *>(mapped) + 8);
    readback->Unmap(0, nullptr);

    release(fence);
    release(list);
    release(allocator);
    release(queue);
    release(readback);
    release(output);
    release(input);
    release(upload);
    release(pipeline);
    release(root);
    release(device);
    release(adapter);
    release(factory);
    return true;
}
} // namespace

int main(int argc, char **argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    AddVectoredExceptionHandler(1, name_the_fault);
    if (argc > 1)
    {
        // A container from a file run the same way (to compare with one Microsoft's compiler made).
        FILE *file = nullptr;
        if (fopen_s(&file, argv[1], "rb") != 0 || !file)
            return 10;
        std::vector<char> bytes;
        char chunk[4096];
        size_t n = 0;
        while ((n = std::fread(chunk, 1, sizeof(chunk), file)) > 0)
            bytes.insert(bytes.end(), chunk, chunk + n);
        std::fclose(file);
        std::printf("[door] the container %s (%zu bytes) on Windows' own Direct3D 12:\n", argv[1], bytes.size());
        std::vector<uint32_t> results;
        if (!run_on_windows(bytes.data(), bytes.size(), results))
            return 7;
        for (unsigned lane = 0; lane < 8; lane++)
            std::printf("   lane %u: 0x%08X\n", lane, results[lane]);
        return 0;
    }
    std::printf("[door] llvm.copysign.fxd, checked outside the game with Microsoft's tools and Windows' own Direct3D 12\n");
    Microsoft tools;
    if (!load_microsoft(tools))
        return 2;

    // 1. The module as the Xbox's DXIL calls copysign.
    std::string words;
    IDxcBlob *as_called = assemble(tools, kModule, words);
    if (!as_called)
    {
        std::printf("1. Microsoft's assembler: %s\n", words.c_str());
        return 3;
    }
    const bool valid_as_called = validate(tools, as_called, words);
    std::printf("1. the module calling llvm.copysign.f32: Microsoft's assembler made %zu bytes; Microsoft's validator: "
                "%s\n",
                as_called->GetBufferSize(), valid_as_called ? "valid" : words.c_str());

    // 2. Read back as text, written by llvm.copysign.fxd, made and signed again.
    std::string text = disassemble(tools, as_called);
    if (text.empty())
    {
        std::printf("2. Microsoft's disassembler gave no text\n");
        return 4;
    }
    const door::CopysignFxd fxd = door::llvm_copysign_fxd(text);
    // WHIWHI_FXD_TEXT names a file for the written text, to read it afterwards (the module is this file's own).
    wchar_t keep[MAX_PATH] = {};
    const DWORD keep_length = GetEnvironmentVariableW(L"WHIWHI_FXD_TEXT", keep, MAX_PATH);
    if (keep_length > 0 && keep_length < MAX_PATH)
    {
        FILE *file = nullptr;
        if (_wfopen_s(&file, keep, L"wb") == 0 && file)
        {
            std::fwrite(text.data(), 1, text.size(), file);
            std::fclose(file);
        }
    }
    std::printf("2. llvm.copysign.fxd: %u call(s) written with DXIL's own operations, %u not yet, the declaration %s\n",
                fxd.written, fxd.not_yet, fxd.declaration_removed ? "taken out" : "kept");
    if (fxd.not_yet)
        std::printf("%s", fxd.not_yet_lines.c_str());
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

    // 3. Run on Windows' own Direct3D 12.
    std::printf("3. Windows' own Direct3D 12:\n");
    std::vector<uint32_t> results;
    if (!run_on_windows(windows_form->GetBufferPointer(), windows_form->GetBufferSize(), results))
        return 7;

    // 4. Every result against copysign as IEEE 754 defines it.
    unsigned same = 0;
    for (unsigned lane = 0; lane < 8; lane++)
    {
        const uint32_t expected = (kPairs[lane][0] & 0x7FFFFFFFu) | (kPairs[lane][1] & 0x80000000u);
        const bool equal = results[lane] == expected;
        same += equal ? 1 : 0;
        std::printf("   lane %u: copysign(0x%08X, 0x%08X) = 0x%08X, IEEE 754: 0x%08X %s\n", lane, kPairs[lane][0],
                    kPairs[lane][1], results[lane], expected, equal ? "the same" : "DIFFERENT");
    }
    std::printf("4. %u of 8 results are copysign bit for bit\n", same);

    release(windows_form);
    release(as_called);
    return same == 8 ? 0 : 1;
}
