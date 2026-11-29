// Test helpers shared by the unit tests and the Windows integration test.
#pragma once
#include <cassert>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../src/core.hpp"

namespace testutil {
using namespace spectacles;

// Builds an FMG v2 file the way the game's files are laid out.
inline std::vector<uint8_t> make_fmg(const std::map<int32_t, std::u16string>& entries) {
    // group consecutive ids
    struct G { int32_t first, last; };
    std::vector<G> groups;
    for (auto& kv : entries) {
        if (!groups.empty() && groups.back().last + 1 == kv.first)
            groups.back().last = kv.first;
        else
            groups.push_back({kv.first, kv.first});
    }
    size_t nstr = entries.size();
    size_t offsets_at = 0x28 + groups.size() * 16;
    size_t strings_at = offsets_at + nstr * 8;
    std::vector<uint8_t> out(strings_at, 0);
    auto w32 = [&](size_t at, uint32_t v) { std::memcpy(&out[at], &v, 4); };
    auto w64 = [&](size_t at, uint64_t v) { std::memcpy(&out[at], &v, 8); };
    out[2] = 2;
    out[8] = 1;
    w32(0x0C, uint32_t(groups.size()));
    w32(0x10, uint32_t(nstr));
    w32(0x14, 0xFF);
    w64(0x18, offsets_at);
    int32_t index = 0;
    for (size_t i = 0; i < groups.size(); i++) {
        w32(0x28 + i * 16, uint32_t(index));
        w32(0x28 + i * 16 + 4, uint32_t(groups[i].first));
        w32(0x28 + i * 16 + 8, uint32_t(groups[i].last));
        index += groups[i].last - groups[i].first + 1;
    }
    size_t slot = 0;
    for (auto& kv : entries) {
        if (kv.second.empty()) {  // null entry
            w64(offsets_at + slot * 8, 0);
        } else {
            w64(offsets_at + slot * 8, out.size());
            for (char16_t c : kv.second) {
                out.push_back(uint8_t(c & 0xFF));
                out.push_back(uint8_t(c >> 8));
            }
            out.push_back(0);
            out.push_back(0);
        }
        slot++;
    }
    while (out.size() % 4) out.push_back(0);
    w32(4, uint32_t(out.size()));
    return out;
}

// What the game does: id -> slot -> base + offset -> string.
inline std::u16string game_lookup(const uint8_t* base, int32_t id) {
    Fmg f;
    FmgHeader h;
    bool ok = parse_fmg_header(base, 0x28, h, uint64_t(uintptr_t(base)));
    assert(ok);
    (void)ok;
    // re-parse groups straight from memory (size is irrelevant for lookups)
    std::vector<FmgGroup> groups;
    for (uint32_t i = 0; i < h.group_count; i++) {
        FmgGroup g;
        std::memcpy(&g, base + 0x28 + i * 16, 12);
        groups.push_back(g);
    }
    for (auto& g : groups) {
        if (id >= g.first_id && id <= g.last_id) {
            int64_t slot = g.first_index + (id - g.first_id);
            int64_t off;
            std::memcpy(&off, base + h.offsets_offset + slot * 8, 8);
            if (off == 0) return u"<null>";
            const uint8_t* p = h.relocated ? reinterpret_cast<const uint8_t*>(uintptr_t(off)) : base + off;
            std::u16string s;
            for (;; p += 2) {
                char16_t c = char16_t(p[0] | (p[1] << 8));
                if (!c) break;
                s.push_back(c);
            }
            return s;
        }
    }
    return u"<missing>";
}

}  // namespace testutil
