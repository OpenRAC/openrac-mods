// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The texts keyed as another disc keys them (texts.h).
#include "texts.h"

#include <map>
#include <set>
#include <utility>

namespace czech {

std::vector<Text> on_disc(std::span<const Text> texts, std::span<const DiscKey> keys) {
    using Key = std::pair<std::uint32_t, std::uint32_t>;
    std::multimap<Key, std::uint32_t> theirs;
    std::set<Key> taken;

    for (const DiscKey& k : keys) {
        taken.insert({k.kind, k.theirs});

        if (!k.none) {
            theirs.insert({{k.kind, k.ours}, k.theirs});
        }
    }

    std::vector<Text> out;
    out.reserve(texts.size());

    for (const Text& t : texts) {
        // The disc's own key for this text, when it is PAL v2.00's and no other text's there.
        if (!taken.contains({t.kind, t.key})) {
            out.push_back(t);
        }

        const auto [first, last] = theirs.equal_range({t.kind, t.key});

        for (auto i = first; i != last; ++i) {
            out.push_back({t.kind, i->second, t.utf8});
        }
    }

    return out;
}

}  // namespace czech
