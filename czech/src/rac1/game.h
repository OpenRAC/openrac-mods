// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// Ratchet & Clank's part of the Czech mod (game.cpp), which src/mod.cpp loads for rac1.
#pragma once

#include "openrac/mod.hpp"

// Checks the disc, gives the port the Czech texts and puts the Czech letters in the fonts; or,
// with the developer's dump on, writes the game's own texts out instead. Throws openrac::Error to
// refuse the load.
void rac1_load(openrac::Mod& mod);
