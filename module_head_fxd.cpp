// module_head_fxd. See module_head_fxd.hpp.

#include "module_head_fxd.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <map>
#include <regex>
#include <set>
#include <utility>
#include <vector>

namespace door
{
namespace
{
const char *const kXboxTarget = "target triple = \"dxil-ms-xb2\"";
const char *const kWindowsTarget = "target triple = \"dxil-ms-dx\"";

std::vector<std::string> split_lines(const std::string &text)
{
    std::vector<std::string> lines;
    std::string line;
    for (const char c : text)
    {
        if (c == '\n')
        {
            lines.push_back(line);
            line.clear();
        }
        else if (c != '\r')
        {
            line += c;
        }
    }
    if (!line.empty())
        lines.push_back(line);
    return lines;
}

bool starts_with(const std::string &s, const char *prefix)
{
    return s.compare(0, std::strlen(prefix), prefix) == 0;
}

bool is_digit(char c)
{
    return c >= '0' && c <= '9';
}

// One metadata definition: "!12 = !{...}" (a node) or "!name = !{...}" (a named note).
struct Definition
{
    size_t line = 0;                  // the line that holds it
    size_t open = std::string::npos;  // the place of its "!{"
    size_t close = std::string::npos; // the place of its closing "}"
    std::vector<std::string> operands;
};

struct Metadata
{
    std::map<unsigned long, Definition> nodes;
    std::map<std::string, Definition> named;
    unsigned long next = 0; // the first number no node has
};

// The operands of the list "!{" ... "}" at `open`, split at the commas of the list's own level; strings (!"...")
// and nested brackets are kept whole. `close` gets the place of the closing brace.
std::vector<std::string> operands_at(const std::string &line, size_t open, size_t &close)
{
    std::vector<std::string> operands;
    std::string current;
    int depth = 0;
    bool in_string = false;
    close = std::string::npos;
    for (size_t i = open + 2; i < line.size(); ++i)
    {
        const char c = line[i];
        if (in_string)
        {
            current += c;
            if (c == '"')
                in_string = false;
            continue;
        }
        if (c == '"')
        {
            in_string = true;
            current += c;
            continue;
        }
        if (c == '}' && depth == 0)
        {
            close = i;
            break;
        }
        if (c == '{' || c == '(' || c == '<' || c == '[')
            depth++;
        if (c == '}' || c == ')' || c == '>' || c == ']')
            depth--;
        if (c == ',' && depth == 0)
        {
            operands.push_back(current);
            current.clear();
            continue;
        }
        current += c;
    }
    if (!current.empty())
        operands.push_back(current);
    for (std::string &operand : operands)
    {
        const size_t first = operand.find_first_not_of(' ');
        const size_t last = operand.find_last_not_of(' ');
        operand = first == std::string::npos ? std::string() : operand.substr(first, last - first + 1);
    }
    return operands;
}

Metadata read_metadata(const std::vector<std::string> &lines)
{
    Metadata metadata;
    for (size_t i = 0; i < lines.size(); ++i)
    {
        const std::string &line = lines[i];
        if (line.size() < 2 || line[0] != '!')
            continue;
        const size_t equals = line.find(" = ");
        if (equals == std::string::npos || equals < 2)
            continue;
        const std::string name = line.substr(1, equals - 1);
        Definition definition;
        definition.line = i;
        size_t open = equals + 3;
        if (line.compare(open, 9, "distinct ") == 0)
            open += 9;
        if (line.compare(open, 2, "!{") == 0)
        {
            definition.open = open;
            definition.operands = operands_at(line, open, definition.close);
        }
        if (is_digit(name[0]))
        {
            const unsigned long number = std::stoul(name);
            metadata.nodes[number] = definition;
            metadata.next = std::max(metadata.next, number + 1);
        }
        else
        {
            metadata.named[name] = definition;
        }
    }
    return metadata;
}

// The number of a node operand ("!12" -> 12); false for anything else.
bool node_number(const std::string &operand, unsigned long &number)
{
    if (operand.size() < 2 || operand[0] != '!')
        return false;
    for (size_t i = 1; i < operand.size(); ++i)
    {
        if (!is_digit(operand[i]))
            return false;
    }
    number = std::stoul(operand.substr(1));
    return true;
}

// The value of a typed integer constant ("i32 5" -> 5, "i32 -1" -> -1, "i1 true" -> 1); false for anything else.
bool constant_of(const std::string &operand, long long &value)
{
    const size_t space = operand.find(' ');
    if (space == std::string::npos || space < 2 || operand[0] != 'i')
        return false;
    for (size_t i = 1; i < space; ++i)
    {
        if (!is_digit(operand[i]))
            return false;
    }
    const std::string number = operand.substr(space + 1);
    if (number == "true" || number == "false")
    {
        value = number == "true" ? 1 : 0;
        return true;
    }
    const size_t first_digit = (!number.empty() && number[0] == '-') ? 1 : 0;
    if (number.size() <= first_digit || number.size() > 20)
        return false;
    for (size_t i = first_digit; i < number.size(); ++i)
    {
        if (!is_digit(number[i]))
            return false;
    }
    value = std::stoll(number);
    return true;
}

int hex_digit(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

// The text of a metadata string (!"abc" -> abc), LLVM's \XX escapes read; false for anything else.
bool string_of(const std::string &operand, std::string &text)
{
    if (operand.size() < 3 || operand[0] != '!' || operand[1] != '"' || operand.back() != '"')
        return false;
    text.clear();
    for (size_t i = 2; i + 1 < operand.size(); ++i)
    {
        if (operand[i] == '\\' && i + 3 < operand.size() && hex_digit(operand[i + 1]) >= 0 &&
            hex_digit(operand[i + 2]) >= 0)
        {
            text += static_cast<char>(hex_digit(operand[i + 1]) * 16 + hex_digit(operand[i + 2]));
            i += 2;
            continue;
        }
        text += operand[i];
    }
    return true;
}

// A string of the module as the words of what is not written yet show it: itself when it is plainly a name,
// otherwise only its length.
std::string shown(const std::string &s)
{
    bool plain = !s.empty() && s.size() <= 48;
    for (const char c : s)
        plain = plain && (std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.' || c == '-');
    return plain ? "'" + s + "'" : "(a string of " + std::to_string(s.size()) + " characters)";
}

// The strings of the note in their order, its nested lists followed, and the nodes it is made of; false when the
// note holds anything but strings and lists of them.
bool read_note(const Metadata &metadata, const std::vector<std::string> &operands, int depth,
               std::vector<std::string> &strings, std::set<unsigned long> &nodes)
{
    if (depth > 8)
        return false;
    for (const std::string &operand : operands)
    {
        std::string text;
        if (string_of(operand, text))
        {
            strings.push_back(text);
            continue;
        }
        unsigned long number = 0;
        if (!node_number(operand, number))
            return false;
        const auto node = metadata.nodes.find(number);
        if (node == metadata.nodes.end() || node->second.close == std::string::npos)
            return false;
        nodes.insert(number);
        if (!read_note(metadata, node->second.operands, depth + 1, strings, nodes))
            return false;
    }
    return true;
}

// The node a named note points at, when it points at exactly one list.
const Definition *single_node(const Metadata &metadata, const char *name)
{
    const auto named = metadata.named.find(name);
    unsigned long number = 0;
    if (named == metadata.named.end() || named->second.operands.size() != 1 ||
        !node_number(named->second.operands[0], number))
        return nullptr;
    const auto node = metadata.nodes.find(number);
    return node == metadata.nodes.end() || node->second.close == std::string::npos ? nullptr : &node->second;
}

// A version node: !{i32 major, i32 minor}.
bool version_of(const Definition *node, long long &major, long long &minor)
{
    return node && node->operands.size() == 2 && constant_of(node->operands[0], major) &&
           constant_of(node->operands[1], minor);
}

// A resource of dx.resources: its range for createHandleFromBinding and its properties for annotateHandle, the way
// Microsoft's compiler (Windows SDK) writes them for the same resource at shader model 6.6.
struct Resource
{
    uint32_t lower = 0;
    uint32_t upper = 0;
    uint32_t space = 0;
    uint32_t properties[2] = {0, 0};
    std::string not_yet; // why its properties are not written yet
};

// DXIL's resource classes, in the order of dx.resources and of createHandle's class operand.
const char *const kClasses[4] = {"SRV", "UAV", "CBV", "sampler"};

// The element stride of a structured buffer: its extra properties hold tag 1, the stride, and nothing else.
bool stride_of(const Metadata &metadata, const std::string &extra, uint32_t &stride)
{
    unsigned long number = 0;
    if (!node_number(extra, number))
        return false;
    const auto node = metadata.nodes.find(number);
    long long tag = 0;
    long long value = 0;
    if (node == metadata.nodes.end() || node->second.operands.size() != 2 ||
        !constant_of(node->second.operands[0], tag) || tag != 1 || !constant_of(node->second.operands[1], value) ||
        value <= 0)
        return false;
    stride = static_cast<uint32_t>(value);
    return true;
}

// Every resource of dx.resources by its class and its range ID. A record holds its ID, symbol, name, space, lower
// bound and range size, then by class: SRV kind, sample count, extra; UAV kind, globally coherent, counter,
// rasterizer ordered, extra; CBV size in bytes, extra; sampler kind, extra.
std::map<std::pair<unsigned, long long>, Resource> read_resources(const Metadata &metadata)
{
    std::map<std::pair<unsigned, long long>, Resource> resources;
    const Definition *top = single_node(metadata, "dx.resources");
    if (!top)
        return resources;
    for (unsigned c = 0; c < 4 && c < top->operands.size(); ++c)
    {
        unsigned long list_number = 0;
        if (!node_number(top->operands[c], list_number))
            continue; // null: none of this class
        const auto list = metadata.nodes.find(list_number);
        if (list == metadata.nodes.end())
            continue;
        for (const std::string &record_operand : list->second.operands)
        {
            unsigned long record_number = 0;
            if (!node_number(record_operand, record_number))
                continue;
            const auto record = metadata.nodes.find(record_number);
            if (record == metadata.nodes.end())
                continue;
            const std::vector<std::string> &e = record->second.operands;
            long long id = 0, space = 0, lower = 0, size = 0;
            if (e.size() < 8 || !constant_of(e[0], id) || !constant_of(e[3], space) || !constant_of(e[4], lower) ||
                !constant_of(e[5], size))
                continue;
            Resource &resource = resources[{c, id}];
            resource.space = static_cast<uint32_t>(space);
            resource.lower = static_cast<uint32_t>(lower);
            resource.upper = size == -1 ? 0xFFFFFFFFu : static_cast<uint32_t>(lower + size - 1);
            if (size == 0 || size < -1)
            {
                resource.not_yet = std::string("a ") + kClasses[c] + " range of size " + std::to_string(size);
                continue;
            }
            if (c == 2)
            {
                // A constant buffer: DXIL's kind 13, and its size in bytes.
                long long bytes = 0;
                if (e.size() == 8 && constant_of(e[6], bytes) && e[7] == "null")
                {
                    resource.properties[0] = 13;
                    resource.properties[1] = static_cast<uint32_t>(bytes);
                }
                else
                {
                    resource.not_yet = "a constant buffer record of another shape";
                }
                continue;
            }
            if (c == 3)
            {
                resource.not_yet = "a sampler";
                continue;
            }
            uint32_t flags = 0;
            size_t extra = 8;
            if (c == 1)
            {
                // A UAV: bit 12, and its flags: rasterizer ordered bit 13, globally coherent bit 14, counter bit 15.
                long long coherent = 0, counter = 0, ordered = 0;
                if (e.size() != 11 || !constant_of(e[7], coherent) || !constant_of(e[8], counter) ||
                    !constant_of(e[9], ordered))
                {
                    resource.not_yet = "a UAV record of another shape";
                    continue;
                }
                flags = (1u << 12) | (ordered ? 1u << 13 : 0u) | (coherent ? 1u << 14 : 0u) | (counter ? 1u << 15 : 0u);
                extra = 10;
            }
            else if (e.size() != 9)
            {
                resource.not_yet = "an SRV record of another shape";
                continue;
            }
            long long kind = 0;
            if (!constant_of(e[6], kind))
                resource.not_yet = std::string("a ") + kClasses[c] + " record of another shape";
            else if (kind == 11 && e[extra] == "null")
                resource.properties[0] = 11u | flags; // a raw buffer
            else if (kind == 12 && stride_of(metadata, e[extra], resource.properties[1]))
                resource.properties[0] = 12u | flags; // a structured buffer, with its element stride
            else
                resource.not_yet = std::string("a ") + kClasses[c] + " of DXIL's kind " + std::to_string(kind);
        }
    }
    return resources;
}

// One operand as LLVM's text writes it: a local value (%12, %name, %"a name"), a global (@name), or a constant
// written without commas or parentheses (1, -1, true, undef).
const char *const kOperand = R"((%[-a-zA-Z$._0-9]+|%"[^"]*"|@[-a-zA-Z$._0-9]+|[-+a-zA-Z0-9$._]+))";

// "<result> = call %dx.types.Handle @dx.op.createHandle(i32 57, i8 <class>, i32 <range ID>, i32 <index>,
// i1 <non-uniform>)", with the comment Microsoft's disassembler writes after it.
const std::regex &create_handle_pattern()
{
    static const std::regex pattern(std::string(R"(^(\s*)(%[-a-zA-Z$._0-9]+|%"[^"]*") = (?:tail |notail )?call )") +
                                    R"(%dx\.types\.Handle @dx\.op\.createHandle\(i32 57, i8 ([0-9]+), i32 (-?[0-9]+), )" +
                                    R"(i32 )" + kOperand + R"(, i1 )" + kOperand + R"(\)\s*(;.*)?$)");
    return pattern;
}

std::string i32(uint32_t value)
{
    return std::to_string(static_cast<int32_t>(value));
}

std::string joined(const std::vector<std::string> &operands)
{
    std::string text;
    for (size_t i = 0; i < operands.size(); ++i)
        text += (i ? ", " : "") + operands[i];
    return text;
}

// Whether the line names the node `token` ("!12"), not one with a longer number.
bool names_node(const std::string &line, const std::string &token)
{
    size_t at = 0;
    while ((at = line.find(token, at)) != std::string::npos)
    {
        const size_t after = at + token.size();
        if (after >= line.size() || !is_digit(line[after]))
            return true;
        at = after;
    }
    return false;
}

struct Rewrite
{
    size_t line = 0;
    std::vector<std::string> lines;
};
} // namespace

HeadFxd module_head_fxd(std::string &module_text, unsigned vendor_lanes)
{
    HeadFxd done;
    const std::vector<std::string> lines = split_lines(module_text);
    // What each line becomes (itself, other lines, or none), and the nodes written after the last line.
    std::vector<std::vector<std::string>> out(lines.size());
    for (size_t i = 0; i < lines.size(); ++i)
        out[i].push_back(lines[i]);
    std::vector<std::string> added;
    std::set<std::string> not_yet;

    // 1. The target name.
    for (size_t i = 0; i < lines.size(); ++i)
    {
        if (lines[i] == kXboxTarget)
        {
            out[i] = {kWindowsTarget};
            done.target_written = true;
        }
    }

    const Metadata metadata = read_metadata(lines);
    unsigned long next = metadata.next;

    // 2. The note, and what its options ask.
    const auto note = metadata.named.find("xbox.compiler.options");
    std::set<unsigned long> note_nodes;
    bool note_known = false;
    bool note_read = false;
    if (note != metadata.named.end())
    {
        done.note_found = true;
        std::vector<std::string> strings;
        if (!read_note(metadata, note->second.operands, 0, strings, note_nodes) || strings.size() % 2 != 0)
        {
            not_yet.insert("the note in another shape than pairs of strings");
        }
        else
        {
            note_known = true;
            note_read = true;
            for (size_t i = 0; i + 1 < strings.size(); i += 2)
            {
                const std::string &name = strings[i];
                const std::string &value = strings[i + 1];
                if (name == "__XBOX_INLINE_SOURCE")
                    continue; // -Qsource_in_debug_module: the source in the PDB beside the shader, not in the program
                if (name == "__XBOX_ENABLE_WAVE32" && (value == "1" || value == "0"))
                {
                    done.wave32_asked = done.wave32_asked || value == "1";
                    continue;
                }
                note_known = false;
                not_yet.insert("the note's option " + shown(name) + " = " + shown(value));
            }
        }
    }

    // 3. The lane count: 32 where the note asks for it, the vendor's form where the note asks for none. The module said
    // as shader model 6.6, its handles made the 6.6 way, and the entry's property tag 11 with the count. All of it, or
    // none of it.
    if (vendor_lanes != 32 && vendor_lanes != 64)
        vendor_lanes = 0;
    const unsigned lanes_asked = done.wave32_asked ? 32u : (note_read ? vendor_lanes : 0u);
    if (lanes_asked)
    {
        std::set<std::string> missing;
        std::string kind;
        long long model_major = 0, model_minor = 0, version_major = 0, version_minor = 0;
        long long valver_major = 0, valver_minor = 0;
        const Definition *model = single_node(metadata, "dx.shaderModel");
        if (!model || model->operands.size() != 3 || !string_of(model->operands[0], kind) ||
            !constant_of(model->operands[1], model_major) || !constant_of(model->operands[2], model_minor))
            missing.insert("the shader model in another shape");
        else if (kind != "cs" || model_major != 6)
            missing.insert("a lane count for shader model " + shown(kind) + " " + std::to_string(model_major) + "." +
                           std::to_string(model_minor));
        if (!version_of(single_node(metadata, "dx.version"), version_major, version_minor) || version_major != 1)
            missing.insert("the DXIL version in another shape");
        if (!version_of(single_node(metadata, "dx.valver"), valver_major, valver_minor) || valver_major != 1)
            missing.insert("the validator version in another shape");

        // The entry and its properties, pairs of a tag and a value.
        const Definition *entry = single_node(metadata, "dx.entryPoints");
        std::vector<std::string> properties;
        if (!entry || entry->operands.size() != 5)
        {
            missing.insert("the entry in another shape");
        }
        else if (entry->operands[4] != "null")
        {
            unsigned long number = 0;
            const auto node =
                node_number(entry->operands[4], number) ? metadata.nodes.find(number) : metadata.nodes.end();
            if (node == metadata.nodes.end() || node->second.close == std::string::npos ||
                node->second.operands.size() % 2 != 0)
                missing.insert("the entry's properties in another shape");
            else
                properties = node->second.operands;
        }

        // The handles, each with its resource's range and properties.
        const std::map<std::pair<unsigned, long long>, Resource> resources = read_resources(metadata);
        const bool names_taken = module_text.find("%fxd.bind.") != std::string::npos;
        std::vector<Rewrite> rewrites;
        size_t handle_type = std::string::npos;
        size_t declaration = std::string::npos;
        bool has_bind_type = false, has_properties_type = false, has_bind = false, has_annotate = false;
        for (size_t i = 0; i < lines.size(); ++i)
        {
            const std::string &line = lines[i];
            if (starts_with(line, ";"))
                continue;
            if (line == "%dx.types.Handle = type { i8* }")
                handle_type = i;
            has_bind_type = has_bind_type || starts_with(line, "%dx.types.ResBind = type ");
            has_properties_type = has_properties_type || starts_with(line, "%dx.types.ResourceProperties = type ");
            const bool declares = starts_with(line, "declare ");
            has_bind = has_bind || (declares && line.find("@dx.op.createHandleFromBinding(") != std::string::npos);
            has_annotate = has_annotate || (declares && line.find("@dx.op.annotateHandle(") != std::string::npos);
            if (line.find("@dx.op.createHandle(") == std::string::npos)
                continue;
            if (declares)
            {
                declaration = i;
                continue;
            }
            std::smatch call;
            if (!std::regex_match(line, call, create_handle_pattern()))
            {
                missing.insert("a handle made in another form than createHandle(i32 57, i8, i32, i32, i1)");
                continue;
            }
            const unsigned long resource_class = std::stoul(call[3].str());
            const auto found =
                resources.find({static_cast<unsigned>(resource_class), std::stoll(call[4].str())});
            if (resource_class > 3 || found == resources.end())
            {
                missing.insert("a handle without its resource in dx.resources");
                continue;
            }
            if (!found->second.not_yet.empty())
            {
                missing.insert(found->second.not_yet);
                continue;
            }
            const Resource &resource = found->second;
            const std::string indent = call[1].str();
            const std::string result = call[2].str();
            // The handle from the binding gets a name of its own, taken from the call's result (%12 gives
            // %fxd.bind.12), so that numbered values keep their order; the result itself is the annotated handle.
            std::string bind = result[1] != '"' ? "%fxd.bind." + result.substr(1)
                                                : "%fxd.bind.q" + std::to_string(rewrites.size());
            if (names_taken)
                bind += ".c" + std::to_string(rewrites.size());
            Rewrite rewrite;
            rewrite.line = i;
            rewrite.lines.push_back(indent + bind +
                                    " = call %dx.types.Handle @dx.op.createHandleFromBinding(i32 217, "
                                    "%dx.types.ResBind { i32 " +
                                    i32(resource.lower) + ", i32 " + i32(resource.upper) + ", i32 " +
                                    i32(resource.space) + ", i8 " + std::to_string(resource_class) + " }, i32 " +
                                    call[5].str() + ", i1 " + call[6].str() + ")");
            rewrite.lines.push_back(indent + result + " = call %dx.types.Handle @dx.op.annotateHandle(i32 216, " +
                                    "%dx.types.Handle " + bind + ", %dx.types.ResourceProperties { i32 " +
                                    i32(resource.properties[0]) + ", i32 " + i32(resource.properties[1]) + " })");
            rewrites.push_back(rewrite);
        }
        if (!rewrites.empty() && (handle_type == std::string::npos || declaration == std::string::npos))
            missing.insert("handles without the type or the declaration they are made with");

        if (!missing.empty())
        {
            not_yet.insert(missing.begin(), missing.end());
        }
        else
        {
            // The handles, their two types and their two declarations (createHandle's goes: none is left).
            for (const Rewrite &rewrite : rewrites)
                out[rewrite.line] = rewrite.lines;
            done.handles_written = static_cast<unsigned>(rewrites.size());
            if (!rewrites.empty())
            {
                if (!has_bind_type)
                    out[handle_type].push_back("%dx.types.ResBind = type { i32, i32, i32, i8 }");
                if (!has_properties_type)
                    out[handle_type].push_back("%dx.types.ResourceProperties = type { i32, i32 }");
            }
            if (declaration != std::string::npos)
            {
                std::vector<std::string> declarations;
                if (!rewrites.empty() && !has_annotate)
                    declarations.push_back("declare %dx.types.Handle @dx.op.annotateHandle(i32, %dx.types.Handle, "
                                           "%dx.types.ResourceProperties) nounwind readnone");
                if (!rewrites.empty() && !has_bind)
                {
                    if (!declarations.empty())
                        declarations.push_back("");
                    declarations.push_back("declare %dx.types.Handle @dx.op.createHandleFromBinding(i32, "
                                           "%dx.types.ResBind, i32, i1) nounwind readnone");
                }
                out[declaration] = declarations;
                if (declaration > 0 && starts_with(lines[declaration - 1], "; Function Attrs:"))
                    out[declaration - 1].clear();
            }

            // The module said as shader model 6.6, DXIL 1.6, for a validator of at least 1.6, each in a node of its
            // own (a node may be shared).
            const auto said_anew = [&](const char *name, const std::string &list) {
                const unsigned long number = next++;
                added.push_back("!" + std::to_string(number) + " = !{" + list + "}");
                out[metadata.named.at(name).line] = {"!" + std::string(name) + " = !{!" + std::to_string(number) + "}"};
            };
            if (model_minor < 6)
            {
                said_anew("dx.shaderModel", "!\"cs\", i32 6, i32 6");
                done.model_raised = true;
            }
            if (version_minor < 6)
                said_anew("dx.version", "i32 1, i32 6");
            if (valver_minor < 6)
                said_anew("dx.valver", "i32 1, i32 6");

            // The entry's property tag 11 with the count, in a properties node of its own.
            const unsigned long lanes = next++;
            added.push_back("!" + std::to_string(lanes) + " = !{i32 " + std::to_string(lanes_asked) + "}");
            bool replaced = false;
            for (size_t i = 0; i + 1 < properties.size(); i += 2)
            {
                long long tag = 0;
                if (constant_of(properties[i], tag) && tag == 11)
                {
                    properties[i + 1] = "!" + std::to_string(lanes);
                    replaced = true;
                }
            }
            if (!replaced)
            {
                properties.push_back("i32 11");
                properties.push_back("!" + std::to_string(lanes));
            }
            const unsigned long written_properties = next++;
            added.push_back("!" + std::to_string(written_properties) + " = !{" + joined(properties) + "}");
            std::vector<std::string> entry_operands = entry->operands;
            entry_operands[4] = "!" + std::to_string(written_properties);
            const std::string &entry_line = lines[entry->line];
            out[entry->line] = {entry_line.substr(0, entry->open) + "!{" + joined(entry_operands) + "}" +
                                entry_line.substr(entry->close + 1)};
            done.lanes_written = true;
            done.lanes = lanes_asked;
        }
    }

    // 4. The note goes once every option of it has its Windows form written, with the nodes it is made of that no
    // other line names.
    if (done.note_found && note_known && (lanes_asked == 0 || done.lanes_written))
    {
        out[note->second.line].clear();
        std::set<unsigned long> going = note_nodes;
        for (bool changed = true; changed;)
        {
            changed = false;
            std::set<size_t> own_lines;
            for (const unsigned long n : going)
                own_lines.insert(metadata.nodes.at(n).line);
            for (auto n = going.begin(); n != going.end(); ++n)
            {
                const std::string token = "!" + std::to_string(*n);
                bool named_elsewhere = false;
                for (size_t i = 0; i < out.size() && !named_elsewhere; ++i)
                {
                    if (own_lines.count(i))
                        continue;
                    for (const std::string &line : out[i])
                        named_elsewhere = named_elsewhere || names_node(line, token);
                }
                for (const std::string &line : added)
                    named_elsewhere = named_elsewhere || names_node(line, token);
                if (named_elsewhere)
                {
                    // It stays; the others are looked at again, since its own operands are named now.
                    going.erase(n);
                    changed = true;
                    break;
                }
            }
        }
        for (const unsigned long n : going)
            out[metadata.nodes.at(n).line].clear();
        done.note_taken_out = true;
    }

    for (const std::string &words : not_yet)
        done.not_yet += words + "\n";
    std::string text;
    for (const std::vector<std::string> &replacement : out)
    {
        for (const std::string &line : replacement)
        {
            text += line;
            text += '\n';
        }
    }
    for (const std::string &line : added)
    {
        text += line;
        text += '\n';
    }
    module_text.swap(text);
    return done;
}
} // namespace door
