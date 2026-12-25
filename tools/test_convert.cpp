/*
 * PC test of source/program/hangul_convert.hpp. Run through tools/test_convert.py, which feeds
 * the mapping (tools/vgdd1_hangul_map.json) on stdin as "<hangul hex> <code hex>" lines.
 */
#include <cstdio>
#include <cstring>
#include <vector>

#include "../source/program/hangul_convert.hpp"

static int g_failed = 0;

#define CHECK(cond)                                                    \
    do {                                                               \
        if (!(cond)) {                                                 \
            std::printf("FAIL line %d: %s\n", __LINE__, #cond);        \
            g_failed++;                                                \
        }                                                              \
    } while (0)

int main() {
    using namespace vgkb;

    /* 1. Every pair of the mapping, both directions. */
    std::vector<bool> mapped(11172, false);
    unsigned hangul, code;
    int pairs = 0;
    while (std::scanf("%x %x", &hangul, &code) == 2) {
        pairs++;
        mapped[hangul - 0xAC00] = true;
        CHECK(HangulToCode(static_cast<char16_t>(hangul)) == code);
        CHECK(CodeToHangul(code) == hangul);
    }
    CHECK(pairs == static_cast<int>(kCodeCount));

    /* 2. Syllables outside the mapping are kept, and no code is itself a syllable. */
    for (unsigned h = 0xAC00; h <= 0xD7A3; h++) {
        if (!mapped[h - 0xAC00])
            CHECK(HangulToCode(static_cast<char16_t>(h)) == h);
        CHECK(CodeToHangul(h) == h);
    }

    /* 3. The code table is sorted, so the binary search is valid. */
    for (std::size_t i = 1; i < kCodeCount; i++)
        CHECK(kCodeToHangul[i - 1].code < kCodeToHangul[i].code);

    /* 4. Everything that is not part of the mapping passes through untouched, both ways. */
    int untouched = 0;
    for (unsigned c = 1; c <= 0xFFFF; c++) {
        bool isCode = false;
        for (std::size_t i = 0; i < kCodeCount; i++)
            if (kCodeToHangul[i].code == c) { isCode = true; break; }
        if (!isCode) {
            CHECK(CodeToHangul(c) == c);
            untouched++;
        }
        if (c < 0xAC00 || c > 0xD7A3)
            CHECK(HangulToCode(static_cast<char16_t>(c)) == c);
    }
    CHECK(untouched == 0xFFFF - static_cast<int>(kCodeCount));
    CHECK(CodeToHangul(0x1F600) == 0x1F600);
    CHECK(CodeToHangul(0x10000 + kCodeToHangul[0].code) == 0x10000 + kCodeToHangul[0].code);

    /* 5. CopyAsHangul: converts, keeps other characters, terminates, and stops at kMaxText. */
    {
        const char32_t src[] = { kCodeToHangul[0].code, U'A', U' ', kCodeToHangul[kCodeCount - 1].code, U'カ', 0, U'X' };
        char32_t dst[kMaxText + 1];
        std::memset(dst, 0xEE, sizeof(dst));
        CopyAsHangul(dst, src);
        CHECK(dst[0] == kCodeToHangul[0].hangul && dst[1] == U'A' && dst[2] == U' ');
        CHECK(dst[3] == kCodeToHangul[kCodeCount - 1].hangul && dst[4] == U'カ' && dst[5] == 0);
        CHECK(dst[6] == 0xEEEEEEEE);

        std::vector<char32_t> longSrc(kMaxText + 50, kCodeToHangul[1].code);
        longSrc.push_back(0);
        std::vector<char32_t> longDst(kMaxText + 2, 0xEEEEEEEE);
        CopyAsHangul(longDst.data(), longSrc.data());
        CHECK(longDst[kMaxText - 1] == kCodeToHangul[1].hangul);
        CHECK(longDst[kMaxText] == 0);
        CHECK(longDst[kMaxText + 1] == 0xEEEEEEEE);
    }

    /* 6. ConvertToCodes: in place, stops at the terminator and at the capacity. */
    {
        const char16_t h0 = kCodeToHangul[0].hangul, c0 = kCodeToHangul[0].code;
        char16_t text[8] = { h0, u'a', h0, 0, h0, h0, h0, h0 };
        ConvertToCodes(text, 8);
        CHECK(text[0] == c0 && text[1] == u'a' && text[2] == c0 && text[3] == 0);
        CHECK(text[4] == h0 && text[7] == h0);

        char16_t noEnd[4] = { h0, h0, h0, h0 };
        ConvertToCodes(noEnd, 2);
        CHECK(noEnd[0] == c0 && noEnd[1] == c0 && noEnd[2] == h0 && noEnd[3] == h0);

        std::vector<char16_t> big(kMaxText + 10, h0);
        ConvertToCodes(big.data(), big.size());
        CHECK(big[kMaxText - 1] == c0);
        CHECK(big[kMaxText] == h0);

        ConvertToCodes(text, 0);
    }

    std::printf("%d pairs, %d other characters checked, %d failure(s)\n", pairs, untouched, g_failed);
    return g_failed == 0 ? 0 : 1;
}
