// xbox_typed_fxd. See xbox_typed_fxd.hpp.

#include "xbox_typed_fxd.hpp"

#include "fxd_text.hpp"

#include <regex>
#include <set>
#include <vector>

namespace door
{
namespace
{
using fxd_text::Call;
using fxd_text::kName;
using fxd_text::names_value;
using fxd_text::starts_with;

const char *const kTypedLoad = "xbox.TypedLoad.i32";
constexpr long long kOp = 138;      // the number of the operation the program's shaders give it
constexpr long long kByteUint = 65; // AMD's buffer format in GCN's numbers: data format 8, number format UINT

// "<result> = extractvalue %dx.types.ResRet.i32 <value>, <index>".
const std::regex &extract_pattern()
{
    static const std::regex pattern(std::string(R"(^(\s*))") + kName + R"( = extractvalue %dx\.types\.ResRet\.i32 )" +
                                    kName + R"(, ([0-9]+)\s*(;.*)?$)");
    return pattern;
}

// What one function's writing gives.
struct Written
{
    std::map<std::string, unsigned> written;
    std::map<std::string, unsigned> not_yet;
    std::set<std::string> words;
    unsigned values_read = 0;
};

// Writes the calls of one function body. No line that makes an unnamed value is added or taken out, so the body's
// numbering stays as it is.
void write_function(std::vector<std::string> &body, const std::string &module_text, unsigned &counter, Written &w)
{
    // The calls in their form, whose results are read only as their first value with extractvalue.
    std::map<size_t, Call> calls;
    for (size_t i = 0; i < body.size(); ++i)
    {
        const std::string &line = body[i];
        if (line.find(std::string("@") + kTypedLoad + "(") == std::string::npos ||
            line.find("call ") == std::string::npos)
            continue;
        Call call;
        long long op = 0, format = 0;
        if (!fxd_text::parse_call(line, call) || call.name != kTypedLoad || call.result.empty() ||
            call.type != "%dx.types.ResRet.i32" || call.operands.size() != 4 || call.operands[0].first != "i32" ||
            !fxd_text::integer_of(call.operands[0].second, op) || op != kOp ||
            call.operands[1].first != "%dx.types.Handle" || call.operands[2].first != "i32" ||
            call.operands[3].first != "i32")
        {
            w.not_yet[kTypedLoad]++;
            w.words.insert(std::string(kTypedLoad) + ": a call in another form than %dx.types.ResRet.i32 (i32 138, "
                                                     "%dx.types.Handle, i32, i32)");
            continue;
        }
        if (!fxd_text::integer_of(call.operands[3].second, format) || format != kByteUint)
        {
            w.not_yet[kTypedLoad]++;
            w.words.insert(std::string(kTypedLoad) + ": the format " +
                           (call.operands[3].second[0] == '%' ? std::string("as a value") : call.operands[3].second) +
                           " (read so far: 65, a byte as an unsigned integer)");
            continue;
        }
        bool readable = true;
        for (size_t j = 0; j < body.size() && readable; ++j)
        {
            if (j == i || !names_value(body[j], call.result))
                continue;
            std::smatch read;
            readable = std::regex_match(body[j], read, extract_pattern()) && read[3].str() == call.result &&
                       read[4].str() == "0";
        }
        if (!readable)
        {
            w.not_yet[kTypedLoad]++;
            w.words.insert(std::string(kTypedLoad) + ": a result read otherwise than as its first value with "
                                                     "extractvalue");
            continue;
        }
        calls[i] = call;
    }

    std::vector<std::vector<std::string>> out(body.size());
    for (size_t i = 0; i < body.size(); ++i)
        out[i].push_back(body[i]);
    std::map<std::string, std::string> byte_of; // a written result -> the value its byte is the low eight bits of
    for (const auto &entry : calls)
    {
        const Call &call = entry.second;
        const std::string t = fxd_text::temporary_base(call.result, module_text, counter);
        const std::string &offset = call.operands[2].second;
        std::vector<std::string> lines;
        const auto put = [&](const std::string &value, const std::string &text) {
            lines.push_back(call.indent + value + " = " + text + (starts_with(text, "call ") ? call.attachments : ""));
        };
        // The dword that holds the byte, read from the program's view; then the byte's place in it.
        put(t + ".at", "and i32 " + offset + ", -4");
        put(call.result, "call %dx.types.ResRet.i32 @dx.op.rawBufferLoad.i32(i32 139, %dx.types.Handle " +
                             call.operands[1].second + ", i32 " + t + ".at, i32 undef, i8 1, i32 4)");
        put(t + ".word", "extractvalue %dx.types.ResRet.i32 " + call.result + ", 0");
        put(t + ".bits", "shl i32 " + offset + ", 3");
        put(t + ".shift", "and i32 " + t + ".bits, 24");
        put(t + ".down", "lshr i32 " + t + ".word, " + t + ".shift");
        out[entry.first] = lines;
        byte_of[call.result] = t + ".down";
        w.written[kTypedLoad]++;
    }

    // The lines that read a written result's first value read the byte.
    for (size_t j = 0; j < body.size(); ++j)
    {
        std::smatch read;
        if (out[j].size() != 1 || out[j][0] != body[j] || !std::regex_match(body[j], read, extract_pattern()))
            continue;
        const auto found = byte_of.find(read[3].str());
        if (found == byte_of.end())
            continue;
        out[j][0] = read[1].str() + read[2].str() + " = and i32 " + found->second + ", 255";
        w.values_read++;
    }

    std::vector<std::string> written;
    for (const std::vector<std::string> &replacement : out)
        written.insert(written.end(), replacement.begin(), replacement.end());
    body.swap(written);
}
} // namespace

TypedFxd xbox_typed_fxd(std::string &module_text)
{
    TypedFxd done;
    unsigned counter = 0;
    const std::vector<std::string> lines = fxd_text::split_lines(module_text);
    const std::string callee = std::string("@") + kTypedLoad + "(";

    // rawBufferLoad needs shader model 6.2.
    if (!fxd_text::shader_model_at_least(lines, 6, 2))
    {
        for (const std::string &line : lines)
        {
            if (line.find(callee) != std::string::npos && !starts_with(line, "declare ") &&
                line.find("call ") != std::string::npos)
                done.not_yet[kTypedLoad]++;
        }
        if (!done.not_yet.empty())
            done.not_yet_words = "the module is said as a shader model before 6.2\n";
        return done;
    }

    std::set<std::string> words;
    bool used = false;
    const std::vector<std::string> out = fxd_text::write_bodies(lines, [&](std::vector<std::string> &body) {
        Written w;
        write_function(body, module_text, counter, w);
        for (const auto &n : w.written)
            done.written[n.first] += n.second;
        for (const auto &n : w.not_yet)
            done.not_yet[n.first] += n.second;
        words.insert(w.words.begin(), w.words.end());
        done.values_read += w.values_read;
        used = used || !w.written.empty();
        return true;
    });

    // The declaration goes once no call of it is left; rawBufferLoad is declared as Microsoft's compiler declares it.
    std::vector<std::string> needed;
    if (used)
        needed.push_back("declare %dx.types.ResRet.i32 @dx.op.rawBufferLoad.i32(i32, %dx.types.Handle, i32, i32, i8, "
                         "i32) nounwind readonly");
    std::vector<std::string> kept = fxd_text::settle_declarations(out, {kTypedLoad}, needed, done.declarations_removed);
    if (used)
        kept = fxd_text::with_type(kept, "%dx.types.ResRet.i32 = type { i32, i32, i32, i32, i32 }");

    for (const std::string &line : words)
        done.not_yet_words += line + "\n";
    module_text = fxd_text::joined_lines(kept);
    return done;
}
} // namespace door
