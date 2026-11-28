// Nightreign Spectacles - Windows DLL entry point (loaded by ME3 as a native).
//
// A background thread finds the game's effect-name text tables in memory and
// points every effect name at a new string with icon markup in front of it.
// It never touches game code, only text data, so it does not depend on the
// game version.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <atomic>
#include <memory>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "core.hpp"

using namespace spectacles;

namespace {

HMODULE g_module = nullptr;
std::wstring g_dir;
FILE* g_log = nullptr;
std::mutex g_log_mutex;

void logf(const char* fmt, ...) {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (!g_log) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::fprintf(g_log, "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(g_log, fmt, ap);
    va_end(ap);
    std::fputc('\n', g_log);
    std::fflush(g_log);
}

std::wstring module_dir() {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(g_module, buf, DWORD(sizeof(buf) / sizeof(buf[0])));
    std::wstring p(buf, n);
    size_t slash = p.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"." : p.substr(0, slash);
}

bool read_file(const std::wstring& path, std::string& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size;
    if (!GetFileSizeEx(h, &size) || size.QuadPart > 16 * 1024 * 1024) {
        CloseHandle(h);
        return false;
    }
    out.resize(size_t(size.QuadPart));
    DWORD got = 0;
    bool ok = out.empty() || (ReadFile(h, &out[0], DWORD(out.size()), &got, nullptr) && got == out.size());
    CloseHandle(h);
    if (out.size() >= 3 && uint8_t(out[0]) == 0xEF && uint8_t(out[1]) == 0xBB && uint8_t(out[2]) == 0xBF)
        out.erase(0, 3);
    return ok;
}

std::string narrow(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}

// ------------------------------------------------------------------------
// Memory owned by this mod. Two kinds, both made with VirtualAlloc so they are
// easy to recognise (and skip) while scanning:
//  * the arena: the new strings; never freed (the game points at them)
//  * scratch: temporary copies of game data; freed before the next scan, so a
//    copy of an FMG is never mistaken for the real one.
struct Block {
    uintptr_t base;
    size_t size;
};
std::vector<Block> g_arena;
uintptr_t g_arena_cur = 0, g_arena_end = 0;

bool in_arena(uintptr_t p) {
    for (const auto& b : g_arena)
        if (p >= b.base && p < b.base + b.size) return true;
    return false;
}

void* arena_alloc(size_t bytes) {
    bytes = (bytes + 15) & ~size_t(15);
    if (g_arena_cur + bytes > g_arena_end) {
        size_t chunk = bytes > (4u << 20) ? bytes : (4u << 20);
        // top-down: keeps the new strings above the game's heap, so the offsets
        // we store stay positive.
        void* m = VirtualAlloc(nullptr, chunk, MEM_RESERVE | MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
        if (!m) return nullptr;
        g_arena.push_back({uintptr_t(m), chunk});
        g_arena_cur = uintptr_t(m);
        g_arena_end = g_arena_cur + chunk;
    }
    void* p = reinterpret_cast<void*>(g_arena_cur);
    g_arena_cur += bytes;
    return p;
}

struct Scratch {
    uint8_t* p = nullptr;
    size_t size = 0;
    explicit Scratch(size_t n) : size(n) {
        p = static_cast<uint8_t*>(VirtualAlloc(nullptr, n, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    }
    ~Scratch() {
        if (p) VirtualFree(p, 0, MEM_RELEASE);
    }
    Scratch(const Scratch&) = delete;
    Scratch& operator=(const Scratch&) = delete;
};

// Reads that cannot crash: ReadProcessMemory fails instead of faulting when
// the game frees memory under us.
bool safe_read(uintptr_t addr, void* dst, size_t n) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(addr), dst, n, &got) && got == n;
}

bool safe_write(uintptr_t addr, const void* src, size_t n) {
    SIZE_T done = 0;
    if (WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<LPVOID>(addr), src, n, &done) && done == n)
        return true;
    DWORD old;
    if (!VirtualProtect(reinterpret_cast<LPVOID>(addr), n, PAGE_READWRITE, &old)) return false;
    std::memcpy(reinterpret_cast<void*>(addr), src, n);
    VirtualProtect(reinterpret_cast<LPVOID>(addr), n, old, &old);
    return true;
}

// Swaps an 8-byte offset slot from `expected` to `desired`, atomically, and
// only if it still holds `expected` (so memory the game has since reused for
// something else is never overwritten, and the game never reads half a value).
bool cas_slot(uintptr_t at, int64_t expected, int64_t desired) {
    if (at & 7) return false;
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(reinterpret_cast<LPCVOID>(at), &mbi, sizeof(mbi))) return false;
    if (mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
    if (mbi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)) {
        auto* p = reinterpret_cast<volatile LONG64*>(at);
        return InterlockedCompareExchange64(p, LONG64(desired), LONG64(expected)) == LONG64(expected);
    }
    // read-only page: check, then write through the safe path
    int64_t cur;
    if (!safe_read(at, &cur, 8) || cur != expected) return false;
    return safe_write(at, &desired, 8);
}

// ------------------------------------------------------------------------

struct Found {
    uintptr_t addr;
    FmgHeader header;
};

// Walks all readable private memory and returns every FMG header found.
std::vector<Found> scan_for_fmgs(size_t& scanned_bytes) {
    std::vector<Found> out;
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uintptr_t addr = uintptr_t(si.lpMinimumApplicationAddress);
    uintptr_t end = uintptr_t(si.lpMaximumApplicationAddress);
    const size_t kChunk = 4u << 20;
    Scratch buf(kChunk + kFmgHeaderSize);
    if (!buf.p) return out;
    scanned_bytes = 0;

    while (addr < end) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi))) break;
        uintptr_t rbase = uintptr_t(mbi.BaseAddress);
        size_t rsize = mbi.RegionSize;
        uintptr_t next = rbase + rsize;
        // Skip write-combined / uncached memory (GPU upload buffers): reading it
        // is very slow and text never lives there.
        bool readable = (mbi.Protect & (PAGE_READWRITE | PAGE_READONLY | PAGE_WRITECOPY)) &&
                        !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE));
        bool ok_type = mbi.Type == MEM_PRIVATE || mbi.Type == MEM_MAPPED;
        if (mbi.State == MEM_COMMIT && readable && ok_type && !in_arena(rbase) &&
            rbase != uintptr_t(buf.p)) {
            for (uintptr_t pos = rbase; pos < next; pos += kChunk) {
                size_t n = size_t(next - pos);
                if (n > kChunk + kFmgHeaderSize) n = kChunk + kFmgHeaderSize;
                if (n < kFmgHeaderSize) break;
                if (!safe_read(pos, buf.p, n)) {
                    // part of the region went away; try a smaller read
                    n = n > kChunk ? kChunk : n;
                    if (!safe_read(pos, buf.p, n)) continue;
                }
                scanned_bytes += n;
                size_t limit = n - kFmgHeaderSize;
                if (limit > kChunk) limit = kChunk;
                for (size_t i = 0; i < limit; i += 4) {
                    const uint8_t* p = buf.p + i;
                    if (p[0] != 0 || p[1] != 0 || p[2] != 2 || p[3] != 0 || p[8] != 1) continue;
                    FmgHeader h;
                    if (parse_fmg_header(p, n - i, h)) out.push_back({pos + i, h});
                }
            }
        }
        if (next <= addr) break;
        addr = next;
    }
    return out;
}

Config g_cfg;
std::unordered_map<int32_t, Effect> g_effects;
std::set<std::pair<uintptr_t, uint32_t>> g_logged;  // FMGs already described in the log
size_t g_total_patched = 0;
bool g_dumped_embed = false;

const char* kind_name(FmgKind k) {
    switch (k) {
        case FmgKind::EffectNames: return "effect names (patched)";
        case FmgKind::EffectTable: return "effect table";
        case FmgKind::EffectDescriptions: return "effect descriptions (left alone)";
        case FmgKind::TextEmbedImageNames: return "text-embedded image names";
        default: return "other";
    }
}

struct Candidate {
    Found found;
    std::unique_ptr<Scratch> copy;
    Fmg fmg;
    Classification c;
};

void dump_image_names(const Fmg& fmg) {
    std::string line;
    int shown = 0;
    fmg.for_each_id([&](int32_t id, int64_t slot) {
        u16string s;
        if (shown < 400 && fmg.string_at(slot, s)) {
            line += std::to_string(id) + "=" + utf16_to_utf8(s) + " ";
            shown++;
            if (line.size() > 200) {
                logf("  image names: %s", line.c_str());
                line.clear();
            }
        }
    });
    if (!line.empty()) logf("  image names: %s", line.c_str());
}

// Points every effect name of one table at new text. Returns entries patched.
size_t patch_names(Candidate& t) {
    const uintptr_t base = t.found.addr;
    const Fmg& fmg = t.fmg;
    auto ours = [&fmg](int64_t v) { return in_arena(uintptr_t(fmg.address_of(v))); };
    // the table may have moved on since we copied it: re-check the header
    uint8_t hdr[kFmgHeaderSize];
    bool same = safe_read(base, hdr, sizeof hdr) && std::memcmp(hdr, t.copy->p, sizeof hdr) == 0;
    SecureZeroMemory(hdr, sizeof hdr);  // never leave an FMG header lying around for the next scan
    if (!same) return 0;

    std::vector<PatchItem> plan = plan_patch(t.fmg, g_effects, g_cfg, ours);
    if (plan.empty()) return 0;

    // 1) write all new strings, 2) then switch the offsets over.
    std::vector<std::pair<int64_t, int64_t>> slots;  // slot, new value
    slots.reserve(plan.size());
    int samples = 0;
    for (const auto& item : plan) {
        size_t bytes = (item.text.size() + 1) * 2;
        auto* dst = static_cast<char16_t*>(arena_alloc(bytes));
        if (!dst) {
            logf("out of memory for new strings");
            break;
        }
        std::memcpy(dst, item.text.data(), item.text.size() * 2);
        dst[item.text.size()] = 0;
        slots.push_back({item.slot, t.fmg.value_for(uint64_t(uintptr_t(dst)))});
        if (g_cfg.log_samples && samples < 3) {
            logf("  e.g. id %d -> %s", item.id, utf16_to_utf8(item.text).c_str());
            samples++;
        }
    }
    MemoryBarrier();
    size_t done = 0;
    for (const auto& s : slots) {
        uintptr_t at = base + uintptr_t(t.fmg.slot_position(s.first));
        if (cas_slot(at, t.fmg.slot_value(s.first), s.second)) done++;
    }
    logf("  patched %u of %u effect names in FMG at %p", unsigned(done), unsigned(plan.size()), (void*)base);
    return done;
}

// One pass over everything found. Returns entries patched.
size_t process_all(const std::vector<Found>& found) {
    std::vector<Candidate> tables;
    for (const auto& f : found) {
        Candidate cand;
        cand.found = f;
        cand.copy.reset(new Scratch(f.header.file_size));
        if (!cand.copy->p || !safe_read(f.addr, cand.copy->p, f.header.file_size)) continue;
        if (!parse_fmg(cand.copy->p, f.header.file_size, cand.fmg, nullptr, f.addr)) continue;
        const uintptr_t base = f.addr;
        const Fmg& fmg = cand.fmg;
        auto ours = [&fmg](int64_t v) { return in_arena(uintptr_t(fmg.address_of(v))); };
        cand.c = classify_fmg(cand.fmg, g_effects, g_cfg, ours);
        if (cand.c.kind == FmgKind::TextEmbedImageNames) {
            if (g_logged.insert({base, f.header.file_size}).second) {
                logf("FMG at %p: %u bytes, %u entries -> %s", (void*)base, f.header.file_size,
                     unsigned(cand.c.total_ids), kind_name(cand.c.kind));
                if (!g_dumped_embed) {
                    g_dumped_embed = true;
                    dump_image_names(cand.fmg);
                }
            }
            continue;
        }
        if (cand.c.kind != FmgKind::EffectTable) continue;
        tables.push_back(std::move(cand));
    }

    std::vector<Classification> cls;
    for (auto& t : tables) cls.push_back(t.c);
    decide_kinds(cls, g_cfg);
    size_t patched = 0;
    for (size_t i = 0; i < tables.size(); i++) {
        tables[i].c.kind = cls[i].kind;
        const auto& c = cls[i];
        if (g_logged.insert({tables[i].found.addr, tables[i].found.header.file_size}).second) {
            logf("FMG at %p: %u bytes, %s, ids %d..%d, %u with text, %u in effects.csv, %u exact English names, "
                 "median length %u -> %s",
                 (void*)tables[i].found.addr, tables[i].found.header.file_size,
                 tables[i].fmg.absolute ? "pointers" : "offsets", c.min_id, c.max_id,
                 unsigned(c.total_ids), unsigned(c.matched_ids), unsigned(c.exact_names),
                 unsigned(c.median_length), kind_name(c.kind));
        }
        if (c.kind == FmgKind::EffectNames) patched += patch_names(tables[i]);
    }
    return patched;  // copies are freed here, before the next scan
}

DWORD WINAPI worker(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    Sleep(DWORD(g_cfg.scan_delay_ms));
    int passes = 0;
    int quiet_passes_after_success = 0;
    for (;;) {
        passes++;
        DWORD t0 = GetTickCount();
        size_t scanned = 0;
        std::vector<Found> found = scan_for_fmgs(scanned);
        size_t patched = process_all(found);
        g_total_patched += patched;
        DWORD dt = GetTickCount() - t0;
        if (passes <= 3 || patched)
            logf("scan %d: %u MB in %u ms, %u FMG headers, %u names patched now, %u total", passes,
                 unsigned(scanned >> 20), unsigned(dt), unsigned(found.size()), unsigned(patched),
                 unsigned(g_total_patched));

        // Fast scans until the tables have been patched and stayed so for a few
        // passes (the DLC table can show up a bit later), then slow re-checks
        // in case the game reloads its text (e.g. language change).
        int wait = g_cfg.scan_interval_ms;
        if (g_total_patched > 0) {
            if (patched == 0) quiet_passes_after_success++;
            if (quiet_passes_after_success >= 5) wait = g_cfg.rescan_interval_ms;
        } else if (passes == 40) {
            logf("still no effect names found after %d scans; will keep trying slowly", passes);
        }
        if (g_total_patched == 0 && passes > 40) wait = g_cfg.rescan_interval_ms / 4;
        Sleep(DWORD(wait > 500 ? wait : 500));
    }
    return 0;
}

void start() {
    g_dir = module_dir();
    std::wstring log_path = g_dir + L"\\spectacles.log";
    g_log = _wfopen(log_path.c_str(), L"w");
    logf("Nightreign Spectacles %s starting (dll folder: %s)", SPECTACLES_VERSION, narrow(g_dir).c_str());

    wchar_t exe[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    logf("game: %s", narrow(std::wstring(exe, n)).c_str());

    g_cfg = default_config();
    std::string text;
    if (read_file(g_dir + L"\\spectacles.ini", text)) {
        std::vector<std::string> warnings;
        parse_config(text, g_cfg, &warnings);
        for (const auto& w : warnings) logf("spectacles.ini: %s", w.c_str());
        logf("loaded spectacles.ini");
    } else {
        logf("no spectacles.ini, using defaults");
    }
    const char* modes[] = {"image", "text", "both"};
    logf("mode=%s image_size=%d image_src=%s", modes[int(g_cfg.mode)], g_cfg.image_size, g_cfg.image_src.c_str());

    if (read_file(g_dir + L"\\effects.csv", text)) {
        std::vector<std::string> warnings;
        g_effects = parse_effects(text, &warnings);
        for (size_t i = 0; i < warnings.size() && i < 20; i++) logf("%s", warnings[i].c_str());
        logf("loaded %u effects from effects.csv", unsigned(g_effects.size()));
    } else {
        logf("ERROR: effects.csv not found next to the dll; nothing to do");
        return;
    }
    HANDLE th = CreateThread(nullptr, 0, worker, nullptr, 0, nullptr);
    if (th) CloseHandle(th);
}

}  // namespace

extern "C" __declspec(dllexport) const char* spectacles_version() { return SPECTACLES_VERSION; }

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = inst;
        DisableThreadLibraryCalls(inst);
        // Do the real work on our own thread: DllMain runs under the loader lock.
        HANDLE th = CreateThread(
            nullptr, 0, [](LPVOID) -> DWORD { start(); return 0; }, nullptr, 0, nullptr);
        if (th) CloseHandle(th);
    }
    return TRUE;
}
