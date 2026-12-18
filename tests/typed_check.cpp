// The check of xbox_typed_fxd outside the game, with Microsoft's own tools and Windows' own Direct3D 12. No game data:
// the module it works on is written in this file. Built by door\build.cmd, run with "door\build.cmd typedcheck".
//
// A buffer of 8 KB on the card holds bytes. Over it lies the program's kind of view: a raw view (u0, through a
// descriptor table, as the builder's shader takes it) of 4 KB from the buffer's byte 1,024 on, so that what lies
// before and after the view is not zero. The module calls the typed load in the program's own form (its values
// unnamed, its head as the program's shaders come, the operation 138 and the format 65) and reads the first value of
// each result, as the program's shader does. Thread t, of 4,160 (the last 64 past the view's end):
//   loads the byte at offset t (every byte of the view, at each of the four places in its dword, and 64 past it);
//   loads the byte at 3t + 1 and keeps it, its low four bits, and (read a second time) it with its eight bits turned;
//   loads the byte at 9t + 5 and keeps it and its bit 7;
//   stores them as eight words at 32t of a second raw view (u1), with the offset 9t + 5 and a 0.
//
// 1. The module read back as text by Microsoft's disassembler, its head written by module_head_fxd and the typed load
//    by xbox_typed_fxd, made again and signed.
// 2. Windows' own Direct3D 12 with the Agility SDK's runtime in .\D3D12\ runs it on the card.
// 3. Every word against AMD's definition of the format 65 (data format 8 with number format UINT): the byte at the
//    offset as an unsigned integer, 0 for an offset past the view's end.
//
// Exit code 0 when all of it holds.

#define NOMINMAX
#include "microsoft_tools.hpp"
#include "module_head_fxd.hpp"
#include "xbox_typed_fxd.hpp"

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
constexpr UINT kAgilityVersion = 621;
constexpr uint32_t kGroups = 65;
constexpr uint32_t kThreads = kGroups * 64; // 4,160
constexpr uint32_t kBytesSize = 8192;       // the buffer of bytes
constexpr uint32_t kViewStart = 1024;       // the view's first byte in it
constexpr uint32_t kViewSize = 4096;        // the view's bytes
constexpr uint32_t kResultWords = 8;        // what each thread stores
constexpr uint32_t kResultsSize = kThreads * kResultWords * 4;
constexpr uint32_t kMarker = 0xA5A5A5A5u; // the results' words before the run

const char *const kModule = R"(target datalayout = "e-m:e-p:32:32-i1:32-i8:32-i16:32-i32:32-i64:64-f16:32-f32:32-f64:64-n8:16:32:64"
target triple = "dxil-ms-xb2"

%dx.types.Handle = type { i8* }
%dx.types.ResRet.i32 = type { i32, i32, i32, i32, i32 }
%struct.RWByteAddressBuffer = type { i32 }

define void @main() {
  %1 = call %dx.types.Handle @dx.op.createHandle(i32 57, i8 1, i32 1, i32 1, i1 false)
  %2 = call %dx.types.Handle @dx.op.createHandle(i32 57, i8 1, i32 0, i32 0, i1 false)
  %3 = call i32 @dx.op.threadId.i32(i32 93, i32 0)
  %4 = call %dx.types.ResRet.i32 @xbox.TypedLoad.i32(i32 138, %dx.types.Handle %2, i32 %3, i32 65)
  %5 = extractvalue %dx.types.ResRet.i32 %4, 0
  %6 = mul i32 %3, 3
  %7 = add i32 %6, 1
  %8 = call %dx.types.ResRet.i32 @xbox.TypedLoad.i32(i32 138, %dx.types.Handle %2, i32 %7, i32 65)
  %9 = extractvalue %dx.types.ResRet.i32 %8, 0
  %10 = and i32 %9, 15
  %11 = extractvalue %dx.types.ResRet.i32 %8, 0
  %12 = xor i32 %11, 255
  %13 = mul i32 %3, 9
  %14 = add i32 %13, 5
  %15 = call %dx.types.ResRet.i32 @xbox.TypedLoad.i32(i32 138, %dx.types.Handle %2, i32 %14, i32 65)
  %16 = extractvalue %dx.types.ResRet.i32 %15, 0
  %17 = and i32 %16, 128
  %18 = shl i32 %3, 5
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %1, i32 %18, i32 undef, i32 %5, i32 %9, i32 %10, i32 %12, i8 15, i32 4)
  %19 = add i32 %18, 16
  call void @dx.op.rawBufferStore.i32(i32 140, %dx.types.Handle %1, i32 %19, i32 undef, i32 %16, i32 %17, i32 %14, i32 0, i8 15, i32 4)
  ret void
}

declare i32 @dx.op.threadId.i32(i32, i32) #0

declare %dx.types.Handle @dx.op.createHandle(i32, i8, i32, i32, i1) #1

declare %dx.types.ResRet.i32 @xbox.TypedLoad.i32(i32, %dx.types.Handle, i32, i32) #1

declare void @dx.op.rawBufferStore.i32(i32, %dx.types.Handle, i32, i32, i32, i32, i32, i32, i8, i32) #2

attributes #0 = { nounwind readnone }
attributes #1 = { nounwind readonly }
attributes #2 = { nounwind }

!llvm.ident = !{!0}
!dx.version = !{!1}
!dx.valver = !{!2}
!dx.shaderModel = !{!3}
!dx.resources = !{!4}
!dx.entryPoints = !{!8}
!xbox.compiler.options = !{!11}

!0 = !{!"whiwhi door: a hand-made check module"}
!1 = !{i32 1, i32 5}
!2 = !{i32 1, i32 8}
!3 = !{!"cs", i32 6, i32 5}
!4 = !{null, !5, null, null}
!5 = !{!6, !7}
!6 = !{i32 0, %struct.RWByteAddressBuffer* undef, !"", i32 0, i32 0, i32 1, i32 11, i1 false, i1 false, i1 false, null}
!7 = !{i32 1, %struct.RWByteAddressBuffer* undef, !"", i32 0, i32 1, i32 1, i32 11, i1 false, i1 false, i1 false, null}
!8 = !{void ()* @main, !"main", null, !4, !9}
!9 = !{i32 0, i64 16, i32 4, !10}
!10 = !{i32 64, i32 1, i32 1}
!11 = !{!"__XBOX_INLINE_SOURCE", !"1"}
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

// The buffer of bytes before the run, as words.
std::vector<uint32_t> bytes_before()
{
    std::vector<uint32_t> words(kBytesSize / 4);
    for (uint32_t i = 0; i < words.size(); ++i)
        words[i] = mixed(i + 0xB17Eu);
    return words;
}

// AMD's definition of the typed load with the format 65 on the view: the byte at the offset as an unsigned integer;
// past the view's end, 0.
uint32_t byte_at(const std::vector<uint32_t> &words, uint32_t offset)
{
    if (offset >= kViewSize)
        return 0;
    const uint32_t at = kViewStart + offset;
    return (words[at / 4] >> (8 * (at % 4))) & 0xFFu;
}

// What the threads store, by AMD's definition.
std::vector<uint32_t> results_wanted(const std::vector<uint32_t> &words)
{
    std::vector<uint32_t> want(static_cast<size_t>(kThreads) * kResultWords);
    for (uint32_t t = 0; t < kThreads; ++t)
    {
        const uint32_t b0 = byte_at(words, t);
        const uint32_t b1 = byte_at(words, 3 * t + 1);
        const uint32_t o2 = 9 * t + 5;
        const uint32_t b2 = byte_at(words, o2);
        uint32_t *r = &want[static_cast<size_t>(t) * kResultWords];
        r[0] = b0;
        r[1] = b1;
        r[2] = b1 & 15;
        r[3] = b1 ^ 255;
        r[4] = b2;
        r[5] = b2 & 128;
        r[6] = o2;
        r[7] = 0;
    }
    return want;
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
    ID3D12Resource *bytes = nullptr;
    ID3D12Resource *results = nullptr;
    ID3D12DescriptorHeap *heap = nullptr;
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
    std::printf("   the device is on %ls\n", adapter_desc.Description);

    // The root signature: one descriptor table with two views, u0 and u1, the way the builder's shader takes its u0.
    D3D12_DESCRIPTOR_RANGE1 range = {};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
    range.NumDescriptors = 2;
    range.BaseShaderRegister = 0;
    range.RegisterSpace = 0;
    range.Flags = D3D12_DESCRIPTOR_RANGE_FLAG_NONE;
    range.OffsetInDescriptorsFromTableStart = 0;
    D3D12_ROOT_PARAMETER1 parameter = {};
    parameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameter.DescriptorTable.NumDescriptorRanges = 1;
    parameter.DescriptorTable.pDescriptorRanges = &range;
    parameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_VERSIONED_ROOT_SIGNATURE_DESC root_desc = {};
    root_desc.Version = D3D_ROOT_SIGNATURE_VERSION_1_1;
    root_desc.Desc_1_1.NumParameters = 1;
    root_desc.Desc_1_1.pParameters = &parameter;
    root_desc.Desc_1_1.Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE;
    ID3DBlob *root_blob = nullptr;
    ID3DBlob *root_error = nullptr;
    hr = serialize(&root_desc, &root_blob, &root_error);
    if (SUCCEEDED(hr))
        hr = card.device->CreateRootSignature(0, root_blob->GetBufferPointer(), root_blob->GetBufferSize(),
                                              IID_PPV_ARGS(&card.root));
    std::printf("   the root signature (one descriptor table: u0 and u1): 0x%08lx\n", static_cast<unsigned long>(hr));
    release(root_blob);
    release(root_error);
    if (FAILED(hr))
        return false;
    D3D12_COMMAND_QUEUE_DESC queue_desc = {};
    queue_desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    if (FAILED(card.device->CreateCommandQueue(&queue_desc, IID_PPV_ARGS(&card.queue))))
        return false;

    // The buffers, and their raw views in a shader-visible table: u0 over 4 KB of the bytes from byte 1,024 on, u1 over
    // the results.
    card.bytes = make_buffer(card.device, D3D12_HEAP_TYPE_DEFAULT, kBytesSize,
                             D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_DEST);
    card.results = make_buffer(card.device, D3D12_HEAP_TYPE_DEFAULT, kResultsSize,
                               D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_DESCRIPTOR_HEAP_DESC heap_desc = {};
    heap_desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heap_desc.NumDescriptors = 2;
    heap_desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (!card.bytes || !card.results ||
        FAILED(card.device->CreateDescriptorHeap(&heap_desc, IID_PPV_ARGS(&card.heap))))
        return false;
    const UINT step = card.device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    D3D12_CPU_DESCRIPTOR_HANDLE place = card.heap->GetCPUDescriptorHandleForHeapStart();
    D3D12_UNORDERED_ACCESS_VIEW_DESC view = {};
    view.Format = DXGI_FORMAT_R32_TYPELESS;
    view.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
    view.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;
    view.Buffer.FirstElement = kViewStart / 4;
    view.Buffer.NumElements = kViewSize / 4;
    card.device->CreateUnorderedAccessView(card.bytes, nullptr, &view, place);
    view.Buffer.FirstElement = 0;
    view.Buffer.NumElements = kResultsSize / 4;
    place.ptr += step;
    card.device->CreateUnorderedAccessView(card.results, nullptr, &view, place);
    return true;
}

bool run(Card &card, IDxcBlob *container, const std::vector<uint32_t> &bytes, std::vector<uint32_t> &read_back)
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
    ID3D12Resource *upload = make_buffer(device, D3D12_HEAP_TYPE_UPLOAD, kBytesSize + kResultsSize,
                                         D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_GENERIC_READ);
    ID3D12Resource *readback = make_buffer(device, D3D12_HEAP_TYPE_READBACK, kResultsSize, D3D12_RESOURCE_FLAG_NONE,
                                           D3D12_RESOURCE_STATE_COPY_DEST);
    void *mapped = nullptr;
    if (!upload || !readback || FAILED(upload->Map(0, nullptr, &mapped)))
        return false;
    std::memcpy(mapped, bytes.data(), kBytesSize);
    const std::vector<uint32_t> marked(kResultsSize / 4, kMarker);
    std::memcpy(static_cast<uint8_t *>(mapped) + kBytesSize, marked.data(), kResultsSize);
    upload->Unmap(0, nullptr);
    ID3D12CommandAllocator *allocator = nullptr;
    ID3D12GraphicsCommandList *list = nullptr;
    ID3D12Fence *fence = nullptr;
    if (FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) ||
        FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, pipeline,
                                         IID_PPV_ARGS(&list))) ||
        FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))))
        return false;
    list->CopyBufferRegion(card.bytes, 0, upload, 0, kBytesSize);
    list->CopyBufferRegion(card.results, 0, upload, kBytesSize, kResultsSize);
    D3D12_RESOURCE_BARRIER barriers[2] = {};
    for (int b = 0; b < 2; ++b)
    {
        barriers[b].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barriers[b].Transition.pResource = b == 0 ? card.bytes : card.results;
        barriers[b].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barriers[b].Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        barriers[b].Transition.StateAfter = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    }
    list->ResourceBarrier(2, barriers);
    ID3D12DescriptorHeap *heaps[] = {card.heap};
    list->SetDescriptorHeaps(1, heaps);
    list->SetComputeRootSignature(card.root);
    list->SetComputeRootDescriptorTable(0, card.heap->GetGPUDescriptorHandleForHeapStart());
    list->Dispatch(kGroups, 1, 1);
    barriers[1].Transition.StateBefore = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    barriers[1].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    list->ResourceBarrier(1, &barriers[1]);
    list->CopyBufferRegion(readback, 0, card.results, 0, kResultsSize);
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
        read_back.assign(static_cast<const uint32_t *>(mapped), static_cast<const uint32_t *>(mapped) + kResultsSize / 4);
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

// Compares one of the eight words of every thread; prints its counts and up to three differences. Returns how many
// differ.
unsigned compare_word(const char *name, unsigned word, const std::vector<uint32_t> &got,
                      const std::vector<uint32_t> &want, uint32_t (*offset_of)(uint32_t))
{
    unsigned same = 0, different = 0, shown = 0, past = 0;
    std::string differences;
    for (uint32_t t = 0; t < kThreads; ++t)
    {
        const size_t i = static_cast<size_t>(t) * kResultWords + word;
        if (offset_of && offset_of(t) >= kViewSize)
            past++;
        if (got[i] == want[i])
        {
            same++;
            continue;
        }
        different++;
        if (shown++ < 3)
        {
            char line[96];
            std::snprintf(line, sizeof(line), " (thread %u: 0x%08x, AMD's 0x%08x)", t, got[i], want[i]);
            differences += line;
        }
    }
    char counted[48] = "";
    if (offset_of)
        std::snprintf(counted, sizeof(counted), " (%u of them past the view)", past);
    std::printf("   %-52s %5u the same%s%s%s\n", name, same, counted, different ? ", DIFFERENT:" : "",
                differences.c_str());
    return different;
}

uint32_t offset_t(uint32_t t)
{
    return t;
}
uint32_t offset_3t1(uint32_t t)
{
    return 3 * t + 1;
}
uint32_t offset_9t5(uint32_t t)
{
    return 9 * t + 5;
}
} // namespace

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    AddVectoredExceptionHandler(1, name_the_fault);
    std::printf("[door] xbox_typed_fxd, checked outside the game with Microsoft's tools and Windows' own Direct3D 12\n");
    Microsoft tools;
    if (!load_microsoft(tools))
        return 2;
    std::string words;

    Card card;
    std::printf("1. the card:\n");
    if (!open_card(card))
        return 7;

    // The module as the program's shaders come, written.
    IDxcBlob *as_it_comes = assemble(tools, kModule, words);
    if (!as_it_comes)
    {
        std::printf("2. Microsoft's assembler: %s\n", words.c_str());
        return 4;
    }
    std::string text = disassemble(tools, as_it_comes);
    release(as_it_comes);
    const door::HeadFxd head = door::module_head_fxd(text);
    const door::TypedFxd typed = door::xbox_typed_fxd(text);
    unsigned written = 0;
    for (const auto &n : typed.written)
        written += n.second;
    std::printf("2. the module calling the typed load as the program's shader does: module_head_fxd: the lane count %u, "
                "%u handle(s); xbox_typed_fxd: %u call(s) written, first values read as the byte %u, declarations "
                "taken out %u\n",
                head.lanes, head.handles_written, written, typed.values_read, typed.declarations_removed);
    for (const auto &n : typed.not_yet)
        std::printf("   not written yet: %s %u\n", n.first.c_str(), n.second);
    if (!typed.not_yet_words.empty())
        std::printf("%s", typed.not_yet_words.c_str());
    // WHIWHI_TYPED_TEXT names a file for the written text, to read it afterwards (the module is this file's own).
    wchar_t keep[MAX_PATH] = {};
    const DWORD keep_length = GetEnvironmentVariableW(L"WHIWHI_TYPED_TEXT", keep, MAX_PATH);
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

    // On the card, and every word against AMD's definition.
    std::printf("3. Windows' own Direct3D 12, %u threads, the bytes' view of %u bytes from the buffer's byte %u:\n",
                kThreads, kViewSize, kViewStart);
    const std::vector<uint32_t> bytes = bytes_before();
    std::vector<uint32_t> got;
    const bool ran = run(card, windows_form, bytes, got);
    release(windows_form);
    if (!ran)
        return 8;
    const std::vector<uint32_t> want = results_wanted(bytes);
    std::printf("4. the words against AMD's definition of the format 65 (a byte as an unsigned integer):\n");
    unsigned different = 0;
    different += compare_word("the byte at t", 0, got, want, offset_t);
    different += compare_word("the byte at 3t + 1", 1, got, want, offset_3t1);
    different += compare_word("its low four bits", 2, got, want, offset_3t1);
    different += compare_word("it read a second time, its eight bits turned", 3, got, want, offset_3t1);
    different += compare_word("the byte at 9t + 5", 4, got, want, offset_9t5);
    different += compare_word("its bit 7", 5, got, want, offset_9t5);
    different += compare_word("the offset 9t + 5", 6, got, want, nullptr);
    different += compare_word("the 0", 7, got, want, nullptr);
    std::printf("   %u word(s) different from AMD's definition\n", different);
    const bool holds = valid && typed.not_yet.empty() && written == 3 && typed.values_read == 4 && different == 0;
    std::printf("%s\n", holds ? "it holds" : "it does not hold");
    return holds ? 0 : 1;
}
