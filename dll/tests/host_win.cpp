// Windows integration test: pretends to be the game.
//
// Puts an effect-name table and an effect-description table (same ids, same
// layout as the game's FMG files) on the heap, loads spectacles.dll from the
// folder given on the command line, and waits for the names to change.
// Runs on Windows or under Wine:  wine host_win.exe <folder with dll+csv+ini>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdio>

#include "fmg_test_util.hpp"

using namespace testutil;

static void* heap_copy(const std::vector<uint8_t>& v) {
    void* p = HeapAlloc(GetProcessHeap(), 0, v.size() + 64);
    // put the table at an odd-ish but 16-aligned spot inside a bigger block,
    // like a file inside a decompressed binder
    uint8_t* q = static_cast<uint8_t*>(p) + 16;
    std::memcpy(q, v.data(), v.size());
    return q;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: host_win <folder with spectacles.dll>\n");
        return 2;
    }
    std::map<int32_t, std::u16string> names = {
        {310000, u"Increased Maximum HP"},        {310100, u"Increased Maximum FP"},
        {320200, u"Improved Fire Attack Power"},  {320201, u"Impaired Physical Damage Negation"},
        {320100, u"Improved Lightning Attack Power"}, {7000000, u"Vigor +1"},
    };
    // enough real ids (from the real effects.csv) to look like the real table
    const int32_t more[] = {311000, 311100, 311500, 311600, 311601, 311700, 311701, 311800, 311801, 311900,
                            312000, 312001, 312002, 312100, 312300, 312500, 312501};
    for (int32_t id : more) names[id] = u"Some effect " + std::u16string(1, char16_t(u'A' + (id % 26)));
    std::map<int32_t, std::u16string> descs;
    for (auto& kv : names) descs[kv.first] = kv.second + u". A long description of what this effect does in battle.";

    auto* name_tbl = static_cast<uint8_t*>(heap_copy(make_fmg(names)));
    // Like the game after loading: header field and string slots become addresses.
    {
        uint64_t base = uint64_t(uintptr_t(name_tbl)), field, groups = 0;
        std::memcpy(&groups, name_tbl + 0x0C, 4);
        uint32_t count;
        std::memcpy(&count, name_tbl + 0x10, 4);
        std::memcpy(&field, name_tbl + 0x18, 8);
        uint64_t slots = field;
        field += base;
        std::memcpy(name_tbl + 0x18, &field, 8);
        for (uint32_t i = 0; i < count; i++) {
            uint64_t v;
            std::memcpy(&v, name_tbl + slots + i * 8, 8);
            if (v) v += base;
            std::memcpy(name_tbl + slots + i * 8, &v, 8);
        }
    }
    auto* desc_tbl = static_cast<uint8_t*>(heap_copy(make_fmg(descs)));
    std::printf("tables at %p and %p\n", (void*)name_tbl, (void*)desc_tbl);

    std::string dir = argv[1];
    std::string dll = dir + "\\spectacles.dll";
    HMODULE m = LoadLibraryA(dll.c_str());
    if (!m) {
        std::printf("FAIL: LoadLibrary(%s) error %lu\n", dll.c_str(), GetLastError());
        return 1;
    }
    auto ver = reinterpret_cast<const char* (*)()>(GetProcAddress(m, "spectacles_version"));
    std::printf("loaded spectacles %s\n", ver ? ver() : "?");

    for (int i = 0; i < 300; i++) {
        Sleep(100);
        std::u16string fire = game_lookup(name_tbl, 320200);
        if (fire != u"Improved Fire Attack Power") {
            std::string f = spectacles::utf16_to_utf8(fire);
            std::string bad = spectacles::utf16_to_utf8(game_lookup(name_tbl, 320201));
            std::string hp = spectacles::utf16_to_utf8(game_lookup(name_tbl, 310000));
            std::string desc = spectacles::utf16_to_utf8(game_lookup(desc_tbl, 320200));
            std::printf("fire: %s\nbad:  %s\nhp:   %s\ndesc: %s\n", f.c_str(), bad.c_str(), hp.c_str(), desc.c_str());
            bool images = f.find("<img") != std::string::npos;
            bool ok = f.find("Improved Fire Attack Power") != std::string::npos &&
                      desc == "Improved Fire Attack Power. A long description of what this effect does in battle.";
            if (images)  // mode = image or both
                ok = ok && f.find("SB_Spectacles_fire") != std::string::npos &&
                     f.find("SB_Spectacles_great") != std::string::npos &&
                     bad.find("SB_Spectacles_bad") != std::string::npos;
            // wait for a couple more scans: nothing may be patched twice
            Sleep(3000);
            std::string again = spectacles::utf16_to_utf8(game_lookup(name_tbl, 320200));
            ok = ok && again == f;
            std::printf(ok ? "PASS: spectacles.dll works on this PC\n" : "FAIL\n");
            return ok ? 0 : 1;
        }
    }
    std::printf("FAIL: names never changed\n");
    return 1;
}
