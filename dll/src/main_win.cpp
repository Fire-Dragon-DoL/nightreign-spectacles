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

std::string hex(const uint8_t* p, size_t n);

struct Found {
    uintptr_t addr;
    FmgHeader header;
};

bool scannable(const MEMORY_BASIC_INFORMATION& mbi) {
    // Skip write-combined / uncached memory (GPU upload buffers): reading it
    // is very slow and text never lives there.
    bool readable = (mbi.Protect & (PAGE_READWRITE | PAGE_READONLY | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE)) &&
                    !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE));
    bool ok_type = mbi.Type == MEM_PRIVATE || mbi.Type == MEM_MAPPED;
    return mbi.State == MEM_COMMIT && readable && ok_type && !in_arena(uintptr_t(mbi.BaseAddress));
}

size_t g_reject[kRejectCount];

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
        if (scannable(mbi) && rbase != uintptr_t(buf.p)) {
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
                    if (p[0] != 0 || p[1] != 0 || p[2] != 2 || p[3] != 0) continue;
                    int why = fmg_header_reject(p, n - i, pos + i);
                    g_reject[why]++;
                    if (why == 9 && g_reject[9] <= 3) {
                        logf("refused header at %p (offsets field %#llx):%s", (void*)(pos + i),
                             (unsigned long long)*reinterpret_cast<const uint64_t*>(p + 0x18),
                             hex(p, 0x40).c_str());
                    }
                    FmgHeader h;
                    if (why == 0 && parse_fmg_header(p, n - i, h, pos + i)) out.push_back({pos + i, h});
                }
            }
        }
        if (next <= addr) break;
        addr = next;
    }
    return out;
}

Config g_cfg;
std::unordered_map<int32_t, Effect> g_effects;  // effects.csv: weapon/relic effect names
std::unordered_map<int32_t, Effect> g_powers;   // powers.csv: Dormant Powers (item names)
std::set<std::pair<uintptr_t, uint32_t>> g_logged;  // FMGs already described in the log
size_t g_total_patched = 0;
bool g_dumped_embed = false;

const char* kind_name(FmgKind k) {
    switch (k) {
        case FmgKind::EffectNames: return "names (patched)";
        case FmgKind::EffectTable: return "table";
        case FmgKind::EffectDescriptions: return "descriptions (left alone)";
        case FmgKind::TextEmbedImageNames: return "text-embedded image names";
        default: return "other";
    }
}


// ------------------------------------------------------------- probe ------
// Troubleshooting aid: finds `probe_text` (UTF-16, as the game stores text)
// anywhere in memory and describes its surroundings in the log.

std::string hex(const uint8_t* p, size_t n) {
    static const char* d = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n; i++) {
        if (i && i % 16 == 0) s += " |";
        s += ' ';
        s += d[p[i] >> 4];
        s += d[p[i] & 15];
    }
    return s;
}

void log_region(const char* what, uintptr_t a) {
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(reinterpret_cast<LPCVOID>(a), &mbi, sizeof(mbi))) return;
    logf("    %s %p in region %p size %llu type %#lx protect %#lx", what, (void*)a, mbi.BaseAddress,
         (unsigned long long)mbi.RegionSize, (unsigned long)mbi.Type, (unsigned long)mbi.Protect);
}

void log_bytes(const char* what, uintptr_t a, size_t n) {
    std::vector<uint8_t> b(n);
    for (size_t off = 0; off < n; off += 64) {
        size_t k = n - off < 64 ? n - off : 64;
        if (safe_read(a + off, b.data() + off, k))
            logf("    %s +%03x:%s", what, unsigned(off), hex(b.data() + off, k).c_str());
    }
}

// Calls f(address, bytes, length) for every readable chunk of memory.
template <class F>
void for_each_chunk(F f) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uintptr_t addr = uintptr_t(si.lpMinimumApplicationAddress), end = uintptr_t(si.lpMaximumApplicationAddress);
    const size_t kChunk = 4u << 20, kOverlap = 4096;
    Scratch buf(kChunk + kOverlap);
    if (!buf.p) return;
    while (addr < end) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi))) break;
        uintptr_t rbase = uintptr_t(mbi.BaseAddress), next = rbase + mbi.RegionSize;
        if (scannable(mbi) && rbase != uintptr_t(buf.p)) {
            for (uintptr_t pos = rbase; pos < next; pos += kChunk) {
                size_t n = size_t(next - pos);
                if (n > kChunk + kOverlap) n = kChunk + kOverlap;
                if (!safe_read(pos, buf.p, n)) continue;
                if (!f(pos, buf.p, n, n > kChunk ? kChunk : n)) return;
            }
        }
        if (next <= addr) break;
        addr = next;
    }
}

void run_probe(const std::string& text) {
    u16string needle = utf8_to_utf16(text);
    if (needle.size() < 4) return;
    std::vector<uint8_t> nb(needle.size() * 2);
    std::memcpy(nb.data(), needle.data(), nb.size());
    logf("PROBE: looking for \"%s\" in memory", text.c_str());
    std::vector<uintptr_t> hits;
    for_each_chunk([&](uintptr_t base, const uint8_t* p, size_t n, size_t limit) {
        for (size_t i = 0; i + nb.size() <= n && i < limit; i += 2) {
            if (p[i] == nb[0] && std::memcmp(p + i, nb.data(), nb.size()) == 0) {
                uintptr_t at = base + i;
                // our own copies of the search text do not count
                if (at == uintptr_t(nb.data()) || at == uintptr_t(needle.data())) continue;
                hits.push_back(at);
                if (hits.size() >= 12) return false;
            }
        }
        return true;
    });
    logf("PROBE: %u hit(s)", unsigned(hits.size()));
    if (hits.empty()) return;
    std::set<uintptr_t> targets(hits.begin(), hits.end());
    uintptr_t lo = *targets.begin(), hi = *targets.rbegin();
    std::vector<std::pair<uintptr_t, uintptr_t>> refs;  // where, target
    for_each_chunk([&](uintptr_t base, const uint8_t* p, size_t n, size_t limit) {
        for (size_t i = 0; i + 8 <= n && i < limit; i += 8) {
            uint64_t v;
            std::memcpy(&v, p + i, 8);
            if (v < lo || v > hi) continue;
            if (targets.count(uintptr_t(v))) {
                refs.push_back({base + i, uintptr_t(v)});
                if (refs.size() >= 40) return false;
            }
        }
        return true;
    });
    for (uintptr_t h : hits) {
        logf("  hit %p", (void*)h);
        log_region("string", h);
        log_bytes("before", h - 0x80, 0x80 + nb.size() + 16);
        // nearest thing that looks like an FMG header (any version) within 1 MB before
        for (size_t span : {size_t(1) << 20, size_t(1) << 16, size_t(1) << 12}) {
            std::vector<uint8_t> back(span);
            uintptr_t from = h > span ? h - span : 0;
            if (!safe_read(from, back.data(), span)) continue;
            bool found = false;
            for (size_t i = span & ~size_t(3); i >= 16; i -= 4) {
                const uint8_t* q = back.data() + i - 16;
                if (q[0] == 0 && q[1] == 0 && q[2] <= 2 && q[3] == 0 && q[8] == 1 && q[9] == 0) {
                    logf("    header-like bytes %u before the string:", unsigned(h - (from + i - 16)));
                    log_bytes("hdr", from + i - 16, 0x40);
                    found = true;
                    break;
                }
            }
            if (!found) logf("    no header-like bytes within %u bytes before", unsigned(span));
            break;
        }
        int shown = 0;
        for (auto& r : refs)
            if (r.second == h && shown++ < 4) {
                log_region("pointed to from", r.first);
                log_bytes("ref", r.first - 0x40, 0x80);
            }
        if (!shown) logf("    nothing points straight at it");
    }
}

struct Candidate {
    const std::unordered_map<int32_t, Effect>* list = nullptr;
    const char* what = "effect";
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

    std::vector<PatchItem> plan = plan_patch(t.fmg, *t.list, g_cfg, ours);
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
    // Loaded tables can be read-only: make the slot table writable once (not
    // once per entry, which took seconds), swap, then restore.
    uintptr_t table = base + uintptr_t(t.fmg.header.offsets_offset);
    size_t table_len = size_t(t.fmg.header.string_count) * 8;
    DWORD old = 0;
    bool unprotected = false;
    MEMORY_BASIC_INFORMATION mbi;
    if (VirtualQuery(reinterpret_cast<LPCVOID>(table), &mbi, sizeof(mbi)) && mbi.State == MEM_COMMIT &&
        !(mbi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)))
        unprotected = VirtualProtect(reinterpret_cast<LPVOID>(table), table_len, PAGE_READWRITE, &old) != 0;
    size_t done = 0;
    for (const auto& s : slots) {
        uintptr_t at = base + uintptr_t(t.fmg.slot_position(s.first));
        if (cas_slot(at, t.fmg.slot_value(s.first), s.second)) done++;
    }
    if (unprotected) VirtualProtect(reinterpret_cast<LPVOID>(table), table_len, old, &old);
    logf("  patched %u of %u %s names in FMG at %p", unsigned(done), unsigned(plan.size()), t.what, (void*)base);
    return done;
}

// Troubleshooting for Dormant Powers: once per FMG, logs how many powers.csv
// ids it holds (a table is taken as the powers table at >= 80%) and one of
// its texts for such an id, so the right table can be spotted in the log.
std::set<std::pair<uintptr_t, uint32_t>> g_logged_powers;

template <class Ours>
void log_power_overlap(const Candidate& cand, uintptr_t base, uint32_t size, Ours ours) {
    Classification pc = classify_fmg(cand.fmg, g_powers, g_cfg, ours, true);
    if (pc.matched_ids == 0 || !g_logged_powers.insert({base, size}).second) return;
    std::string sample;
    for (const auto& kv : g_powers) {
        int64_t slot = cand.fmg.slot_of(kv.first);
        u16string text;
        if (slot >= 0 && cand.fmg.slot_value(slot) != 0 && cand.fmg.string_at(slot, text)) {
            if (text.size() > 80) text.resize(80);
            sample = "id " + std::to_string(kv.first) + " = \"" + utf16_to_utf8(text) + "\"";
            break;
        }
    }
    logf("powers check: FMG at %p (%u bytes, ids %d..%d, %u with text) holds %u of %u powers.csv ids%s%s",
         (void*)base, size, pc.min_id, pc.max_id, unsigned(pc.total_ids), unsigned(pc.matched_ids),
         unsigned(g_powers.size()), sample.empty() ? "" : ", e.g. ", sample.c_str());
}

// Once: the Dormant Power names table's entries that powers.csv does not
// have, and powers.csv ids the table does not have, so powers.csv can be fixed.
bool g_dumped_powers = false;

void log_power_table(const Candidate& t) {
    if (g_dumped_powers) return;
    g_dumped_powers = true;
    unsigned extra = 0, missing = 0;
    t.fmg.for_each_id([&](int32_t id, int64_t slot) {
        if (g_powers.count(id) || t.fmg.slot_value(slot) == 0) return;
        u16string text;
        if (!t.fmg.string_at(slot, text) || text.empty() || in_arena(uintptr_t(t.fmg.address_of(t.fmg.slot_value(slot)))))
            return;
        extra++;
        logf("  power table entry not in powers.csv: %d,%s", id, utf16_to_utf8(text).c_str());
    });
    for (const auto& kv : g_powers)
        if (t.fmg.slot_of(kv.first) < 0 || t.fmg.slot_value(t.fmg.slot_of(kv.first)) == 0) {
            missing++;
            logf("  powers.csv id not in the power table: %d", kv.first);
        }
    logf("  power table: %u entries not in powers.csv, %u powers.csv ids missing from it", extra, missing);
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
        cand.list = &g_effects;
        if (!g_powers.empty()) log_power_overlap(cand, base, f.header.file_size, ours);
        if (cand.c.kind != FmgKind::EffectTable && !g_powers.empty()) {
            Classification pc = classify_fmg(cand.fmg, g_powers, g_cfg, ours, true);
            if (pc.kind == FmgKind::EffectTable) {
                cand.c = pc;
                cand.list = &g_powers;
                cand.what = "power";
            }
        }
        if (cand.c.kind != FmgKind::EffectTable) continue;
        tables.push_back(std::move(cand));
    }

    size_t patched = 0;
    // decide names vs descriptions separately for effects and powers
    for (const auto* list : {&g_effects, &g_powers}) {
        std::vector<size_t> idx;
        std::vector<Classification> cls;
        for (size_t i = 0; i < tables.size(); i++)
            if (tables[i].list == list) {
                idx.push_back(i);
                cls.push_back(tables[i].c);
            }
        decide_kinds(cls, g_cfg);
        for (size_t k = 0; k < idx.size(); k++) {
            Candidate& t = tables[idx[k]];
            t.c.kind = cls[k].kind;
            const auto& c = cls[k];
            if (g_logged.insert({t.found.addr, t.found.header.file_size}).second) {
                logf("FMG at %p: %u bytes, %s, ids %d..%d, %u with text, %u of %s list, %u exact English names, "
                     "median length %u -> %s %s",
                     (void*)t.found.addr, t.found.header.file_size,
                     t.fmg.absolute ? (t.fmg.header.relocated ? "loaded (pointers)" : "pointers")
                                    : (t.fmg.header.relocated ? "loaded (offsets)" : "offsets"),
                     c.min_id, c.max_id, unsigned(c.total_ids), unsigned(c.matched_ids), t.what,
                     unsigned(c.exact_names), unsigned(c.median_length), t.what, kind_name(c.kind));
            }
            if (c.kind == FmgKind::EffectNames && list == &g_powers) log_power_table(t);
            if (c.kind == FmgKind::EffectNames) patched += patch_names(t);
        }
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
        if (passes <= 3 || passes == 10) {
            std::string r;
            for (int k = 0; k < kRejectCount; k++)
                if (g_reject[k]) r += std::string(" ") + kRejectNames[k] + "=" + std::to_string(g_reject[k]);
            logf("header candidates so far:%s", r.empty() ? " none" : r.c_str());
        }
        // early (scan 2, ~10 s in: names are loaded by then) and again later, in
        // case the text only appears once a menu is open (scan 8 comes ~2.5 min
        // in, once the scans have slowed down)
        if (passes == 2 || passes == 8 || passes == 30)
            for (size_t i = 0; i < g_cfg.probe_texts.size() && i < 12; i++) run_probe(g_cfg.probe_texts[i]);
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
    // settings first: they decide whether there is a log at all
    g_cfg = default_config();
    std::string text;
    bool have_ini = read_file(g_dir + L"\\spectacles.ini", text);
    std::vector<std::string> warnings;
    if (have_ini) parse_config(text, g_cfg, &warnings);
    if (g_cfg.log) {
        std::wstring log_path = g_dir + L"\\spectacles.log";
        g_log = _wfopen(log_path.c_str(), L"w");
    }
    logf("Nightreign Spectacles %s starting (dll folder: %s)", SPECTACLES_VERSION, narrow(g_dir).c_str());

    wchar_t exe[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    logf("game: %s", narrow(std::wstring(exe, n)).c_str());
    for (const auto& w : warnings) logf("spectacles.ini: %s", w.c_str());
    logf(have_ini ? "loaded spectacles.ini" : "no spectacles.ini, using defaults");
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
    if (read_file(g_dir + L"\\powers.csv", text)) {
        std::vector<std::string> warnings;
        g_powers = parse_effects(text, &warnings);
        for (size_t i = 0; i < warnings.size() && i < 20; i++) logf("powers.csv: %s", warnings[i].c_str());
        logf("loaded %u Dormant Powers from powers.csv", unsigned(g_powers.size()));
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
