// amd_read_fxd: see amd_read_fxd.hpp.

#include "amd_read_fxd.hpp"

#include "fxd_text.hpp"

#include <algorithm>
#include <cstdint>
#include <regex>
#include <set>
#include <vector>

namespace door
{
namespace
{
using fxd_text::Call;
using fxd_text::starts_with;

struct ReadForm
{
    const char *name;
    unsigned op;    // the number of the operation the program's shaders give the function
    unsigned words; // the dwords it reads
};

const ReadForm kReads[] = {
    {"xbox.global_load_dword_with_cache", 356, 1},
    {"xbox.global_load_dwordx2_with_cache", 357, 2},
    {"xbox.global_load_dwordx3_with_cache", 358, 3},
    {"xbox.global_load_dwordx4_with_cache", 359, 4},
    {"xbox.s_load_dword_with_cache", 364, 1},
};

const char *const kLeft[] = {
    "xbox.global_store_dword_with_cache", "xbox.global_store_dwordx3_with_cache",
    "xbox.global_store_dwordx4_with_cache", "xbox.global_atomic_add",
    "xbox.global_atomic_sub", "xbox.global_atomic_fmax",
    "xbox.global_atomic_fmin",
};

// AmdExtD3DShaderIntrinsicsSpaceId, and MakeAmdShaderIntrinsicsInstruction(LoadDwAtAddr 0x14, phase, 0): the magic
// code 5 in bits 28-31, the phase in bits 24-25, the opcode in bits 0-7.
constexpr unsigned kSpace = 2147420894u;
constexpr unsigned kPhase0 = (0x5u << 28) | (0u << 24) | 0x14u;
constexpr unsigned kPhase1 = (0x5u << 28) | (1u << 24) | 0x14u;
const char *const kHandle = "%fxd.amdext.h";

const ReadForm *read_named(const std::string &name)
{
    for (const ReadForm &form : kReads)
    {
        if (name == form.name)
            return &form;
    }
    return nullptr;
}

bool left_named(const std::string &name)
{
    for (const char *left : kLeft)
    {
        if (name == left)
            return true;
    }
    return false;
}

// The type of n dwords as the program's functions give them: i32, or a structure of n i32.
std::string words_type(unsigned n)
{
    if (n == 1)
        return "i32";
    std::string type = "{ i32";
    for (unsigned k = 1; k < n; ++k)
        type += ", i32";
    return type + " }";
}

bool has_form(const Call &call, const ReadForm &form)
{
    return call.operands.size() == 4 && call.operands[0].first == "i32" &&
           call.operands[0].second == std::to_string(form.op) && call.operands[1].first == "i64" &&
           call.operands[2].first == "i32" && call.operands[3].first == "i32" && call.type == words_type(form.words) &&
           !call.result.empty();
}

// "<result> = extractvalue { i32, ... } <value>, <index>": 1 indent, 2 result, 3 type, 4 value, 5 index.
const std::regex &extract_pattern()
{
    static const std::regex pattern(std::string(R"(^(\s*))") + fxd_text::kName +
                                    R"( = extractvalue (\{ i32(?:, i32)* \}) )" + fxd_text::kName +
                                    R"(, ([0-9]+)\s*(;.*)?$)");
    return pattern;
}

struct Written
{
    std::map<std::string, unsigned> written, not_yet, left;
    std::set<std::string> words;
    unsigned results_read = 0;
};

struct Read
{
    size_t line = 0;
    Call call;
    const ReadForm *form = nullptr;
    std::vector<size_t> extracts; // the extractvalue lines its result is read with
    bool ok = true;
};

// Writes the reads of one function's body. False when there is nothing to write; the body then stays as it was.
bool write_function(std::vector<std::string> &body, const std::string &module_text, unsigned &counter, Written &w)
{
    std::vector<Read> reads;
    for (size_t i = 0; i < body.size(); ++i)
    {
        const std::string &line = body[i];
        if (line.find("@xbox.") == std::string::npos || line.find("call ") == std::string::npos)
            continue;
        Call call;
        if (!fxd_text::parse_call(line, call))
            continue;
        if (left_named(call.name))
        {
            w.left[call.name]++;
            continue;
        }
        const ReadForm *form = read_named(call.name);
        if (!form)
            continue;
        if (!has_form(call, *form))
        {
            w.not_yet[call.name]++;
            w.words.insert(std::string(form->name) + ": a call in another form than " + words_type(form->words) +
                           " (i32 " + std::to_string(form->op) + ", i64, i32, i32)");
            continue;
        }
        Read read;
        read.line = i;
        read.call = call;
        read.form = form;
        reads.push_back(read);
    }
    if (reads.empty())
        return false;

    // A result of two to four dwords: every line that names it has to be an extractvalue of one of its dwords.
    for (Read &r : reads)
    {
        if (r.form->words == 1)
            continue;
        for (size_t j = 0; j < body.size() && r.ok; ++j)
        {
            if (j == r.line || !fxd_text::names_value(body[j], r.call.result))
                continue;
            std::smatch m;
            if (std::regex_match(body[j], m, extract_pattern()) && m[4].str() == r.call.result &&
                m[3].str() == words_type(r.form->words))
                r.extracts.push_back(j);
            else
                r.ok = false;
        }
        if (!r.ok)
        {
            w.not_yet[r.call.name]++;
            w.words.insert(std::string(r.form->name) + ": a result read otherwise than with extractvalue");
        }
    }

    std::vector<std::vector<std::string>> out(body.size());
    for (size_t i = 0; i < body.size(); ++i)
        out[i] = {body[i]};
    bool any = false;
    for (const Read &r : reads)
    {
        if (!r.ok)
            continue;
        any = true;
        const std::string t = fxd_text::temporary_base(r.call.result, module_text, counter);
        const std::string &address = r.call.operands[1].second;
        const std::string &ind = r.call.indent;
        std::vector<std::string> lines;
        lines.push_back(ind + t + ".lo = trunc i64 " + address + " to i32");
        lines.push_back(ind + t + ".s = lshr i64 " + address + ", 32");
        lines.push_back(ind + t + ".hi = trunc i64 " + t + ".s to i32");
        std::vector<std::string> word_names;
        for (unsigned k = 0; k < r.form->words; ++k)
        {
            const std::string kk = std::to_string(k);
            lines.push_back(ind + t + ".p" + kk + " = call i32 @dx.op.atomicCompareExchange.i32(i32 79, " +
                            "%dx.types.Handle " + kHandle + ", i32 " + std::to_string(kPhase0) +
                            ", i32 undef, i32 undef, i32 " + t + ".lo, i32 " + t + ".hi)");
            // The first dword keeps the call's own name, so that the body's numbering stays as it was.
            const std::string name = k == 0 ? r.call.result : t + ".w" + kk;
            lines.push_back(ind + name + " = call i32 @dx.op.atomicCompareExchange.i32(i32 79, %dx.types.Handle " +
                            kHandle + ", i32 " + std::to_string(kPhase1) + ", i32 undef, i32 undef, i32 " +
                            std::to_string(4 * k) + ", i32 0)");
            word_names.push_back(name);
        }
        out[r.line] = lines;
        for (size_t j : r.extracts)
        {
            std::smatch m;
            std::regex_match(body[j], m, extract_pattern());
            const unsigned index = static_cast<unsigned>(std::stoul(m[5].str()));
            out[j] = {m[1].str() + m[2].str() + " = add i32 " + word_names[index] + ", 0"};
            w.results_read++;
        }
        w.written[r.call.name]++;
    }
    if (!any)
        return false;

    // The special view's handle, once, at the start of the function.
    std::vector<std::string> written;
    written.push_back("  " + std::string(kHandle) +
                      ".b = call %dx.types.Handle @dx.op.createHandleFromBinding(i32 217, %dx.types.ResBind { i32 0, "
                      "i32 0, i32 " +
                      std::to_string(kSpace) + ", i8 1 }, i32 0, i1 false)");
    written.push_back("  " + std::string(kHandle) + " = call %dx.types.Handle @dx.op.annotateHandle(i32 216, " +
                      "%dx.types.Handle " + kHandle + ".b, %dx.types.ResourceProperties { i32 4107, i32 0 })");
    for (const std::vector<std::string> &o : out)
        written.insert(written.end(), o.begin(), o.end());
    body.swap(written);
    return true;
}

// The number of the next metadata node of the module.
unsigned next_metadata(const std::vector<std::string> &lines)
{
    unsigned next = 0;
    for (const std::string &line : lines)
    {
        if (line.size() < 2 || line[0] != '!' || !fxd_text::is_digit(line[1]))
            continue;
        size_t end = 1;
        while (end < line.size() && fxd_text::is_digit(line[end]))
            ++end;
        next = (std::max)(next, static_cast<unsigned>(std::stoul(line.substr(1, end - 1))) + 1);
    }
    return next;
}

// Adds the special view (a raw UAV, u0 in space 2147420894) to the module's resources. False when the module's
// resources have another shape.
bool add_special_view(std::vector<std::string> &lines)
{
    size_t named = lines.size();
    for (size_t i = 0; i < lines.size(); ++i)
    {
        if (starts_with(lines[i], "!dx.resources = !{"))
            named = i;
    }
    unsigned next = next_metadata(lines);
    std::string node;
    if (named == lines.size())
    {
        node = "!" + std::to_string(next++);
        lines.push_back(node + " = !{null, null, null, null}");
        size_t entry = lines.size();
        for (size_t i = 0; i < lines.size(); ++i)
        {
            if (starts_with(lines[i], "!dx.entryPoints = !{"))
                entry = i;
        }
        if (entry == lines.size())
            return false;
        const std::string first = lines[entry].substr(20, lines[entry].find('}', 20) - 20);
        const size_t at = fxd_text::metadata_line(lines, first);
        if (at >= lines.size())
            return false;
        size_t close = 0;
        const size_t open = lines[at].find("!{");
        std::vector<std::string> ops = fxd_text::list_operands(lines[at], open, close);
        if (ops.size() < 4 || close == std::string::npos)
            return false;
        ops[3] = node;
        lines[at] = lines[at].substr(0, open) + "!{" + fxd_text::joined(ops) + "}";
        lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(entry), "!dx.resources = !{" + node + "}");
    }
    else
    {
        node = lines[named].substr(18, lines[named].find('}', 18) - 18);
    }
    const size_t at = fxd_text::metadata_line(lines, node);
    if (at >= lines.size())
        return false;
    size_t close = 0;
    const size_t open = lines[at].find("!{");
    std::vector<std::string> lists = fxd_text::list_operands(lines[at], open, close);
    if (lists.size() != 4 || close == std::string::npos)
        return false;

    // The UAV list (the second of the four): its members, and the next id in it.
    std::vector<std::string> members;
    unsigned id = 0;
    size_t list_at = lines.size();
    if (lists[1] != "null")
    {
        list_at = fxd_text::metadata_line(lines, lists[1]);
        if (list_at >= lines.size())
            return false;
        size_t c = 0;
        members = fxd_text::list_operands(lines[list_at], lines[list_at].find("!{"), c);
        for (const std::string &m : members)
        {
            const size_t ml = fxd_text::metadata_line(lines, m);
            if (ml >= lines.size())
                return false;
            size_t cc = 0;
            const std::vector<std::string> fields = fxd_text::list_operands(lines[ml], lines[ml].find("!{"), cc);
            long long number = 0;
            if (fields.empty() || !starts_with(fields[0], "i32 ") || !fxd_text::integer_of(fields[0].substr(4), number))
                return false;
            id = (std::max)(id, static_cast<unsigned>(number) + 1);
        }
    }
    const std::string name = "!" + std::to_string(next++);
    lines.push_back(name + " = !{i32 " + std::to_string(id) + ", %struct.RWByteAddressBuffer* undef, !\"\", i32 " +
                    std::to_string(kSpace) + ", i32 0, i32 1, i32 11, i1 false, i1 false, i1 false, null}");
    members.push_back(name);
    if (list_at < lines.size())
    {
        lines[list_at] = lines[list_at].substr(0, lines[list_at].find("!{")) + "!{" + fxd_text::joined(members) + "}";
    }
    else
    {
        lists[1] = "!" + std::to_string(next++);
        lines.push_back(lists[1] + " = !{" + fxd_text::joined(members) + "}");
    }
    const size_t again = fxd_text::metadata_line(lines, node);
    lines[again] = lines[again].substr(0, lines[again].find("!{")) + "!{" + fxd_text::joined(lists) + "}";
    return true;
}

// How many UAVs the module's resources hold.
unsigned uav_count(const std::vector<std::string> &lines)
{
    for (const std::string &line : lines)
    {
        if (!starts_with(line, "!dx.resources = !{"))
            continue;
        const std::string node = line.substr(18, line.find('}', 18) - 18);
        const size_t at = fxd_text::metadata_line(lines, node);
        if (at >= lines.size())
            return 0;
        size_t c = 0;
        const std::vector<std::string> lists = fxd_text::list_operands(lines[at], lines[at].find("!{"), c);
        if (lists.size() != 4 || lists[1] == "null")
            return 0;
        const size_t ul = fxd_text::metadata_line(lines, lists[1]);
        if (ul >= lines.size())
            return 0;
        return static_cast<unsigned>(fxd_text::list_operands(lines[ul], lines[ul].find("!{"), c).size());
    }
    return 0;
}
} // namespace

AmdReadFxd amd_read_fxd(std::string &module_text)
{
    AmdReadFxd done;
    if (module_text.find("@xbox.") == std::string::npos)
        return done;
    const std::vector<std::string> lines = fxd_text::split_lines(module_text);
    std::set<std::string> words;

    if (!fxd_text::shader_model_at_least(lines, 6, 6))
    {
        for (const std::string &line : lines)
        {
            const size_t at = line.find("@xbox.");
            if (at == std::string::npos || starts_with(line, "declare ") || line.find("call ") == std::string::npos)
                continue;
            const std::string name = line.substr(at + 1, line.find('(', at) - at - 1);
            if (read_named(name))
                done.not_yet[name]++;
            else if (left_named(name))
                done.left[name]++;
        }
        if (!done.not_yet.empty())
            done.not_yet_words = "the module is said as a shader model before 6.6\n";
        return done;
    }

    unsigned counter = 0;
    bool any = false;
    std::map<std::string, unsigned> written;
    unsigned results_read = 0;
    std::vector<std::string> out = fxd_text::write_bodies(lines, [&](std::vector<std::string> &body) {
        Written w;
        const bool wrote = write_function(body, module_text, counter, w);
        for (const auto &n : w.left)
            done.left[n.first] += n.second;
        for (const auto &n : w.not_yet)
            done.not_yet[n.first] += n.second;
        words.insert(w.words.begin(), w.words.end());
        if (wrote)
        {
            for (const auto &n : w.written)
                written[n.first] += n.second;
            results_read += w.results_read;
            any = true;
        }
        return wrote;
    });
    if (!any || !add_special_view(out))
    {
        // Nothing written, or the special view cannot be added: the module stays as it was.
        for (const auto &n : written)
            done.not_yet[n.first] += n.second;
        if (any)
            words.insert("the module's resources are in another shape; nothing written");
        for (const std::string &line : words)
            done.not_yet_words += line + "\n";
        return done;
    }
    done.written = written;
    done.results_read = results_read;
    done.view_added = true;

    std::vector<std::string> names;
    for (const ReadForm &form : kReads)
        names.push_back(form.name);
    const std::vector<std::string> needed = {
        "declare %dx.types.Handle @dx.op.createHandleFromBinding(i32, %dx.types.ResBind, i32, i1) nounwind readnone",
        "declare %dx.types.Handle @dx.op.annotateHandle(i32, %dx.types.Handle, %dx.types.ResourceProperties) nounwind "
        "readnone",
        "declare i32 @dx.op.atomicCompareExchange.i32(i32, %dx.types.Handle, i32, i32, i32, i32, i32) nounwind",
    };
    unsigned removed = 0;
    std::vector<std::string> kept = fxd_text::settle_declarations(out, names, needed, removed);
    kept = fxd_text::with_type(kept, "%dx.types.Handle = type { i8* }");
    kept = fxd_text::with_type(kept, "%dx.types.ResBind = type { i32, i32, i32, i8 }");
    kept = fxd_text::with_type(kept, "%dx.types.ResourceProperties = type { i32, i32 }");
    kept = fxd_text::with_type(kept, "%struct.RWByteAddressBuffer = type { i32 }");

    // The shader's flags: 64-bit operations for the address's halves, and more than eight UAVs where there are.
    uint64_t bits = fxd_text::kInt64OpsFlag;
    if (uav_count(kept) > 8)
        bits |= 1ull << 15;
    uint64_t added = 0;
    if (!fxd_text::set_shader_flags(kept, bits, added))
        words.insert("the shader flags: the entry in another shape");

    for (const std::string &line : words)
        done.not_yet_words += line + "\n";
    module_text = fxd_text::joined_lines(kept);
    return done;
}
} // namespace door
