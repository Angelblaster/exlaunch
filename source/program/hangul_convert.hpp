#pragma once

#include <cstddef>
#include <cstdint>

/*
 * Text conversion of the keyboard bridge: Hangul <-> the codes the Korean patch stores.
 * Nothing here depends on the game or on exlaunch, so tools/test_convert.cpp builds it on a PC.
 */

namespace vgkb {

    /* Longest text that is converted (the game uses far less). */
    inline constexpr std::size_t kMaxText = 1024;

#include "hangul_table.inc"

    inline constexpr std::size_t kCodeCount = sizeof(kCodeToHangul) / sizeof(kCodeToHangul[0]);

    /* Typed Hangul -> code stored in the game data. Anything else is kept. */
    inline char16_t HangulToCode(char16_t ch) {
        if (ch >= 0xAC00 && ch <= 0xD7A3) {
            const std::uint16_t code = kHangulToCode[ch - 0xAC00];
            if (code != 0)
                return static_cast<char16_t>(code);
        }
        return ch;
    }

    /* Code stored in the game data -> Hangul shown by the patched font. Anything else is kept. */
    inline char32_t CodeToHangul(char32_t ch) {
        if (ch > 0xFFFF)
            return ch;
        std::size_t lo = 0;
        std::size_t hi = kCodeCount;
        while (lo < hi) {
            const std::size_t mid = (lo + hi) / 2;
            if (kCodeToHangul[mid].code < ch)
                lo = mid + 1;
            else
                hi = mid;
        }
        if (lo < kCodeCount && kCodeToHangul[lo].code == ch)
            return kCodeToHangul[lo].hangul;
        return ch;
    }

    /* Copies a game string for the keyboard, with codes turned into Hangul. dst holds kMaxText + 1 characters. */
    inline void CopyAsHangul(char32_t* dst, const char32_t* src) {
        std::size_t i = 0;
        for (; i < kMaxText && src[i] != 0; i++)
            dst[i] = CodeToHangul(src[i]);
        dst[i] = 0;
    }

    /* Turns the Hangul of a keyboard result into codes, in place. capacity is the buffer size in characters. */
    inline void ConvertToCodes(char16_t* text, std::size_t capacity) {
        if (capacity > kMaxText)
            capacity = kMaxText;
        for (std::size_t i = 0; i < capacity && text[i] != 0; i++)
            text[i] = HangulToCode(text[i]);
    }
}
