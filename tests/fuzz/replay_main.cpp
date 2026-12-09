// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Replay driver for the fuzz targets (no libFuzzer needed): runs every seed and a deterministic stream of mutations
// of it, plus any files given. ctest runs it under the normal and the ASan/UBSan builds.
//
//   ircam_fuzz_replay <target|all> [--iterations N] [--seed S] [--write-seeds DIR] [files...]

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>

#include "fuzz_targets.h"

namespace {

using ircam_fuzz::Bytes;

// Byte-level mutations in the spirit of libFuzzer's: flips, interesting values, little/big-endian 32-bit values
// (chunk sizes, dimensions), truncation, duplication and removal of runs. A third of the edits land in the last
// sixteenth of the input, where the IRCAM metadata row and the AVI index live.
void mutate(Bytes& b, std::mt19937& rng) {
    static const std::uint32_t k32[] = {0u, 1u, 2u, 0x7Fu, 0x80u, 0xFFu, 0x100u, 0x7FFFu, 0x8000u, 0xFFFFu, 0x10000u,
                                        0x7FFFFFFFu, 0x80000000u, 0xFFFFFFFFu, 0xFFFFFFFEu};
    const int edits = 1 + int(rng() % 6);
    for (int e = 0; e < edits && !b.empty(); e++) {
        std::size_t at = rng() % b.size();
        if (rng() % 3 == 0 && b.size() > 16) at = b.size() - 1 - rng() % (b.size() / 16);
        switch (rng() % 8) {
            case 0: b[at] ^= static_cast<std::uint8_t>(1u << (rng() % 8)); break;
            case 1: b[at] = static_cast<std::uint8_t>(rng()); break;
            case 2: b[at] = static_cast<std::uint8_t>(k32[rng() % std::size(k32)]); break;
            case 3:
            case 4: {
                const std::uint32_t v = k32[rng() % std::size(k32)];
                for (int i = 0; i < 4 && at + i < b.size(); i++)
                    b[at + i] = static_cast<std::uint8_t>(e % 2 ? v >> (8 * (3 - i)) : v >> (8 * i));
                break;
            }
            case 5: b.resize(at); break;
            case 6: {
                const std::size_t n = std::min<std::size_t>(1 + rng() % 64, b.size() - at);
                b.insert(b.begin() + std::ptrdiff_t(at), b.begin() + std::ptrdiff_t(at), b.begin() + std::ptrdiff_t(at + n));
                break;
            }
            default: {
                const std::size_t n = std::min<std::size_t>(1 + rng() % 64, b.size() - at);
                b.erase(b.begin() + std::ptrdiff_t(at), b.begin() + std::ptrdiff_t(at + n));
                break;
            }
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: ircam_fuzz_replay <target|all> [--iterations N] [--seed S] [--write-seeds DIR] [files...]\n");
        return 2;
    }
    const std::string which = argv[1];
    unsigned long iterations = 200, seed = 1;
    std::string seedDir;
    std::vector<std::string> files;
    for (int i = 2; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--iterations" && i + 1 < argc) iterations = std::strtoul(argv[++i], nullptr, 10);
        else if (a == "--seed" && i + 1 < argc) seed = std::strtoul(argv[++i], nullptr, 10);
        else if (a == "--write-seeds" && i + 1 < argc) seedDir = argv[++i];
        else files.push_back(a);
    }

    bool found = false;
    for (const ircam_fuzz::Target& t : ircam_fuzz::targets()) {
        if (which != "all" && which != t.name) continue;
        found = true;
        const std::vector<Bytes> seeds = t.seeds();
        if (!seedDir.empty()) {
            const auto dir = std::filesystem::path(seedDir) / t.name;
            std::filesystem::create_directories(dir);
            for (std::size_t i = 0; i < seeds.size(); i++) {
                std::ofstream f(dir / ("seed" + std::to_string(i)), std::ios::binary);
                f.write(reinterpret_cast<const char*>(seeds[i].data()), std::streamsize(seeds[i].size()));
            }
            std::printf("%s: wrote %zu seeds to %s\n", t.name, seeds.size(), dir.string().c_str());
            continue;
        }
        unsigned long runs = 0, accepted = 0;
        for (const std::string& path : files) {
            std::ifstream f(path, std::ios::binary);
            const Bytes b{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
            t.run(b.data(), b.size());
            runs++;
        }
        std::mt19937 rng(static_cast<std::mt19937::result_type>(seed));
        for (std::size_t n = 0; n < seeds.size(); n++) {
            const Bytes& s = seeds[n];
            t.run(s.data(), s.size());
            runs++;
            if (!ircam_fuzz::lastAccepted()) {
                std::fprintf(stderr, "%s: seed %zu is not accepted by the loader (the seeds must reach the deep paths)\n", t.name, n);
                return 1;
            }
            for (unsigned long i = 0; i < iterations; i++) {
                Bytes b = s;
                mutate(b, rng);
                t.run(b.data(), b.size());
                runs++;
                accepted += ircam_fuzz::lastAccepted() ? 1 : 0;
            }
        }
        std::printf("%s: %lu inputs, %lu mutated inputs still accepted, no crash\n", t.name, runs, accepted);
    }
    if (!found) {
        std::fprintf(stderr, "unknown target %s\n", which.c_str());
        return 2;
    }
    return 0;
}
