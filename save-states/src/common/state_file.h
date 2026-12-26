// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// A slot's file: what the state is of (game, disc, level, kind of snapshot, time), then the port's
// snapshot, compressed.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace states {

// What a state is of.
struct StateInfo {
    std::string game;         // The game's id ("rac2").
    std::string disc;         // Its disc ("ntsc").
    std::string planet;       // The level's name, for the menu.
    std::int32_t level = -1;  // The level's number.
    std::int64_t time = 0;    // When it was saved, in seconds since 1970.
    // The kind of snapshot (openrac_api.savestate_format): a port of another never loads it.
    std::uint32_t format = 0;
};

// Writes the state `raw` to `file` through a temporary file, so a state is whole or not there.
// Returns an empty string, or what went wrong.
std::string write_state(
    const std::filesystem::path& file, const StateInfo& info, const std::vector<std::uint8_t>& raw
);

// Reads only what the state in `file` is of. False for no state there.
bool read_info(const std::filesystem::path& file, StateInfo& info);

// Reads the state in `file`. Returns an empty string, or what went wrong.
std::string read_state(
    const std::filesystem::path& file, StateInfo& info, std::vector<std::uint8_t>& raw
);

}  // namespace states
