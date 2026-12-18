// The check with known truth, with Windows' own tools only: no game data, no card, nothing beyond the Windows SDK.
// Built and run by build.cmd ("build.cmd windows").
//
// For every shader below (our own, written for the check), Microsoft's compiler of the Windows SDK (dxcompiler.dll)
// makes Windows' own DXIL. That DXIL is the truth. Then:
// 1. Microsoft's validator (dxil.dll) answers Windows' own container: it is valid.
// 2. Microsoft's disassembler gives the module as text. Its head is put in the form the program's shaders come with:
//    the target 'dxil-ms-xb2' and the note 'xbox.compiler.options' (__XBOX_INLINE_SOURCE, and for one compute shader
//    __XBOX_ENABLE_WAVE32). Microsoft's assembler and validator answer that form: it is refused.
// 3. The whole fxd package writes it, in the door's order: llvm_copysign_fxd, module_head_fxd, xbox_arithmetic_fxd,
//    xbox_lane_fxd, xbox_memory_fxd, xbox_typed_fxd. Microsoft's assembler and validator answer the written module:
//    it is signed.
// 4. A drawing shader asks for no lane count, so fxd must give back Windows' own text, line for line. The writers of
//    the program's own functions find none of them here and must change nothing. A compute shader gets its lane
//    count, shader model 6.6 and its handles made the 6.6 way, and must be signed.
//
// Exit code 0 when all of it holds.

#include "llvm_copysign_fxd.hpp"
#include "microsoft_tools.hpp"
#include "module_head_fxd.hpp"
#include "xbox_arithmetic_fxd.hpp"
#include "xbox_lane_fxd.hpp"
#include "xbox_memory_fxd.hpp"
#include "xbox_typed_fxd.hpp"

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

using namespace door_check;

namespace
{
struct Shader
{
    const char *name;
    const wchar_t *profile;
    const char *source;
    bool wave32; // the note asks for 32 lanes
};

const char *const kFlatPs = R"(
cbuffer C : register(b0) { float4 colour; };
float4 main(float4 pos : SV_Position) : SV_Target0 { return colour; }
)";

const char *const kQuadVs = R"(
cbuffer C : register(b0) { float4 scale_offset; };
struct Out { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
Out main(float2 corner : POSITION, float2 uv : TEXCOORD0)
{
    Out o;
    o.pos = float4(corner * scale_offset.xy + scale_offset.zw, 0.0, 1.0);
    o.uv = uv;
    return o;
}
)";

const char *const kQuadPs = R"(
Texture2D<float4> tex : register(t0);
SamplerState smp : register(s0);
cbuffer C : register(b0) { float4 tint; };
float4 main(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target0 { return tex.Sample(smp, uv) * tint; }
)";

const char *const kVideoAlphaPs = R"(
Texture2D<float> plane_y : register(t0);
Texture2D<float> plane_cr : register(t1);
Texture2D<float> plane_cb : register(t2);
Texture2D<float> plane_a : register(t3);
SamplerState smp : register(s0);
cbuffer C : register(b0) { float4 row_r; float4 row_g; float4 row_b; float4 tint; };
float4 main(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target0
{
    float alpha = plane_a.Sample(smp, uv);
    if (alpha <= 0.0)
        discard;
    float4 yuv = float4(plane_y.Sample(smp, uv), plane_cr.Sample(smp, uv), plane_cb.Sample(smp, uv), 1.0);
    float3 rgb = float3(dot(yuv, row_r), dot(yuv, row_g), dot(yuv, row_b));
    return float4(saturate(rgb), alpha) * tint;
}
)";

const char *const kLineGs = R"(
cbuffer C : register(b0) { float4 g[4]; };
struct VSOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
struct GSOut { float4 pos : SV_Position; float4 a : COLOR0; int b : TEXCOORD5; float2 c : TEXCOORD2; uint d : TEXCOORD7; };
[maxvertexcount(6)]
void main(line VSOut i[2], uint pid : SV_PrimitiveID, inout TriangleStream<GSOut> s)
{
    [unroll] for (int k = 0; k < 2; k++)
    {
        GSOut o;
        o.pos = i[k].pos * g[0];
        o.a = float4(i[k].uv, g[1].xy) + pid;
        o.b = (int)(i[1 - k].pos.x * 100.0) - (int)pid;
        o.c = i[0].uv - i[1].uv;
        o.d = pid * 3 + k;
        s.Append(o);
    }
    s.RestartStrip();
    GSOut o;
    o.pos = i[0].pos + i[1].pos;
    o.a = i[0].pos;
    o.b = -7;
    o.c = i[1].uv;
    o.d = 9;
    s.Append(o);
}
)";

const char *const kTriangleGs = R"(
struct VSOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
struct GSOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
[instance(3)]
[maxvertexcount(3)]
void main(triangle VSOut i[3], uint iid : SV_GSInstanceID, inout TriangleStream<GSOut> s)
{
    for (int k = 0; k < 3; k++) { GSOut o; o.pos = i[k].pos + iid; o.uv = i[k].uv; s.Append(o); }
}
)";

const char *const kLanesCs = R"(
ByteAddressBuffer input : register(t0);
RWByteAddressBuffer output : register(u0);
[numthreads(64, 1, 1)]
void main(uint id : SV_DispatchThreadID)
{
    uint v = input.Load(id * 4);
    uint first = WaveReadLaneFirst(v);
    uint lowest = WaveActiveMin(v);
    uint below = WavePrefixCountBits(v > first);
    output.Store4(id * 16, uint4(first, lowest, below, WaveGetLaneIndex()));
}
)";

const Shader kShaders[] = {
    {"flat_ps", L"ps_6_0", kFlatPs, false},
    {"quad_vs", L"vs_6_0", kQuadVs, false},
    {"quad_ps", L"ps_6_0", kQuadPs, false},
    {"video_alpha_ps", L"ps_6_0", kVideoAlphaPs, false},
    {"line_gs", L"gs_6_0", kLineGs, false},
    {"triangle_gs", L"gs_6_0", kTriangleGs, false},
    {"lanes_cs (no lane count asked)", L"cs_6_0", kLanesCs, false},
    {"lanes_cs (32 lanes asked)", L"cs_6_0", kLanesCs, true},
};

// Microsoft's compiler: HLSL to Windows' own container.
IDxcBlob *compile(Microsoft &tools, const Shader &shader, std::string &words)
{
    IDxcBlobEncoding *source = nullptr;
    tools.utils->CreateBlob(shader.source, static_cast<UINT32>(std::strlen(shader.source)), DXC_CP_UTF8, &source);
    IDxcOperationResult *result = nullptr;
    HRESULT status = E_FAIL;
    const HRESULT hr =
        tools.compiler->Compile(source, L"check.hlsl", L"main", shader.profile, nullptr, 0, nullptr, 0, nullptr, &result);
    if (result)
        result->GetStatus(&status);
    IDxcBlob *container = nullptr;
    if (SUCCEEDED(hr) && SUCCEEDED(status))
        result->GetResult(&container);
    else
        words = words_of(result);
    release(result);
    release(source);
    return container;
}

std::vector<std::string> lines_of(const std::string &text)
{
    std::vector<std::string> lines;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line))
    {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
            line.pop_back();
        if (!line.empty())
            lines.push_back(line);
    }
    return lines;
}

// The head the program's shaders come with: the target 'dxil-ms-xb2' and the note 'xbox.compiler.options'.
bool program_form(const std::string &windows_text, bool wave32, std::string &text)
{
    text = windows_text;
    const std::string windows_target = "target triple = \"dxil-ms-dx\"";
    const size_t at = text.find(windows_target);
    if (at == std::string::npos)
        return false;
    text.replace(at, windows_target.size(), "target triple = \"dxil-ms-xb2\"");
    unsigned long highest = 0;
    for (size_t i = text.find("\n!"); i != std::string::npos; i = text.find("\n!", i + 1))
    {
        const char *digits = text.c_str() + i + 2;
        if (*digits >= '0' && *digits <= '9')
        {
            const unsigned long n = std::strtoul(digits, nullptr, 10);
            if (n > highest)
                highest = n;
        }
    }
    const unsigned long source_option = highest + 1, lanes_option = highest + 2;
    if (!text.empty() && text.back() != '\n')
        text += '\n';
    text += "!xbox.compiler.options = !{!" + std::to_string(source_option) +
            (wave32 ? ", !" + std::to_string(lanes_option) : std::string()) + "}\n";
    text += "!" + std::to_string(source_option) + " = !{!\"__XBOX_INLINE_SOURCE\", !\"1\"}\n";
    if (wave32)
        text += "!" + std::to_string(lanes_option) + " = !{!\"__XBOX_ENABLE_WAVE32\", !\"1\"}\n";
    return true;
}

std::string first_line(const std::string &words)
{
    const size_t end = words.find('\n');
    return end == std::string::npos ? words : words.substr(0, end);
}
} // namespace

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("[fxd] the whole package against Windows' own DXIL, with Microsoft's tools only\n");
    Microsoft tools;
    if (!load_microsoft(tools))
        return 2;

    unsigned held = 0, failed = 0;
    for (const Shader &shader : kShaders)
    {
        const bool compute = shader.profile[0] == L'c';
        std::printf("\n%s (%ls)\n", shader.name, shader.profile);
        bool holds = true;

        // 1. Windows' own container.
        std::string words;
        IDxcBlob *windows = compile(tools, shader, words);
        if (!windows)
        {
            std::printf("  1. Microsoft's compiler refused it: %s\n", first_line(words).c_str());
            ++failed;
            continue;
        }
        const bool windows_valid = validate(tools, windows, words, false);
        std::printf("  1. Windows' own container: %zu bytes; Microsoft's validator: %s\n", windows->GetBufferSize(),
                    windows_valid ? "valid" : first_line(words).c_str());
        holds = holds && windows_valid;

        // 2. The head in the program's form.
        const std::string windows_text = disassemble(tools, windows);
        release(windows);
        std::string text;
        if (windows_text.empty() || !program_form(windows_text, shader.wave32, text))
        {
            std::printf("  2. Microsoft's disassembler gave no text with Windows' target\n");
            ++failed;
            continue;
        }
        IDxcBlob *as_program = assemble(tools, text, words);
        bool refused = true;
        if (as_program)
        {
            refused = !validate(tools, as_program, words, false);
            release(as_program);
        }
        std::printf("  2. with the program's head: Microsoft's validator %s%s\n", refused ? "refused it: " : "took it",
                    refused ? first_line(words).c_str() : "");
        holds = holds && refused;

        // 3. The whole package, in the door's order.
        const door::CopysignFxd copysign = door::llvm_copysign_fxd(text);
        const door::HeadFxd head = door::module_head_fxd(text, compute ? 64u : 0u);
        const door::ArithmeticFxd arithmetic = door::xbox_arithmetic_fxd(text);
        const door::LaneFxd lane = door::xbox_lane_fxd(text);
        const door::MemoryWindow window;
        const door::MemoryFxd memory = door::xbox_memory_fxd(text, window);
        const door::TypedFxd typed = door::xbox_typed_fxd(text);
        std::printf("  3. fxd: target %s, note %s, lanes %u%s, %u handle(s) made the 6.6 way; copysign calls %u\n",
                    head.target_written ? "written" : "NOT written", head.note_taken_out ? "taken out" : "KEPT",
                    head.lanes, head.model_raised ? ", said as 6.6" : "", head.handles_written,
                    copysign.written + copysign.half_written + copysign.double_written + copysign.vector_written);
        holds = holds && head.target_written && head.note_taken_out && head.not_yet.empty();
        if (!head.not_yet.empty())
            std::printf("     not written yet:\n%s", head.not_yet.c_str());
        const std::string untouched = arithmetic.not_yet_words + lane.not_yet_words + memory.not_yet_words +
                                      typed.not_yet_words;
        if (!untouched.empty())
            std::printf("     the writers' words:\n%s\n", untouched.c_str());

        IDxcBlob *written = assemble(tools, text, words);
        bool signed_ok = false;
        if (written)
        {
            signed_ok = validate(tools, written, words, true);
            std::printf("     Microsoft's validator on the written module: %s\n",
                        signed_ok ? "signed" : first_line(words).c_str());
            release(written);
        }
        else
            std::printf("     Microsoft's assembler: %s\n", first_line(words).c_str());
        holds = holds && signed_ok;

        // 4. Windows' own text back, line for line, where no lane count is asked.
        if (compute)
        {
            const unsigned expected = shader.wave32 ? 32u : 64u;
            std::printf("  4. lane count written: %u (expected %u)\n", head.lanes, expected);
            holds = holds && head.lanes_written && head.lanes == expected;
        }
        else
        {
            const std::vector<std::string> want = lines_of(windows_text), got = lines_of(text);
            size_t differ = 0, first = 0;
            for (size_t i = 0; i < want.size() || i < got.size(); ++i)
                if (i >= want.size() || i >= got.size() || want[i] != got[i])
                {
                    if (!differ)
                        first = i;
                    ++differ;
                }
            if (differ)
                std::printf("  4. NOT Windows' own text: %zu line(s) differ, the first at line %zu:\n     want: %s\n"
                            "     got:  %s\n",
                            differ, first + 1, first < want.size() ? want[first].c_str() : "(none)",
                            first < got.size() ? got[first].c_str() : "(none)");
            else
                std::printf("  4. Windows' own text, line for line (%zu lines)\n", want.size());
            holds = holds && differ == 0;
        }

        std::printf("  %s\n", holds ? "HOLDS" : "DOES NOT HOLD");
        holds ? ++held : ++failed;
    }

    std::printf("\n%u of %zu hold, %u do not\n", held, sizeof(kShaders) / sizeof(kShaders[0]), failed);
    return failed ? 1 : 0;
}
