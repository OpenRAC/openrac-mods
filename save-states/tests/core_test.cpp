// SPDX-License-Identifier: GPL-3.0-or-later
// The save states mod's part with no host: the compressor gives back every kind of bytes and
// refuses damaged ones; a slot's file keeps its state and what it is of, and a damaged, cut or
// foreign file is refused; a load goes to the state's level first, and only once.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <vector>

#include "load_flow.h"
#include "lz.h"
#include "state_file.h"

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c);                           \
            std::exit(1);                                                                          \
        }                                                                                          \
    } while (0)

namespace {

using Bytes = std::vector<std::uint8_t>;
using states::LoadFlow;
using Step = LoadFlow::Step;

// Bytes as game memory has them: runs of zeros, repeats and noise.
Bytes memory_like(std::size_t size, unsigned seed) {
    std::mt19937 random(seed);
    Bytes bytes;

    while (bytes.size() < size) {
        const std::size_t length = 1 + random() % 2000;
        const unsigned kind = random() % 4;

        for (std::size_t i = 0; i < length; ++i) {
            bytes.push_back(
                static_cast<std::uint8_t>(
                    kind == 0   ? 0
                    : kind == 1 ? random()
                    : kind == 2 ? i % 7
                                : i / 16
                )
            );
        }
    }

    bytes.resize(size);
    return bytes;
}

void compressor() {
    // Every small size, then big ones.
    for (std::size_t size = 0; size < 300; ++size) {
        const Bytes raw = memory_like(size, static_cast<unsigned>(size));
        const Bytes packed = states::compress(raw.data(), raw.size());
        Bytes back(size);

        CHECK(states::expand(packed.data(), packed.size(), back.data(), back.size()));
        CHECK(back == raw);
    }

    for (const std::size_t size : {std::size_t{70000}, std::size_t{3000000}}) {
        const Bytes raw = memory_like(size, 7);
        Bytes packed = states::compress(raw.data(), raw.size());
        Bytes back(size);

        CHECK(packed.size() < size / 2);
        CHECK(states::expand(packed.data(), packed.size(), back.data(), back.size()));
        CHECK(back == raw);
        // Cut, or another size: refused.
        CHECK(!states::expand(packed.data(), packed.size() - 10, back.data(), back.size()));
        CHECK(!states::expand(packed.data(), packed.size(), back.data(), back.size() - 1));

        // Damaged bytes: any answer, but never outside the buffers (run under ASan to see).
        std::mt19937 random(3);

        for (int i = 0; i < 50; ++i) {
            packed[random() % packed.size()] = static_cast<std::uint8_t>(random());
            states::expand(packed.data(), packed.size(), back.data(), back.size());
        }
    }
}

void file() {
    const std::filesystem::path folder = "save-states-core-test";
    const std::filesystem::path path = folder / "rac2-ntsc" / "slot-1.state";
    const Bytes raw = memory_like(500000, 1);
    states::StateInfo info;
    states::StateInfo read;
    Bytes back;

    std::filesystem::remove_all(folder);
    CHECK(!states::read_info(path, read));
    CHECK(!states::read_state(path, read, back).empty());

    info.game = "rac2";
    info.disc = "ntsc";
    info.planet = "Oozla";
    info.level = 1;
    info.time = 1234567890123;
    info.format = 0x89ABCDEFu;
    CHECK(states::write_state(path, info, raw).empty());
    CHECK(states::read_info(path, read));
    CHECK(read.game == "rac2" && read.disc == "ntsc" && read.planet == "Oozla");
    CHECK(read.level == 1 && read.time == info.time && read.format == info.format);
    CHECK(states::read_state(path, read, back).empty());
    CHECK(back == raw);

    // Written over by a newer one, with no temporary file left.
    info.level = 2;
    CHECK(states::write_state(path, info, raw).empty());
    CHECK(states::read_info(path, read) && read.level == 2);
    CHECK(!std::filesystem::exists(folder / "rac2-ntsc" / "slot-1.state.part"));

    // A byte changed.
    {
        std::fstream out(path, std::ios::binary | std::ios::in | std::ios::out);
        out.seekp(5000);
        out.put('\x55');
        out.put('\xAA');
    }
    CHECK(!states::read_state(path, read, back).empty());

    // Cut short.
    CHECK(states::write_state(path, info, raw).empty());
    std::filesystem::resize_file(path, 1000);
    CHECK(!states::read_state(path, read, back).empty());

    // Something else.
    std::ofstream(path, std::ios::trunc) << "not a state";
    CHECK(!states::read_info(path, read));
    std::filesystem::remove_all(folder);
}

openrac_play_status at(int phase, int level) {
    openrac_play_status status{};
    status.phase = phase;
    status.level = level;
    return status;
}

void flow() {
    // The same level: at once, from the pause menu too.
    CHECK(LoadFlow(3).next(at(OPENRAC_PLAY_PLAYING, 3)) == Step::Load);
    CHECK(LoadFlow(3).next(at(OPENRAC_PLAY_MENU, 3)) == Step::Load);

    // Another level: travel once, skip its scene, then load.
    LoadFlow travel(3);
    CHECK(travel.next(at(OPENRAC_PLAY_PLAYING, 1)) == Step::Travel);
    CHECK(travel.next(at(OPENRAC_PLAY_PLAYING, 1)) == Step::Wait);
    CHECK(travel.next(at(OPENRAC_PLAY_LOADING, 3)) == Step::Wait);

    int skips = 0;

    for (int i = 0; i < 90; ++i) {
        const Step step = travel.next(at(OPENRAC_PLAY_SCENE, 3));

        CHECK(step == Step::Wait || step == Step::Skip);
        skips += step == Step::Skip ? 1 : 0;
    }

    CHECK(skips == 3);
    CHECK(travel.next(at(OPENRAC_PLAY_PLAYING, 3)) == Step::Load);

    // The title: a start, asked again when it was refused.
    LoadFlow title(0);
    CHECK(title.next(at(OPENRAC_PLAY_FRONT_END, -1)) == Step::Start);
    title.not_moved();
    CHECK(title.next(at(OPENRAC_PLAY_FRONT_END, -1)) == Step::Start);
    CHECK(title.next(at(OPENRAC_PLAY_FRONT_END, -1)) == Step::Wait);

    // Refused for good.
    LoadFlow refused(3);

    for (int i = 0; i < LoadFlow::kMaxRefused; ++i) {
        CHECK(refused.next(at(OPENRAC_PLAY_PLAYING, 3)) == Step::Load);
        refused.refused();
    }

    CHECK(refused.next(at(OPENRAC_PLAY_PLAYING, 3)) == Step::GiveUp);

    // A level that never comes.
    LoadFlow lost(3);

    for (int i = 0; i < LoadFlow::kMaxTicks; ++i) {
        CHECK(lost.next(at(OPENRAC_PLAY_LOADING, 3)) == Step::Wait);
    }

    CHECK(lost.next(at(OPENRAC_PLAY_LOADING, 3)) == Step::GiveUp);
}

}  // namespace

int main() {
    compressor();
    file();
    flow();
    return 0;
}
