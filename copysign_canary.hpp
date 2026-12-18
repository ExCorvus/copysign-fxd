// Compatibility wrapper in the integrated copysign-fxd package.
// The function name and result shape are kept; the integrated door writer now owns the rewrite passes.

#pragma once

#include <string>

#include "llvm_copysign_fxd.hpp"

namespace canary
{
struct CopysignCanary
{
    // Result from the integrated door writer. Its written/declaration_removed fields retain their f32 meanings.
    door::CopysignFxd original;

    unsigned half_written = 0;
    unsigned double_written = 0;
    unsigned f8_written = 0;
    bool half_declaration_removed = false;
    bool double_declaration_removed = false;
    bool f8_declaration_removed = false;

    // Calls still carrying any @llvm.copysign.* after all integrated passes.
    unsigned not_yet = 0;
    std::string not_yet_lines;
};

// Calls door::llvm_copysign_fxd (f32 first, then f16, f64 and LLVM f8) and maps its added result fields.
// The module text is edited in place. The public wrapper name and signature are unchanged.
CopysignCanary write_copysign_canary(std::string &module_text);
} // namespace canary
