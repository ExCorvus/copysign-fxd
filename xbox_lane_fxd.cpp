// xbox_lane_fxd. See xbox_lane_fxd.hpp.

#include "xbox_lane_fxd.hpp"

#include "fxd_text.hpp"

#include <cstdint>
#include <regex>
#include <set>
#include <utility>
#include <vector>

namespace door
{
namespace
{
using fxd_text::Call;
using fxd_text::integer_of;
using fxd_text::made_by;
using fxd_text::names_value;
using fxd_text::PairRead;
using fxd_text::starts_with;

enum class Kind
{
    LaneId,
    ReadLane,
    First32,
    First64,
    Swizzle,
    Ballot,
    MaskCount,
    BitCount,
    MinU
};

struct Form
{
    const char *name;
    unsigned op;      // the number of the operation the program's shaders give the function
    Kind kind;
    const char *type; // the type it gives
    const char *a;    // the types of its operands after the number (nullptr: none)
    const char *b;
};

const Form kForms[] = {
    {"xbox.GetLaneID", 64, Kind::LaneId, "i32", nullptr, nullptr},
    {"xbox.ReadLane.i32", 51, Kind::ReadLane, "i32", "i32", "i32"},
    {"xbox.MakeUniform.i32", 50, Kind::First32, "i32", "i32", nullptr},
    {"xbox.MakeUniform.i64", 50, Kind::First64, "i64", "i64", nullptr},
    {"xbox.LaneSwizzle.i32", 53, Kind::Swizzle, "i32", "i32", "i32"},
    {"xbox.Ballot64", 25, Kind::Ballot, "{ i32, i32 }", "i32", nullptr},
    {"xbox.MBCNT64", 107, Kind::MaskCount, "i32", "{ i32, i32 }", nullptr},
    {"xbox.S_BCNT1_U64", 130, Kind::BitCount, "i32", "{ i32, i32 }", nullptr},
    {"xbox.WaveMin_U32", 113, Kind::MinU, "i32", "i32", nullptr},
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

std::string form_words(const Form &form)
{
    std::string words = std::string(form.name) + ": a call in another form than " + form.type + " (i32 " +
                        std::to_string(form.op);
    if (form.a)
        words += std::string(", ") + form.a;
    if (form.b)
        words += std::string(", ") + form.b;
    return words + ")";
}

// Whether a call has the form: its number of the operation, the type it gives and the types of its operands.
bool has_form(const Call &call, const Form &form)
{
    const size_t count = 1 + (form.a ? 1 : 0) + (form.b ? 1 : 0);
    if (call.type != form.type || call.operands.size() != count)
        return false;
    if (call.operands[0].first != "i32" || call.operands[0].second != std::to_string(form.op))
        return false;
    if (form.a && call.operands[1].first != form.a)
        return false;
    return !form.b || call.operands[2].first == form.b;
}

// What one function's writing gives, kept apart until the function holds together.
struct Written
{
    std::map<std::string, unsigned> written;
    std::map<std::string, unsigned> not_yet;
    std::set<std::string> words;
    unsigned ballot_reads = 0;
    unsigned pairs_read = 0;
    unsigned pairs_extracted = 0;
    unsigned pair_lines_removed = 0;
    std::set<std::string> ops; // DXIL's operations used: "waveGetLaneIndex", "unaryBits.i32", ...
};

// Writes the calls of one function body. True with the body written; false with the body to be kept as it was.
bool write_function(std::vector<std::string> &body, const std::string &module_text, unsigned &counter, Written &w)
{
    const std::map<std::string, size_t> made_at = fxd_text::made_at_lines(body);

    // The calls of the nine, in their forms.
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
        if (!fxd_text::parse_call(line, call) || call.result.empty() || call.name != name ||
            !has_form(call, *form))
        {
            w.not_yet[name]++;
            w.words.insert(form_words(*form));
            continue;
        }
        long long pattern = 0;
        if (form->kind == Kind::Swizzle &&
            (!integer_of(call.operands[2].second, pattern) || pattern < 0 || pattern >= 0x8000))
        {
            w.not_yet[name]++;
            w.words.insert(name + ": a pattern other than a constant in bit-mask mode (bit 15 clear)");
            continue;
        }
        calls[i] = {form, call};
    }

    // A Ballot64 is written where every line that reads its result is an extractvalue of one of its two words, or a
    // MBCNT64 or S_BCNT1_U64 written here.
    std::set<std::string> ballots;
    for (const auto &entry : calls)
    {
        if (entry.second.first->kind != Kind::Ballot)
            continue;
        const std::string &result = entry.second.second.result;
        bool readable = true;
        for (size_t j = 0; j < body.size() && readable; ++j)
        {
            if (j == entry.first || !names_value(body[j], result))
                continue;
            std::smatch read;
            if (std::regex_match(body[j], read, fxd_text::extract_pattern()) && read[4].str() == result &&
                read[2].str() == "i32" && read[3].str() == "i32")
                continue;
            const auto user = calls.find(j);
            readable = user != calls.end() &&
                       (user->second.first->kind == Kind::MaskCount || user->second.first->kind == Kind::BitCount) &&
                       user->second.second.operands[1].second == result;
        }
        if (readable)
        {
            ballots.insert(result);
        }
        else
        {
            w.not_yet["xbox.Ballot64"]++;
            w.words.insert("xbox.Ballot64: a result read otherwise than with extractvalue, MBCNT64 or S_BCNT1_U64");
        }
    }

    std::vector<std::vector<std::string>> out(body.size());
    for (size_t i = 0; i < body.size(); ++i)
        out[i].push_back(body[i]);
    std::set<size_t> pair_makers;

    for (const auto &entry : calls)
    {
        const Form &form = *entry.second.first;
        const Call &call = entry.second.second;
        if (form.kind == Kind::Ballot && !ballots.count(call.result))
            continue;
        const std::string &indent = call.indent;
        const std::string &result = call.result;
        const std::string t = fxd_text::temporary_base(result, module_text, counter);
        std::vector<std::string> lines;
        // The metadata the call carries goes onto every one of DXIL's operations written for it.
        const auto put = [&](const std::string &value, const std::string &text) {
            lines.push_back(indent + value + " = " + text + (starts_with(text, "call ") ? call.attachments : ""));
        };
        // The two words {low, high} of a pair operand.
        unsigned read_here = 0;
        unsigned extracted_here = 0;
        const auto words_of = [&](const std::string &pair, std::string words[2]) {
            if (ballots.count(pair))
            {
                for (int k = 0; k < 2; ++k)
                {
                    words[k] = t + ".m." + std::to_string(k);
                    put(words[k], "extractvalue %dx.types.fouri32 " + pair + ", " + std::to_string(k));
                }
                read_here++;
                return true;
            }
            PairRead read;
            if (!fxd_text::read_pair(body, made_at, pair, "i32", indent, t + ".m", read))
                return false;
            lines.insert(lines.end(), read.read_lines.begin(), read.read_lines.end());
            pair_makers.insert(read.made_by_lines.begin(), read.made_by_lines.end());
            (read.extracted ? extracted_here : read_here)++;
            words[0] = read.elements[0];
            words[1] = read.elements[1];
            return true;
        };

        switch (form.kind)
        {
        case Kind::LaneId:
            put(result, "call i32 @dx.op.waveGetLaneIndex(i32 111)");
            w.ops.insert("waveGetLaneIndex");
            break;
        case Kind::ReadLane: {
            // V_READLANE_B32 takes the lane's number in the low bits the lane count holds: masked with the lane
            // count less one, unless it is a constant below 32.
            const std::string &value = call.operands[1].second;
            const std::string &lane = call.operands[2].second;
            std::string at = lane;
            long long number = 0;
            if (!integer_of(lane, number) || number < 0 || number >= 32)
            {
                put(t + ".count", "call i32 @dx.op.waveGetLaneCount(i32 112)");
                put(t + ".top", "add i32 " + t + ".count, -1");
                put(t + ".at", "and i32 " + lane + ", " + t + ".top");
                at = t + ".at";
                w.ops.insert("waveGetLaneCount");
            }
            put(result, "call i32 @dx.op.waveReadLaneAt.i32(i32 117, i32 " + value + ", i32 " + at + ")");
            w.ops.insert("waveReadLaneAt.i32");
            break;
        }
        case Kind::First32:
            put(result, "call i32 @dx.op.waveReadLaneFirst.i32(i32 118, i32 " + call.operands[1].second + ")");
            w.ops.insert("waveReadLaneFirst.i32");
            break;
        case Kind::First64:
            put(result, "call i64 @dx.op.waveReadLaneFirst.i64(i32 118, i64 " + call.operands[1].second + ")");
            w.ops.insert("waveReadLaneFirst.i64");
            break;
        case Kind::Swizzle: {
            // DS_SWIZZLE_B32 in bit-mask mode: within each group of 32 lanes, lane ((lane & and) | or) ^ xor; 0 where
            // that lane is not active.
            long long pattern = 0;
            integer_of(call.operands[2].second, pattern);
            const uint32_t bits = static_cast<uint32_t>(pattern);
            const uint32_t and_mask = bits & 31u;
            const uint32_t or_mask = (bits >> 5) & 31u;
            const uint32_t xor_mask = (bits >> 10) & 31u;
            put(t + ".lane", "call i32 @dx.op.waveGetLaneIndex(i32 111)");
            std::string at = t + ".in";
            put(at, "and i32 " + t + ".lane, " + std::to_string(static_cast<int32_t>(0xFFFFFFE0u | and_mask)));
            if (or_mask)
            {
                put(t + ".or", "or i32 " + at + ", " + std::to_string(or_mask));
                at = t + ".or";
            }
            if (xor_mask)
            {
                put(t + ".xor", "xor i32 " + at + ", " + std::to_string(xor_mask));
                at = t + ".xor";
            }
            put(t + ".read", "call i32 @dx.op.waveReadLaneAt.i32(i32 117, i32 " + call.operands[1].second + ", i32 " +
                                 at + ")");
            put(t + ".active", "call %dx.types.fouri32 @dx.op.waveActiveBallot(i32 116, i1 true)");
            put(t + ".lo", "extractvalue %dx.types.fouri32 " + t + ".active, 0");
            put(t + ".hi", "extractvalue %dx.types.fouri32 " + t + ".active, 1");
            put(t + ".low", "icmp ult i32 " + at + ", 32");
            put(t + ".word", "select i1 " + t + ".low, i32 " + t + ".lo, i32 " + t + ".hi");
            put(t + ".shift", "and i32 " + at + ", 31");
            put(t + ".bits", "lshr i32 " + t + ".word, " + t + ".shift");
            put(t + ".bit", "and i32 " + t + ".bits, 1");
            put(t + ".on", "icmp ne i32 " + t + ".bit, 0");
            put(result, "select i1 " + t + ".on, i32 " + t + ".read, i32 0");
            w.ops.insert("waveGetLaneIndex");
            w.ops.insert("waveReadLaneAt.i32");
            w.ops.insert("waveActiveBallot");
            break;
        }
        case Kind::Ballot:
            put(t + ".c", "icmp ne i32 " + call.operands[1].second + ", 0");
            put(result, "call %dx.types.fouri32 @dx.op.waveActiveBallot(i32 116, i1 " + t + ".c)");
            w.ops.insert("waveActiveBallot");
            break;
        case Kind::MaskCount: {
            // V_MBCNT_LO_U32_B32 and V_MBCNT_HI_U32_B32: the mask's bits below this lane, the low word whole for
            // lanes 32 to 63 and the high word none for lanes 0 to 31.
            std::string mask[2];
            if (!words_of(call.operands[1].second, mask))
                break;
            put(t + ".lane", "call i32 @dx.op.waveGetLaneIndex(i32 111)");
            put(t + ".low", "icmp ult i32 " + t + ".lane, 32");
            put(t + ".shift", "and i32 " + t + ".lane, 31");
            put(t + ".one", "shl i32 1, " + t + ".shift");
            put(t + ".below", "add i32 " + t + ".one, -1");
            put(t + ".lo.in", "and i32 " + mask[0] + ", " + t + ".below");
            put(t + ".lo.part", "select i1 " + t + ".low, i32 " + t + ".lo.in, i32 " + mask[0]);
            put(t + ".hi.in", "and i32 " + mask[1] + ", " + t + ".below");
            put(t + ".hi.part", "select i1 " + t + ".low, i32 0, i32 " + t + ".hi.in");
            put(t + ".lo.n", "call i32 @dx.op.unaryBits.i32(i32 31, i32 " + t + ".lo.part)");
            put(t + ".hi.n", "call i32 @dx.op.unaryBits.i32(i32 31, i32 " + t + ".hi.part)");
            put(result, "add i32 " + t + ".lo.n, " + t + ".hi.n");
            w.ops.insert("waveGetLaneIndex");
            w.ops.insert("unaryBits.i32");
            break;
        }
        case Kind::BitCount: {
            std::string value[2];
            if (!words_of(call.operands[1].second, value))
                break;
            put(t + ".lo.n", "call i32 @dx.op.unaryBits.i32(i32 31, i32 " + value[0] + ")");
            put(t + ".hi.n", "call i32 @dx.op.unaryBits.i32(i32 31, i32 " + value[1] + ")");
            put(result, "add i32 " + t + ".lo.n, " + t + ".hi.n");
            w.ops.insert("unaryBits.i32");
            break;
        }
        case Kind::MinU:
            put(result, "call i32 @dx.op.waveActiveOp.i32(i32 119, i32 " + call.operands[1].second + ", i8 2, i8 1)");
            w.ops.insert("waveActiveOp.i32");
            break;
        }
        if (lines.empty() || made_by(lines.back()) != result)
        {
            // A pair operand in a form not read here: the call stays as it was.
            w.not_yet[form.name]++;
            w.words.insert(std::string(form.name) + ": a constant pair in another form");
            continue;
        }
        out[entry.first] = lines;
        w.written[form.name]++;
        w.pairs_read += read_here;
        w.pairs_extracted += extracted_here;
    }

    // The extractvalue lines that read a written Ballot64's words read DXIL's own ballot.
    for (size_t j = 0; j < body.size(); ++j)
    {
        std::smatch read;
        if (out[j].size() != 1 || out[j][0] != body[j] ||
            !std::regex_match(body[j], read, fxd_text::extract_pattern()) || !ballots.count(read[4].str()) ||
            read[2].str() != "i32" || read[3].str() != "i32")
            continue;
        out[j][0] = body[j].substr(0, body[j].find_first_not_of(' ')) + read[1].str() +
                    " = extractvalue %dx.types.fouri32 " + read[4].str() + ", " + read[5].str();
        w.ballot_reads++;
    }

    // The insertvalue lines that made the pairs read here, once nothing uses them; then the values are numbered again.
    w.pair_lines_removed = fxd_text::remove_unused_makers(out, body, pair_makers);
    std::vector<std::string> written;
    for (const std::vector<std::string> &replacement : out)
        written.insert(written.end(), replacement.begin(), replacement.end());
    if (w.pair_lines_removed > 0 && !fxd_text::renumber(written, body))
        return false;
    body.swap(written);
    return true;
}
} // namespace

LaneFxd xbox_lane_fxd(std::string &module_text)
{
    LaneFxd done;
    std::set<std::string> words;
    std::set<std::string> ops;
    unsigned counter = 0;

    // The functions, one by one.
    const std::vector<std::string> out =
        fxd_text::write_bodies(fxd_text::split_lines(module_text), [&](std::vector<std::string> &body) {
            Written w;
            if (write_function(body, module_text, counter, w))
            {
                for (const auto &n : w.written)
                    done.written[n.first] += n.second;
                for (const auto &n : w.not_yet)
                    done.not_yet[n.first] += n.second;
                words.insert(w.words.begin(), w.words.end());
                done.ballot_reads += w.ballot_reads;
                done.pairs_read += w.pairs_read;
                done.pairs_extracted += w.pairs_extracted;
                done.pair_lines_removed += w.pair_lines_removed;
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
        {"waveGetLaneIndex", "declare i32 @dx.op.waveGetLaneIndex(i32) nounwind readonly"},
        {"waveGetLaneCount", "declare i32 @dx.op.waveGetLaneCount(i32) nounwind readnone"},
        {"waveReadLaneAt.i32", "declare i32 @dx.op.waveReadLaneAt.i32(i32, i32, i32) nounwind"},
        {"waveReadLaneFirst.i32", "declare i32 @dx.op.waveReadLaneFirst.i32(i32, i32) nounwind"},
        {"waveReadLaneFirst.i64", "declare i64 @dx.op.waveReadLaneFirst.i64(i32, i64) nounwind"},
        {"waveActiveBallot", "declare %dx.types.fouri32 @dx.op.waveActiveBallot(i32, i1) nounwind"},
        {"waveActiveOp.i32", "declare i32 @dx.op.waveActiveOp.i32(i32, i32, i8, i8) nounwind"},
        {"unaryBits.i32", "declare i32 @dx.op.unaryBits.i32(i32, i32) nounwind readnone"},
    };
    std::vector<std::string> needed;
    bool wave = false;
    for (const auto &declaration : kDeclarations)
    {
        if (!ops.count(declaration.first))
            continue;
        needed.push_back(declaration.second);
        wave = wave || starts_with(declaration.first, "wave");
    }
    std::vector<std::string> kept = fxd_text::settle_declarations(out, names, needed, done.declarations_removed);
    if (ops.count("waveActiveBallot"))
        kept = fxd_text::with_type(kept, "%dx.types.fouri32 = type { i32, i32, i32, i32 }");

    // The shader's flags: DXIL's wave operations, and its 64-bit operations for the 64-bit read of the first lane.
    const uint64_t bits = (wave ? fxd_text::kWaveOpsFlag : 0) |
                          (ops.count("waveReadLaneFirst.i64") ? fxd_text::kInt64OpsFlag : 0);
    uint64_t added = 0;
    if (bits && !fxd_text::set_shader_flags(kept, bits, added))
        words.insert("the shader flags: the entry in another shape");
    done.wave_flag_added = (added & fxd_text::kWaveOpsFlag) != 0;
    done.int64_flag_added = (added & fxd_text::kInt64OpsFlag) != 0;

    for (const std::string &line : words)
        done.not_yet_words += line + "\n";
    module_text = fxd_text::joined_lines(kept);
    return done;
}
} // namespace door
