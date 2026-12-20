// SPDX-License-Identifier: GPL-3.0-or-later
// The RAC1 mods' reward appearance: original lettering, colours, native source classes and approved frames.
// No game image or model bytes are shipped; the SDK styles copies of the player's loaded assets.
#include "reward_visuals.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {
const openrac_api* host;
int pack_id = -1, other_id = -1, gold_vendor_id = -1;
#if defined(OPENRAC_VISUAL_FRAMES)
const openrac_visual_frame pack_frames[OPENRAC_VISUAL_FRAMES] =
    {{0.0f, 0.0f, 0.0f, 0.699999928f, 0.0f, 0.0f, 0.0f, {0.0f, 0.0f, 0.0f}, 1u},
     {18.75f, -1.75f, 0.0f, 0.0858999714f, 90.0f, 0.0f, 90.0f, {0.0f, 0.0f, 0.0f}, 1u},
     {-2.25f, 0.0f, 0.0f, 0.141899943f, 0.0f, 0.0f, 0.0f, {0.0f, 0.0f, 0.0f}, 1u},
     {0.0f, 0.0f, 1.04899966f, 0.699999868f, 0.0f, 0.0f, 0.0f, {0.0f, 0.0f, 0.0f}, 0u},
     {0.0f, 0.0f, 0.0f, 0.599999904f, 0.0f, 0.0f, 0.0f, {0.0f, 0.0f, 0.0f}, 0u}};
const openrac_visual_frame other_frames[OPENRAC_VISUAL_FRAMES] =
    {{0.0f, 0.0f, 0.0f, 1.0f, 0.0f, -90.0f, 0.0f, {0.0f, 0.0f, 0.0f}, 1u},
     {-0.5f, 1.0f, 0.0f, 0.690699994f, -55.5f, -90.0f, 0.0f, {0.0f, 0.0f, 0.0f}, 1u},
     {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, -90.0f, 0.0f, {0.0f, 0.0f, 0.0f}, 3u},
     {0.0f, 0.0f, 1.19899976f, 0.617899954f, 0.0f, -90.0f, 0.0f, {0.0f, 0.0f, 0.0f}, 1u},
     {0.0f, 0.0f, 0.0f, 0.599999964f, 0.0f, -90.0f, 0.0f, {0.0f, 0.0f, 0.0f}, 0u}};
const openrac_visual_frame gold_frames[OPENRAC_VISUAL_FRAMES] =
    {{0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, {0.0f, 0.0f, 0.0f}, 1u},
     {23.0f, 1.0f, 0.0f, 0.75879997f, -39.0f, -1.0f, 39.5f, {0.0f, 0.0f, 0.0f}, 1u},
     {10.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, {0.0f, 1.64799976f, 0.0f}, 3u},
     {0.0f, 0.0f, 1.0f, 0.617899954f, 0.0f, -90.0f, 0.0f, {0.0f, 0.0f, 0.0f}, 1u},
     {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, {0.0f, 0.0f, 0.0f}, 0u}};

// Original five-by-seven glyph masks: only the letters in BOLT and PACK are needed.
std::array<std::uint8_t, 7> glyph(char letter) {
    switch (letter) {
        case 'B':
            return {30, 17, 17, 30, 17, 17, 30};
        case 'O':
            return {14, 17, 17, 17, 17, 17, 14};
        case 'L':
            return {16, 16, 16, 16, 16, 16, 31};
        case 'T':
            return {31, 4, 4, 4, 4, 4, 4};
        case 'P':
            return {30, 17, 17, 30, 16, 16, 16};
        case 'A':
            return {14, 17, 17, 31, 17, 17, 17};
        case 'C':
            return {14, 17, 16, 16, 16, 17, 14};
        case 'K':
            return {17, 18, 20, 24, 20, 18, 17};
        default:
            return {};
    }
}

// Paints one scaled glyph cell into an original transparent overlay, leaving the loaded texture beneath it.
void pixel(std::vector<std::uint8_t>& image, int x, int y, int size, bool outline) {
    const std::array<std::uint8_t, 4> colour =
        outline ? std::array<std::uint8_t, 4>{30, 25, 15, 255}
                : std::array<std::uint8_t, 4>{248, 230, 171, 255};
    for (int row = std::max(y * 4, 0); row < std::min((y + size) * 4, 512); ++row) {
        for (int column = std::max(x * 4, 0); column < std::min((x + size) * 4, 512); ++column) {
            std::copy(colour.begin(), colour.end(), image.begin() + (row * 512 + column) * 4);
        }
    }
}

std::vector<std::uint8_t> lettering() {
    std::vector<std::uint8_t> image(512 * 512 * 4);
    for (int border : {1, 0}) {
        for (int line = 0; line < 2; ++line) {
            const char* text = line ? "PACK" : "BOLT";
            const int y = line ? 85 : 8;
            for (int character = 0; character < 4; ++character) {
                const auto rows = glyph(text[character]);
                for (int row = 0; row < 7; ++row) {
                    for (int column = 0; column < 5; ++column) {
                        if (rows[row] & (1u << (4 - column))) {
                            pixel(
                                image,
                                6 + character * 30 + column * 5 - border,
                                y + row * 5 - border,
                                5 + border * 2,
                                border != 0
                            );
                        }
                    }
                }
            }
        }
    }
    return image;
}

openrac_visual_definition definition(int source, const openrac_visual_frame* frames) {
    openrac_visual_definition result{};
    result.size = sizeof result;
    result.source_class = source;
    std::fill_n(result.tint, 4, 1.0f);
    std::copy_n(frames, OPENRAC_VISUAL_FRAMES, result.frames);
    return result;
}

void register_models(openrac_mod* mod) {
    // The pointer slot must exist on this host, even while two development builds share a minor.
    if (host->api_minor < 43
        || host->size
               < offsetof(openrac_api, moby_visual_register) + sizeof(host->moby_visual_register)
        || !host->moby_visual_register) {
        return;
    }
    auto image = lettering();
    auto pack = definition(500, pack_frames);
    pack.overlay = {512, 512, image.data(), {.123f, .415f, .715f, .902f}, 63u};
    pack_id = host->moby_visual_register(mod, &pack);

    auto other = definition(1134, other_frames);
    other.flags = OPENRAC_VISUAL_NEUTRAL_TEXTURE | OPENRAC_VISUAL_NEUTRAL_MATERIAL
                  | OPENRAC_VISUAL_REPLACE_COLOUR;
    other.colour_axis = 2;
    other.colour_count = 7;
    const float stops[7] =
        {0, 1.f / 6 / .85f, 2.f / 6 / .85f, 3.f / 6 / .85f, 4.f / 6 / .85f, 5.f / 6 / .85f, 1};
    const float colours[7][4] =
        {{1, 0, 0, 1},
         {1, 1, 0, 1},
         {0, 1, 0, 1},
         {0, 1, 1, 1},
         {0, 0, 1, 1},
         {1, 0, 1, 1},
         {1, 0, .9f, 1}};
    std::copy_n(stops, 7, other.positions);
    for (int n = 0; n < 7; ++n) {
        std::copy_n(colours[n], 4, other.colours[n]);
    }
    other_id = host->moby_visual_register(mod, &other);

    auto gold = definition(1134, gold_frames);
    gold_vendor_id = host->moby_visual_register(mod, &gold);
}
#endif
}  // namespace

extern "C" void rando_visual_init(const openrac_api* api, openrac_mod* mod) {
    host = api;
    pack_id = other_id = gold_vendor_id = -1;
#if defined(OPENRAC_VISUAL_FRAMES)
    if (host) {
        try {
            register_models(mod);
        } catch (...) {
            pack_id = other_id = gold_vendor_id = -1;
            if (host->log) {
                host->log(
                    mod,
                    OPENRAC_LOG_WARN,
                    "Reward model definitions unavailable; keeping native displays"
                );
            }
        }
    }
#else
    (void)mod;
#endif
}

extern "C" int rando_visual_pack(void) {
    return pack_id >= 0 ? pack_id : 0x0D;
}

extern "C" int rando_visual_other(void) {
    return other_id >= 0 ? other_id : 0x46E;
}

extern "C" int rando_visual_vendor(int native_class) {
    return native_class == 1134 && gold_vendor_id >= 0 ? gold_vendor_id : native_class;
}
