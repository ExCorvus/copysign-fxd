// xbox_memory_fxd. See xbox_memory_fxd.hpp.

#include "xbox_memory_fxd.hpp"

#include "fxd_text.hpp"

#include <regex>
#include <set>
#include <utility>
#include <vector>

namespace door
{
namespace
{
using fxd_text::Call;
using fxd_text::kName;
using fxd_text::kOperand;
using fxd_text::names_value;
using fxd_text::starts_with;

enum class Kind
{
    Load,
    Store,
    Add,
    Sub,
    Max,
    Min
};

struct Form
{
    const char *name;
    unsigned op;    // the number of the operation the program's shaders give the function
    Kind kind;
    unsigned words; // the dwords it reads or writes
};

const Form kForms[] = {
    {"xbox.global_load_dword_with_cache", 356, Kind::Load, 1},
    {"xbox.global_load_dwordx2_with_cache", 357, Kind::Load, 2},
    {"xbox.global_load_dwordx3_with_cache", 358, Kind::Load, 3},
    {"xbox.global_load_dwordx4_with_cache", 359, Kind::Load, 4},
    {"xbox.s_load_dword_with_cache", 364, Kind::Load, 1},
    {"xbox.global_store_dword_with_cache", 360, Kind::Store, 1},
    {"xbox.global_store_dwordx3_with_cache", 362, Kind::Store, 3},
    {"xbox.global_store_dwordx4_with_cache", 363, Kind::Store, 4},
    {"xbox.global_atomic_add", 355, Kind::Add, 1},
    {"xbox.global_atomic_sub", 367, Kind::Sub, 1},
    {"xbox.global_atomic_fmax", 369, Kind::Max, 1},
    {"xbox.global_atomic_fmin", 368, Kind::Min, 1},
};

const Form *form_named(const std::string &name)
{
    for (const Form &form : kForms)
    {
        if (name == form.name)
            return &form;
    }
    return nullptr;
}

// The type of n dwords as the program's functions give and take them: i32, or a structure of n i32.
std::string words_type(unsigned n)
{
    if (n == 1)
        return "i32";
    std::string type = "{ i32";
    for (unsigned k = 1; k < n; ++k)
        type += ", i32";
    return type + " }";
}

// Whether a call has the form: its number of the operation, the type it gives and the types of its operands.
bool has_form(const Call &call, const Form &form)
{
    if (call.operands.size() < 3 || call.operands[0].first != "i32" ||
        call.operands[0].second != std::to_string(form.op) || call.operands[1].first != "i64")
        return false;
    switch (form.kind)
    {
    case Kind::Load:
        return call.type == words_type(form.words) && !call.result.empty() && call.operands.size() == 4 &&
               call.operands[2].first == "i32" && call.operands[3].first == "i32";
    case Kind::Store:
        return call.type == "void" && call.operands.size() == 5 && call.operands[2].first == words_type(form.words) &&
               call.operands[3].first == "i32" && call.operands[4].first == "i32";
    case Kind::Add:
    case Kind::Sub:
        return call.type == "i32" && !call.result.empty() && call.operands.size() == 3 &&
               call.operands[2].first == "i32";
    case Kind::Max:
    case Kind::Min:
        return call.type == "float" && !call.result.empty() && call.operands.size() == 3 &&
               call.operands[2].first == "float";
    }
    return false;
}

std::string form_words(const Form &form)
{
    const std::string words = words_type(form.words);
    switch (form.kind)
    {
    case Kind::Load:
        return std::string(form.name) + ": a call in another form than " + words + " (i32 " + std::to_string(form.op) +
               ", i64, i32, i32)";
    case Kind::Store:
        return std::string(form.name) + ": a call in another form than void (i32 " + std::to_string(form.op) +
               ", i64, " + words + ", i32, i32)";
    case Kind::Add:
    case Kind::Sub:
        return std::string(form.name) + ": a call in another form than i32 (i32 " + std::to_string(form.op) +
               ", i64, i32)";
    default:
        return std::string(form.name) + ": a call in another form than float (i32 " + std::to_string(form.op) +
               ", i64, float)";
    }
}

// "<result> = insertvalue { i32, ... } <aggregate>, i32 <element>, <index>".
const std::regex &insert_pattern()
{
    static const std::regex pattern(std::string(R"(^\s*)") + kName + R"( = insertvalue (\{ i32(?:, i32)* \}) )" +
                                    R"((%[-a-zA-Z$._0-9]+|%"[^"]*"|undef|zeroinitializer|)" +
                                    R"(\{ i32 [^,{}]+(?:, i32 [^,{}]+)* \}), i32 )" + kOperand +
                                    R"(, ([0-9]+)\s*(;.*)?$)");
    return pattern;
}

// "<result> = extractvalue { i32, ... } <value>, <index>".
const std::regex &extract_pattern()
{
    static const std::regex pattern(std::string(R"(^(\s*))") + kName + R"( = extractvalue (\{ i32(?:, i32)* \}) )" +
                                    kName + R"(, ([0-9]+)\s*(;.*)?$)");
    return pattern;
}

// The n dwords of a constant ("{ i32 1, i32 2, i32 3 }", zeroinitializer, undef).
bool constant_words(const std::string &value, unsigned n, std::vector<std::string> &words)
{
    words.assign(n, std::string());
    if (value == "undef" || value == "zeroinitializer")
    {
        for (std::string &word : words)
            word = value == "undef" ? "undef" : "0";
        return true;
    }
    if (value.size() < 4 || value.compare(0, 2, "{ ") != 0 || value.compare(value.size() - 2, 2, " }") != 0)
        return false;
    const std::string inner = value.substr(2, value.size() - 4);
    std::vector<std::string> pieces;
    for (size_t start = 0;;)
    {
        const size_t comma = inner.find(", ", start);
        pieces.push_back(inner.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
        if (comma == std::string::npos)
            break;
        start = comma + 2;
    }
    if (pieces.size() != n)
        return false;
    for (unsigned k = 0; k < n; ++k)
    {
        if (!starts_with(pieces[k], "i32 "))
            return false;
        words[k] = pieces[k].substr(4);
    }
    return true;
}

// How a stored value of n dwords is read.
struct WordsRead
{
    std::vector<std::string> words;
    std::vector<size_t> made_by_lines;   // the insertvalue lines it was read from
    std::vector<std::string> read_lines; // the extractvalue lines it is read with
    bool extracted = false;
};

// The n dwords of a stored value: a constant as it is written; a value made by insertvalue from what it was made of;
// any other with extractvalue lines, named `base`.0 to `base`.n-1.
bool read_words(const std::vector<std::string> &body, const std::map<std::string, size_t> &made_at,
                const std::string &value, unsigned n, const std::string &indent, const std::string &base,
                WordsRead &read)
{
    const std::string type = words_type(n);
    if (value.empty())
        return false;
    if (value[0] != '%')
        return constant_words(value, n, read.words);
    read.words.assign(n, std::string());
    std::vector<bool> have(n, false);
    unsigned known = 0;
    std::string current = value;
    for (int depth = 0; depth < 16; ++depth)
    {
        const auto made = made_at.find(current);
        std::smatch link;
        if (made == made_at.end() || !std::regex_match(body[made->second], link, insert_pattern()) ||
            link[2].str() != type)
            break;
        const unsigned long index = std::stoul(link[5].str());
        if (index >= n)
            break;
        if (!have[index])
        {
            read.words[index] = link[4].str();
            have[index] = true;
            known++;
        }
        read.made_by_lines.push_back(made->second);
        if (known == n)
            return true;
        const std::string from = link[3].str();
        if (from[0] == '%')
        {
            current = from;
            continue;
        }
        std::vector<std::string> rest;
        if (!constant_words(from, n, rest))
            break;
        for (unsigned k = 0; k < n; ++k)
        {
            if (!have[k])
                read.words[k] = rest[k];
        }
        return true;
    }
    // Made elsewhere: read with extractvalue.
    read.made_by_lines.clear();
    read.extracted = true;
    for (unsigned k = 0; k < n; ++k)
    {
        read.words[k] = base + "." + std::to_string(k);
        read.read_lines.push_back(indent + read.words[k] + " = extractvalue " + type + " " + value + ", " +
                                  std::to_string(k));
    }
    return true;
}

// What one function's writing gives, kept apart until the function holds together.
struct Written
{
    std::map<std::string, unsigned> written;
    std::map<std::string, unsigned> not_yet;
    std::set<std::string> words;
    unsigned results_read = 0;
    unsigned values_read = 0;
    unsigned values_extracted = 0;
    unsigned value_lines_removed = 0;
    std::set<std::string> ops; // DXIL's operations used: "rawBufferLoad.i32", "atomicBinOp.i32", ...
};

// Writes the calls of one function body. True with the body written; false with the body to be kept as it was.
bool write_function(std::vector<std::string> &body, const std::string &module_text, const MemoryWindow &window,
                    unsigned &counter, Written &w)
{
    const std::map<std::string, size_t> made_at = fxd_text::made_at_lines(body);

    // The calls of the twelve, in their forms.
    std::map<size_t, std::pair<const Form *, Call>> calls;
    for (size_t i = 0; i < body.size(); ++i)
    {
        const std::string &line = body[i];
        const size_t at = line.find("@xbox.");
        const size_t open = at == std::string::npos ? std::string::npos : line.find('(', at);
        if (open == std::string::npos || line.find("call ") == std::string::npos)
            continue;
        const std::string name = line.substr(at + 1, open - at - 1);
        const Form *form = form_named(name);
        if (!form)
            continue;
        Call call;
        if (!fxd_text::parse_call(line, call) || call.name != name || !has_form(call, *form))
        {
            w.not_yet[name]++;
            w.words.insert(form_words(*form));
            continue;
        }
        calls[i] = {form, call};
    }

    // A load of two to four dwords is written where every line that reads its result is an extractvalue of one of
    // them.
    std::set<std::string> results;
    for (const auto &entry : calls)
    {
        const Form &form = *entry.second.first;
        if (form.kind != Kind::Load || form.words == 1)
            continue;
        const std::string &result = entry.second.second.result;
        bool readable = true;
        for (size_t j = 0; j < body.size() && readable; ++j)
        {
            if (j == entry.first || !names_value(body[j], result))
                continue;
            std::smatch read;
            readable = std::regex_match(body[j], read, extract_pattern()) && read[4].str() == result &&
                       read[3].str() == words_type(form.words) && std::stoul(read[5].str()) < form.words;
        }
        if (readable)
        {
            results.insert(result);
        }
        else
        {
            w.not_yet[form.name]++;
            w.words.insert(std::string(form.name) + ": a result read otherwise than with extractvalue");
        }
    }

    std::vector<std::vector<std::string>> out(body.size());
    for (size_t i = 0; i < body.size(); ++i)
        out[i].push_back(body[i]);
    std::set<size_t> makers;
    const std::string base = std::to_string(static_cast<long long>(window.base));
    const std::string step = std::to_string(window.step_bits);
    const std::string mask = std::to_string((1ull << window.step_bits) - 1);

    for (const auto &entry : calls)
    {
        const Form &form = *entry.second.first;
        const Call &call = entry.second.second;
        if (form.kind == Kind::Load && form.words > 1 && !results.count(call.result))
            continue;
        const std::string t = fxd_text::temporary_base(
            call.result.empty() ? "%s" + std::to_string(entry.first) : call.result, module_text, counter);
        const std::string &indent = call.indent;
        std::vector<std::string> lines;
        // The metadata the call carries goes onto every one of DXIL's operations written for it.
        const auto put = [&](const std::string &value, const std::string &text) {
            lines.push_back(indent + value + " = " + text + (starts_with(text, "call ") ? call.attachments : ""));
        };

        // A stored value's dwords first: a value in a form not read here leaves the call as it was.
        std::vector<std::string> stored;
        if (form.kind == Kind::Store)
        {
            if (form.words == 1)
            {
                stored.push_back(call.operands[2].second);
            }
            else
            {
                WordsRead read;
                if (!read_words(body, made_at, call.operands[2].second, form.words, indent, t + ".w", read))
                {
                    w.not_yet[form.name]++;
                    w.words.insert(std::string(form.name) + ": a constant value in another form");
                    continue;
                }
                lines.insert(lines.end(), read.read_lines.begin(), read.read_lines.end());
                makers.insert(read.made_by_lines.begin(), read.made_by_lines.end());
                (read.extracted ? w.values_extracted : w.values_read)++;
                stored = read.words;
            }
        }

        // The view and the offset in it.
        const std::string &address = call.operands[1].second;
        put(t + ".d", "sub i64 " + address + ", " + base);
        if (window.page_table)
        {
            // The page table: the word of the address's 64 KiB step names the view and the page in it.
            put(t + ".pg", "lshr i64 " + t + ".d, 16");
            put(t + ".pg32", "trunc i64 " + t + ".pg to i32");
            put(t + ".pb", "shl i32 " + t + ".pg32, 2");
            put(t + ".th", "call %dx.types.Handle @dx.op.createHandleFromHeap(i32 218, i32 " +
                               std::to_string(window.table_view) + ", i1 false, i1 false)");
            put(t + ".ta", "call %dx.types.Handle @dx.op.annotateHandle(i32 216, %dx.types.Handle " + t +
                               ".th, %dx.types.ResourceProperties { i32 4107, i32 0 })");
            put(t + ".tr", "call %dx.types.ResRet.i32 @dx.op.rawBufferLoad.i32(i32 139, %dx.types.Handle " + t +
                               ".ta, i32 " + t + ".pb, i32 undef, i8 1, i32 4)");
            put(t + ".tw", "extractvalue %dx.types.ResRet.i32 " + t + ".tr, 0");
            put(t + ".none", "icmp eq i32 " + t + ".tw, 0");
            put(t + ".w1", "sub i32 " + t + ".tw, 1");
            put(t + ".vn", "lshr i32 " + t + ".w1, 12");
            put(t + ".va", "add i32 " + t + ".vn, " + std::to_string(window.first_view));
            put(t + ".at", "select i1 " + t + ".none, i32 " + std::to_string(window.null_view) + ", i32 " + t + ".va");
            put(t + ".pp", "and i32 " + t + ".w1, 4095");
            put(t + ".po", "shl i32 " + t + ".pp, 16");
            put(t + ".lo", "trunc i64 " + t + ".d to i32");
            put(t + ".low", "and i32 " + t + ".lo, 65535");
            put(t + ".off", "or i32 " + t + ".po, " + t + ".low");
            w.ops.insert("rawBufferLoad.i32");
        }
        else
        {
            put(t + ".k", "lshr i64 " + t + ".d, " + step);
            put(t + ".n", "trunc i64 " + t + ".k to i32");
            put(t + ".at", "add i32 " + t + ".n, " + std::to_string(window.first_view));
            put(t + ".lo", "trunc i64 " + t + ".d to i32");
            put(t + ".off", "and i32 " + t + ".lo, " + mask);
        }
        put(t + ".table", "call %dx.types.Handle @dx.op.createHandleFromHeap(i32 218, i32 " + t +
                             ".at, i1 false, i1 true)");
        put(t + ".view", "call %dx.types.Handle @dx.op.annotateHandle(i32 216, %dx.types.Handle " + t +
                             ".table, %dx.types.ResourceProperties { i32 4107, i32 0 })");
        const std::string view = "%dx.types.Handle " + t + ".view, i32 " + t + ".off";
        w.ops.insert("createHandleFromHeap");
        w.ops.insert("annotateHandle");

        switch (form.kind)
        {
        case Kind::Load: {
            const std::string load = "call %dx.types.ResRet.i32 @dx.op.rawBufferLoad.i32(i32 139, " + view +
                                     ", i32 undef, i8 " + std::to_string((1u << form.words) - 1) + ", i32 4)";
            if (form.words == 1)
            {
                put(t + ".v", load);
                put(call.result, "extractvalue %dx.types.ResRet.i32 " + t + ".v, 0");
            }
            else
            {
                put(call.result, load);
            }
            w.ops.insert("rawBufferLoad.i32");
            break;
        }
        case Kind::Store: {
            std::string values;
            for (unsigned k = 0; k < 4; ++k)
                values += ", i32 " + (k < stored.size() ? stored[k] : std::string("undef"));
            lines.push_back(indent + "call void @dx.op.rawBufferStore.i32(i32 140, " + view + ", i32 undef" + values +
                            ", i8 " + std::to_string((1u << form.words) - 1) + ", i32 4)" + call.attachments);
            w.ops.insert("rawBufferStore.i32");
            break;
        }
        case Kind::Add:
        case Kind::Sub: {
            std::string value = call.operands[2].second;
            if (form.kind == Kind::Sub)
            {
                put(t + ".neg", "sub i32 0, " + value);
                value = t + ".neg";
            }
            // atomicBinOp: the operation (Add, 0) before the offset.
            put(call.result, "call i32 @dx.op.atomicBinOp.i32(i32 78, %dx.types.Handle " + t + ".view, i32 0, i32 " +
                                 t + ".off, i32 undef, i32 undef, i32 " + value + ")");
            w.ops.insert("atomicBinOp.i32");
            break;
        }
        case Kind::Max:
        case Kind::Min: {
            // On the float's bits: a value with the sign bit clear through IMax (IMin), one with it set through UMin
            // (UMax); the other operation gets a value that changes nothing, and so do both for a NaN.
            const bool max = form.kind == Kind::Max;
            const std::string signed_op = max ? "5" : "4";             // IMax, IMin
            const std::string unsigned_op = max ? "6" : "7";           // UMin, UMax
            const std::string signed_none = max ? "-2147483648" : "2147483647";
            const std::string unsigned_none = max ? "-1" : "0";
            const std::string &value = call.operands[2].second;
            put(t + ".bits", "bitcast float " + value + " to i32");
            put(t + ".nan", "call i1 @dx.op.isSpecialFloat.f32(i32 8, float " + value + ")");
            put(t + ".sign", "icmp slt i32 " + t + ".bits, 0");
            put(t + ".number", "xor i1 " + t + ".nan, true");
            put(t + ".clear", "xor i1 " + t + ".sign, true");
            put(t + ".up", "and i1 " + t + ".clear, " + t + ".number");
            put(t + ".down", "and i1 " + t + ".sign, " + t + ".number");
            put(t + ".sv", "select i1 " + t + ".up, i32 " + t + ".bits, i32 " + signed_none);
            put(t + ".s", "call i32 @dx.op.atomicBinOp.i32(i32 78, %dx.types.Handle " + t + ".view, i32 " + signed_op +
                              ", i32 " + t + ".off, i32 undef, i32 undef, i32 " + t + ".sv)");
            put(t + ".uv", "select i1 " + t + ".down, i32 " + t + ".bits, i32 " + unsigned_none);
            put(t + ".u", "call i32 @dx.op.atomicBinOp.i32(i32 78, %dx.types.Handle " + t + ".view, i32 " +
                              unsigned_op + ", i32 " + t + ".off, i32 undef, i32 undef, i32 " + t + ".uv)");
            put(t + ".old", "select i1 " + t + ".down, i32 " + t + ".u, i32 " + t + ".s");
            put(call.result, "bitcast i32 " + t + ".old to float");
            w.ops.insert("atomicBinOp.i32");
            w.ops.insert("isSpecialFloat.f32");
            break;
        }
        }
        out[entry.first] = lines;
        w.written[form.name]++;
    }

    // The extractvalue lines that read a written load's dwords read DXIL's own ResRet.
    for (size_t j = 0; j < body.size(); ++j)
    {
        std::smatch read;
        if (out[j].size() != 1 || out[j][0] != body[j] || !std::regex_match(body[j], read, extract_pattern()) ||
            !results.count(read[4].str()))
            continue;
        out[j][0] = read[1].str() + read[2].str() + " = extractvalue %dx.types.ResRet.i32 " + read[4].str() + ", " +
                    read[5].str();
        w.results_read++;
    }

    // The insertvalue lines that made the stored values read here, once nothing uses them; then the values are
    // numbered again.
    w.value_lines_removed = fxd_text::remove_unused_makers(out, body, makers);
    std::vector<std::string> written;
    for (const std::vector<std::string> &replacement : out)
        written.insert(written.end(), replacement.begin(), replacement.end());
    if (w.value_lines_removed > 0 && !fxd_text::renumber(written, body))
        return false;
    body.swap(written);
    return true;
}

// ---- the root-view form ----------------------------------------------------------------------------------------

// How the root views and the window table are named in the module: shader model 6.6 makes handles from their
// bindings, an earlier one from their resource ids.
struct ViewNames
{
    unsigned count = 0;
    unsigned space = 0;
    bool model66 = true;
    std::vector<unsigned> view_ids; // the UAV ids of the views (before 6.6)
    unsigned table_id = 0;          // the CBV id of the window table (before 6.6)
};

// The handle of root view `i` (or of the window table), as the lines that make it.
std::vector<std::string> handle_lines(const ViewNames &names, bool table, unsigned i, const std::string &indent,
                                      const std::string &value)
{
    std::vector<std::string> lines;
    const std::string reg = std::to_string(table ? 0 : i);
    const std::string cls = table ? "2" : "1";
    if (names.model66)
    {
        lines.push_back(indent + value + ".b = call %dx.types.Handle @dx.op.createHandleFromBinding(i32 217, "
                                         "%dx.types.ResBind { i32 " +
                        reg + ", i32 " + reg + ", i32 " + std::to_string(names.space) + ", i8 " + cls + " }, i32 " +
                        reg + ", i1 false)");
        const std::string props = table ? "{ i32 13, i32 " + std::to_string(16 * names.count) + " }" : "{ i32 4107, i32 0 }";
        lines.push_back(indent + value + " = call %dx.types.Handle @dx.op.annotateHandle(i32 216, %dx.types.Handle " +
                        value + ".b, %dx.types.ResourceProperties " + props + ")");
    }
    else
    {
        const unsigned id = table ? names.table_id : names.view_ids[i];
        lines.push_back(indent + value + " = call %dx.types.Handle @dx.op.createHandle(i32 57, i8 " + cls + ", i32 " +
                        std::to_string(id) + ", i32 " + reg + ", i1 false)");
    }
    return lines;
}

// The block each line of a body lies in, by the name its branches use ("%0" for an entry block without a name).
std::vector<std::string> blocks_of(const std::vector<std::string> &body)
{
    std::vector<std::string> blocks(body.size());
    std::string current;
    for (size_t i = 0; i < body.size(); ++i)
    {
        const std::string &line = body[i];
        if (starts_with(line, "; <label>:"))
        {
            size_t end = 10;
            while (end < line.size() && fxd_text::is_digit(line[end]))
                ++end;
            current = "%" + line.substr(10, end - 10);
        }
        else if (!line.empty() && line[0] != ' ' && line[0] != ';')
        {
            const size_t colon = line.find(':');
            if (colon != std::string::npos && (line.find(' ') == std::string::npos || colon < line.find(' ')))
                current = "%" + line.substr(0, colon);
        }
        else if (current.empty() && line.find_first_not_of(' ') != std::string::npos && line[0] == ' ')
        {
            current = "%0";
        }
        blocks[i] = current;
    }
    return blocks;
}

// Writes the calls of one function body through the root views. True with the body written; false with the body to
// be kept as it was.
bool write_function_views(std::vector<std::string> &body, const std::string &module_text, const ViewNames &names,
                          unsigned &counter, Written &w)
{
    const std::map<std::string, size_t> made_at = fxd_text::made_at_lines(body);
    const std::vector<std::string> blocks = blocks_of(body);

    std::map<size_t, std::pair<const Form *, Call>> calls;
    for (size_t i = 0; i < body.size(); ++i)
    {
        const std::string &line = body[i];
        const size_t at = line.find("@xbox.");
        const size_t open = at == std::string::npos ? std::string::npos : line.find('(', at);
        if (open == std::string::npos || line.find("call ") == std::string::npos)
            continue;
        const std::string name = line.substr(at + 1, open - at - 1);
        const Form *form = form_named(name);
        if (!form)
            continue;
        Call call;
        if (!fxd_text::parse_call(line, call) || call.name != name || !has_form(call, *form))
        {
            w.not_yet[name]++;
            w.words.insert(form_words(*form));
            continue;
        }
        calls[i] = {form, call};
    }
    if (calls.empty())
        return true;

    std::set<std::string> results;
    for (const auto &entry : calls)
    {
        const Form &form = *entry.second.first;
        if (form.kind != Kind::Load || form.words == 1)
            continue;
        const std::string &result = entry.second.second.result;
        bool readable = true;
        for (size_t j = 0; j < body.size() && readable; ++j)
        {
            if (j == entry.first || !names_value(body[j], result))
                continue;
            std::smatch read;
            readable = std::regex_match(body[j], read, extract_pattern()) && read[4].str() == result &&
                       read[3].str() == words_type(form.words) && std::stoul(read[5].str()) < form.words;
        }
        if (readable)
        {
            results.insert(result);
        }
        else
        {
            w.not_yet[form.name]++;
            w.words.insert(std::string(form.name) + ": a result read otherwise than with extractvalue");
        }
    }

    std::vector<std::vector<std::string>> out(body.size());
    for (size_t i = 0; i < body.size(); ++i)
        out[i].push_back(body[i]);
    std::set<size_t> makers;
    std::map<std::string, std::string> last_label; // a block's name -> the block its end now lies in
    const unsigned n = names.count;
    const std::string N = std::to_string(n);

    for (const auto &entry : calls)
    {
        const Form &form = *entry.second.first;
        const Call &call = entry.second.second;
        if (form.kind == Kind::Load && form.words > 1 && !results.count(call.result))
            continue;
        const std::string t = fxd_text::temporary_base(
            call.result.empty() ? "%s" + std::to_string(entry.first) : call.result, module_text, counter);
        const std::string label = t.substr(1);
        const std::string &indent = call.indent;
        std::vector<std::string> lines;
        const auto put = [&](const std::string &value, const std::string &text) {
            lines.push_back(indent + value + " = " + text + (starts_with(text, "call @dx.op.raw") ||
                                                                     starts_with(text, "call i32 @dx.op.atomic") ||
                                                                     starts_with(text, "call %dx.types.ResRet")
                                                                 ? call.attachments
                                                                 : ""));
        };

        std::vector<std::string> stored;
        if (form.kind == Kind::Store)
        {
            if (form.words == 1)
            {
                stored.push_back(call.operands[2].second);
            }
            else
            {
                WordsRead read;
                if (!read_words(body, made_at, call.operands[2].second, form.words, indent, t + ".w", read))
                {
                    w.not_yet[form.name]++;
                    w.words.insert(std::string(form.name) + ": a constant value in another form");
                    continue;
                }
                lines.insert(lines.end(), read.read_lines.begin(), read.read_lines.end());
                makers.insert(read.made_by_lines.begin(), read.made_by_lines.end());
                (read.extracted ? w.values_extracted : w.values_read)++;
                stored = read.words;
            }
        }

        // Window 0 is the view for the graphics side only, and root view 0 its page table: one word for each 64 KiB
        // page of the view, the pool's own address of the page it shows divided by 64 KiB, 0 for a page not shown.
        // An address in the view becomes the pool's own address of the same byte (0, in no window, for a page not
        // shown); any other address stays as it is. Then the window that holds it is looked for, from window 1 on.
        const std::string &given = call.operands[1].second;
        put(t + ".pd", "sub i64 " + given + ", %fxd.win.start0");
        put(t + ".pin", "icmp ult i64 " + t + ".pd, %fxd.win.view0");
        put(t + ".pg", "lshr i64 " + t + ".pd, 16");
        put(t + ".pg32", "trunc i64 " + t + ".pg to i32");
        put(t + ".pi", "select i1 " + t + ".pin, i32 " + t + ".pg32, i32 0");
        put(t + ".pb", "shl i32 " + t + ".pi, 2");
        for (const std::string &l : handle_lines(names, false, 0, indent, t + ".ph"))
            lines.push_back(l);
        put(t + ".pr", "call %dx.types.ResRet.i32 @dx.op.rawBufferLoad.i32(i32 139, %dx.types.Handle " + t + ".ph, i32 " +
                           t + ".pb, i32 undef, i8 1, i32 4)");
        put(t + ".pe", "extractvalue %dx.types.ResRet.i32 " + t + ".pr, 0");
        put(t + ".pe64", "zext i32 " + t + ".pe to i64");
        put(t + ".pa", "shl i64 " + t + ".pe64, 16");
        put(t + ".plow", "and i64 " + t + ".pd, 65535");
        put(t + ".pt", "or i64 " + t + ".pa, " + t + ".plow");
        put(t + ".pz", "icmp eq i32 " + t + ".pe, 0");
        put(t + ".pn", "select i1 " + t + ".pz, i64 0, i64 " + t + ".pt");
        put(t + ".addr", "select i1 " + t + ".pin, i64 " + t + ".pn, i64 " + given);
        w.ops.insert("rawBufferLoad.i32");
        const std::string address = t + ".addr";
        // The window the address lies in, and the offset in its view: the first window that holds it. Window 0 holds
        // no address itself.
        for (unsigned i = 0; i < n; ++i)
        {
            const std::string k = std::to_string(i);
            put(t + ".d" + k, "sub i64 " + address + ", %fxd.win.start" + k);
            put(t + ".in" + k, "icmp ult i64 " + t + ".d" + k + ", " + (i == 0 ? std::string("0") : "%fxd.win.length" + k));
        }
        for (unsigned i = n; i-- > 0;)
        {
            const std::string k = std::to_string(i);
            const std::string next_x = i + 1 == n ? N : t + ".x" + std::to_string(i + 1);
            const std::string next_o = i + 1 == n ? "0" : t + ".o" + std::to_string(i + 1);
            put(t + ".x" + k, "select i1 " + t + ".in" + k + ", i32 " + k + ", i32 " + next_x);
            put(t + ".o" + k, "select i1 " + t + ".in" + k + ", i64 " + t + ".d" + k + ", i64 " + next_o);
        }
        put(t + ".off", "trunc i64 " + t + ".o0 to i32");

        // What does not depend on the view comes before the branch.
        std::string value;
        const bool max = form.kind == Kind::Max;
        if (form.kind == Kind::Add || form.kind == Kind::Sub)
        {
            value = call.operands[2].second;
            if (form.kind == Kind::Sub)
            {
                put(t + ".neg", "sub i32 0, " + value);
                value = t + ".neg";
            }
        }
        if (form.kind == Kind::Max || form.kind == Kind::Min)
        {
            const std::string signed_none = max ? "-2147483648" : "2147483647";
            const std::string unsigned_none = max ? "-1" : "0";
            const std::string &v = call.operands[2].second;
            put(t + ".bits", "bitcast float " + v + " to i32");
            put(t + ".nan", "call i1 @dx.op.isSpecialFloat.f32(i32 8, float " + v + ")");
            put(t + ".sign", "icmp slt i32 " + t + ".bits, 0");
            put(t + ".number", "xor i1 " + t + ".nan, true");
            put(t + ".clear", "xor i1 " + t + ".sign, true");
            put(t + ".up", "and i1 " + t + ".clear, " + t + ".number");
            put(t + ".down", "and i1 " + t + ".sign, " + t + ".number");
            put(t + ".sv", "select i1 " + t + ".up, i32 " + t + ".bits, i32 " + signed_none);
            put(t + ".uv", "select i1 " + t + ".down, i32 " + t + ".bits, i32 " + unsigned_none);
            w.ops.insert("isSpecialFloat.f32");
        }

        std::string cases;
        for (unsigned i = 0; i < n; ++i)
            cases += " i32 " + std::to_string(i) + ", label %" + label + ".w" + std::to_string(i);
        lines.push_back(indent + "switch i32 " + t + ".x0, label %" + label + ".none [" + cases + " ]");

        std::vector<std::string> incoming; // "[ value, %block ]" for the result
        for (unsigned i = 0; i < n; ++i)
        {
            const std::string k = std::to_string(i);
            const std::string block = label + ".w" + k;
            lines.push_back(block + ":");
            const std::string h = t + ".h" + k;
            for (const std::string &l : handle_lines(names, false, i, indent, h))
                lines.push_back(l);
            const std::string view = "%dx.types.Handle " + h + ", i32 " + t + ".off";
            switch (form.kind)
            {
            case Kind::Load: {
                const std::string load = "call %dx.types.ResRet.i32 @dx.op.rawBufferLoad.i32(i32 139, " + view +
                                         ", i32 undef, i8 " + std::to_string((1u << form.words) - 1) + ", i32 4)";
                put(t + ".v" + k, load);
                if (form.words == 1)
                {
                    put(t + ".e" + k, "extractvalue %dx.types.ResRet.i32 " + t + ".v" + k + ", 0");
                    incoming.push_back("[ " + t + ".e" + k + ", %" + block + " ]");
                }
                else
                {
                    incoming.push_back("[ " + t + ".v" + k + ", %" + block + " ]");
                }
                w.ops.insert("rawBufferLoad.i32");
                break;
            }
            case Kind::Store: {
                std::string values;
                for (unsigned q = 0; q < 4; ++q)
                    values += ", i32 " + (q < stored.size() ? stored[q] : std::string("undef"));
                lines.push_back(indent + "call void @dx.op.rawBufferStore.i32(i32 140, " + view + ", i32 undef" +
                                values + ", i8 " + std::to_string((1u << form.words) - 1) + ", i32 4)" +
                                call.attachments);
                w.ops.insert("rawBufferStore.i32");
                break;
            }
            case Kind::Add:
            case Kind::Sub:
                put(t + ".a" + k, "call i32 @dx.op.atomicBinOp.i32(i32 78, %dx.types.Handle " + h + ", i32 0, i32 " + t +
                                      ".off, i32 undef, i32 undef, i32 " + value + ")");
                incoming.push_back("[ " + t + ".a" + k + ", %" + block + " ]");
                w.ops.insert("atomicBinOp.i32");
                break;
            case Kind::Max:
            case Kind::Min: {
                const std::string signed_op = max ? "5" : "4";   // IMax, IMin
                const std::string unsigned_op = max ? "6" : "7"; // UMin, UMax
                put(t + ".s" + k, "call i32 @dx.op.atomicBinOp.i32(i32 78, %dx.types.Handle " + h + ", i32 " +
                                      signed_op + ", i32 " + t + ".off, i32 undef, i32 undef, i32 " + t + ".sv)");
                put(t + ".u" + k, "call i32 @dx.op.atomicBinOp.i32(i32 78, %dx.types.Handle " + h + ", i32 " +
                                      unsigned_op + ", i32 " + t + ".off, i32 undef, i32 undef, i32 " + t + ".uv)");
                put(t + ".old" + k, "select i1 " + t + ".down, i32 " + t + ".u" + k + ", i32 " + t + ".s" + k);
                incoming.push_back("[ " + t + ".old" + k + ", %" + block + " ]");
                w.ops.insert("atomicBinOp.i32");
                break;
            }
            }
            lines.push_back(indent + "br label %" + label + ".join");
        }
        lines.push_back(label + ".none:");
        lines.push_back(indent + "br label %" + label + ".join");
        lines.push_back(label + ".join:");
        const auto phi = [&](const std::string &result, const std::string &type, const std::string &none) {
            std::string text = "phi " + type + " ";
            for (size_t q = 0; q < incoming.size(); ++q)
                text += incoming[q] + ", ";
            text += "[ " + none + ", %" + label + ".none ]";
            put(result, text);
        };
        switch (form.kind)
        {
        case Kind::Load:
            if (form.words == 1)
                phi(call.result, "i32", "0");
            else
                phi(call.result, "%dx.types.ResRet.i32", "zeroinitializer");
            break;
        case Kind::Store:
            break;
        case Kind::Add:
        case Kind::Sub:
            phi(call.result, "i32", "0");
            break;
        case Kind::Max:
        case Kind::Min:
            phi(t + ".old", "i32", "0");
            put(call.result, "bitcast i32 " + t + ".old to float");
            break;
        }
        out[entry.first] = lines;
        last_label[blocks[entry.first]] = "%" + label + ".join";
        w.written[form.name]++;
    }
    if (w.written.empty())
        return true;

    // The window table, read once at the start of the function.
    size_t first = 0;
    while (first < body.size() &&
           (body[first].find_first_not_of(' ') == std::string::npos || body[first][0] != ' ' ||
            body[first].find_first_not_of(' ') == body[first].find(';')))
        ++first;
    if (first >= body.size())
        return false;
    {
        std::vector<std::string> table;
        const std::string ind = "  ";
        for (const std::string &l : handle_lines(names, true, 0, ind, "%fxd.win.cb"))
            table.push_back(l);
        for (unsigned i = 0; i < n; ++i)
        {
            const std::string k = std::to_string(i);
            const std::string r = "%fxd.win.r" + k;
            table.push_back(ind + r + " = call %dx.types.CBufRet.i32 @dx.op.cbufferLoadLegacy.i32(i32 59, "
                                      "%dx.types.Handle %fxd.win.cb, i32 " +
                            k + ")");
            table.push_back(ind + "%fxd.win.lo" + k + " = extractvalue %dx.types.CBufRet.i32 " + r + ", 0");
            table.push_back(ind + "%fxd.win.hi" + k + " = extractvalue %dx.types.CBufRet.i32 " + r + ", 1");
            table.push_back(ind + "%fxd.win.len" + k + " = extractvalue %dx.types.CBufRet.i32 " + r + ", 2");
            table.push_back(ind + "%fxd.win.l" + k + " = zext i32 %fxd.win.lo" + k + " to i64");
            table.push_back(ind + "%fxd.win.h" + k + " = zext i32 %fxd.win.hi" + k + " to i64");
            table.push_back(ind + "%fxd.win.u" + k + " = shl i64 %fxd.win.h" + k + ", 32");
            table.push_back(ind + "%fxd.win.start" + k + " = or i64 %fxd.win.u" + k + ", %fxd.win.l" + k);
            table.push_back(ind + "%fxd.win.length" + k + " = zext i32 %fxd.win.len" + k + " to i64");
        }
        // Window 0's length is the view's, which may be longer than 4 GiB: its fourth word holds the upper half.
        if (n > 0)
        {
            table.push_back(ind + "%fxd.win.top0 = extractvalue %dx.types.CBufRet.i32 %fxd.win.r0, 3");
            table.push_back(ind + "%fxd.win.t0 = zext i32 %fxd.win.top0 to i64");
            table.push_back(ind + "%fxd.win.u0t = shl i64 %fxd.win.t0, 32");
            table.push_back(ind + "%fxd.win.view0 = or i64 %fxd.win.u0t, %fxd.win.length0");
        }
        out[first].insert(out[first].begin(), table.begin(), table.end());
        w.ops.insert("cbufferLoadLegacy.i32");
    }

    // The extractvalue lines that read a written load's dwords read DXIL's own ResRet.
    for (size_t j = 0; j < body.size(); ++j)
    {
        std::smatch read;
        if (out[j].size() != 1 || out[j][0] != body[j] || !std::regex_match(body[j], read, extract_pattern()) ||
            !results.count(read[4].str()))
            continue;
        out[j][0] = read[1].str() + read[2].str() + " = extractvalue %dx.types.ResRet.i32 " + read[4].str() + ", " +
                    read[5].str();
        w.results_read++;
    }

    w.value_lines_removed = fxd_text::remove_unused_makers(out, body, makers);
    std::vector<std::string> written;
    for (const std::vector<std::string> &replacement : out)
        written.insert(written.end(), replacement.begin(), replacement.end());

    // A block whose end now lies in a later block: the phis of the blocks it goes on to name that one.
    for (std::string &line : written)
    {
        if (line.find(" = phi ") == std::string::npos)
            continue;
        for (const auto &moved : last_label)
        {
            const std::string from = ", " + moved.first + " ]";
            const std::string to = ", " + moved.second + " ]";
            for (size_t at = line.find(from); at != std::string::npos; at = line.find(from, at + to.size()))
                line.replace(at, from.size(), to);
        }
    }
    if (w.value_lines_removed > 0 && !fxd_text::renumber(written, body))
        return false;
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

// Adds the root views (UAVs u0..u(count-1)) and the window table (CBV b0), in `names.space`, to the module's resources.
// Fills in their ids. False when the module's resources have another shape.
bool add_view_resources(std::vector<std::string> &lines, ViewNames &names)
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
        // No resources yet: a node of four empty lists, named and set on the entry point.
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

    // The entries of one list (UAVs 1, CBVs 2), and the next id in it.
    const auto extend = [&](size_t which, const std::vector<std::string> &entries, std::vector<unsigned> &ids) {
        std::vector<std::string> members;
        unsigned id = 0;
        size_t list_at = lines.size();
        if (lists[which] != "null")
        {
            list_at = fxd_text::metadata_line(lines, lists[which]);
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
                const std::vector<std::string> fields =
                    fxd_text::list_operands(lines[ml], lines[ml].find("!{"), cc);
                long long number = 0;
                if (fields.empty() || !starts_with(fields[0], "i32 ") ||
                    !fxd_text::integer_of(fields[0].substr(4), number))
                    return false;
                id = (std::max)(id, static_cast<unsigned>(number) + 1);
            }
        }
        for (const std::string &e : entries)
        {
            const std::string name = "!" + std::to_string(next++);
            lines.push_back(name + " = !{i32 " + std::to_string(id) + ", " + e + "}");
            ids.push_back(id++);
            members.push_back(name);
        }
        if (list_at < lines.size())
        {
            lines[list_at] = lines[list_at].substr(0, lines[list_at].find("!{")) + "!{" + fxd_text::joined(members) + "}";
        }
        else
        {
            lists[which] = "!" + std::to_string(next++);
            lines.push_back(lists[which] + " = !{" + fxd_text::joined(members) + "}");
        }
        return true;
    };
    const std::string space = std::to_string(names.space);
    std::vector<std::string> views;
    for (unsigned i = 0; i < names.count; ++i)
        views.push_back("%struct.RWByteAddressBuffer* undef, !\"\", i32 " + space + ", i32 " + std::to_string(i) +
                        ", i32 1, i32 11, i1 false, i1 false, i1 false, null");
    std::vector<unsigned> table_ids;
    if (!extend(1, views, names.view_ids) ||
        !extend(2, {"%fxd.windows* undef, !\"\", i32 " + space + ", i32 0, i32 1, i32 " +
                    std::to_string(16 * names.count) + ", null"},
                table_ids))
        return false;
    names.table_id = table_ids[0];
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

MemoryFxd xbox_memory_fxd(std::string &module_text, const MemoryRootViews &views)
{
    MemoryFxd done;
    std::set<std::string> words;
    std::set<std::string> ops;
    unsigned counter = 0;
    std::vector<std::string> lines = fxd_text::split_lines(module_text);
    if (views.count == 0 || module_text.find("@xbox.") == std::string::npos)
        return done;
    ViewNames names;
    names.count = views.count;
    names.space = views.space;
    names.model66 = fxd_text::shader_model_at_least(lines, 6, 6);
    // Before 6.6 a handle names its resource's id: the resources are added first, then the calls written.
    std::vector<std::string> with_resources = lines;
    if (!add_view_resources(with_resources, names))
    {
        for (const std::string &line : lines)
        {
            const size_t at = line.find("@xbox.");
            if (at == std::string::npos || starts_with(line, "declare ") || line.find("call ") == std::string::npos)
                continue;
            const std::string name = line.substr(at + 1, line.find('(', at) - at - 1);
            if (form_named(name))
                done.not_yet[name]++;
        }
        if (!done.not_yet.empty())
            done.not_yet_words = "the module's resources: a shape not followed here\n";
        return done;
    }

    const std::vector<std::string> out = fxd_text::write_bodies(with_resources, [&](std::vector<std::string> &body) {
        Written w;
        if (write_function_views(body, module_text, names, counter, w))
        {
            for (const auto &c : w.written)
                done.written[c.first] += c.second;
            for (const auto &c : w.not_yet)
                done.not_yet[c.first] += c.second;
            words.insert(w.words.begin(), w.words.end());
            done.results_read += w.results_read;
            done.values_read += w.values_read;
            done.values_extracted += w.values_extracted;
            done.value_lines_removed += w.value_lines_removed;
            ops.insert(w.ops.begin(), w.ops.end());
            return true;
        }
        for (const auto &c : w.written)
            done.not_yet[c.first] += c.second;
        for (const auto &c : w.not_yet)
            done.not_yet[c.first] += c.second;
        words.insert("a function whose numbering is not followed here");
        return false;
    });
    if (done.written.empty())
    {
        // Nothing written: the module stays as it was, without the views.
        for (const std::string &line : words)
            done.not_yet_words += line + "\n";
        return done;
    }
    done.root_views_used = true;

    std::vector<std::string> fnames;
    for (const Form &form : kForms)
        fnames.push_back(form.name);
    std::vector<std::string> needed;
    if (names.model66)
    {
        needed.push_back("declare %dx.types.Handle @dx.op.createHandleFromBinding(i32, %dx.types.ResBind, i32, i1) "
                         "nounwind readnone");
        needed.push_back("declare %dx.types.Handle @dx.op.annotateHandle(i32, %dx.types.Handle, "
                         "%dx.types.ResourceProperties) nounwind readnone");
    }
    else
    {
        needed.push_back("declare %dx.types.Handle @dx.op.createHandle(i32, i8, i32, i32, i1) nounwind readonly");
    }
    needed.push_back("declare %dx.types.CBufRet.i32 @dx.op.cbufferLoadLegacy.i32(i32, %dx.types.Handle, i32) nounwind "
                     "readonly");
    static const std::pair<const char *, const char *> kDeclarations[] = {
        {"rawBufferLoad.i32", "declare %dx.types.ResRet.i32 @dx.op.rawBufferLoad.i32(i32, %dx.types.Handle, i32, i32, "
                              "i8, i32) nounwind readonly"},
        {"rawBufferStore.i32", "declare void @dx.op.rawBufferStore.i32(i32, %dx.types.Handle, i32, i32, i32, i32, i32, "
                               "i32, i8, i32) nounwind"},
        {"atomicBinOp.i32", "declare i32 @dx.op.atomicBinOp.i32(i32, %dx.types.Handle, i32, i32, i32, i32, i32) "
                            "nounwind"},
        {"isSpecialFloat.f32", "declare i1 @dx.op.isSpecialFloat.f32(i32, float) nounwind readnone"},
    };
    for (const auto &declaration : kDeclarations)
    {
        if (ops.count(declaration.first))
            needed.push_back(declaration.second);
    }
    std::vector<std::string> kept = fxd_text::settle_declarations(out, fnames, needed, done.declarations_removed);
    kept = fxd_text::with_type(kept, "%struct.RWByteAddressBuffer = type { i32 }");
    kept = fxd_text::with_type(kept, "%fxd.windows = type { [" + std::to_string(names.count) + " x <4 x i32>] }");
    kept = fxd_text::with_type(kept, "%dx.types.CBufRet.i32 = type { i32, i32, i32, i32 }");
    if (names.model66)
    {
        kept = fxd_text::with_type(kept, "%dx.types.ResBind = type { i32, i32, i32, i8 }");
        kept = fxd_text::with_type(kept, "%dx.types.ResourceProperties = type { i32, i32 }");
    }
    if (ops.count("rawBufferLoad.i32"))
        kept = fxd_text::with_type(kept, "%dx.types.ResRet.i32 = type { i32, i32, i32, i32, i32 }");

    // The shader's flags: 64-bit operations for the address arithmetic, and more than eight UAVs where there are.
    uint64_t bits = fxd_text::kInt64OpsFlag;
    if (uav_count(kept) > 8)
        bits |= 1ull << 15;
    uint64_t added = 0;
    if (!fxd_text::set_shader_flags(kept, bits, added))
        words.insert("the shader flags: the entry in another shape");
    done.int64_flag_added = (added & fxd_text::kInt64OpsFlag) != 0;

    for (const std::string &line : words)
        done.not_yet_words += line + "\n";
    module_text = fxd_text::joined_lines(kept);
    return done;
}

MemoryFxd xbox_memory_fxd(std::string &module_text, const MemoryWindow &window)
{
    MemoryFxd done;
    std::set<std::string> words;
    std::set<std::string> ops;
    unsigned counter = 0;
    const std::vector<std::string> lines = fxd_text::split_lines(module_text);

    // Resources taken from the table need shader model 6.6; the window needs a step of 1 to 31 bits.
    const bool model = fxd_text::shader_model_at_least(lines, 6, 6);
    const bool step = window.step_bits >= 1 && window.step_bits <= 31;
    if (!model || !step)
    {
        for (const std::string &line : lines)
        {
            const size_t at = line.find("@xbox.");
            if (at == std::string::npos || starts_with(line, "declare ") || line.find("call ") == std::string::npos)
                continue;
            const std::string name = line.substr(at + 1, line.find('(', at) - at - 1);
            if (form_named(name))
                done.not_yet[name]++;
        }
        if (!done.not_yet.empty())
            done.not_yet_words = !model ? "the module is said as a shader model before 6.6\n"
                                        : "the window's step is not 1 to 31 bits\n";
        return done;
    }

    // The functions, one by one.
    const std::vector<std::string> out = fxd_text::write_bodies(lines, [&](std::vector<std::string> &body) {
        Written w;
        if (write_function(body, module_text, window, counter, w))
        {
            for (const auto &n : w.written)
                done.written[n.first] += n.second;
            for (const auto &n : w.not_yet)
                done.not_yet[n.first] += n.second;
            words.insert(w.words.begin(), w.words.end());
            done.results_read += w.results_read;
            done.values_read += w.values_read;
            done.values_extracted += w.values_extracted;
            done.value_lines_removed += w.value_lines_removed;
            ops.insert(w.ops.begin(), w.ops.end());
            return true;
        }
        for (const auto &n : w.written)
            done.not_yet[n.first] += n.second;
        for (const auto &n : w.not_yet)
            done.not_yet[n.first] += n.second;
        words.insert("a function whose numbering is not followed here");
        return false;
    });

    // The declarations of the functions no call is left of go, with the comment above them; DXIL's operations used
    // are declared as Microsoft's compiler declares them.
    std::vector<std::string> names;
    for (const Form &form : kForms)
        names.push_back(form.name);
    static const std::pair<const char *, const char *> kDeclarations[] = {
        {"createHandleFromHeap", "declare %dx.types.Handle @dx.op.createHandleFromHeap(i32, i32, i1, i1) nounwind "
                                 "readnone"},
        {"annotateHandle", "declare %dx.types.Handle @dx.op.annotateHandle(i32, %dx.types.Handle, "
                           "%dx.types.ResourceProperties) nounwind readnone"},
        {"rawBufferLoad.i32", "declare %dx.types.ResRet.i32 @dx.op.rawBufferLoad.i32(i32, %dx.types.Handle, i32, i32, "
                              "i8, i32) nounwind readonly"},
        {"rawBufferStore.i32", "declare void @dx.op.rawBufferStore.i32(i32, %dx.types.Handle, i32, i32, i32, i32, i32, "
                               "i32, i8, i32) nounwind"},
        {"atomicBinOp.i32", "declare i32 @dx.op.atomicBinOp.i32(i32, %dx.types.Handle, i32, i32, i32, i32, i32) "
                            "nounwind"},
        {"isSpecialFloat.f32", "declare i1 @dx.op.isSpecialFloat.f32(i32, float) nounwind readnone"},
    };
    std::vector<std::string> needed;
    for (const auto &declaration : kDeclarations)
    {
        if (ops.count(declaration.first))
            needed.push_back(declaration.second);
    }
    std::vector<std::string> kept = fxd_text::settle_declarations(out, names, needed, done.declarations_removed);
    // A module that reached memory by address only has no handle of its own, and Microsoft's assembler keeps no type
    // nothing uses: DXIL's handle type is added where the views need it.
    if (ops.count("createHandleFromHeap"))
        kept = fxd_text::with_type(kept, "%dx.types.Handle = type { i8* }");
    if (ops.count("annotateHandle"))
        kept = fxd_text::with_type(kept, "%dx.types.ResourceProperties = type { i32, i32 }");
    if (ops.count("rawBufferLoad.i32"))
        kept = fxd_text::with_type(kept, "%dx.types.ResRet.i32 = type { i32, i32, i32, i32, i32 }");

    // The shader's flags: resources taken from the table, and 64-bit operations for the address arithmetic.
    if (ops.count("createHandleFromHeap"))
    {
        uint64_t added = 0;
        if (!fxd_text::set_shader_flags(kept, fxd_text::kHeapIndexingFlag | fxd_text::kInt64OpsFlag, added))
            words.insert("the shader flags: the entry in another shape");
        done.heap_flag_added = (added & fxd_text::kHeapIndexingFlag) != 0;
        done.int64_flag_added = (added & fxd_text::kInt64OpsFlag) != 0;
    }

    for (const std::string &line : words)
        done.not_yet_words += line + "\n";
    module_text = fxd_text::joined_lines(kept);
    return done;
}
} // namespace door
