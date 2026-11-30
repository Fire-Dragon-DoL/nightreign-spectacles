// Nightreign Spectacles - platform independent core.
//
// The game keeps its text tables (FMG files) in memory exactly as they are on
// disk: a header, a table of id groups, a table of 64-bit string offsets
// (relative to the start of the FMG) and the UTF-16 strings. Text lookups go
// id -> group -> offset slot -> base + offset. So to change what an effect is
// called we write a new string somewhere else and point its offset slot at it.
//
// Everything in here works on a *copy* of the FMG bytes, so it can be unit
// tested on any OS. main_win.cpp does the reading/writing of game memory.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace spectacles {

using u16string = std::u16string;

// ---------------------------------------------------------------- FMG -------

constexpr size_t kFmgHeaderSize = 0x28;
constexpr uint32_t kMaxFmgSize = 64u * 1024u * 1024u;

struct FmgGroup {
    int32_t first_index;  // index of this group's first offset slot
    int32_t first_id;
    int32_t last_id;
};

struct FmgHeader {
    uint32_t file_size = 0;
    uint32_t group_count = 0;
    uint32_t string_count = 0;
    uint64_t offsets_offset = 0;  // where the string offset slots start (relative)
    bool relocated = false;       // the header held it as an absolute address
};

// Checks the 0x28 header bytes. Cheap, used while scanning memory.
// `base` is the address the header lives at (0 if unknown); when given, a
// header whose offsets field was turned into an absolute address (as the
// game does when it loads a table) is accepted too.
bool parse_fmg_header(const uint8_t* p, size_t avail, FmgHeader& out, uint64_t base = 0);
// Why a header was refused: 0 = accepted, otherwise one of kRejectNames.
int fmg_header_reject(const uint8_t* p, size_t avail, uint64_t base = 0);
constexpr int kRejectCount = 12;
extern const char* const kRejectNames[kRejectCount];

// A fully validated FMG (groups checked), read from a copy of its bytes.
struct Fmg {
    FmgHeader header;
    std::vector<FmgGroup> groups;
    const uint8_t* data = nullptr;  // the copy
    size_t size = 0;
    // Where the real table lives in memory. Lets us understand slots that
    // hold absolute pointers instead of offsets (if the game relocates them).
    uint64_t base = 0;
    bool absolute = false;  // slots hold pointers (decided by parse_fmg)

    // Offset (within the FMG) a slot points to, or -1 if it points elsewhere.
    int64_t slot_target(int64_t slot) const;
    // The value to store in a slot so that it points at memory address `addr`.
    int64_t value_for(uint64_t addr) const { return absolute ? int64_t(addr) : int64_t(addr - base); }
    // The memory address a slot value points at.
    uint64_t address_of(int64_t value) const { return absolute ? uint64_t(value) : base + uint64_t(value); }

    // Offset slot index of an id, or -1.
    int64_t slot_of(int32_t id) const;
    // Raw value stored in a slot.
    int64_t slot_value(int64_t slot) const;
    // Byte offset (within the FMG) of slot `slot`.
    uint64_t slot_position(int64_t slot) const { return header.offsets_offset + uint64_t(slot) * 8; }
    // The string a slot points to, if it points inside this FMG.
    bool string_at(int64_t slot, u16string& out) const;
    // Calls f(id, slot) for every id of every group.
    template <class F>
    void for_each_id(F f) const {
        for (const auto& g : groups)
            for (int64_t id = g.first_id; id <= g.last_id; ++id)
                f(int32_t(id), int64_t(g.first_index) + (id - g.first_id));
    }
};

// Validates the whole FMG copy. `data` must hold `size` bytes; `base` is the
// address of the real table (0 when unknown, e.g. a file on disk).
bool parse_fmg(const uint8_t* data, size_t size, Fmg& out, std::string* why = nullptr, uint64_t base = 0);

// ------------------------------------------------------------- config -------

enum class Mode { Image, Text, Both };

struct Effect {
    std::string icon;     // icon name, e.g. "fire"
    int rating = 0;       // "great" column: 3 = super great (3 stars), 1 = great (gold star),
                          // 0 = nothing, -1 = bad (red X), -3 = very bad (3 red X)
    u16string name;       // English name (whitespace collapsed), for recognising the table
    std::string text_color;  // "text_color" column: "#RRGGBB" overrides color.<icon>; empty = none
};

// Collapses runs of whitespace to one space and trims.
u16string normalize_ws(const u16string& s);

struct Config {
    Mode mode = Mode::Both;
    int image_size = 26;
    int image_vspace = -24;
    std::string image_src = "img://SB_Spectacles_{icon}";
    std::string image_tag = "<img src='{src}' width='{size}' height='{size}' vspace='{vspace}'/>";
    std::string great_icon = "great";
    std::string bad_icon = "bad";
    std::string supergreat_icon = "supergreat";  // great = 3
    std::string superbad_icon = "superbad";      // great = -3
    std::string separator = " ";
    // raw markup around the whole new name (e.g. <textformat leading='-20'>)
    std::string wrap_before, wrap_after;
    bool color_text = true;
    std::map<std::string, std::string> colors;  // icon -> "#RRGGBB" ("none" = keep the game's colour)
    std::map<std::string, int> sizes;           // icon -> picture size (0 = no picture)
    std::map<std::string, int> vspaces;         // icon -> vertical offset
    int scan_delay_ms = 4000;
    int scan_interval_ms = 3000;
    int rescan_interval_ms = 120000;
    int max_name_length = 80;  // names FMG vs description FMG heuristic
    bool log_samples = false;
    bool log = false;  // write spectacles.log
    // Troubleshooting: text (as shown in game) to look for in memory; the log
    // then describes where and how the game stores it.
    // probe_text: texts to look for in memory (troubleshooting). Several can be
    // given separated by | or on several probe_text lines.
    std::vector<std::string> probe_texts;
};

Config default_config();
// Parses spectacles.ini text (simple "key = value" lines, ';' or '#' comments,
// [sections] are only for readability).
void parse_config(const std::string& text, Config& cfg, std::vector<std::string>* warnings = nullptr);
// Parses effects.csv text. Columns come from the header line
// (text_id,icon,great,text_color,name); without a header the old
// text_id,icon,great,name order is assumed. name must be the last column.
// Every row is kept, also those with nothing to show (see plan_patch).
std::unordered_map<int32_t, Effect> parse_effects(const std::string& text, std::vector<std::string>* warnings = nullptr);

// ---------------------------------------------------------- patching -------

// The markup put in front of an effect name. Empty if nothing to add.
std::string prefix_for(const Config& cfg, const Effect& e);
// Text appended after the name (closing tags). Empty if nothing to add.
std::string suffix_for(const Config& cfg, const Effect& e);

u16string utf8_to_utf16(const std::string& s);
std::string utf16_to_utf8(const u16string& s);

enum class FmgKind { Unknown, EffectTable, EffectNames, EffectDescriptions, TextEmbedImageNames };

struct Classification {
    FmgKind kind = FmgKind::Unknown;
    size_t matched_ids = 0;    // ids of this FMG that are in effects.csv
    size_t total_ids = 0;      // ids with a string
    size_t median_length = 0;  // of the matched strings
    size_t exact_names = 0;    // strings equal to the English name in effects.csv
    size_t already_ours = 0;   // slots already pointing at our text
    int32_t min_id = 0, max_id = 0;
};

// Effect tables come in pairs with the same ids: names and descriptions.
// Turns every EffectTable into EffectNames or EffectDescriptions:
//  * mostly equal to the English names            -> names
//  * already patched by us                         -> names
//  * a table with overlapping ids has longer text  -> names (and that one is descriptions)
//  * alone: median length <= max_name_length       -> names
void decide_kinds(std::vector<Classification>& tables, const Config& cfg);

// Decides what an FMG is. `already_ours(slot_value)` tells whether a slot
// already points to text this mod wrote (those count as matched names).
// sparse = false: an effect table (nearly every id of the FMG is in `effects`).
// sparse = true:  a table that contains most (>= 65%) of `effects`, among
//                 any number of other ids (used for Dormant Powers).
template <class Ours>
Classification classify_fmg(const Fmg& fmg, const std::unordered_map<int32_t, Effect>& effects,
                            const Config& cfg, Ours already_ours, bool sparse = false);

struct PatchItem {
    int32_t id;
    int64_t slot;
    u16string text;  // full replacement string (without terminator)
};

// Builds the replacement strings for an effect-name FMG. Slots that already
// point to our own text are skipped.
template <class Ours>
std::vector<PatchItem> plan_patch(const Fmg& fmg, const std::unordered_map<int32_t, Effect>& effects,
                                  const Config& cfg, Ours already_ours);

// ----------------------------------------------------------- inline -------

template <class Ours>
Classification classify_fmg(const Fmg& fmg, const std::unordered_map<int32_t, Effect>& effects,
                            const Config& cfg, Ours already_ours, bool sparse) {
    (void)cfg;
    Classification c;
    std::vector<size_t> lengths;
    size_t kg = 0;
    bool first = true;
    fmg.for_each_id([&](int32_t id, int64_t slot) {
        int64_t v = fmg.slot_value(slot);
        if (v == 0) return;
        if (first) { c.min_id = id; first = false; }
        c.max_id = id;
        c.total_ids++;
        bool ours = already_ours(v);
        if (ours) c.already_ours++;
        u16string s;
        bool have = !ours && fmg.string_at(slot, s);
        if (have && s.size() >= 3 && s[0] == u'K' && s[1] == u'G' && s[2] == u'_') kg++;
        auto it = effects.find(id);
        if (it != effects.end()) {
            c.matched_ids++;
            if (have) {
                lengths.push_back(s.size());
                if (!it->second.name.empty() && normalize_ws(s) == it->second.name) c.exact_names++;
            }
        }
    });
    if (c.total_ids >= 20 && kg * 2 >= c.total_ids) {
        c.kind = FmgKind::TextEmbedImageNames;
        return c;
    }
    if (sparse) {
        // must hold most of the list (>= 65%), and the list must be meaningful.
        // In game the Dormant Power table holds 42 of 59 powers.csv ids (71%),
        // because some ids from Paramdex are not the ones the game uses.
        if (effects.size() < 10 || c.matched_ids * 100 < effects.size() * 65) return c;
    } else {
        if (c.total_ids < 10) return c;
        // Effect tables: nearly every id is one of ours.
        if (c.matched_ids * 10 < c.total_ids * 9) return c;
    }
    if (!lengths.empty()) {
        std::vector<size_t> sorted = lengths;
        std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 2, sorted.end());
        c.median_length = sorted[sorted.size() / 2];
    }
    c.kind = FmgKind::EffectTable;
    return c;
}

template <class Ours>
std::vector<PatchItem> plan_patch(const Fmg& fmg, const std::unordered_map<int32_t, Effect>& effects,
                                  const Config& cfg, Ours already_ours) {
    std::vector<PatchItem> out;
    fmg.for_each_id([&](int32_t id, int64_t slot) {
        auto it = effects.find(id);
        if (it == effects.end()) return;
        int64_t v = fmg.slot_value(slot);
        if (v == 0 || already_ours(v)) return;
        u16string original;
        if (!fmg.string_at(slot, original)) return;
        std::string pre = prefix_for(cfg, it->second);
        std::string suf = suffix_for(cfg, it->second);
        if (pre.empty() && suf.empty()) return;
        PatchItem p;
        p.id = id;
        p.slot = slot;
        p.text = utf8_to_utf16(cfg.wrap_before + pre) + original + utf8_to_utf16(suf + cfg.wrap_after);
        out.push_back(std::move(p));
    });
    return out;
}

}  // namespace spectacles
