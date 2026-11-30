#include "core.hpp"

#include <cstring>
#include <sstream>

namespace spectacles {

namespace {

uint32_t rd32(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
}
uint64_t rd64(const uint8_t* p) {
    uint64_t v;
    std::memcpy(&v, p, 8);
    return v;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
    return s.substr(a, b - a);
}

std::string lower(std::string s) {
    for (auto& c : s)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

std::string replace_all(std::string s, const std::string& from, const std::string& to) {
    if (from.empty()) return s;
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
    return s;
}

}  // namespace

// ---------------------------------------------------------------- FMG -------

const char* const kRejectNames[kRejectCount] = {
    "ok", "too short", "magic", "unicode flag", "bytes 9-11", "0xFF marker", "zero at 0x20",
    "group count", "string count", "offsets position", "too big", "size too small",
};

int fmg_header_reject(const uint8_t* p, size_t avail, uint64_t base) {
    if (avail < kFmgHeaderSize) return 1;
    // 00 | big endian 00 | version 02 | 00
    if (p[0] != 0 || p[1] != 0 || p[2] != 2 || p[3] != 0) return 2;
    // unicode 01, then three zero bytes
    if (p[8] != 1) return 3;
    if (p[9] != 0 || p[10] != 0 || p[11] != 0) return 4;
    if (rd32(p + 0x14) != 0xFF) return 5;
    if (rd64(p + 0x20) != 0) return 6;
    uint32_t file_size = rd32(p + 4), groups = rd32(p + 0x0C), strings = rd32(p + 0x10);
    uint64_t offsets = rd64(p + 0x18);
    if (groups == 0 || groups > 1000000) return 7;
    if (strings == 0 || strings > 4000000) return 8;
    const uint64_t expected = kFmgHeaderSize + uint64_t(groups) * 16;
    if (offsets != expected && !(base && offsets == base + expected)) return 9;
    if (file_size > kMaxFmgSize) return 10;
    if (uint64_t(file_size) < expected + uint64_t(strings) * 8) return 11;
    return 0;
}

bool parse_fmg_header(const uint8_t* p, size_t avail, FmgHeader& out, uint64_t base) {
    if (fmg_header_reject(p, avail, base) != 0) return false;
    FmgHeader h;
    h.file_size = rd32(p + 4);
    h.group_count = rd32(p + 0x0C);
    h.string_count = rd32(p + 0x10);
    h.offsets_offset = kFmgHeaderSize + uint64_t(h.group_count) * 16;
    h.relocated = rd64(p + 0x18) != h.offsets_offset;
    out = h;
    return true;
}

bool parse_fmg(const uint8_t* data, size_t size, Fmg& out, std::string* why, uint64_t base) {
    auto fail = [&](const char* msg) {
        if (why) *why = msg;
        return false;
    };
    FmgHeader h;
    if (!parse_fmg_header(data, size, h, base)) return fail("bad header");
    if (size < h.file_size) return fail("truncated");
    Fmg f;
    f.header = h;
    f.data = data;
    f.size = h.file_size;
    f.groups.reserve(h.group_count);
    int64_t expected_index = 0;
    int64_t prev_last = INT64_MIN;
    for (uint32_t i = 0; i < h.group_count; i++) {
        const uint8_t* g = data + kFmgHeaderSize + size_t(i) * 16;
        FmgGroup grp;
        grp.first_index = int32_t(rd32(g));
        grp.first_id = int32_t(rd32(g + 4));
        grp.last_id = int32_t(rd32(g + 8));
        if (grp.last_id < grp.first_id) return fail("group ids reversed");
        if (int64_t(grp.first_id) <= prev_last) return fail("group ids not ascending");
        if (grp.first_index != expected_index) return fail("group index mismatch");
        expected_index += int64_t(grp.last_id) - grp.first_id + 1;
        prev_last = grp.last_id;
        f.groups.push_back(grp);
    }
    if (expected_index != int64_t(h.string_count)) return fail("string count mismatch");
    f.base = base;
    // Offsets or pointers? Count which reading makes sense for the slots.
    size_t rel = 0, abs = 0;
    for (uint32_t i = 0; i < h.string_count; i++) {
        uint64_t v = rd64(data + h.offsets_offset + uint64_t(i) * 8);
        if (v == 0) continue;
        if (v >= h.offsets_offset && v < h.file_size) rel++;
        else if (base && v >= base + h.offsets_offset && v < base + h.file_size) abs++;
    }
    f.absolute = abs > rel;
    out = std::move(f);
    return true;
}

int64_t Fmg::slot_of(int32_t id) const {
    // binary search over groups
    size_t lo = 0, hi = groups.size();
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        const auto& g = groups[mid];
        if (id < g.first_id)
            hi = mid;
        else if (id > g.last_id)
            lo = mid + 1;
        else
            return int64_t(g.first_index) + (int64_t(id) - g.first_id);
    }
    return -1;
}

int64_t Fmg::slot_value(int64_t slot) const {
    if (slot < 0 || slot >= int64_t(header.string_count)) return 0;
    return int64_t(rd64(data + slot_position(slot)));
}

int64_t Fmg::slot_target(int64_t slot) const {
    int64_t v = slot_value(slot);
    if (v == 0) return -1;
    uint64_t off = absolute ? uint64_t(v) - base : uint64_t(v);
    if (off >= size) return -1;
    return int64_t(off);
}

bool Fmg::string_at(int64_t slot, u16string& out) const {
    int64_t off = slot_target(slot);
    if (off <= 0) return false;
    out.clear();
    for (uint64_t p = uint64_t(off); p + 1 < size; p += 2) {
        char16_t c = char16_t(data[p] | (data[p + 1] << 8));
        if (c == 0) return true;
        out.push_back(c);
        if (out.size() > 100000) return false;
    }
    return false;  // no terminator
}

// ------------------------------------------------------------- config -------

Config default_config() {
    Config c;
    c.colors = {
        {"fire", "#FF7A2E"},   {"lightning", "#FFE14D"}, {"frost", "#8FD8FF"}, {"holy", "#FFD36B"},
        {"magic", "#7FA8FF"},  {"poison", "#7BE36B"},    {"rot", "#FF6F9A"},   {"blood", "#FF4B4B"},
        {"sleep", "#C2A2FF"},  {"madness", "#FFB13B"},   {"death", "#D8D8E0"}, {"ghost", "#DCE6FF"},
        {"heart", "#FF6B8A"},  {"fp", "#6FB2FF"},        {"stamina", "#8CF0A0"}, {"sparkle", "#E9A6FF"},
        {"wand", "#D9A6FF"},   {"bow", "#FF9C7A"},       {"hide", "#C8C8D8"},  {"coin", "#FFD24A"},
        {"shield", "#8FB8FF"}, {"muscle", "#E0E0E8"},    {"sword", "#F0F0F8"}, {"gift", "#FF8FB0"},
        {"bad", "#FF3030"},    {"great", "#FFD000"},
        {"superbad", "#FF3030"}, {"supergreat", "#FFD000"},
    };
    return c;
}

void parse_config(const std::string& text, Config& cfg, std::vector<std::string>* warnings) {
    std::istringstream in(text);
    std::string line;
    int lineno = 0;
    while (std::getline(in, line)) {
        lineno++;
        std::string t = trim(line);
        if (t.empty() || t[0] == ';' || t[0] == '#' || t[0] == '[') continue;
        size_t eq = t.find('=');
        if (eq == std::string::npos) {
            if (warnings) warnings->push_back("line " + std::to_string(lineno) + ": no '='");
            continue;
        }
        std::string key = lower(trim(t.substr(0, eq)));
        std::string val = trim(t.substr(eq + 1));
        auto as_int = [&](int& dst) {
            try {
                dst = std::stoi(val);
            } catch (...) {
                if (warnings) warnings->push_back("line " + std::to_string(lineno) + ": not a number");
            }
        };
        auto as_bool = [&](bool& dst) {
            std::string v = lower(val);
            dst = (v == "1" || v == "true" || v == "yes" || v == "on");
        };
        if (key == "mode") {
            std::string v = lower(val);
            if (v == "image") cfg.mode = Mode::Image;
            else if (v == "text") cfg.mode = Mode::Text;
            else if (v == "both") cfg.mode = Mode::Both;
            else if (warnings) warnings->push_back("line " + std::to_string(lineno) + ": mode must be image, text or both");
        } else if (key == "image_size") as_int(cfg.image_size);
        else if (key == "image_vspace") as_int(cfg.image_vspace);
        else if (key == "image_src") cfg.image_src = val;
        else if (key == "image_tag") cfg.image_tag = val;
        else if (key == "great_icon") cfg.great_icon = val;
        else if (key == "bad_icon") cfg.bad_icon = val;
        else if (key == "supergreat_icon") cfg.supergreat_icon = val;
        else if (key == "superbad_icon") cfg.superbad_icon = val;
        else if (key == "wrap_before") cfg.wrap_before = val;
        else if (key == "wrap_after") cfg.wrap_after = val;
        else if (key == "separator") cfg.separator = replace_all(val, "{space}", " ");
        else if (key == "color_text") as_bool(cfg.color_text);
        else if (key == "scan_delay_ms") as_int(cfg.scan_delay_ms);
        else if (key == "scan_interval_ms") as_int(cfg.scan_interval_ms);
        else if (key == "rescan_interval_ms") as_int(cfg.rescan_interval_ms);
        else if (key == "max_name_length") as_int(cfg.max_name_length);
        else if (key == "log_samples") as_bool(cfg.log_samples);
        else if (key == "log") as_bool(cfg.log);
        else if (key == "probe_text") {
            // "a | b | c" and repeated probe_text lines both add texts
            std::string all = val + "|";
            size_t p0 = 0, bar;
            while ((bar = all.find('|', p0)) != std::string::npos) {
                std::string one = trim(all.substr(p0, bar - p0));
                if (!one.empty()) cfg.probe_texts.push_back(one);
                p0 = bar + 1;
            }
        }
        else if (key.rfind("color.", 0) == 0) cfg.colors[key.substr(6)] = val;
        else if (key.rfind("size.", 0) == 0) { int v = 0; as_int(v); cfg.sizes[key.substr(5)] = v; }
        else if (key.rfind("vspace.", 0) == 0) { int v = 0; as_int(v); cfg.vspaces[key.substr(7)] = v; }
        else if (warnings) warnings->push_back("line " + std::to_string(lineno) + ": unknown key '" + key + "'");
    }
}

namespace {

std::string unquote(const std::string& v) {
    if (v.size() >= 2 && v.front() == '"' && v.back() == '"')
        return replace_all(v.substr(1, v.size() - 2), "\"\"", "\"");
    return v;
}

// "#RRGGBB" / "RRGGBB" -> "#RRGGBB"; "", "none" -> "" (no colour). Others are kept as typed.
std::string normalize_color(const std::string& v) {
    std::string t = trim(v);
    std::string l = lower(t);
    if (l.empty() || l == "none") return "";
    if (t.size() == 6 && t.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos) return "#" + t;
    return t;
}

}  // namespace

std::unordered_map<int32_t, Effect> parse_effects(const std::string& text, std::vector<std::string>* warnings) {
    std::unordered_map<int32_t, Effect> out;
    std::istringstream in(text);
    std::string line;
    int lineno = 0;
    std::vector<std::string> cols = {"text_id", "icon", "great", "name"};
    auto warn = [&](const std::string& m) {
        if (warnings) warnings->push_back("effects.csv line " + std::to_string(lineno) + ": " + m);
    };
    while (std::getline(in, line)) {
        lineno++;
        std::string t = trim(line);
        if (t.empty() || t[0] == '#') continue;
        // split into cols.size() fields; the last one (name) keeps any commas
        std::vector<std::string> f;
        size_t pos = 0;
        while (f.size() + 1 < cols.size()) {
            size_t c = t.find(',', pos);
            if (c == std::string::npos) break;
            f.push_back(trim(t.substr(pos, c - pos)));
            pos = c + 1;
        }
        f.push_back(trim(t.substr(pos)));
        if (lower(f[0]) == "text_id") {  // header: take the column order from it
            std::vector<std::string> h;
            std::string all = t + ",";
            size_t p = 0, c;
            while ((c = all.find(',', p)) != std::string::npos) {
                h.push_back(lower(trim(all.substr(p, c - p))));
                p = c + 1;
            }
            if (h.back() != "name") warn("name should be the last column");
            cols = h;
            continue;
        }
        if (f.size() < 2) continue;
        auto field = [&](const char* name) -> std::string {
            for (size_t i = 0; i < cols.size() && i < f.size(); i++)
                if (cols[i] == name) return unquote(f[i]);
            return "";
        };
        int32_t id;
        try {
            std::string id_s = field("text_id");
            size_t used = 0;
            long long v = std::stoll(id_s, &used);
            if (used != id_s.size()) throw 1;
            id = int32_t(v);
        } catch (...) {
            warn("bad id");
            continue;
        }
        Effect e;
        std::string icon = lower(field("icon"));
        e.icon = icon.empty() ? "none" : icon;
        std::string g = field("great");
        if (g == "1" || g == "+1") e.rating = 1;
        else if (g == "3" || g == "+3") e.rating = 3;
        else if (g == "-1") e.rating = -1;
        else if (g == "-3") e.rating = -3;
        else if (!g.empty() && g != "0") warn("great must be -3, -1, 0, 1 or 3");
        e.text_color = normalize_color(field("text_color"));
        e.name = normalize_ws(utf8_to_utf16(field("name")));
        // Rows with nothing to show (icon none, great 0, no text_color) are kept:
        // they add no markup (plan_patch skips them) but still count when
        // recognising the effect tables, which needs ~all of a table's ids.
        out[id] = e;
    }
    return out;
}

// ---------------------------------------------------------- patching -------

u16string normalize_ws(const u16string& s) {
    u16string out;
    bool space = false;
    for (char16_t c : s) {
        bool ws = c == u' ' || c == u'\n' || c == u'\r' || c == u'\t' || c == 0x3000 || c == 0x200B;
        if (ws) {
            space = !out.empty();
            continue;
        }
        if (space) out.push_back(u' ');
        space = false;
        out.push_back(c);
    }
    return out;
}

void decide_kinds(std::vector<Classification>& tables, const Config& cfg) {
    auto overlaps = [](const Classification& a, const Classification& b) {
        return a.min_id <= b.max_id && b.min_id <= a.max_id;
    };
    for (size_t i = 0; i < tables.size(); i++) {
        Classification& t = tables[i];
        if (t.kind != FmgKind::EffectTable) continue;
        size_t readable = t.matched_ids - t.already_ours;
        if (t.already_ours * 2 >= t.matched_ids || (readable && t.exact_names * 2 >= readable)) {
            t.kind = FmgKind::EffectNames;
            continue;
        }
        bool longer_partner = false, shorter_partner = false;
        for (size_t j = 0; j < tables.size(); j++) {
            if (j == i) continue;
            const Classification& o = tables[j];
            if (o.kind != FmgKind::EffectTable && o.kind != FmgKind::EffectNames &&
                o.kind != FmgKind::EffectDescriptions)
                continue;
            if (!overlaps(t, o)) continue;
            bool o_is_names = o.already_ours * 2 >= o.matched_ids ||
                              (o.matched_ids > o.already_ours && o.exact_names * 2 >= o.matched_ids - o.already_ours);
            if (o_is_names || o.median_length < t.median_length) shorter_partner = true;
            else if (o.median_length > t.median_length) longer_partner = true;
        }
        if (shorter_partner) t.kind = FmgKind::EffectDescriptions;
        else if (longer_partner) t.kind = FmgKind::EffectNames;
        else t.kind = t.median_length <= size_t(cfg.max_name_length) ? FmgKind::EffectNames
                                                                     : FmgKind::EffectDescriptions;
    }
}

namespace {

std::string image_markup(const Config& cfg, const std::string& icon) {
    auto si = cfg.sizes.find(icon);
    int size = si == cfg.sizes.end() ? cfg.image_size : si->second;
    auto vi = cfg.vspaces.find(icon);
    int vspace = vi == cfg.vspaces.end() ? cfg.image_vspace : vi->second;
    if (size <= 0) return "";
    std::string src = replace_all(cfg.image_src, "{icon}", icon);
    std::string tag = cfg.image_tag;
    tag = replace_all(tag, "{src}", src);
    tag = replace_all(tag, "{icon}", icon);
    tag = replace_all(tag, "{size}", std::to_string(size));
    tag = replace_all(tag, "{vspace}", std::to_string(vspace));
    return tag;
}

std::string color_of(const Config& cfg, const std::string& icon) {
    auto it = cfg.colors.find(icon);
    return it == cfg.colors.end() ? std::string() : normalize_color(it->second);
}

// The colour for the effect's name: the CSV's text_color, else color.<icon>.
// Empty = leave the game's colour.
std::string text_color_for(const Config& cfg, const Effect& e) {
    bool text = cfg.mode == Mode::Text || cfg.mode == Mode::Both;
    if (!text || !cfg.color_text) return "";
    if (!e.text_color.empty()) return e.text_color;
    return e.icon == "none" ? std::string() : color_of(cfg, e.icon);
}

}  // namespace

// The marker picture for the "great" column (empty for 0).
std::string rating_icon(const Config& cfg, int rating) {
    switch (rating) {
        case 3: return cfg.supergreat_icon;
        case 1: return cfg.great_icon;
        case -1: return cfg.bad_icon;
        case -3: return cfg.superbad_icon;
        default: return "";
    }
}

std::string prefix_for(const Config& cfg, const Effect& e) {
    std::string out;
    bool images = cfg.mode == Mode::Image || cfg.mode == Mode::Both;
    std::string marker = rating_icon(cfg, e.rating);
    // an effect whose own picture is the red X / gold star gets only the marker
    // (no "bad" picture next to the red X, no single star next to three stars)
    bool own_is_marker = e.rating < 0 ? (e.icon == cfg.bad_icon || e.icon == cfg.superbad_icon)
                       : e.rating > 0 ? (e.icon == cfg.great_icon || e.icon == cfg.supergreat_icon)
                                      : false;
    bool has_icon = e.icon != "none" && !own_is_marker;
    if (images) {
        if (has_icon) out += image_markup(cfg, e.icon);
        if (!marker.empty()) out += image_markup(cfg, marker);
    } else if (!marker.empty()) {
        // text only: stars / X made of text
        std::string mark = e.rating > 0 ? std::string(size_t(e.rating), '*') : std::string(size_t(-e.rating), 'X');
        std::string col = color_of(cfg, marker);
        out += col.empty() ? mark : "<font color='" + col + "'>" + mark + "</font>";
    }
    if (!out.empty()) out += cfg.separator;
    std::string col = text_color_for(cfg, e);
    if (!col.empty()) out += "<font color='" + col + "'>";
    return out;
}

std::string suffix_for(const Config& cfg, const Effect& e) {
    return text_color_for(cfg, e).empty() ? std::string() : std::string("</font>");
}

u16string utf8_to_utf16(const std::string& s) {
    u16string out;
    size_t i = 0;
    while (i < s.size()) {
        uint32_t c = uint8_t(s[i]);
        size_t extra = 0;
        if (c >= 0xF0) { c &= 0x07; extra = 3; }
        else if (c >= 0xE0) { c &= 0x0F; extra = 2; }
        else if (c >= 0xC0) { c &= 0x1F; extra = 1; }
        i++;
        for (size_t k = 0; k < extra && i < s.size(); k++, i++) c = (c << 6) | (uint8_t(s[i]) & 0x3F);
        if (c >= 0x10000) {
            c -= 0x10000;
            out.push_back(char16_t(0xD800 + (c >> 10)));
            out.push_back(char16_t(0xDC00 + (c & 0x3FF)));
        } else {
            out.push_back(char16_t(c));
        }
    }
    return out;
}

std::string utf16_to_utf8(const u16string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        uint32_t c = s[i];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < s.size()) {
            c = 0x10000 + ((c - 0xD800) << 10) + (s[i + 1] - 0xDC00);
            i++;
        }
        if (c < 0x80) out.push_back(char(c));
        else if (c < 0x800) { out.push_back(char(0xC0 | (c >> 6))); out.push_back(char(0x80 | (c & 0x3F))); }
        else if (c < 0x10000) {
            out.push_back(char(0xE0 | (c >> 12)));
            out.push_back(char(0x80 | ((c >> 6) & 0x3F)));
            out.push_back(char(0x80 | (c & 0x3F)));
        } else {
            out.push_back(char(0xF0 | (c >> 18)));
            out.push_back(char(0x80 | ((c >> 12) & 0x3F)));
            out.push_back(char(0x80 | ((c >> 6) & 0x3F)));
            out.push_back(char(0x80 | (c & 0x3F)));
        }
    }
    return out;
}

}  // namespace spectacles
