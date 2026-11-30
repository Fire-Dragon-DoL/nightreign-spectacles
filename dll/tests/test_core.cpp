// Unit tests for the platform independent core. Run: make test
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#include "../src/core.hpp"
#include "fmg_test_util.hpp"

using namespace spectacles;
using namespace testutil;

static int failures = 0;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                   \
        }                                                                 \
    } while (0)

static std::string read_text(const char* path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// The colours that were the defaults before 1.6.0 (now names keep the game's
// colour unless spectacles.ini or the csv sets one); most tests use them.
static spectacles::Config colored_config() {
    spectacles::Config c = spectacles::default_config();
    spectacles::parse_config(
        "color.fire = #FF7A2E\ncolor.heart = #FF6B8A\ncolor.fp = #6FB2FF\ncolor.stamina = #8CF0A0\n"
        "color.bad = #FF3030\ncolor.great = #FFD000\ncolor.superbad = #FF3030\ncolor.supergreat = #FFD000\n"
        "color.sword = #F0F0F8\ncolor.shield = #8FB8FF\n",
        c);
    return c;
}

int main(int argc, char** argv) {
    // ---- header / parse
    std::map<int32_t, std::u16string> names = {
        {310000, u"Increased Maximum HP"}, {310100, u"Increased Maximum FP"},
        {320200, u"Improved Fire Attack Power"}, {320201, u"Impaired Physical Damage Negation"},
        {7000000, u"Vigor +1"}, {7000001, u"Vigor +2"}, {7000002, u""},
        {8000000, u"Some effect\nwith two lines"},
    };
    for (int i = 0; i < 20; i++) names[9000000 + i] = u"Filler effect";
    auto bytes = make_fmg(names);
    FmgHeader h;
    CHECK(parse_fmg_header(bytes.data(), bytes.size(), h));
    CHECK(h.group_count == 6);
    Fmg fmg;
    std::string why;
    CHECK(parse_fmg(bytes.data(), bytes.size(), fmg, &why));
    CHECK(fmg.slot_of(320201) >= 0);
    CHECK(fmg.slot_of(320202) == -1);
    std::u16string s;
    CHECK(fmg.string_at(fmg.slot_of(320200), s) && s == u"Improved Fire Attack Power");
    CHECK(!fmg.string_at(fmg.slot_of(7000002), s));  // null entry

    // corrupt variants are refused
    {
        auto b = bytes;
        b[2] = 1;
        CHECK(!parse_fmg_header(b.data(), b.size(), h));
        b = bytes;
        uint32_t bad = 5;
        std::memcpy(&b[0x28], &bad, 4);  // first group index must be 0
        Fmg f2;
        CHECK(!parse_fmg(b.data(), b.size(), f2));
    }

    // ---- effects + config
    std::string csv =
        "# comment\n"
        "text_id,icon,great,name\n"
        "310000,heart,1,Increased Maximum HP\n"
        "310100,fp,0,Increased Maximum FP\n"
        "320200,fire,1,\"Improved Fire Attack Power, with comma\"\n"
        "320201,bad,0,Impaired Physical Damage Negation\n"
        "7000000,heart,1,Vigor +1\n"
        "7000001,heart,1,Vigor +2\n"
        "7000002,heart,0,\n"
        "8000000,none,0,nothing\n";
    for (int i = 0; i < 20; i++) csv += std::to_string(9000000 + i) + ",sword,0,Filler\n";
    std::vector<std::string> warn;
    auto effects = parse_effects(csv, &warn);
    CHECK(warn.empty());
    CHECK(effects.size() == 28 && effects[8000000].icon == "none");  // the "none" row is kept (adds nothing)
    CHECK(effects[320200].icon == "fire" && effects[320200].rating == 1);
    CHECK(effects[320200].name == u"Improved Fire Attack Power, with comma");
    CHECK(effects[310100].rating == 0 && effects[310100].text_color.empty());

    Config cfg = colored_config();
    parse_config("[general]\nmode = both\nimage_size = 48\ncolor.fire = #123456\nbogus = 1\n", cfg, &warn);
    CHECK(cfg.image_size == 48);
    CHECK(cfg.colors["fire"] == "#123456");
    {
        Config q = colored_config();
        CHECK(!q.log);  // off by default
        parse_config("log = 1\r\ncolor.Dragon = #FF3030\r\n", q);
        CHECK(q.log);
        CHECK(q.colors["dragon"] == "#FF3030");  // own icon names work, case-insensitive
        // per-icon picture size / offset; size 0 = colour only
        parse_config("mode = both\nsize.bad = 24\nvspace.bad = -8\nsize.great = 0\n", q);
        Effect bad{"bad", 0, {}, {}};
        CHECK(prefix_for(q, bad) == "<img src='img://SB_Spectacles_bad' width='24' height='24' vspace='-8'/> <font color='#FF3030'>");
        parse_config("size.bad = 0\n", q);
        CHECK(prefix_for(q, bad) == "<font color='#FF3030'>");
        {
            Config w = colored_config();
            parse_config("wrap_before = <textformat leading='-20'>\nwrap_after = </textformat>\n", w);
            Fmg f2;
            CHECK(parse_fmg(bytes.data(), bytes.size(), f2));
            auto plan = plan_patch(f2, effects, w, [](int64_t) { return false; });
            CHECK(!plan.empty());
            std::string t = utf16_to_utf8(plan[0].text);
            CHECK(t.rfind("<textformat leading='-20'><img", 0) == 0);
            CHECK(t.size() > 13 && t.compare(t.size() - 13, 13, "</textformat>") == 0);
        }
        Effect star{"heart", 1, {}, {}};
        CHECK(prefix_for(q, star).find("SB_Spectacles_great") == std::string::npos);
    }
    CHECK(warn.size() == 1);

    // ---- great = -1 / 0 / 1, text_color column, color.<icon> = none
    {
        std::vector<std::string> w;
        auto e = parse_effects(
            "text_id,icon,great,text_color,name\n"
            "1,fire,-1,none,Fire but bad\n"
            "2,heart,1,#00FF00,Green heart, with comma\n"
            "3,none,0,FF00FF,Only a colour\n"
            "4,bad,-1,,Already the red X\n"
            "5,none,0,none,dropped\n"
            "6,sword,2,,odd great\n"
            "8,fire,3,none,Super fire\n"
            "9,heart,-3,none,Very bad heart\n"
            "10,bad,-3,none,Bad icon, very bad\n",
            &w);
        CHECK(w.size() == 1);  // great = 2
        CHECK(e.size() == 9 && e.count(5));  // kept for table recognition...
        CHECK(prefix_for(colored_config(), e[5]).empty() && suffix_for(colored_config(), e[5]).empty());  // ...but adds nothing
        CHECK(e[8].rating == 3 && e[9].rating == -3);
        CHECK(e[1].rating == -1 && e[1].text_color.empty());
        CHECK(e[2].rating == 1 && e[2].text_color == "#00FF00" && e[2].name == u"Green heart, with comma");
        CHECK(e[3].icon == "none" && e[3].text_color == "#FF00FF");
        CHECK(e[6].rating == 0);
        Config b = colored_config();
        // bad: own picture, then the red X; name keeps the icon's colour
        CHECK(prefix_for(b, e[1]) == "<img src='img://SB_Spectacles_fire' width='26' height='26' vspace='-24'/>"
                                     "<img src='img://SB_Spectacles_bad' width='26' height='26' vspace='-24'/> "
                                     "<font color='#FF7A2E'>");
        // the red X is not shown twice
        CHECK(prefix_for(b, e[4]) == "<img src='img://SB_Spectacles_bad' width='26' height='26' vspace='-24'/> "
                                     "<font color='#FF3030'>");
        // 3 = three stars, -3 = three red X (instead of the single bad picture)
        CHECK(prefix_for(b, e[8]) == "<img src='img://SB_Spectacles_fire' width='26' height='26' vspace='-24'/>"
                                     "<img src='img://SB_Spectacles_supergreat' width='26' height='26' vspace='-24'/> "
                                     "<font color='#FF7A2E'>");
        CHECK(prefix_for(b, e[9]).find("SB_Spectacles_superbad") != std::string::npos);
        CHECK(prefix_for(b, e[10]) == "<img src='img://SB_Spectacles_superbad' width='26' height='26' vspace='-24'/> "
                                      "<font color='#FF3030'>");
        // text_color overrides color.<icon>
        CHECK(prefix_for(b, e[2]).find("<font color='#00FF00'>") != std::string::npos);
        CHECK(prefix_for(b, e[3]) == "<font color='#FF00FF'>" && suffix_for(b, e[3]) == "</font>");
        // color.<icon> = none: the game's own colour
        Config n = colored_config();
        parse_config("color.fire = none\n", n);
        CHECK(prefix_for(n, e[1]).find("<font") == std::string::npos && suffix_for(n, e[1]).empty());
        CHECK(prefix_for(n, Effect{"fire", 0, {}, "#123456"}).find("<font color='#123456'>") != std::string::npos);
        // text-only mode: X made of text for bad ones
        Config t = colored_config();
        parse_config("mode = text\n", t);
        CHECK(prefix_for(t, e[1]) == "<font color='#FF3030'>X</font> <font color='#FF7A2E'>");
        CHECK(prefix_for(t, e[8]) == "<font color='#FFD000'>***</font> <font color='#FF7A2E'>");
        CHECK(prefix_for(t, e[9]).rfind("<font color='#FF3030'>XXX</font> ", 0) == 0);
        // color_text = 0 turns every colour off, text_color included
        parse_config("color_text = 0\n", t);
        CHECK(suffix_for(t, e[2]).empty());
        // old files without text_color (and without a header) still load
        auto old = parse_effects("7,heart,1,Old style, with comma\n");
        CHECK(old[7].rating == 1 && old[7].name == u"Old style, with comma" && old[7].text_color.empty());
    }

    // ---- classification
    auto never = [](int64_t) { return false; };
    Classification c = classify_fmg(fmg, effects, cfg, never);
    CHECK(c.kind == FmgKind::EffectTable);
    CHECK(c.exact_names == 5);
    {
        std::vector<Classification> v = {c};
        decide_kinds(v, cfg);
        CHECK(v[0].kind == FmgKind::EffectNames);
    }

    // descriptions: same ids, long strings
    std::map<int32_t, std::u16string> desc;
    for (auto& kv : names)
        if (!kv.second.empty())
            desc[kv.first] = kv.second + u" raises something a lot when you do the thing for a long time.";
    auto dbytes = make_fmg(desc);
    Fmg dfmg;
    CHECK(parse_fmg(dbytes.data(), dbytes.size(), dfmg));
    {
        // names and descriptions found together: the shorter one is the names,
        // whatever the language (simulate non-English: no exact name matches)
        Classification dn = classify_fmg(dfmg, effects, cfg, never);
        CHECK(dn.kind == FmgKind::EffectTable);
        Classification nn = c;
        nn.exact_names = 0;
        std::vector<Classification> v = {dn, nn};
        decide_kinds(v, cfg);
        CHECK(v[0].kind == FmgKind::EffectDescriptions);
        CHECK(v[1].kind == FmgKind::EffectNames);
        // English: exact names win even if lengths were confusing
        Classification en = c;
        en.median_length = 500;
        en.exact_names = 20;
        v = {dn, en};
        decide_kinds(v, cfg);
        CHECK(v[1].kind == FmgKind::EffectNames);
        CHECK(v[0].kind == FmgKind::EffectDescriptions);
    }

    // an unrelated table is left alone
    std::map<int32_t, std::u16string> other;
    for (int i = 0; i < 50; i++) other[100 + i] = u"Weapon name";
    auto obytes = make_fmg(other);
    Fmg ofmg;
    CHECK(parse_fmg(obytes.data(), obytes.size(), ofmg));
    CHECK(classify_fmg(ofmg, effects, cfg, never).kind == FmgKind::Unknown);

    // key icon image name table is recognised (for the log)
    std::map<int32_t, std::u16string> kg;
    for (int i = 0; i < 30; i++) kg[2000 + i] = u"KG_Key_A";
    auto kbytes = make_fmg(kg);
    Fmg kfmg;
    CHECK(parse_fmg(kbytes.data(), kbytes.size(), kfmg));
    CHECK(classify_fmg(kfmg, effects, cfg, never).kind == FmgKind::TextEmbedImageNames);

    // ---- markup
    {
        Config img = cfg;
        img.mode = Mode::Image;
        std::string pre = prefix_for(img, effects[320200]);
        CHECK(pre == "<img src='img://SB_Spectacles_fire' width='48' height='48' vspace='-24'/>"
                     "<img src='img://SB_Spectacles_great' width='48' height='48' vspace='-24'/> ");
        CHECK(suffix_for(img, effects[320200]).empty());
        Config txt = cfg;
        txt.mode = Mode::Text;
        CHECK(prefix_for(txt, effects[310100]) == "<font color='#6FB2FF'>");
        CHECK(suffix_for(txt, effects[310100]) == "</font>");
        CHECK(prefix_for(txt, effects[310000]) == "<font color='#FFD000'>*</font> <font color='#FF6B8A'>");
    }

    // ---- patch end to end, the way main_win.cpp does it
    {
        std::vector<uint8_t> mem = bytes;
        size_t fmg_size = mem.size();
        mem.resize(fmg_size + 64 * 1024, 0);  // room for "our" strings after the FMG
        size_t arena = fmg_size + 16;
        auto ours = [&](int64_t v) { return v >= int64_t(fmg_size); };
        Fmg live;
        CHECK(parse_fmg(mem.data(), fmg_size, live));
        auto plan = plan_patch(live, effects, cfg, ours);
        CHECK(plan.size() == 26);  // 27 effects, minus the null entry
        for (auto& p : plan) {
            size_t at = arena;
            for (char16_t ch : p.text) {
                mem[arena++] = uint8_t(ch & 0xFF);
                mem[arena++] = uint8_t(ch >> 8);
            }
            mem[arena++] = 0;
            mem[arena++] = 0;
            int64_t v = int64_t(at);
            std::memcpy(&mem[live.slot_position(p.slot)], &v, 8);
        }
        std::u16string fire = game_lookup(mem.data(), 320200);
        CHECK(fire.find(u"SB_Spectacles_fire") != std::u16string::npos);
        CHECK(fire.find(u"SB_Spectacles_great") != std::u16string::npos);
        CHECK(fire.find(u"Improved Fire Attack Power</font>") != std::u16string::npos);
        CHECK(game_lookup(mem.data(), 7000002) == u"<null>");
        CHECK(game_lookup(mem.data(), 8000000) == u"Some effect\nwith two lines");  // icon none: untouched

        // a second pass changes nothing (no double icons)
        Fmg again;
        CHECK(parse_fmg(mem.data(), fmg_size, again));
        CHECK(plan_patch(again, effects, cfg, ours).empty());
        std::vector<Classification> v = {classify_fmg(again, effects, cfg, ours)};
        CHECK(v[0].kind == FmgKind::EffectTable && v[0].already_ours == 26);
        decide_kinds(v, cfg);
        CHECK(v[0].kind == FmgKind::EffectNames);
    }

    // ---- a table whose slots were turned into absolute pointers
    {
        std::vector<uint8_t> mem = bytes;
        const uint64_t base = 0x7ff600000000ull;
        Fmg rel;
        CHECK(parse_fmg(mem.data(), mem.size(), rel, nullptr, base));
        CHECK(!rel.absolute);
        for (uint32_t i = 0; i < rel.header.string_count; i++) {
            uint64_t v;
            std::memcpy(&v, &mem[rel.slot_position(i)], 8);
            if (v) v += base;
            std::memcpy(&mem[rel.slot_position(i)], &v, 8);
        }
        Fmg abs;
        CHECK(parse_fmg(mem.data(), mem.size(), abs, nullptr, base));
        CHECK(abs.absolute);
        // the game also turns the header's "offsets start" field into an address
        uint64_t field;
        std::memcpy(&field, &mem[0x18], 8);
        field += base;
        std::memcpy(&mem[0x18], &field, 8);
        CHECK(fmg_header_reject(mem.data(), mem.size(), 0) == 9);    // unknown base: refused
        CHECK(fmg_header_reject(mem.data(), mem.size(), base) == 0);  // known base: accepted
        CHECK(parse_fmg(mem.data(), mem.size(), abs, nullptr, base));
        CHECK(abs.absolute && abs.header.relocated && abs.header.offsets_offset == rel.header.offsets_offset);
        std::u16string t;
        CHECK(abs.string_at(abs.slot_of(320200), t) && t == u"Improved Fire Attack Power");
        CHECK(abs.value_for(base + 0x1000) == int64_t(base + 0x1000));
        CHECK(rel.value_for(base + 0x1000) == 0x1000);
        auto none = [](int64_t) { return false; };
        CHECK(plan_patch(abs, effects, cfg, none).size() == 26);
    }

    // ---- defaults: no text colours, log off; text markers still gold / red
    {
        Config d = spectacles::default_config();
        CHECK(d.colors.empty() && !d.log && !d.log_samples && d.mode == Mode::Both);
        Effect fire{"fire", 1, u"Fire", {}};
        CHECK(prefix_for(d, fire) == "<img src='img://SB_Spectacles_fire' width='26' height='26' vspace='-24'/>"
                                     "<img src='img://SB_Spectacles_great' width='26' height='26' vspace='-24'/> ");
        CHECK(suffix_for(d, fire).empty());
        CHECK(prefix_for(d, Effect{"fire", 0, u"Fire", "#123456"}).find("<font color='#123456'>") != std::string::npos);
        Config dt = spectacles::default_config();
        parse_config("mode = text\n", dt);
        CHECK(prefix_for(dt, fire) == "<font color='#FFD000'>*</font> ");
        CHECK(prefix_for(dt, Effect{"heart", -3, u"x", {}}) == "<font color='#FF3030'>XXX</font> ");
    }

    // ---- several probe texts: separated by |, or on several lines
    {
        Config pc = colored_config();
        parse_config("probe_text = Improved Affinity Damage Negation +12% | HP Recovery From Successful Guarding +10\n"
                     "probe_text = Sudden Enemy Death upon Attacks that Land\nprobe_text =\n", pc);
        CHECK(pc.probe_texts.size() == 3);
        CHECK(pc.probe_texts[0] == "Improved Affinity Damage Negation +12%");
        CHECK(pc.probe_texts[2] == "Sudden Enemy Death upon Attacks that Land");
    }

    // ---- a table whose csv rows are mostly "nothing to show" is still found
    {
        std::map<int32_t, std::u16string> t;
        std::string csv = "text_id,icon,great,text_color,name\n";
        for (int i = 0; i < 30; i++) {
            t[5000000 + i] = u"Some effect";
            csv += std::to_string(5000000 + i) + (i < 5 ? ",fire,0,none,Some effect\n" : ",none,0,none,Some effect\n");
        }
        auto tb = make_fmg(t);
        Fmg tf;
        CHECK(parse_fmg(tb.data(), tb.size(), tf, nullptr));
        auto te = parse_effects(csv);
        CHECK(te.size() == 30);
        Config tc = colored_config();
        auto never3 = [](int64_t) { return false; };
        CHECK(classify_fmg(tf, te, tc, never3).kind == FmgKind::EffectTable);
        CHECK(plan_patch(tf, te, tc, never3).size() == 5);  // only the rows with a picture
    }

    // ---- the real effects.csv shipped with the mod
    if (argc > 1) {
        std::string real = read_text(argv[1]);
        std::vector<std::string> w;
        auto e = parse_effects(real, &w);
        CHECK(w.empty());
        CHECK(e.size() > 900);
        std::set<std::string> icons;
        for (auto& kv : e) icons.insert(kv.second.icon);
        std::printf("real effects.csv: %zu effects, %zu icons\n", e.size(), icons.size());
        CHECK(e.count(320200) && e[320200].icon == "fire");
    }

    // ---- Dormant Powers: a few ids inside a big item-name table
    {
        std::map<int32_t, std::u16string> goods, info;
        for (int i = 0; i < 300; i++) {
            goods[100 + i] = u"Some Item";
            info[100 + i] = u"A long explanation of what this item does when you use it.";
        }
        std::unordered_map<int32_t, Effect> powers;
        for (int i = 0; i < 20; i++) {
            int32_t id = 8000000 + i * 100;
            goods[id] = u"Improved Thing";
            info[id] = u"Improves the thing by a lot, for the rest of the expedition.";
            powers[id] = Effect{"shield", i == 0 ? 1 : 0, u"Improved Thing", {}};
        }
        auto gb = make_fmg(goods), ib = make_fmg(info);
        Fmg gf, inf;
        CHECK(parse_fmg(gb.data(), gb.size(), gf) && parse_fmg(ib.data(), ib.size(), inf));
        auto never2 = [](int64_t) { return false; };
        // not an effect table in the normal sense...
        CHECK(classify_fmg(gf, powers, cfg, never2).kind == FmgKind::Unknown);
        // ...but it holds the whole powers list
        Classification g = classify_fmg(gf, powers, cfg, never2, true);
        Classification d = classify_fmg(inf, powers, cfg, never2, true);
        CHECK(g.kind == FmgKind::EffectTable && g.matched_ids == 20 && g.exact_names == 20);
        std::vector<Classification> v = {d, g};
        decide_kinds(v, cfg);
        CHECK(v[0].kind == FmgKind::EffectDescriptions && v[1].kind == FmgKind::EffectNames);
        auto plan = plan_patch(gf, powers, cfg, never2);
        CHECK(plan.size() == 20);  // only the powers, never the other items
        // a table holding 71% of the list is taken (in game: 42 of 59)...
        {
            std::unordered_map<int32_t, Effect> some = powers;
            for (int i = 0; i < 8; i++) some[9100000 + i] = Effect{"fire", 0, {}, {}};  // 20 of 28
            CHECK(classify_fmg(gf, some, cfg, never2, true).kind == FmgKind::EffectTable);
        }
        // ...a table missing most of the list is not taken
        std::unordered_map<int32_t, Effect> more = powers;
        for (int i = 0; i < 20; i++) more[9000000 + i] = Effect{"fire", 0, {}, {}};
        CHECK(classify_fmg(gf, more, cfg, never2, true).kind == FmgKind::Unknown);
        // the real powers.csv parses
        if (argc > 2) {
            auto real = parse_effects(read_text(argv[2]));
            CHECK(real.size() == 159 && real[8200000].icon == "shield" && real[8700000].icon == "poisonheal");
        }
    }

    // ---- utf8 <-> utf16
    CHECK(utf16_to_utf8(utf8_to_utf16("Améliorée ★ 火")) == "Améliorée ★ 火");

    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("all core tests passed\n");
    return 0;
}
