#include "lib.hpp"

#include <cstring>

#include "hangul_convert.hpp"

/*
 * VGDD1 Korean keyboard bridge
 *
 * Target: Cardfight!! Vanguard Dear Days (Switch) ver 1.7.1
 *         main build ID F81EE61AA514F48E8B42D4241586CAAB1E1CF407
 *
 * The Korean patch draws Hangul glyphs over kanji cells of the game font and
 * stores its text in the English slot, so every Korean string in the game data
 * is made of kanji code points. Text typed on the system keyboard is real
 * Hangul and therefore never matches (card search finds nothing), and the
 * keyboard itself shows the game's guide text as kanji.
 *
 * This module sits between the game and the system keyboard:
 *   1. Keyboard mode: with the game language set to English (the slot the
 *      Korean patch uses), free-text keyboards open as "all languages"
 *      (mode 8) instead of "Latin only" (mode 4), so the Korean layout is
 *      available. Japanese is left as it is.
 *   2. Before the keyboard opens: guide text and initial text are converted
 *      from the patch's kanji codes to real Hangul, so they read as Korean.
 *   3. After the keyboard closes: typed Hangul is converted to the patch's
 *      kanji codes, so the game compares it against its own data.
 *
 * Nothing is touched unless the game code matches ver 1.7.1 exactly.
 */

namespace vgkb {

    namespace off {
        /* u32 OpenKeyboard(KeyboardRequest*): the only caller of nn::swkbd::ShowKeyboard. */
        constexpr ptrdiff_t OpenKeyboard = 0x3da510;
        /* bl nn::swkbd::MakePreset / bl nn::swkbd::ShowKeyboard inside OpenKeyboard. */
        constexpr ptrdiff_t CallMakePreset = 0x3da540;
        constexpr ptrdiff_t CallShowKeyboard = 0x3da7a8;
        /*
         * Free-text path inside OpenKeyboard. The request carries the game language
         * (2 = English, 13 = Japanese); a jump table picks the keyboard mode from it.
         * Every Latin language stores w9, which is loaded here with 4 (Latin only).
         */
        constexpr ptrdiff_t LatinMode = 0x3da580;
        /* str w9, [sp, #0x200]: the jump table target that stores it into the keyboard config. */
        constexpr ptrdiff_t LatinModeStore = 0x3da81c;
        /* adrp + ldr that fetch the address of the result holder below. */
        constexpr ptrdiff_t LoadResultHolder = 0x3da72c;
        /* nn::swkbd::String* (heap object: char16_t* buffer, u64 buffer size in bytes). */
        constexpr ptrdiff_t ResultHolder = 0x2ce8350;
    }

    /* KeyboardRequest fields used here (wchar_t strings, 4 bytes per character). */
    constexpr size_t kReqGuideText = 0x58;
    constexpr size_t kReqInitialText = 0x60;

    constexpr u32 kInsnOpenKeyboard = 0xA9BD7BFD;     /* stp x29, x30, [sp, #-0x30]! */
    constexpr u32 kInsnCallMakePreset = 0x940AF444;   /* bl nn::swkbd::MakePreset */
    constexpr u32 kInsnCallShowKeyboard = 0x940AF3BE; /* bl nn::swkbd::ShowKeyboard */
    constexpr u32 kInsnLatinModeStore = 0xB90203E9;   /* str w9, [sp, #0x200] */
    constexpr u32 kInsnLoadResultHolder[2] = { 0x900035D4, 0xF9465A94 }; /* adrp x20, 0xa92000; ldr x20, [x20, #0xcb0] */

    constexpr u32 kInsnLatinModeOriginal = 0x52800089; /* mov w9, #4 (Latin only) */
    constexpr u32 kInsnLatinModePatched = 0x52800109;  /* mov w9, #8 (all languages) */

    u32 ReadInsn(ptrdiff_t offset) {
        u32 insn;
        std::memcpy(&insn, reinterpret_cast<const void*>(exl::util::modules::GetTargetOffset(offset)), sizeof(insn));
        return insn;
    }

    /* True only for ver 1.7.1. The mode instruction may already be patched. */
    bool CheckSignatures() {
        if (ReadInsn(off::OpenKeyboard) != kInsnOpenKeyboard)
            return false;
        if (ReadInsn(off::CallMakePreset) != kInsnCallMakePreset)
            return false;
        if (ReadInsn(off::CallShowKeyboard) != kInsnCallShowKeyboard)
            return false;
        if (ReadInsn(off::LatinModeStore) != kInsnLatinModeStore)
            return false;
        if (ReadInsn(off::LoadResultHolder) != kInsnLoadResultHolder[0])
            return false;
        if (ReadInsn(off::LoadResultHolder + 4) != kInsnLoadResultHolder[1])
            return false;
        const u32 mode = ReadInsn(off::LatinMode);
        return mode == kInsnLatinModeOriginal || mode == kInsnLatinModePatched;
    }

    void ApplyKeyboardModePatch() {
        if (ReadInsn(off::LatinMode) != kInsnLatinModeOriginal)
            return; /* Already patched. */
        exl::patch::CodePatcher patcher(static_cast<uintptr_t>(off::LatinMode));
        patcher.Write<u32>(kInsnLatinModePatched);
    }

    /* Turns the Hangul of the keyboard result into codes, in place. */
    void ConvertKeyboardResult() {
        const void* holder;
        std::memcpy(&holder, reinterpret_cast<const void*>(exl::util::modules::GetTargetOffset(off::ResultHolder)), sizeof(holder));
        if (holder == nullptr)
            return;
        char16_t* text;
        u64 sizeBytes;
        std::memcpy(&text, holder, sizeof(text));
        std::memcpy(&sizeBytes, static_cast<const u8*>(holder) + 8, sizeof(sizeBytes));
        if (text == nullptr)
            return;
        ConvertToCodes(text, static_cast<size_t>(sizeBytes / sizeof(char16_t)));
    }

    template<typename T>
    T ReadField(const void* base, size_t offset) {
        T value;
        std::memcpy(&value, static_cast<const u8*>(base) + offset, sizeof(T));
        return value;
    }

    template<typename T>
    void WriteField(void* base, size_t offset, T value) {
        std::memcpy(static_cast<u8*>(base) + offset, &value, sizeof(T));
    }

    /* The keyboard is modal and opened from one place, so one set of buffers is enough. */
    char32_t g_GuideText[kMaxText + 1];
    char32_t g_InitialText[kMaxText + 1];
}

HOOK_DEFINE_TRAMPOLINE(OpenKeyboardHook) {
    static u32 Callback(void* request) {
        const char32_t* guide = vgkb::ReadField<const char32_t*>(request, vgkb::kReqGuideText);
        const char32_t* initial = vgkb::ReadField<const char32_t*>(request, vgkb::kReqInitialText);

        if (guide != nullptr) {
            vgkb::CopyAsHangul(vgkb::g_GuideText, guide);
            vgkb::WriteField<const char32_t*>(request, vgkb::kReqGuideText, vgkb::g_GuideText);
        }
        if (initial != nullptr) {
            vgkb::CopyAsHangul(vgkb::g_InitialText, initial);
            vgkb::WriteField<const char32_t*>(request, vgkb::kReqInitialText, vgkb::g_InitialText);
        }

        /* Returns after the keyboard has been closed. */
        const u32 result = Orig(request);

        vgkb::WriteField<const char32_t*>(request, vgkb::kReqGuideText, guide);
        vgkb::WriteField<const char32_t*>(request, vgkb::kReqInitialText, initial);

        vgkb::ConvertKeyboardResult();
        return result;
    }
};

extern "C" void exl_main(void* x0, void* x1) {
    /* Setup hooking environment. */
    exl::hook::Initialize();

    /* Refuse to touch the game unless this is exactly ver 1.7.1. */
    if (!vgkb::CheckSignatures())
        return;

    vgkb::ApplyKeyboardModePatch();
    OpenKeyboardHook::InstallAtOffset(vgkb::off::OpenKeyboard);
}

extern "C" NORETURN void exl_exception_entry() {
    /* Note: this is only applicable in the context of applets/sysmodules. */
    EXL_ABORT("Default exception handler called!");
}
