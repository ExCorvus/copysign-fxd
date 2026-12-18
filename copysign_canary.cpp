// Compatibility wrapper; see copysign_canary.hpp.
// The integrated door function owns the f32 and added-form passes, so this file does not duplicate them.

#include "copysign_canary.hpp"

namespace canary
{
CopysignCanary write_copysign_canary(std::string &module_text)
{
    CopysignCanary done;
    done.original = door::llvm_copysign_fxd(module_text);
    done.half_written = done.original.half_written;
    done.double_written = done.original.double_written;
    done.f8_written = done.original.f8_written;
    done.half_declaration_removed = done.original.half_declaration_removed;
    done.double_declaration_removed = done.original.double_declaration_removed;
    done.f8_declaration_removed = done.original.f8_declaration_removed;
    done.not_yet = done.original.not_yet;
    done.not_yet_lines = done.original.not_yet_lines;
    return done;
}
} // namespace canary
