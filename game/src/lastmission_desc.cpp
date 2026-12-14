// In-game descriptions of the Last Mission items, accessories and dresspheres (compiled by the owner from the game;
// shown with the Minus button). Looked up by name, see lm_type_desc().
#include <cstring>

#include "ffxsm/lastmission.h"

namespace ffxsm {
namespace {
struct Desc { const char* name; const char* text; };
#if __has_include("lastmission_desc.inc")
#include "lastmission_desc.inc"
#define FFXSM_HAVE_LM_DESC 1
#else
// Public source: the descriptions are the owner's own transcription of the game text and are not shipped.
#define FFXSM_HAVE_LM_DESC 0
#endif
}  // namespace

std::string lm_type_desc(uint16_t type) {
#if FFXSM_HAVE_LM_DESC
    const std::string name = lm_type_name(type);
    for (const auto& d : kDesc)
        if (name == d.name) return d.text;
#else
    (void)type;
#endif
    return "";
}
}  // namespace ffxsm
