#include "lib.hpp"
#include "nn/fs.hpp"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>

/*
 * DSTS Six Battle - Nintendo Switch port
 * Probe build v0.2
 *
 * Target: Digimon Story Time Stranger (Switch) v262144
 *         main build ID 135C83CDEA06AEC2D858E1BC7D53D72F7257166C
 *
 * This build does NOT change how the game plays. It only writes what the game
 * does into sd:/dsts_six_battle_log.txt so that the PC -> Switch mapping can be
 * confirmed on real hardware before any real patch is made.
 *
 * v0.2: the log is now started as soon as the game mounts its RomFS (title
 *       screen), and it always states whether the signature check passed.
 */

namespace nn::fs {
    /* Not declared by exlaunch's headers. */
    Result DeleteFile(char const* path);
    Result MountRom(char const* name, void* cache, unsigned long cacheSize);
}

namespace dsts {

    constexpr const char* kVersionText = "DSTS Six Battle probe v0.2 (game v262144)";
    constexpr const char* kLogPath = "sd:/dsts_six_battle_log.txt";

    namespace off {
        constexpr ptrdiff_t BattleAreaSetup    = 0x7d7010; /* void BattleArea::Setup(BattleArea*, int mode) */
        constexpr ptrdiff_t HudLayoutPanels    = 0x1b5290; /* void Hud::LayoutPanels(Hud*, int count) */
        constexpr ptrdiff_t GetPlayerPartyUnit = 0x5674a0; /* Unit* GetPlayerPartyUnit(int partyIndex) */
        constexpr ptrdiff_t UnitIsValid        = 0x5dfd9c; /* bool IsValid(Unit*) */
    }

    /* Instruction words that must match game v262144 before anything is hooked. */
    struct Signature {
        ptrdiff_t offset;
        u32 insn;
    };

    constexpr Signature kSignatures[] = {
        { 0x7d7010, 0xd10383ff }, /* BattleArea::Setup: sub sp, sp, #0xe0 */
        { 0x7d7034, 0xb900e401 }, /* BattleArea::Setup: str w1, [x0, #0xe4] */
        { 0x7d80f4, 0x9400015d }, /* BattleArea::Setup: bl Refresh */
        { 0x7d7fc4, 0x9105027b }, /* BattleArea::Setup: add x27, x19, #0x140 */
        { 0x7d593c, 0xa9be7bfd }, /* BattleArea ctor */
        { 0x1b5290, 0xd10203ff }, /* Hud::LayoutPanels: sub sp, sp, #0x80 */
        { 0x1b52c8, 0xf9405508 }, /* Hud::LayoutPanels: ldr x8, [x8, #0xa8] */
        { 0x5674a0, 0xa9be7bfd }, /* GetPlayerPartyUnit */
        { 0x5674f4, 0x71000a7f }, /* GetPlayerPartyUnit: cmp w19, #2 */
        { 0x5dfd9c, 0xb4000120 }, /* IsValid: cbz x0 */
    };

    /* ------------------------------------------------------------------ */
    /* SD card log                                                         */
    /* ------------------------------------------------------------------ */

    std::atomic_flag g_LogLock; /* C++20: default-constructed clear. */
    bool g_SdReady = false;
    bool g_SdBroken = false;
    int g_MountFailures = 0;
    u32 g_LastMountRc = 0;
    s64 g_LogOffset = 0;

    /* Boot report, filled in by exl_main. The file system must not be touched that
       early (the game has not set its fs allocator yet), so it is written later. */
    constexpr int kSignatureCount = static_cast<int>(sizeof(kSignatures) / sizeof(kSignatures[0]));
    int g_SigFailIndex = -1; /* -1: every signature matched */
    u32 g_SigFound = 0;
    bool g_HooksInstalled = false;

    int FormatBootReport(char* out, size_t size) {
        const void* base = reinterpret_cast<const void*>(exl::util::modules::GetTargetStart());
        if (g_SigFailIndex < 0) {
            return std::snprintf(out, size,
                                 "%s\nmain base = %p\nsignatures: OK (%d/%d), hooks installed=%d\nsd mount: ok (failed tries before: %d, last rc=0x%x)\n",
                                 kVersionText, base, kSignatureCount, kSignatureCount, g_HooksInstalled ? 1 : 0,
                                 g_MountFailures, static_cast<unsigned>(g_LastMountRc));
        }
        const Signature& sig = kSignatures[g_SigFailIndex];
        return std::snprintf(out, size,
                             "%s\nmain base = %p\nsignatures: MISMATCH #%d at main+0x%lx found=%08x expected=%08x -> hooks NOT installed\nsd mount: ok (failed tries before: %d, last rc=0x%x)\n",
                             kVersionText, base, g_SigFailIndex, static_cast<unsigned long>(sig.offset),
                             static_cast<unsigned>(g_SigFound), static_cast<unsigned>(sig.insn),
                             g_MountFailures, static_cast<unsigned>(g_LastMountRc));
    }

    bool WriteAt(nn::fs::FileHandle handle, const char* data, size_t len) {
        const auto option = nn::fs::WriteOption::CreateOption(nn::fs::WriteOptionFlag_Flush);
        if (nn::fs::WriteFile(handle, g_LogOffset, data, len, option) != 0)
            return false;
        g_LogOffset += static_cast<s64>(len);
        return true;
    }

    void WriteRaw(const char* data, size_t len) {
        while (g_LogLock.test_and_set(std::memory_order_acquire)) {
        }

        do {
            if (g_SdBroken)
                break;

            bool first = false;
            if (!g_SdReady) {
                const Result rc = nn::fs::MountSdCardForDebug("sd");
                if (rc != 0) {
                    /* Too early or not permitted: retry on later calls, then give up. */
                    g_LastMountRc = rc;
                    if (++g_MountFailures >= 20)
                        g_SdBroken = true;
                    break;
                }
                /* Start a fresh log every time the game boots. */
                nn::fs::DeleteFile(kLogPath);
                nn::fs::CreateFile(kLogPath, 0);
                g_SdReady = true;
                first = true;
            }

            nn::fs::FileHandle handle;
            if (nn::fs::OpenFile(&handle, kLogPath, nn::fs::OpenMode_Write | nn::fs::OpenMode_Append) != 0)
                break;

            if (first) {
                char header[512];
                int n = FormatBootReport(header, sizeof(header));
                if (n > 0) {
                    size_t hlen = static_cast<size_t>(n) < sizeof(header) ? static_cast<size_t>(n) : sizeof(header) - 1;
                    WriteAt(handle, header, hlen);
                }
            }

            WriteAt(handle, data, len);
            nn::fs::CloseFile(handle);
        } while (false);

        g_LogLock.clear(std::memory_order_release);
    }

    class LogBuilder {
        char m_Buf[4096];
        size_t m_Len = 0;

      public:
        void Add(const char* fmt, ...) __attribute__((format(printf, 2, 3)));

        void Flush() {
            if (m_Len != 0) {
                WriteRaw(m_Buf, m_Len);
                m_Len = 0;
            }
        }
    };

    void LogBuilder::Add(const char* fmt, ...) {
        if (m_Len + 2 >= sizeof(m_Buf))
            return;

        const size_t avail = sizeof(m_Buf) - 1 - m_Len;
        va_list args;
        va_start(args, fmt);
        const int n = std::vsnprintf(m_Buf + m_Len, avail, fmt, args);
        va_end(args);
        if (n < 0)
            return;

        const size_t wrote = static_cast<size_t>(n) < avail ? static_cast<size_t>(n) : avail - 1;
        m_Len += wrote;
        m_Buf[m_Len++] = '\n';
    }

    /* ------------------------------------------------------------------ */
    /* Game memory helpers                                                 */
    /* ------------------------------------------------------------------ */

    template<typename T>
    T Read(const void* base, size_t offset) {
        T value;
        std::memcpy(&value, static_cast<const u8*>(base) + offset, sizeof(T));
        return value;
    }

    bool UnitIsValid(void* unit) {
        using Fn = bool (*)(void*);
        return reinterpret_cast<Fn>(exl::util::modules::GetTargetOffset(off::UnitIsValid))(unit);
    }

    bool CheckSignatures() {
        for (int i = 0; i < kSignatureCount; i++) {
            const Signature& sig = kSignatures[i];
            u32 insn;
            std::memcpy(&insn, reinterpret_cast<const void*>(exl::util::modules::GetTargetOffset(sig.offset)), sizeof(insn));
            if (insn != sig.insn) {
                g_SigFailIndex = i;
                g_SigFound = insn;
                return false;
            }
        }
        return true;
    }

    void AddUnit(LogBuilder& log, const char* group, int index, void* unit) {
        if (unit == nullptr) {
            log.Add("  %s[%d] = null", group, index);
            return;
        }
        log.Add("  %s[%d] = %p valid=%d d8=%08x dc=%08x e0=%08x e4=%08x e8=%08x",
                group, index, unit, UnitIsValid(unit) ? 1 : 0,
                static_cast<unsigned>(Read<u32>(unit, 0xd8)),
                static_cast<unsigned>(Read<u32>(unit, 0xdc)),
                static_cast<unsigned>(Read<u32>(unit, 0xe0)),
                static_cast<unsigned>(Read<u32>(unit, 0xe4)),
                static_cast<unsigned>(Read<u32>(unit, 0xe8)));
    }

    void AddArea(LogBuilder& log, const char* when, void* area) {
        log.Add("[%s] area=%p side=%d mode=%d", when, area,
                static_cast<int>(Read<s32>(area, 0xdc)),
                static_cast<int>(Read<s32>(area, 0xe4)));
        for (int i = 0; i < 7; i++)
            AddUnit(log, "active", i, Read<void*>(area, 0x108 + static_cast<size_t>(i) * 8));
        for (int i = 0; i < 3; i++)
            AddUnit(log, "reserve", i, Read<void*>(area, 0x140 + static_cast<size_t>(i) * 8));
        for (int i = 0; i < 4; i++)
            AddUnit(log, "special", i, Read<void*>(area, 0x158 + static_cast<size_t>(i) * 8));
    }

    void* g_LastPartyUnit[6] = {};
}

/* ---------------------------------------------------------------------- */
/* Hooks (observe only)                                                    */
/* ---------------------------------------------------------------------- */

HOOK_DEFINE_TRAMPOLINE(BattleAreaSetupHook) {
    static void Callback(void* area, s32 mode) {
        dsts::LogBuilder log;
        log.Add("== BattleArea::Setup enter: area=%p mode=%d side=%d", area,
                static_cast<int>(mode), static_cast<int>(dsts::Read<s32>(area, 0xdc)));
        log.Flush();

        Orig(area, mode);

        dsts::AddArea(log, "after Setup", area);
        log.Flush();
    }
};

HOOK_DEFINE_TRAMPOLINE(HudLayoutPanelsHook) {
    static void Callback(void* hud, s32 count) {
        dsts::LogBuilder log;
        log.Add("== Hud::LayoutPanels: hud=%p count=%d guestFlag=%u", hud, static_cast<int>(count),
                static_cast<unsigned>(dsts::Read<u8>(hud, 0x19a8)));
        for (int i = 0; i < 7; i++) {
            const size_t base = (i < 6) ? (0x50 + static_cast<size_t>(i) * 0x3a0) : 0x1610;
            log.Add("  panel[%d] used=%u slot=%d", i,
                    static_cast<unsigned>(dsts::Read<u8>(hud, base + 0x398)),
                    static_cast<int>(dsts::Read<s32>(hud, base + 0x39c)));
        }
        log.Flush();

        Orig(hud, count);
    }
};

HOOK_DEFINE_TRAMPOLINE(GetPlayerPartyUnitHook) {
    static void* Callback(s32 index) {
        void* unit = Orig(index);
        if (index >= 0 && index < 6 && dsts::g_LastPartyUnit[index] != unit) {
            dsts::g_LastPartyUnit[index] = unit;
            dsts::LogBuilder log;
            log.Add("GetPlayerPartyUnit(%d) -> %p", static_cast<int>(index), unit);
            log.Flush();
        }
        return unit;
    }
};

/* SDK function (resolved by name, so it does not depend on the game version).
   The game mounts its RomFS right after setting up the file system, which makes
   this the earliest safe point to open the SD card and write the boot report. */
HOOK_DEFINE_TRAMPOLINE(MountRomHook) {
    static Result Callback(char const* name, void* cache, unsigned long cacheSize) {
        const Result rc = Orig(name, cache, cacheSize);
        dsts::LogBuilder log;
        log.Add("[boot] nn::fs::MountRom(\"%s\") -> 0x%x", name != nullptr ? name : "(null)", static_cast<unsigned>(rc));
        log.Flush();
        return rc;
    }
};

extern "C" void exl_main(void* x0, void* x1) {
    /* Setup hooking environment. */
    exl::hook::Initialize();

    /* Always installed, so the log also appears when the signature check fails. */
    MountRomHook::InstallAtFuncPtr(nn::fs::MountRom);

    /* Refuse to touch anything unless this is exactly game v262144. */
    if (!dsts::CheckSignatures())
        return;

    BattleAreaSetupHook::InstallAtOffset(dsts::off::BattleAreaSetup);
    HudLayoutPanelsHook::InstallAtOffset(dsts::off::HudLayoutPanels);
    GetPlayerPartyUnitHook::InstallAtOffset(dsts::off::GetPlayerPartyUnit);
    dsts::g_HooksInstalled = true;
}

extern "C" NORETURN void exl_exception_entry() {
    /* Note: this is only applicable in the context of applets/sysmodules. */
    EXL_ABORT("Default exception handler called!");
}
