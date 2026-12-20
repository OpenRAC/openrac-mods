// SPDX-License-Identifier: GPL-3.0-or-later
// Checks real mod definitions and compatibility with a shorter host table, without a game or assets.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "reward_visuals.h"

namespace {
int failures;

void check(bool value) {
    if (!value) {
        ++failures;
        std::fputs("reward visual check failed\n", stderr);
    }
}
#if defined(OPENRAC_VISUAL_FRAMES)
std::vector<openrac_visual_definition> definitions;
std::vector<std::uint8_t> label;

int capture(openrac_mod*, const openrac_visual_definition* definition) {
    definitions.push_back(*definition);
    if (definition->overlay.width) {
        const std::size_t bytes =
            static_cast<std::size_t>(definition->overlay.width) * definition->overlay.height * 4;
        label.assign(definition->overlay.rgba, definition->overlay.rgba + bytes);
    }
    definitions.back().overlay.rgba = nullptr;
    return OPENRAC_VISUAL_ID_FIRST + static_cast<int>(definitions.size()) - 1;
}
#endif
}  // namespace

int main() {
    openrac_api api{};
    api.size = sizeof api;
    api.api_minor = 22;
    rando_visual_init(&api, nullptr);
    check(
        rando_visual_pack() == 0x0D && rando_visual_other() == 1134
        && rando_visual_vendor(1134) == 1134
    );
#if defined(OPENRAC_VISUAL_FRAMES)
    api.api_minor = 43;
    api.moby_visual_register = capture;
    api.size = offsetof(openrac_api, moby_visual_register);
    rando_visual_init(&api, nullptr);
    check(definitions.empty() && rando_visual_pack() == 0x0D);
    api.size = sizeof api;
    rando_visual_init(&api, nullptr);
    check(definitions.size() == 3);
    if (definitions.size() == 3) {
        check(rando_visual_pack() == OPENRAC_VISUAL_ID_FIRST);
        check(rando_visual_other() == OPENRAC_VISUAL_ID_FIRST + 1);
        check(
            rando_visual_vendor(1134) == OPENRAC_VISUAL_ID_FIRST + 2
            && rando_visual_vendor(500) == 500
        );
        check(
            definitions[0].source_class == 500 && definitions[1].source_class == 1134
            && definitions[2].source_class == 1134
        );
        check(definitions[0].overlay.faces == 63 && label.size() == 512 * 512 * 4);
        check(label[(32 * 512 + 24) * 4] == 248 && label[(340 * 512 + 24) * 4] == 248);
        check(label[(256 * 512 + 256) * 4 + 3] == 0);
        check(
            definitions[1].colour_count == 7 && definitions[1].positions[0] == 0
            && definitions[1].positions[6] == 1
        );
        check(std::abs(definitions[0].frames[OPENRAC_VISUAL_WORLD].scale - .7f) < .0001f);
        check(std::abs(definitions[0].frames[OPENRAC_VISUAL_DISPLAY_CASE].scale - .6f) < .0001f);
        check(
            definitions[0].frames[OPENRAC_VISUAL_INSET].x == 18.75f
            && definitions[0].frames[OPENRAC_VISUAL_PREVIEW].x == -2.25f
        );
    }
    api.moby_visual_register = nullptr;
    rando_visual_init(&api, nullptr);
    check(rando_visual_pack() == 0x0D && rando_visual_vendor(1134) == 1134);
#endif
    return failures ? 1 : 0;
}
