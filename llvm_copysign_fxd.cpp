// llvm.copysign.fxd, every float form. See llvm_copysign_fxd.hpp.

#include "llvm_copysign_fxd.hpp"

#include <regex>
#include <vector>

namespace door
{
namespace
{
// One operand as LLVM's text writes it: a local value (%12, %name, %"a name"), a global (@name), a constant
// written without commas or parentheses (1.000000e+00, 0x7FF8000000000000, 0xH3C00, undef, zeroinitializer), or a
// vector constant (<float 1.000000e+00, float -0.000000e+00>).
const char *const kOperand = R"((%[-a-zA-Z$._0-9]+|%"[^"]*"|@[-a-zA-Z$._0-9]+|<[^<>]*>|[-+a-zA-Z0-9$._]+))";

// A float type, alone or as a vector of it.
const char *const kType = R"((half|float|double|f8|<[0-9]+ x (?:half|float|double|f8)>))";

// "[<result> = ]call <type> @llvm.copysign.<form>(<type> <magnitude>, <type> <sign>)", with what LLVM may write around
// it: a tail marker, fast-math flags, and after the call its attributes, metadata or a comment.
const std::regex &call_pattern()
{
    static const std::regex pattern(std::string(R"(^(\s*)(?:(%[-a-zA-Z$._0-9]+|%"[^"]*") = )?)") +
                                    R"((?:tail |musttail |notail )?call )" +
                                    R"((?:(?:fast|nnan|ninf|nsz|arcp|contract|afn|reassoc) )*)" + kType +
                                    R"( @llvm\.copysign\.([a-z0-9]+)\()" + kType + " " + kOperand + ", " + kType +
                                    " " + kOperand + R"(\)(.*)$)");
    return pattern;
}

// The whole number of the same width as each float, and the two masks: every bit but the sign, and the sign bit.
struct Form
{
    const char *element;
    const char *bits;
    const char *magnitude_mask;
    const char *sign_mask;
};

const Form *form_of(const std::string &element)
{
    static const Form forms[] = {
        {"half", "i16", "32767", "-32768"},
        {"float", "i32", "2147483647", "-2147483648"},
        {"double", "i64", "9223372036854775807", "-9223372036854775808"},
        // ExCorvus's side project (2026-12-18: "i also don't have a problem with having created f8 llvm as a side
        // project"): LLVM's f8 spelling, kept although the LLVM of DXIL has no 8-bit float type.
        {"f8", "i8", "127", "-128"},
    };
    for (const Form &form : forms)
    {
        if (element == form.element)
            return &form;
    }
    return nullptr;
}

// The name LLVM gives the call for a type: float -> f32, <4 x float> -> v4f32.
std::string suffix_of(const std::string &type)
{
    const auto scalar = [](const std::string &element) {
        return element == "half"     ? std::string("f16")
               : element == "float"  ? std::string("f32")
               : element == "double" ? std::string("f64")
                                     : std::string("f8");
    };
    if (type[0] != '<')
        return scalar(type);
    const std::size_t x = type.find(" x ");
    return "v" + type.substr(1, x - 1) + scalar(type.substr(x + 3, type.size() - x - 4));
}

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

bool is_declaration(const std::string &line)
{
    return line.compare(0, 8, "declare ") == 0;
}

// The names of the five values this function adds for one call: taken from the call's own result (%12 gives
// %fxd.12.m and so on), so that numbered values keep their order; a quoted result, or a name already in the text,
// gets a counted one.
std::string temporaries_for(const std::string &result, unsigned counter, const std::string &text)
{
    std::string base = (result.size() > 1 && result[1] != '"') ? "%fxd." + result.substr(1)
                                                                 : "%fxd.q" + std::to_string(counter);
    if (text.find(base + ".") != std::string::npos)
        base += ".c" + std::to_string(counter);
    return base;
}

// A mask for the type: the number itself, or for a vector the same number in every element.
std::string mask_for(const std::string &type, const Form &form, const char *mask)
{
    if (type[0] != '<')
        return mask;
    const unsigned count = static_cast<unsigned>(std::stoul(type.substr(1)));
    std::string text = "<";
    for (unsigned i = 0; i < count; ++i)
        text += std::string(i ? ", " : "") + form.bits + " " + mask;
    return text + ">";
}
} // namespace

CopysignFxd llvm_copysign_fxd(std::string &module_text)
{
    CopysignFxd done;
    const std::vector<std::string> lines = split_lines(module_text);
    std::vector<std::string> out;
    out.reserve(lines.size());

    unsigned counter = 0;
    for (const std::string &line : lines)
    {
        if (line.find("@llvm.copysign.") == std::string::npos || is_declaration(line))
        {
            out.push_back(line);
            continue;
        }

        std::smatch call;
        const bool matched = std::regex_match(line, call, call_pattern());
        const std::string type = matched ? call[3].str() : std::string();
        const bool vector = matched && type[0] == '<';
        const Form *form =
            matched ? form_of(vector ? type.substr(type.find(" x ") + 3, type.size() - type.find(" x ") - 4) : type)
                    : nullptr;
        if (!matched || !form || call[4].str() != suffix_of(type) || call[5].str() != type || call[7].str() != type)
        {
            done.not_yet++;
            done.not_yet_lines += line + "\n";
            out.push_back(line);
            continue;
        }

        const std::string indent = call[1].str();
        const std::string result = call[2].str();
        const std::string magnitude = call[6].str();
        const std::string sign = call[8].str();

        // copysign has no effect beyond its answer: a call whose answer nobody takes is left out.
        if (result.empty())
        {
            done.unused_removed++;
            continue;
        }

        const std::string bits =
            vector ? "<" + type.substr(1, type.find(" x ") - 1) + " x " + form->bits + ">" : std::string(form->bits);
        const std::string t = temporaries_for(result, counter++, module_text);

        // The magnitude's bits without the sign bit, the sign bit of the second value, joined: copysign.
        out.push_back(indent + t + ".m = bitcast " + type + " " + magnitude + " to " + bits);
        out.push_back(indent + t + ".s = bitcast " + type + " " + sign + " to " + bits);
        out.push_back(indent + t + ".a = and " + bits + " " + t + ".m, " + mask_for(type, *form, form->magnitude_mask));
        out.push_back(indent + t + ".b = and " + bits + " " + t + ".s, " + mask_for(type, *form, form->sign_mask));
        out.push_back(indent + t + ".o = or " + bits + " " + t + ".a, " + t + ".b");
        out.push_back(indent + result + " = bitcast " + bits + " " + t + ".o to " + type);

        if (vector)
            done.vector_written++;
        else if (type == "half")
            done.half_written++;
        else if (type == "float")
            done.written++;
        else if (type == "double")
            done.double_written++;
        else
            done.f8_written++;
    }

    // A declaration goes once no call of it is left, with the comment Microsoft's disassembler writes above it.
    std::vector<std::string> kept;
    kept.reserve(out.size());
    for (const std::string &line : out)
    {
        const std::size_t at = line.find("@llvm.copysign.");
        if (is_declaration(line) && at != std::string::npos)
        {
            const std::string callee = line.substr(at, line.find('(', at) - at + 1);
            bool still_called = false;
            for (const std::string &other : out)
            {
                if (!is_declaration(other) && other.find(callee) != std::string::npos)
                    still_called = true;
            }
            if (!still_called)
            {
                if (!kept.empty() && kept.back().compare(0, 17, "; Function Attrs:") == 0)
                    kept.pop_back();
                if (callee == "@llvm.copysign.f32(")
                    done.declaration_removed = true;
                else if (callee == "@llvm.copysign.f16(")
                    done.half_declaration_removed = true;
                else if (callee == "@llvm.copysign.f64(")
                    done.double_declaration_removed = true;
                else if (callee == "@llvm.copysign.f8(")
                    done.f8_declaration_removed = true;
                done.declarations_removed++;
                continue;
            }
        }
        kept.push_back(line);
    }

    std::string text;
    for (const std::string &line : kept)
    {
        text += line;
        text += '\n';
    }
    module_text.swap(text);
    return done;
}
} // namespace door
