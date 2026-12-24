#include "lib.hpp"

#include <cstring>

/*
 * VGDD2 Korean keyboard bridge
 *
 * Target: Cardfight!! Vanguard Dear Days 2 (Switch) ver 1.7.2
 *         main build ID 31705D2AA09326B33EED68E95193AA3C92083302
 *
 * The unofficial Korean patch draws Hangul glyphs over kanji cells of the game
 * font, so every Korean string in the game data is stored as kanji code points.
 * Text typed on the system keyboard is real Hangul and therefore never matches
 * (card search finds nothing), and the keyboard itself shows the game's guide
 * text as kanji.
 *
 * This module sits between the game and the system keyboard:
 *   1. Keyboard mode: free-text keyboards use "all languages" (mode 8), so the
 *      Korean layout is available. Same change as the stand-alone IPS patch.
 *   2. Before the keyboard opens: guide text and initial text are converted
 *      from the patch's kanji codes to real Hangul, so they read as Korean.
 *   3. After the keyboard closes: typed Hangul is converted to the patch's
 *      kanji codes, so the game compares it against its own data.
 *
 * Nothing is touched unless the game code matches ver 1.7.2 exactly.
 */

namespace vgkb {

    namespace off {
        /* u32 OpenKeyboard(KeyboardRequest*): the only caller of nn::swkbd::ShowKeyboard. */
        constexpr ptrdiff_t OpenKeyboard = 0x424b40;
        /* bl nn::swkbd::MakePreset / bl nn::swkbd::ShowKeyboard inside OpenKeyboard. */
        constexpr ptrdiff_t CallMakePreset = 0x424b70;
        constexpr ptrdiff_t CallShowKeyboard = 0x424e08;
        /* End of the free-text path inside OpenKeyboard: 3 instructions + 2 padding words. */
        constexpr ptrdiff_t ModeTail = 0x424eac;
        /* nn::swkbd::String* (heap object: char16_t* buffer, u64 buffer size in bytes). */
        constexpr ptrdiff_t ResultHolder = 0x1ab91d0;
    }

    /* KeyboardRequest fields used here (wchar_t strings, 4 bytes per character). */
    constexpr size_t kReqGuideText = 0x58;
    constexpr size_t kReqInitialText = 0x60;

    constexpr u32 kInsnOpenKeyboard = 0xA9BD7BFD;     /* stp x29, x30, [sp, #-0x30]! */
    constexpr u32 kInsnCallMakePreset = 0x9424A540;   /* bl nn::swkbd::MakePreset */
    constexpr u32 kInsnCallShowKeyboard = 0x9424A4AE; /* bl nn::swkbd::ShowKeyboard */

    constexpr int kTailWords = 5;
    /* ldr x20, [x19, #0x58]; cbnz x20, 0x424bdc; b 0x424c9c; (padding); (padding) */
    constexpr u32 kTailOriginal[kTailWords] = { 0xF9402E74, 0xB5FFE974, 0x17FFFF7A, 0x00000000, 0x00000000 };
    /* mov w8, #8; str w8, [sp, #0x208]; ldr x20, [x19, #0x58]; cbnz x20, 0x424bdc; b 0x424c9c */
    constexpr u32 kTailPatched[kTailWords] = { 0x52800108, 0xB9020BE8, 0xF9402E74, 0xB5FFE934, 0x17FFFF78 };

    /* Longest text handed to the keyboard that is converted (the game uses far less). */
    constexpr size_t kMaxText = 1024;

#include "hangul_table.inc"

    u32 ReadInsn(ptrdiff_t offset) {
        u32 insn;
        std::memcpy(&insn, reinterpret_cast<const void*>(exl::util::modules::GetTargetOffset(offset)), sizeof(insn));
        return insn;
    }

    bool TailMatches(const u32* words) {
        for (int i = 0; i < kTailWords; i++) {
            if (ReadInsn(off::ModeTail + i * 4) != words[i])
                return false;
        }
        return true;
    }

    /* True only for ver 1.7.2. The mode tail may already carry the IPS patch. */
    bool CheckSignatures() {
        if (ReadInsn(off::OpenKeyboard) != kInsnOpenKeyboard)
            return false;
        if (ReadInsn(off::CallMakePreset) != kInsnCallMakePreset)
            return false;
        if (ReadInsn(off::CallShowKeyboard) != kInsnCallShowKeyboard)
            return false;
        return TailMatches(kTailOriginal) || TailMatches(kTailPatched);
    }

    void ApplyKeyboardModePatch() {
        if (!TailMatches(kTailOriginal))
            return; /* Already patched by the IPS. */
        exl::patch::CodePatcher patcher(static_cast<uintptr_t>(off::ModeTail));
        for (int i = 0; i < kTailWords; i++)
            patcher.Write<u32>(kTailPatched[i]);
    }

    /* Typed Hangul -> code stored in the game data. Anything else is kept. */
    char16_t HangulToCode(char16_t ch) {
        if (ch >= 0xAC00 && ch <= 0xD7A3) {
            const u16 code = kHangulToCode[ch - 0xAC00];
            if (code != 0)
                return static_cast<char16_t>(code);
        }
        return ch;
    }

    /* Code stored in the game data -> Hangul shown by the patched font. Anything else is kept. */
    char32_t CodeToHangul(char32_t ch) {
        if (ch > 0xFFFF)
            return ch;
        size_t lo = 0;
        size_t hi = sizeof(kCodeToHangul) / sizeof(kCodeToHangul[0]);
        while (lo < hi) {
            const size_t mid = (lo + hi) / 2;
            if (kCodeToHangul[mid].code < ch)
                lo = mid + 1;
            else
                hi = mid;
        }
        if (lo < sizeof(kCodeToHangul) / sizeof(kCodeToHangul[0]) && kCodeToHangul[lo].code == ch)
            return kCodeToHangul[lo].hangul;
        return ch;
    }

    /* Copies a game string for the keyboard, with codes turned into Hangul. */
    void CopyAsHangul(char32_t* dst, const char32_t* src) {
        size_t i = 0;
        for (; i < kMaxText && src[i] != 0; i++)
            dst[i] = CodeToHangul(src[i]);
        dst[i] = 0;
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
        size_t limit = static_cast<size_t>(sizeBytes / sizeof(char16_t));
        if (limit > kMaxText)
            limit = kMaxText;
        for (size_t i = 0; i < limit && text[i] != 0; i++)
            text[i] = HangulToCode(text[i]);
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

    /* Refuse to touch the game unless this is exactly ver 1.7.2. */
    if (!vgkb::CheckSignatures())
        return;

    vgkb::ApplyKeyboardModePatch();
    OpenKeyboardHook::InstallAtOffset(vgkb::off::OpenKeyboard);
}

extern "C" NORETURN void exl_exception_entry() {
    /* Note: this is only applicable in the context of applets/sysmodules. */
    EXL_ABORT("Default exception handler called!");
}
