#include "lib.hpp"
#include "nn/fs.hpp"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>

/*
 * DSTS Six Battle - Nintendo Switch port
 * Test build v0.10
 *
 * Target: Digimon Story Time Stranger (Switch) v262144
 *         main build ID 135C83CDEA06AEC2D858E1BC7D53D72F7257166C
 *
 * Port of "DSTS Waiting Slot Digimon Battle Crash Collector" (PC, Reloaded-II).
 *
 * Unlike the PC mod, the battle area is not enlarged: its active array already
 * has 7 slots, which fits 6 party Digimon + 1 guest, and the battle HUD already
 * owns 6 party panels + 1 guest panel. So the work is:
 *   1. At the end of BattleArea::Setup (right before Refresh/Position, same
 *      place as PC hook #000) move valid standby units into empty active slots.
 *   2. GetPlayerPartyUnit(3..5) normally reads the standby slots, which are now
 *      empty; return the promoted unit instead (PC hooks #007-#010).
 *   3. Hud::LayoutPanels only knows anchor sets for 1-4 panels (5+ crashes);
 *      lay out 5-7 panels in two columns like PC hook #001.
 *   4. Panel slot limits: SetPanelSlot (slot <= 3 -> <= 6) and the 11 unrolled
 *      "slot <= 2" checks of the all-panels function (PC patch #002).
 *
 * v0.4 (from the first hardware test of v0.3):
 *   - Hud panel count (0x1b4f20) is capped at 4 (cmp/mov #4 at 0x1b506c);
 *     raise the cap to 7 so 5-7 shown panels reach the two-column layout.
 *
 * v0.5 (v0.4 hung at battle start):
 *   - Setup has a light path for an area that is already built: it checks
 *     that active[0..2] / standby[0..2] still hold party 0..5 and, if so,
 *     keeps the units and returns without Refresh/Position. v0.4 promoted
 *     after that path and the battle never started. Instead, for a battle on
 *     a built area whose standby slots are occupied, make Setup take its own
 *     rebuild branch (stored flag +0xd8 != current -> destroy + full path),
 *     so promotion always happens at the end of the full path, where it was
 *     proven on hardware.
 *
 * v0.6 (v0.5 works; the battle info screen of a promoted Digimon shows the
 *       NEXT party member's level/personality/equipment, and the last one
 *       locks input): log, once per caller, every read of a promoted unit's
 *       slot index (GetSlotIndex 0x5d93f4, 4..6 while its party index is 3..5
 *       because the guest keeps slot 3) and every party entry lookup with an
 *       index >= 3 (0x507a3c / 0x50c658). The callers that show up when the
 *       info screen opens are the ones to fix. Nothing else changes.
 *
 * v0.7 (v0.6 log): the info screen opener 0x80a774 does
 *       slot = GetSlotIndex(unit); entry = Party::EntryAt(party, slot), so a
 *       promoted unit (slot 4..6 behind the guest) read party member slot
 *       (the next one), and slot 6 returned null: the screen never opened
 *       and input stayed locked. That one caller now gets the party index
 *       (3..5). No other GetSlotIndex call site feeds a party lookup, and the
 *       HUD, turn and AI callers keep the slot (their arrays cover slots 0..6,
 *       which enemy sides use in the base game). Diagnostics stay on.
 *
 * v0.8 (final battle log + hardware): a story ally joining mid-battle is
 *       placed by BattleArea::PlaceUnit (0x7d9fb0) into an active slot that
 *       the base game always leaves empty (5th-7th). With promotion that slot
 *       holds a promoted unit, so the game took its "replace" path: the old
 *       unit was hidden and queued for deletion without being marked off the
 *       field, so nothing ever hid its panel (ghost panel, unit gone, and the
 *       promotion record pointing at freed memory). Now, before the game
 *       places a unit over a promoted one, that unit goes back to its own
 *       standby slot (taken off the field the way the game takes off a unit
 *       it replaces, and marked off-field like the Change command does, so
 *       its panel hides), and the game places the newcomer into an empty
 *       slot exactly as in the base game. Promotion records now also check
 *       uid and species, so a reused address is never taken for the old
 *       unit. Every player-side placement is logged; the HUD dump is only
 *       written when it changes.
 *
 * v0.9 (v0.8 final battle with Change): after a Change the game re-sorts the
 *       saved party list so that each member's position matches its battle
 *       slot (0x597cb0-0x597d18: slot = GetSlotIndex(unit), and if it differs
 *       from the entry's position, Party::Swap(from, to) at 0x508210). For a
 *       promoted unit the slot is one higher than its party position, so the
 *       entries of party 4 and 5 were swapped (party 5 -> 6 is out of range and
 *       ignored). Later Changes put it right again in that test, but without
 *       one the standby order after the battle and the info screen would be
 *       off. That caller now gets the party index too, like the info screen.
 *
 * v0.10 (v0.9 hardware): in the mixed state (some promoted units sent back,
 *       others still in active 5-7) the Change command is offered on a
 *       promoted unit's own turn, but the game's Change only swaps active 1-3
 *       with standby, so it cannot work for a unit in active 5-7. Chosen
 *       behaviour: as soon as the game places a unit over a promoted one, ALL
 *       promoted units go back to standby. From then on the battle is exactly
 *       the base game layout (3 + guest + story units, standby members in
 *       standby), so Change and everything else behave as in the base game.
 *
 * Everything is still written to sd:/dsts_six_battle_log.txt.
 */

namespace nn::fs {
    /* Not declared by exlaunch's headers. */
    Result DeleteFile(char const* path);
    Result MountRom(char const* name, void* cache, unsigned long cacheSize);
}

namespace dsts {

    constexpr const char* kVersionText = "DSTS Six Battle test v0.10 (game v262144)";
    constexpr const char* kLogPath = "sd:/dsts_six_battle_log.txt";

    namespace off {
        constexpr ptrdiff_t BattleAreaSetup     = 0x7d7010; /* void BattleArea::Setup(BattleArea*, int encountGroupId) */
        constexpr ptrdiff_t BattleAreaRefresh   = 0x7d8668; /* void BattleArea::Refresh(BattleArea*) */
        constexpr ptrdiff_t HudPanelCountCap    = 0x1b506c; /* Hud::CountShownPanels: cmp w21, #4 / mov w8, #4 */
        constexpr ptrdiff_t HudLayoutPanels     = 0x1b5290; /* void Hud::LayoutPanels(Hud*, int count) */
        constexpr ptrdiff_t HudLayoutReady      = 0x1b4c1c; /* bool Hud::IsLayoutReady(Hud*) */
        constexpr ptrdiff_t HudAttachPanel      = 0x1b3b28; /* void Panel::Attach(Panel*, Pane* parent, const char* anchor) */
        constexpr ptrdiff_t LayoutFindPane      = 0xa8cd10; /* Pane* Layout::FindPane(Layout*, const u32* nameHash) */
        constexpr ptrdiff_t LayoutSetPaneOffset = 0xa8d060; /* void Layout::SetPaneOffset(Layout*, const u32* nameHash, const float vec[4]) */
        constexpr ptrdiff_t NameHash            = 0xb00e20; /* u32 NameHash(const char*) */
        constexpr ptrdiff_t GetPlayerPartyUnit  = 0x5674a0; /* Unit* GetPlayerPartyUnit(int partyIndex) */
        constexpr ptrdiff_t GetPlayerActiveUnit = 0x5673a0; /* Unit* GetPlayerActiveUnit(int activeSlot) */
        constexpr ptrdiff_t GameSingleton       = 0x525f94; /* Game* GetGame(); battle start info at +0x80 */
        constexpr ptrdiff_t UnitIsValid         = 0x5dfd9c; /* bool IsValid(Unit*) */
        constexpr ptrdiff_t UnitSlotIndex       = 0x5d93f4; /* int GetSlotIndex(Unit*): active index, standby index + 3 */
        constexpr ptrdiff_t PartyEntryAt        = 0x507a3c; /* Entry* Party::EntryAt(Party*, int) */
        constexpr ptrdiff_t PartyMemberAt       = 0x50c658; /* Entry* Party::MemberAt(Party*, int) */
        constexpr ptrdiff_t InfoScreenSlotRet   = 0x80a7a8; /* battle info screen: return from GetSlotIndex */
        constexpr ptrdiff_t PartySyncSlotRet    = 0x597d04; /* party list re-sort after Change: return from GetSlotIndex */
        constexpr ptrdiff_t BattleAreaPlaceUnit = 0x7d9fb0; /* void BattleArea::PlaceUnit(BattleArea*, const PlaceRequest*) */
        constexpr ptrdiff_t UnitLeaveBattle     = 0x5687e0; /* battle notification for a unit leaving the field */
        constexpr ptrdiff_t UnitActor           = 0x5d93c4; /* Actor* Unit::GetActor(Unit*) */
        constexpr ptrdiff_t ActorStop           = 0x5ad59c; /* void Actor::Stop(Actor*) */
        constexpr ptrdiff_t ActorSetVisible     = 0x5ad28c; /* void Actor::SetVisible(Actor*, bool) */
        constexpr ptrdiff_t UnitSetOffField     = 0x5defe4; /* Unit+0xcf8 = 3 (the HUD update then hides its panel) */
        constexpr ptrdiff_t PanelSlotLimit      = 0x1b65e8; /* Hud::SetPanelSlot: cmp w2, #3 */
    }

    /* BattleArea */
    constexpr size_t kAreaBuilt    = 0xd4;  /* u8, 0 = never built (Setup takes the full path) */
    constexpr size_t kAreaFlagCopy = 0xd8;  /* u8 copy of a start-info flag (0/1); a mismatch makes Setup rebuild */
    constexpr size_t kAreaSide     = 0xdc;  /* 0 = player */
    constexpr size_t kAreaEncount  = 0xe4;  /* encount_group id given to Setup, -1 = not a battle */
    constexpr size_t kAreaActive   = 0x108; /* Unit* [7] */
    constexpr size_t kAreaReserve  = 0x140; /* Unit* [3] */
    constexpr size_t kAreaSpecial  = 0x158; /* Unit* [4] */
    constexpr int kActiveSlots     = 7;
    constexpr int kReserveSlots    = 3;

    /* Unit */
    constexpr size_t kUnitSpecies  = 0xd8;
    constexpr size_t kUnitUid      = 0xdc;
    constexpr size_t kUnitKind     = 0xe8;  /* 1 = Digimon, 2 = agent */
    constexpr size_t kUnitPanel    = 0xcfc; /* party panel number */

    /* BattleArea::PlaceUnit request */
    constexpr size_t kReqType    = 0x0;  /* 1 active, 2 standby, 3 special, 4 fixed unit */
    constexpr size_t kReqIndex   = 0x4;
    constexpr size_t kReqUnit    = 0x8;
    constexpr size_t kReqInherit = 0x40; /* new unit takes HP/SP ratio, status and panel number of the one it replaces */
    constexpr size_t kReqKeepOld = 0x41; /* replaced unit kept in a list instead of being deleted */

    /* Battle start info (Game+0x80) */
    constexpr size_t kGameBattleInfo   = 0x80;
    constexpr size_t kInfoSpecialUnit  = 0x24; /* fixed unit spawned by the battle, -1 = none */

    /* Battle HUD */
    constexpr size_t kHudLayoutRoot  = 0x40;
    constexpr size_t kHudPanels      = 0x50;
    constexpr size_t kHudPanelStride = 0x3a0;
    constexpr size_t kHudGuestPanel  = 0x1610;
    constexpr size_t kHudGuestFlag   = 0x19a8;
    constexpr int kHudPartyPanels    = 6;

    /* Panel (inside the HUD) */
    constexpr size_t kPanelState     = 0x90;  /* 3 = shown, 5/6 = entering */
    constexpr size_t kPanelLayout    = 0xa0;
    constexpr size_t kPanelUsed      = 0x398;
    constexpr size_t kPanelSlot      = 0x39c;

    /* Two-column layout (values of PC hook #001, offsets from anchor status_pos00_00). */
    constexpr float kColumnX[2]   = { -0.32f, 0.03f };
    constexpr float kRowTop       = 0.045f;
    constexpr float kRowSpacing   = 0.105f;
    constexpr float kColumnDrop   = 0.05f;
    constexpr int kRowsPerColumn  = 4;

    /* cmp w8, #2 -> cmp w8, #6 in Hud's all-panels function (unrolled over 6 panels). */
    constexpr ptrdiff_t kAllPanelsSlotChecks[] = {
        0x1b639c, 0x1b63a8, 0x1b63b4, 0x1b63c0, 0x1b63cc, 0x1b63d8,
        0x1b6408, 0x1b6420, 0x1b6438, 0x1b6450, 0x1b6468,
    };
    constexpr u32 kCmpW8_2 = 0x7100091f;
    constexpr u32 kCmpW8_6 = 0x7100191f;
    constexpr u32 kCmpW2_3 = 0x71000c5f;
    constexpr u32 kCmpW2_6 = 0x7100185f;
    constexpr u32 kCmpW21_4 = 0x710012bf;
    constexpr u32 kCmpW21_7 = 0x71001ebf;
    constexpr u32 kMovW8_4 = 0x52800088;
    constexpr u32 kMovW8_7 = 0x528000e8;

    /* Instruction words that must match game v262144 before anything is touched. */
    struct Signature {
        ptrdiff_t offset;
        u32 insn;
    };

    constexpr Signature kSignatures[] = {
        { 0x7d7010, 0xd10383ff }, /* BattleArea::Setup: sub sp, sp, #0xe0 */
        { 0x7d7034, 0xb900e401 }, /* BattleArea::Setup: str w1, [x0, #0xe4] */
        { 0x7d80f4, 0x9400015d }, /* BattleArea::Setup: bl Refresh */
        { 0x7d7fc4, 0x9105027b }, /* BattleArea::Setup: add x27, x19, #0x140 */
        { 0x7d806c, 0xb9402795 }, /* BattleArea::Setup: ldr w21, [x28, #0x24] (special unit) */
        { 0x7d593c, 0xa9be7bfd }, /* BattleArea ctor */
        { 0x7d8668, 0xd10143ff }, /* BattleArea::Refresh */
        { 0x7d70c8, 0x39435268 }, /* BattleArea::Setup: ldrb w8, [x19, #0xd4] (built?) */
        { 0x7d70cc, 0x34006028 }, /* BattleArea::Setup: cbz w8 (not built -> full path) */
        { 0x7d70e8, 0x39436268 }, /* BattleArea::Setup: ldrb w8, [x19, #0xd8] */
        { 0x7d70f0, 0x54005ec1 }, /* BattleArea::Setup: b.ne rebuild (0x7d7cc8) */
        { 0x7d7ccc, 0x97fffba4 }, /* BattleArea::Setup: bl destroy units (0x7d6b5c) */
        { 0x7d7ce4, 0x3903627b }, /* BattleArea::Setup: strb w27, [x19, #0xd8] (full path rewrites it) */
        { 0x7d8448, 0x17ffff2e }, /* BattleArea::Setup: light path end, b epilogue (skips Refresh/Position) */
        { 0x1b506c, kCmpW21_4 },  /* Hud::CountShownPanels: cmp w21, #4 */
        { 0x1b5070, kMovW8_4 },   /* Hud::CountShownPanels: mov w8, #4 */
        { 0x1b5290, 0xd10203ff }, /* Hud::LayoutPanels: sub sp, sp, #0x80 */
        { 0x1b52c8, 0xf9405508 }, /* Hud::LayoutPanels: ldr x8, [x8, #0xa8] */
        { 0x1b4c1c, 0xa9be7bfd }, /* Hud::IsLayoutReady */
        { 0x1b3b28, 0xa9bd7bfd }, /* Panel::Attach */
        { 0xa8cd10, 0xa9bf7bfd }, /* Layout::FindPane */
        { 0xa8d060, 0xa9bb7bfd }, /* Layout::SetPaneOffset */
        { 0xb00e20, 0xb40001a0 }, /* NameHash: cbz x0 */
        { 0x5674a0, 0xa9be7bfd }, /* GetPlayerPartyUnit */
        { 0x5674f4, 0x71000a7f }, /* GetPlayerPartyUnit: cmp w19, #2 */
        { 0x5673a0, 0xa9be7bfd }, /* GetPlayerActiveUnit */
        { 0x525f94, 0xa9be7bfd }, /* GetGame */
        { 0x526870, 0xf9404000 }, /* Game::GetBattleInfo: ldr x0, [x0, #0x80] */
        { 0x5dfd9c, 0xb4000120 }, /* IsValid: cbz x0 */
        { 0x5d93f4, 0xa9bd7bfd }, /* GetSlotIndex */
        { 0x5d9070, 0x940000e1 }, /* Unit HUD update: bl GetSlotIndex (-> SetPanelSlot) */
        { 0x507a3c, 0x37f80161 }, /* Party::EntryAt: tbnz w1, #31 */
        { 0x50c658, 0x37f80161 }, /* Party::MemberAt: tbnz w1, #31 */
        { 0x80a7a4, 0x97f73b14 }, /* battle info screen: bl GetSlotIndex */
        { 0x80a7c0, 0x97f3f49f }, /* battle info screen: bl Party::EntryAt(party, slot) */
        { 0x597cf8, 0xb9400515 }, /* party re-sort: ldr w21, [x8, #4] (entry position) */
        { 0x597d00, 0x940105bd }, /* party re-sort: bl GetSlotIndex */
        { 0x597d04, 0x6b0002bf }, /* party re-sort: cmp w21, w0 */
        { 0x597d18, 0x97fdc13e }, /* party re-sort: bl Party::Swap(party, from, to) */
        { 0x7d9fb0, 0xfc190fe8 }, /* PlaceUnit: str d8, [sp, #-0x70]! */
        { 0x7da03c, 0xb9400688 }, /* PlaceUnit type 1: ldr w8, [x20, #4] */
        { 0x7da04c, 0x91042119 }, /* PlaceUnit type 1: add x25, x8, #0x108 (active) */
        { 0x7da06c, 0x91050119 }, /* PlaceUnit type 2: add x25, x8, #0x140 (standby) */
        { 0x7da104, 0x39410288 }, /* PlaceUnit: ldrb w8, [x20, #0x40] (inherit) */
        { 0x7da170, 0xb94cfea9 }, /* PlaceUnit: ldr w9, [x21, #0xcfc] (panel number) */
        { 0x7da19c, 0x97f63991 }, /* PlaceUnit: bl UnitLeaveBattle(old) */
        { 0x7da1a4, 0x97f7fc88 }, /* PlaceUnit: bl Unit::GetActor(old) */
        { 0x7da1a8, 0x97f74cfd }, /* PlaceUnit: bl Actor::Stop */
        { 0x7da1b8, 0x97f74c35 }, /* PlaceUnit: bl Actor::SetVisible(actor, false) */
        { 0x7da384, 0xf9400688 }, /* PlaceUnit: ldr x8, [x20, #8] (new unit) */
        { 0x5687e0, 0xa9be7bfd }, /* UnitLeaveBattle */
        { 0x5d93c4, 0x5292ef08 }, /* Unit::GetActor: mov w8, #0x9778 */
        { 0x5ad59c, 0xa9ba7bfd }, /* Actor::Stop */
        { 0x5ad28c, 0xf94f8400 }, /* Actor::SetVisible: ldr x0, [x0, #0x1f08] */
        { 0x5defe4, 0x52800068 }, /* Unit::SetOffField: mov w8, #3 */
        { 0x5defe8, 0xb90cf808 }, /* Unit::SetOffField: str w8, [x0, #0xcf8] */
        { 0x1b65e0, 0x7100143f }, /* Hud::SetPanelSlot: cmp w1, #5 */
        { 0x1b65e8, kCmpW2_3 },   /* Hud::SetPanelSlot: cmp w2, #3 */
        { 0x1b639c, kCmpW8_2 }, { 0x1b63a8, kCmpW8_2 }, { 0x1b63b4, kCmpW8_2 }, { 0x1b63c0, kCmpW8_2 },
        { 0x1b63cc, kCmpW8_2 }, { 0x1b63d8, kCmpW8_2 }, { 0x1b6408, kCmpW8_2 }, { 0x1b6420, kCmpW8_2 },
        { 0x1b6438, kCmpW8_2 }, { 0x1b6450, kCmpW8_2 }, { 0x1b6468, kCmpW8_2 },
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
                             "%s\nmain base = %p\nsignatures: MISMATCH #%d at main+0x%lx found=%08x expected=%08x -> nothing installed\nsd mount: ok (failed tries before: %d, last rc=0x%x)\n",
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
        /* Sleep while waiting: a higher-priority thread spinning here could
           otherwise starve a lower-priority holder on the same core forever. */
        while (g_LogLock.test_and_set(std::memory_order_acquire)) {
            svcSleepThread(100000); /* 0.1 ms */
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

    /* One line with its own small frame, for hooks on hot or deep call paths:
       a LogBuilder (4 KB) in the hook would be reserved on every call. */
    __attribute__((noinline, format(printf, 1, 2))) void LogLine(const char* fmt, ...) {
        char buf[256];
        va_list args;
        va_start(args, fmt);
        const int n = std::vsnprintf(buf, sizeof(buf) - 1, fmt, args);
        va_end(args);
        if (n < 0)
            return;
        size_t len = static_cast<size_t>(n) < sizeof(buf) - 1 ? static_cast<size_t>(n) : sizeof(buf) - 2;
        buf[len++] = '\n';
        WriteRaw(buf, len);
    }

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

    template<typename T>
    void Write(void* base, size_t offset, T value) {
        std::memcpy(static_cast<u8*>(base) + offset, &value, sizeof(T));
    }

    template<typename Fn>
    Fn GameFn(ptrdiff_t offset) {
        return reinterpret_cast<Fn>(exl::util::modules::GetTargetOffset(offset));
    }

    bool UnitIsValid(void* unit) {
        return GameFn<bool (*)(void*)>(off::UnitIsValid)(unit);
    }

    void* ActiveSlot(void* area, int i) { return Read<void*>(area, kAreaActive + static_cast<size_t>(i) * 8); }
    void* ReserveSlot(void* area, int i) { return Read<void*>(area, kAreaReserve + static_cast<size_t>(i) * 8); }

    u8* HudPanel(void* hud, int i) {
        return static_cast<u8*>(hud) + (i < kHudPartyPanels ? kHudPanels + static_cast<size_t>(i) * kHudPanelStride : kHudGuestPanel);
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
        log.Add("[%s] area=%p side=%d encount=%d", when, area,
                static_cast<int>(Read<s32>(area, kAreaSide)),
                static_cast<int>(Read<s32>(area, kAreaEncount)));
        for (int i = 0; i < kActiveSlots; i++)
            AddUnit(log, "active", i, ActiveSlot(area, i));
        for (int i = 0; i < kReserveSlots; i++)
            AddUnit(log, "reserve", i, ReserveSlot(area, i));
        for (int i = 0; i < 4; i++)
            AddUnit(log, "special", i, Read<void*>(area, kAreaSpecial + static_cast<size_t>(i) * 8));
    }

    /* ------------------------------------------------------------------ */
    /* Promotion of standby units                                          */
    /* ------------------------------------------------------------------ */

    /* Set while BattleArea::Setup runs. The full path calls Refresh once at its
       end; the light path (area already built) returns without calling it. */
    void* g_SetupArea = nullptr;
    bool g_SetupRefreshSeen = false;

    /* Party index 3 + k -> unit that was moved out of standby slot k. */
    struct Promotion {
        void* unit;
        u32 uid;
        u32 species;
    };
    Promotion g_Promoted[kReserveSlots] = {};

    /* Fixed unit that the battle spawns itself (start info +0x24), -1 = none.
       PC hook #000 only promotes when this is -1 or 0. */
    s32 BattleSpecialUnit() {
        void* game = GameFn<void* (*)()>(off::GameSingleton)();
        void* info = game != nullptr ? Read<void*>(game, kGameBattleInfo) : nullptr;
        return info != nullptr ? Read<s32>(info, kInfoSpecialUnit) : -1;
    }

    bool HasStandbyUnits(void* area) {
        for (int k = 0; k < kReserveSlots; k++) {
            void* unit = ReserveSlot(area, k);
            if (unit != nullptr && UnitIsValid(unit))
                return true;
        }
        return false;
    }

    /* A battle Setup on an area that is already built takes the light path,
       which keeps the units and skips Refresh/Position, so there is no safe
       point to promote in it. When standby units would have to be promoted,
       make the stored flag copy differ: Setup then destroys the units itself
       and takes the full path, rewriting the copy (0x7d7ce4). */
    bool ShouldForceFullSetup(void* area, s32 encount) {
        if (Read<s32>(area, kAreaSide) != 0 || encount == -1)
            return false;
        if (Read<u8>(area, kAreaBuilt) == 0)
            return false; /* full path anyway */
        if (!HasStandbyUnits(area))
            return false;
        const s32 special = BattleSpecialUnit();
        return special == -1 || special == 0;
    }

    /* Returns the number of units moved. */
    int TryPromote(void* area, const char* path, LogBuilder& log) {
        const s32 side = Read<s32>(area, kAreaSide);
        const s32 encount = Read<s32>(area, kAreaEncount);
        if (side != 0)
            return 0;
        if (encount == -1) {
            log.Add("promote (%s): skipped (setup without encount group)", path);
            return 0;
        }

        const s32 special = BattleSpecialUnit();
        if (special != -1 && special != 0) {
            log.Add("promote (%s): skipped (battle with fixed unit %d)", path, static_cast<int>(special));
            return 0;
        }

        /* Same rule as PC hook #000: each valid standby unit goes to the first
           active slot that does not hold a valid unit, the two are swapped. */
        Promotion promoted[kReserveSlots] = {};
        int next = 0;
        int moved = 0;
        for (int k = 0; k < kReserveSlots; k++) {
            void* unit = ReserveSlot(area, k);
            if (unit == nullptr || !UnitIsValid(unit))
                continue;
            while (next < kActiveSlots) {
                void* slot = ActiveSlot(area, next);
                if (slot == nullptr || !UnitIsValid(slot))
                    break;
                next++;
            }
            if (next >= kActiveSlots) {
                log.Add("promote: no free active slot left for reserve[%d]", k);
                break;
            }
            void* displaced = ActiveSlot(area, next);
            Write<void*>(area, kAreaActive + static_cast<size_t>(next) * 8, unit);
            Write<void*>(area, kAreaReserve + static_cast<size_t>(k) * 8, displaced);
            promoted[k] = { unit, Read<u32>(unit, kUnitUid), Read<u32>(unit, kUnitSpecies) };
            log.Add("promote: reserve[%d] %p -> active[%d]", k, unit, next);
            next++;
            moved++;
        }

        for (int k = 0; k < kReserveSlots; k++)
            g_Promoted[k] = promoted[k];
        log.Add("promote (%s): %d unit(s) moved (encount=%d)", path, moved, static_cast<int>(encount));
        return moved;
    }

    bool SameIdentity(const void* unit, const Promotion& p) {
        return Read<s32>(unit, kUnitKind) == 1 && Read<u32>(unit, kUnitUid) == p.uid && Read<u32>(unit, kUnitSpecies) == p.species;
    }

    /* The promoted unit itself: same address and same identity. The address
       alone is not enough once the game has deleted the unit and reused it. */
    bool IsPromotedUnit(const void* unit, const Promotion& p) {
        return unit != nullptr && p.unit != nullptr && unit == p.unit && SameIdentity(unit, p);
    }

    /* Finds the unit of party index 3 + k among the current player active slots. */
    void* FindPromotedUnit(int k) {
        const Promotion& p = g_Promoted[k];
        if (p.unit == nullptr)
            return nullptr;
        auto getActive = GameFn<void* (*)(s32)>(off::GetPlayerActiveUnit);
        void* byIdentity = nullptr;
        for (int j = 0; j < kActiveSlots; j++) {
            void* unit = getActive(j);
            if (unit == nullptr)
                continue;
            if (IsPromotedUnit(unit, p))
                return unit;
            if (byIdentity == nullptr && SameIdentity(unit, p))
                byIdentity = unit;
        }
        return byIdentity;
    }

    void* g_LastPartyUnit[6] = {};

    /* ------------------------------------------------------------------ */
    /* v0.6 diagnostics                                                    */
    /* ------------------------------------------------------------------ */

    int PromotedIndexOf(const void* unit) {
        if (unit == nullptr)
            return -1;
        for (int k = 0; k < kReserveSlots; k++) {
            if (IsPromotedUnit(unit, g_Promoted[k]))
                return k;
        }
        return -1;
    }

    bool AnyPromoted() {
        for (const auto& promoted : g_Promoted) {
            if (promoted.unit != nullptr)
                return true;
        }
        return false;
    }

    u64 NowMs() {
        u64 ticks;
        asm volatile("mrs %0, cntpct_el0" : "=r"(ticks)); /* 19.2 MHz */
        return ticks / 19200;
    }

    unsigned long MainOffset(uintptr_t addr) {
        return static_cast<unsigned long>(addr - exl::util::modules::GetTargetStart());
    }

    /* (kind, caller, a, b) combinations already logged: a lock-free hash set,
       so hooks on any thread can check it without waiting on each other. */
    constexpr u32 kSeenSlots = 1024;            /* power of two */
    constexpr u32 kSeenLimit = kSeenSlots * 3 / 4;
    std::atomic<u64> g_Seen[kSeenSlots];
    std::atomic<u32> g_SeenCount;

    bool FirstTime(u32 kind, uintptr_t caller, s32 a, s32 b) {
        /* caller: 40 bits of address (user space is 39 bits), then 8+8+8 bits. */
        const u64 key = (static_cast<u64>(caller & 0xFFFFFFFFFFull) << 24) | (static_cast<u64>(kind & 0xFF) << 16) |
                        (static_cast<u64>(static_cast<u32>(a) & 0xFF) << 8) | static_cast<u64>(static_cast<u32>(b) & 0xFF);
        u64 h = key * 0x9E3779B97F4A7C15ull;
        u32 i = static_cast<u32>(h >> 54) & (kSeenSlots - 1);
        for (u32 probe = 0; probe < kSeenSlots; probe++, i = (i + 1) & (kSeenSlots - 1)) {
            u64 cur = g_Seen[i].load(std::memory_order_acquire);
            if (cur == key)
                return false;
            if (cur == 0) {
                if (g_SeenCount.load(std::memory_order_relaxed) >= kSeenLimit)
                    return false; /* enough: stop logging new callers */
                if (g_Seen[i].compare_exchange_strong(cur, key, std::memory_order_acq_rel)) {
                    g_SeenCount.fetch_add(1, std::memory_order_relaxed);
                    return true;
                }
                if (cur == key) /* another thread inserted the same key */
                    return false;
            }
        }
        return false;
    }

    /* ------------------------------------------------------------------ */
    /* Story units placed over promoted units (v0.8)                       */
    /* ------------------------------------------------------------------ */

    void AddUnitBrief(char* buf, size_t size, void* unit) {
        if (unit == nullptr) {
            std::snprintf(buf, size, "null");
            return;
        }
        std::snprintf(buf, size, "%p(sp=%x uid=%08x kind=%d panel=%d)", unit, static_cast<unsigned>(Read<u32>(unit, kUnitSpecies)),
                      static_cast<unsigned>(Read<u32>(unit, kUnitUid)), static_cast<int>(Read<s32>(unit, kUnitKind)),
                      static_cast<int>(Read<s32>(unit, kUnitPanel)));
    }

    void* PlaceTarget(void* area, s32 type, s32 index) {
        switch (type) {
            case 1: return index >= 0 && index < kActiveSlots ? ActiveSlot(area, index) : nullptr;
            case 2: return index >= 0 && index < kReserveSlots ? ReserveSlot(area, index) : nullptr;
            case 3: return index >= 0 && index < 4 ? Read<void*>(area, kAreaSpecial + static_cast<size_t>(index) * 8) : nullptr;
            default: return nullptr;
        }
    }

    /* Undo the promotion of party index 3 + k, which sits in active[slot]:
       back to its own standby slot, off the field. Returns false if that
       standby slot now holds another valid unit. */
    bool ReturnToStandby(void* area, int slot, int k, LogBuilder& log) {
        void* unit = ActiveSlot(area, slot);
        void* home = ReserveSlot(area, k);
        if (home != nullptr && UnitIsValid(home))
            return false;

        /* Off the field the way PlaceUnit takes off a unit it replaces
           (0x7da198-0x7da1b8)... */
        GameFn<void (*)(void*)>(off::UnitLeaveBattle)(unit);
        auto getActor = GameFn<void* (*)(void*)>(off::UnitActor);
        if (void* actor = getActor(unit); actor != nullptr)
            GameFn<void (*)(void*)>(off::ActorStop)(actor);
        if (void* actor = getActor(unit); actor != nullptr)
            GameFn<void (*)(void*, bool)>(off::ActorSetVisible)(actor, false);
        /* ...and marked off the field like the Change command does (0x597494),
           so its own HUD update hides its panel. */
        GameFn<void (*)(void*)>(off::UnitSetOffField)(unit);

        /* Exactly what promotion swapped: whatever it displaced goes back too. */
        Write<void*>(area, kAreaActive + static_cast<size_t>(slot) * 8, home);
        Write<void*>(area, kAreaReserve + static_cast<size_t>(k) * 8, unit);
        g_Promoted[k] = {};
        log.Add("  -> party %d (%p) back to standby[%d], active[%d] is free for the game", 3 + k, unit, k, slot);
        return true;
    }

    /* Active slot holding promoted unit k, -1 if none. */
    int ActiveSlotOfPromoted(void* area, int k) {
        for (int i = 0; i < kActiveSlots; i++) {
            if (IsPromotedUnit(ActiveSlot(area, i), g_Promoted[k]))
                return i;
        }
        return -1;
    }

    /* ------------------------------------------------------------------ */
    /* HUD layout                                                          */
    /* ------------------------------------------------------------------ */

    bool g_CustomLayoutActive = false;

    u32 Hash(const char* name) {
        return GameFn<u32 (*)(const char*)>(off::NameHash)(name);
    }

    void SetPanelOffset(u8* panel, u32 paneHash, float x, float y) {
        void* layout = Read<void*>(panel, kPanelLayout);
        if (layout == nullptr)
            return;
        alignas(16) float vec[4] = { x, y, 0.0f, 0.0f };
        GameFn<void (*)(void*, const u32*, const float*)>(off::LayoutSetPaneOffset)(layout, &paneHash, vec);
    }

    void ResetPanelOffsets(void* hud) {
        const u32 paneHash = Hash("ui_btl_status_panel");
        for (int i = 0; i <= kHudPartyPanels; i++)
            SetPanelOffset(HudPanel(hud, i), paneHash, 0.0f, 0.0f);
    }

    bool PanelIsShown(const u8* panel) {
        const s32 state = Read<s32>(panel, kPanelState);
        return state == 3 || state == 5 || state == 6;
    }

    /* Returns true if handled here; false means "use the game's own" (count 1-4).
       The game's own must never run with count >= 5: its anchor table only has
       entries for 1-4 panels and it would read through a null pointer. */
    bool LayoutPanelsCustom(void* hud, s32 count, LogBuilder& log) {
        if (count <= 4)
            return false;
        if (!GameFn<bool (*)(void*)>(off::HudLayoutReady)(hud))
            return true; /* the game does nothing in this case either */

        /* Same selection as the game: shown party panels with a slot, then the guest. */
        u8* picked[kHudPartyPanels + 1];
        int n = 0;
        for (int i = 0; i < kHudPartyPanels && n < count; i++) {
            u8* panel = HudPanel(hud, i);
            if (!PanelIsShown(panel) || Read<u8>(panel, kPanelUsed) == 0 || Read<s32>(panel, kPanelSlot) < 0)
                continue;
            picked[n++] = panel;
        }
        if (n < count && Read<u8>(hud, kHudGuestFlag) != 0)
            picked[n++] = HudPanel(hud, kHudPartyPanels);

        if (n == 0)
            return true;

        /* Stable sort by battle slot, like the game. */
        for (int i = 1; i < n; i++) {
            u8* cur = picked[i];
            const s32 slot = Read<s32>(cur, kPanelSlot);
            int j = i - 1;
            while (j >= 0 && Read<s32>(picked[j], kPanelSlot) > slot) {
                picked[j + 1] = picked[j];
                j--;
            }
            picked[j + 1] = cur;
        }

        void* root = Read<void*>(hud, kHudLayoutRoot);
        if (root == nullptr)
            return true;
        const u32 parentHash = Hash("ui_btl_status_pos");
        void* parent = GameFn<void* (*)(void*, const u32*)>(off::LayoutFindPane)(root, &parentHash);
        if (parent == nullptr) {
            log.Add("  layout: parent pane not found, skipped");
            return true;
        }

        const u32 paneHash = Hash("ui_btl_status_panel");
        auto attach = GameFn<void (*)(void*, void*, const char*)>(off::HudAttachPanel);
        for (int i = 0; i < n; i++) {
            const int column = i >= kRowsPerColumn ? 1 : 0;
            const int row = column != 0 ? i - kRowsPerColumn : i;
            const float x = kColumnX[column];
            const float y = kRowTop - static_cast<float>(row) * kRowSpacing - static_cast<float>(column) * kColumnDrop;
            attach(picked[i], parent, "status_pos00_00");
            SetPanelOffset(picked[i], paneHash, x, y);
            log.Add("  layout: slot %d -> column %d row %d", static_cast<int>(Read<s32>(picked[i], kPanelSlot)), column, row);
        }
        g_CustomLayoutActive = true;
        return true;
    }

    void ApplyCodePatches() {
        exl::patch::CodePatcher patcher(static_cast<uintptr_t>(off::PanelSlotLimit));
        patcher.Write<u32>(kCmpW2_6);
        for (const ptrdiff_t site : kAllPanelsSlotChecks) {
            patcher.Seek(static_cast<uintptr_t>(site));
            patcher.Write<u32>(kCmpW8_6);
        }
        /* Shown panel count: min(n, 4) -> min(n, 7). */
        patcher.Seek(static_cast<uintptr_t>(off::HudPanelCountCap));
        patcher.Write<u32>(kCmpW21_7);
        patcher.Write<u32>(kMovW8_7);
    }
}

/* ---------------------------------------------------------------------- */
/* Hooks                                                                   */
/* ---------------------------------------------------------------------- */

HOOK_DEFINE_TRAMPOLINE(BattleAreaSetupHook) {
    static void Callback(void* area, s32 encount) {
        dsts::LogBuilder log;
        log.Add("== BattleArea::Setup enter: area=%p encount=%d side=%d", area,
                static_cast<int>(encount), static_cast<int>(dsts::Read<s32>(area, dsts::kAreaSide)));
        log.Flush();

        /* A new player-side setup invalidates the previous promotion record. */
        if (dsts::Read<s32>(area, dsts::kAreaSide) == 0) {
            for (auto& promoted : dsts::g_Promoted)
                promoted = {};
        }

        if (dsts::ShouldForceFullSetup(area, encount)) {
            dsts::Write<u8>(area, dsts::kAreaFlagCopy, 2);
            log.Add("force full setup: standby units present on a built area");
            log.Flush();
        }

        dsts::g_SetupArea = area;
        dsts::g_SetupRefreshSeen = false;
        Orig(area, encount);
        dsts::g_SetupArea = nullptr;

        if (!dsts::g_SetupRefreshSeen)
            log.Add("light setup (kept units, no promotion here)");

        dsts::AddArea(log, "after Setup", area);
        log.Flush();
    }
};

/* Called once at the very end of Setup's full path, before Position (PC hook #000). */
HOOK_DEFINE_TRAMPOLINE(BattleAreaRefreshHook) {
    static void Callback(void* area) {
        if (area == dsts::g_SetupArea && !dsts::g_SetupRefreshSeen) {
            dsts::g_SetupRefreshSeen = true;
            dsts::LogBuilder log;
            dsts::TryPromote(area, "full setup", log);
            log.Flush();
        }
        Orig(area);
    }
};

namespace dsts {
    /* Last HUD state written to the log: the layout runs every turn, so only
       changes are written. */
    struct HudSnapshot {
        s32 count;
        u8 guest;
        u8 used[kHudPartyPanels + 1];
        s32 slot[kHudPartyPanels + 1];
        s32 state[kHudPartyPanels + 1];
    };
    HudSnapshot g_LastHud = {};
    bool g_LastHudValid = false;

    bool HudChanged(void* hud, s32 count) {
        HudSnapshot now = {};
        now.count = count;
        now.guest = Read<u8>(hud, kHudGuestFlag);
        for (int i = 0; i <= kHudPartyPanels; i++) {
            const u8* panel = HudPanel(hud, i);
            now.used[i] = Read<u8>(panel, kPanelUsed);
            now.slot[i] = Read<s32>(panel, kPanelSlot);
            now.state[i] = Read<s32>(panel, kPanelState);
        }
        const bool changed = !g_LastHudValid || std::memcmp(&now, &g_LastHud, sizeof(now)) != 0;
        g_LastHud = now;
        g_LastHudValid = true;
        return changed;
    }
}

HOOK_DEFINE_TRAMPOLINE(HudLayoutPanelsHook) {
    static void Callback(void* hud, s32 count) {
        const bool changed = dsts::HudChanged(hud, count);
        dsts::LogBuilder log;
        log.Add("== Hud::LayoutPanels: hud=%p count=%d guestFlag=%u", hud, static_cast<int>(count),
                static_cast<unsigned>(dsts::Read<u8>(hud, dsts::kHudGuestFlag)));
        for (int i = 0; i <= dsts::kHudPartyPanels; i++) {
            const u8* panel = dsts::HudPanel(hud, i);
            log.Add("  panel[%d] used=%u slot=%d state=%d", i,
                    static_cast<unsigned>(dsts::Read<u8>(panel, dsts::kPanelUsed)),
                    static_cast<int>(dsts::Read<s32>(panel, dsts::kPanelSlot)),
                    static_cast<int>(dsts::Read<s32>(panel, dsts::kPanelState)));
        }

        if (!dsts::LayoutPanelsCustom(hud, count, log)) {
            /* Up to 4 panels: the game's own anchors. Undo our offsets first. */
            if (dsts::g_CustomLayoutActive) {
                dsts::ResetPanelOffsets(hud);
                dsts::g_CustomLayoutActive = false;
            }
            if (changed)
                log.Flush();
            Orig(hud, count);
            return;
        }
        if (changed)
            log.Flush();
    }
};

/* Story units joining or leaving mid-battle (v0.8). */
HOOK_DEFINE_TRAMPOLINE(BattleAreaPlaceUnitHook) {
    static void Callback(void* area, void* req) {
        if (dsts::Read<s32>(area, dsts::kAreaSide) != 0) {
            Orig(area, req);
            return;
        }
        const uintptr_t caller = reinterpret_cast<uintptr_t>(__builtin_return_address(0));
        const s32 type = dsts::Read<s32>(req, dsts::kReqType);
        const s32 index = dsts::Read<s32>(req, dsts::kReqIndex);
        void* incoming = dsts::Read<void*>(req, dsts::kReqUnit);
        void* current = dsts::PlaceTarget(area, type, index);
        const u8 inherit = dsts::Read<u8>(req, dsts::kReqInherit);

        char newDesc[96];
        char oldDesc[96];
        dsts::AddUnitBrief(newDesc, sizeof(newDesc), incoming);
        dsts::AddUnitBrief(oldDesc, sizeof(oldDesc), current);
        dsts::LogBuilder log;
        log.Add("[%lu ms] == place: type=%d index=%d new=%s old=%s inherit=%u keep=%u caller=main+0x%lx",
                static_cast<unsigned long>(dsts::NowMs()), static_cast<int>(type), static_cast<int>(index), newDesc, oldDesc,
                static_cast<unsigned>(inherit), static_cast<unsigned>(dsts::Read<u8>(req, dsts::kReqKeepOld)),
                dsts::MainOffset(caller));

        bool involved = false;
        bool clearedInherit = false;
        const int k = type == 1 ? dsts::PromotedIndexOf(current) : -1;
        if (k >= 0 && incoming != current) {
            /* The story takes over the extra slots: every promoted unit goes back
               to standby, so the rest of the battle runs on the base game layout
               (the game's Change cannot move a unit in active 5-7). */
            involved = true;
            log.Add("  story claims active[%d] held by party %d: all promoted units go back to standby", index, 3 + k);
            const bool targetBack = dsts::ReturnToStandby(area, index, k, log);
            for (int j = 0; j < dsts::kReserveSlots; j++) {
                if (j == k || dsts::g_Promoted[j].unit == nullptr)
                    continue;
                const int slot = dsts::ActiveSlotOfPromoted(area, j);
                if (slot < 0)
                    continue;
                if (!dsts::ReturnToStandby(area, slot, j, log))
                    log.Add("  -> standby[%d] is taken: party %d stays in active[%d]", j, 3 + j, slot);
            }
            if (!targetBack) {
                /* Its standby slot is taken: let the game replace it, but do not
                   let the newcomer take over its HP ratio and party panel. */
                if (inherit != 0) {
                    dsts::Write<u8>(req, dsts::kReqInherit, 0);
                    clearedInherit = true;
                }
                dsts::g_Promoted[k] = {};
                log.Add("  -> standby[%d] is taken: the game replaces party %d (no inheritance)", k, 3 + k);
            }
        }
        log.Flush();

        Orig(area, req);

        if (clearedInherit)
            dsts::Write<u8>(req, dsts::kReqInherit, inherit);
        if (involved || (type == 1 && index >= 3)) {
            dsts::AddArea(log, "after place", area);
            log.Flush();
        }
    }
};

HOOK_DEFINE_TRAMPOLINE(GetPlayerPartyUnitHook) {
    static void* Callback(s32 index) {
        void* unit = Orig(index);
        if (unit == nullptr && index >= 3 && index <= 5)
            unit = dsts::FindPromotedUnit(index - 3);

        if (index >= 0 && index < 6 && dsts::g_LastPartyUnit[index] != unit) {
            dsts::g_LastPartyUnit[index] = unit;
            dsts::LogLine("GetPlayerPartyUnit(%d) -> %p", static_cast<int>(index), unit);
        }
        return unit;
    }
};

/* v0.6 diagnostics: who turns a promoted unit into a slot / party index. */
HOOK_DEFINE_TRAMPOLINE(GetSlotIndexHook) {
    static s32 Callback(void* unit) {
        const uintptr_t caller = reinterpret_cast<uintptr_t>(__builtin_return_address(0));
        const s32 slot = Orig(unit);
        const int k = dsts::PromotedIndexOf(unit);
        if (k < 0)
            return slot;

        /* The battle info screen and the party list re-sort after a Change use
           this value as the party position. A promoted unit sits behind the
           guest in the active list, so its slot is one higher than its party
           position: give those callers the party index. */
        const bool infoScreen = caller == exl::util::modules::GetTargetOffset(dsts::off::InfoScreenSlotRet);
        const bool partySync = caller == exl::util::modules::GetTargetOffset(dsts::off::PartySyncSlotRet);
        if (infoScreen || partySync) {
            const s32 partyIndex = 3 + k;
            if (dsts::FirstTime(4, caller, k, slot)) {
                dsts::LogLine("[%lu ms] fix %s: promoted party %d -> party index %d (slot %d)",
                              static_cast<unsigned long>(dsts::NowMs()), infoScreen ? "info screen" : "party re-sort",
                              static_cast<int>(partyIndex), static_cast<int>(partyIndex), static_cast<int>(slot));
            }
            return partyIndex;
        }

        if (dsts::FirstTime(1, caller, k, slot)) {
            dsts::LogLine("[%lu ms] diag GetSlotIndex: promoted party %d -> slot %d, caller main+0x%lx",
                          static_cast<unsigned long>(dsts::NowMs()), 3 + k, static_cast<int>(slot), dsts::MainOffset(caller));
        }
        return slot;
    }
};

HOOK_DEFINE_TRAMPOLINE(PartyEntryAtHook) {
    static void* Callback(void* party, s32 index) {
        const uintptr_t caller = reinterpret_cast<uintptr_t>(__builtin_return_address(0));
        void* entry = Orig(party, index);
        /* Party indexes only (3..7): the same accessor also serves longer lists. */
        if (index >= 3 && index <= 7 && dsts::AnyPromoted() && dsts::FirstTime(2, caller, index, entry != nullptr ? 1 : 0)) {
            dsts::LogLine("[%lu ms] diag Party::EntryAt(%p, %d) -> %p, caller main+0x%lx",
                          static_cast<unsigned long>(dsts::NowMs()), party, static_cast<int>(index), entry, dsts::MainOffset(caller));
        }
        return entry;
    }
};

HOOK_DEFINE_TRAMPOLINE(PartyMemberAtHook) {
    static void* Callback(void* party, s32 index) {
        const uintptr_t caller = reinterpret_cast<uintptr_t>(__builtin_return_address(0));
        void* entry = Orig(party, index);
        /* Party indexes only (3..7): the same accessor also serves longer lists. */
        if (index >= 3 && index <= 7 && dsts::AnyPromoted() && dsts::FirstTime(3, caller, index, entry != nullptr ? 1 : 0)) {
            dsts::LogLine("[%lu ms] diag Party::MemberAt(%p, %d) -> %p, caller main+0x%lx",
                          static_cast<unsigned long>(dsts::NowMs()), party, static_cast<int>(index), entry, dsts::MainOffset(caller));
        }
        return entry;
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

    /* Refuse to touch the game unless this is exactly v262144. */
    if (!dsts::CheckSignatures())
        return;

    dsts::ApplyCodePatches();
    BattleAreaSetupHook::InstallAtOffset(dsts::off::BattleAreaSetup);
    BattleAreaRefreshHook::InstallAtOffset(dsts::off::BattleAreaRefresh);
    HudLayoutPanelsHook::InstallAtOffset(dsts::off::HudLayoutPanels);
    GetPlayerPartyUnitHook::InstallAtOffset(dsts::off::GetPlayerPartyUnit);
    BattleAreaPlaceUnitHook::InstallAtOffset(dsts::off::BattleAreaPlaceUnit);
    GetSlotIndexHook::InstallAtOffset(dsts::off::UnitSlotIndex);
    PartyEntryAtHook::InstallAtOffset(dsts::off::PartyEntryAt);
    PartyMemberAtHook::InstallAtOffset(dsts::off::PartyMemberAt);
    dsts::g_HooksInstalled = true;
}

extern "C" NORETURN void exl_exception_entry() {
    /* Note: this is only applicable in the context of applets/sysmodules. */
    EXL_ABORT("Default exception handler called!");
}
